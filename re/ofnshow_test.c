/* Harness: Choose Directory (the old-style GetOpenFileNameA picker) has the
 * Windows 95 frame before it is first shown (src32/x86redir.c nofade_cwp;
 * owner, 10 x64 at 150 %, 2026-12-03, flashcap capture: at its first
 * opening the picker showed one frame with Windows' own white title bar
 * and caption buttons before ours).  comdlg32 can show the dialog before
 * the hook procedure's WM_INITDIALOG, where the frame used to be put on.
 * This exe plays the engine (is3x86.dll patches its imports at load) and
 * watches, on its own thread, every moment the picker is shown.
 *   S1  at the first show, the picker already carries the Windows 95 frame
 *   S2  ... at every later show too (none without it)
 *   S3  the picker is cloaked as it first shows (compositor; nothing
 *       of it reaches the screen half-drawn)
 *   S4  ... and uncloaked once its thread has painted it (400 ms on)
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o ofnshow_test.exe ofnshow_test.c -lcomdlg32
 * usage: ofnshow_test <is3x86.dll>   (on the desktop) */
#include <windows.h>
#include <commdlg.h>
#include <stdio.h>

#define FRAME_PROP "IS3X86_FrameProc"      /* w95box.h W95_FRAME_PROP */

static int fails;
static void check(int ok, const char *what, const char *det)
{
    printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", what, det ? "  -- " : "", det ? det : "");
    if (!ok) fails++;
}

static HWND g_dlg;
static int g_shows, g_shows_framed, g_first_framed = -1;
static int g_first_cloaked = -1, g_later_cloaked = -1;
typedef HRESULT (WINAPI *dga_t)(HWND, DWORD, PVOID, DWORD);
static dga_t g_dga;
static int cloaked(HWND h)
{
    DWORD c = 0;
    if (!g_dga) {
        HMODULE d = LoadLibraryA("dwmapi.dll");
        if (d) g_dga = (dga_t)(void (*)(void))GetProcAddress(d, "DwmGetWindowAttribute");
    }
    return g_dga && SUCCEEDED(g_dga(h, 14 /* DWMWA_CLOAKED */, &c, sizeof c)) && c;
}

static int is_picker(HWND h)
{
    char t[64] = "", c[16] = "";
    if (!h || (GetWindowLongA(h, GWL_STYLE) & WS_CHILD)) return 0;
    GetClassNameA(h, c, sizeof c);
    GetWindowTextA(h, t, sizeof t);
    return !lstrcmpA(c, "#32770") && !lstrcmpA(t, "Choose Directory");
}

static void saw_show(HWND h)
{
    int framed;
    if (!is_picker(h)) return;
    framed = GetPropA(h, FRAME_PROP) != NULL;
    if (g_first_framed < 0) g_first_framed = framed;
    if (g_first_cloaked < 0) g_first_cloaked = cloaked(h);
    g_shows++;
    if (framed) g_shows_framed++;
}

static LRESULT CALLBACK cwp(int c, WPARAM w, LPARAM l)
{
    const CWPSTRUCT *p = (const CWPSTRUCT *)l;
    if (c == HC_ACTION && p) {
        if (p->message == WM_SHOWWINDOW && p->wParam) saw_show(p->hwnd);
        else if (p->message == WM_WINDOWPOSCHANGING && p->lParam &&
                 (((const WINDOWPOS *)p->lParam)->flags & SWP_SHOWWINDOW) && !IsWindowVisible(p->hwnd))
            saw_show(p->hwnd);
    }
    return CallNextHookEx(NULL, c, w, l);
}

static UINT_PTR CALLBACK hook(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)w; (void)l;
    if (m == WM_INITDIALOG) { g_dlg = h; SetTimer(h, 1, 400, NULL); }
    if (m == WM_TIMER) {
        KillTimer(h, 1);
        g_later_cloaked = cloaked(h);         /* 400 ms on: shown */
        PostMessageA(h, WM_COMMAND, IDCANCEL, 0);
        return 1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    OPENFILENAMEA o;
    char file[MAX_PATH] = "", det[160];
    HHOOK hk;
    if (argc != 2) { printf("usage: ofnshow_test <is3x86.dll>\n"); return 2; }
    if (!LoadLibraryA(argv[1])) { printf("load failed %lu\n", GetLastError()); return 2; }
    hk = SetWindowsHookExA(WH_CALLWNDPROC, cwp, NULL, GetCurrentThreadId());
    memset(&o, 0, sizeof o);
    o.lStructSize = sizeof o;
    o.lpstrFile = file;
    o.nMaxFile = sizeof file;
    o.lpstrTitle = "Choose Directory";
    o.Flags = OFN_HIDEREADONLY | OFN_ENABLEHOOK;      /* old-style, as the engine's */
    o.lpfnHook = hook;
    GetOpenFileNameA(&o);
    UnhookWindowsHookEx(hk);
    if (!g_shows) { printf("skip: the picker was never seen showing (High Contrast?)\n"); return 0; }
    wsprintfA(det, "first show framed: %s; shows %d, framed %d", g_first_framed ? "yes" : "NO", g_shows, g_shows_framed);
    check(g_first_framed == 1, "S1 the picker carries the Windows 95 frame at its first show", det);
    check(g_shows_framed == g_shows, "S2 every show framed", det);
    {
        BOOL comp = FALSE;
        HRESULT (WINAPI *ce)(BOOL *) = NULL;
        HMODULE d = LoadLibraryA("dwmapi.dll");
        if (d) ce = (HRESULT (WINAPI *)(BOOL *))(void (*)(void))GetProcAddress(d, "DwmIsCompositionEnabled");
        if (!ce || FAILED(ce(&comp)) || !comp) printf("skip S3 / S4: no compositor\n");
        else {
            wsprintfA(det, "cloaked at its first show: %s", g_first_cloaked == 1 ? "yes" : "NO");
            check(g_first_cloaked == 1, "S3 the picker is cloaked as it first shows (nothing half-drawn)", det);
            wsprintfA(det, "cloaked 400 ms later: %s", g_later_cloaked == 1 ? "YES" : g_later_cloaked == 0 ? "no" : "?");
            check(g_later_cloaked == 0, "S4 ... and uncloaked once painted", det);
        }
    }
    printf(fails ? "FAILED (%d)\n" : "PASSED\n", fails);
    return fails;
}
