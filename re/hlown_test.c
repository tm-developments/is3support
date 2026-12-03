/* Harness: the Windows 95 selection highlight (navy) stays out of Windows'
 * own dialogs (x86redir.c hl_windows_own; owner, Vista 2026-12-01: text
 * selected in Map Network Drive was navy).
 * This exe plays the engine image: it loads is3x86.dll and opens the old-
 * style file dialog through its own import.  Network... (psh14), answered
 * here, opens a dialog of a Windows module (shell32) with a selected edit
 * box, and one of this program's, both modally, as Windows opens Map
 * Network Drive.
 *   A  Choose Directory's path box: its selection navy (control)
 *   B  the Windows dialog's edit: no navy, today's highlight instead (old:
 *      navy), and its list box the same
 *   C  after it, Choose Directory's path box is navy again
 * A host whose highlight is navy already is a skip.
 * Build (from re): i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o hlown.exe
 *   hlown_test.c -lgdi32 -lcomdlg32
 * usage: hlown <is3x86.dll>   (on the desktop; not under High Contrast) */
#include <windows.h>
#include <commdlg.h>
#include <stdio.h>

static int fails;
static COLORREF g_today;               /* read before the DLL wraps GetSysColor */
static void check(int ok, const char *s)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", s);
    if (!ok) fails++;
}

static void pump(DWORD ms)
{
    DWORD t = GetTickCount();
    MSG m;
    while (GetTickCount() - t < ms) {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        Sleep(5);
    }
}

/* pixels of color c in the window, read from its own surface */
static int count(HWND h, COLORREF c)
{
    RECT r;
    HDC d = GetWindowDC(h), m = CreateCompatibleDC(d);
    HBITMAP b;
    int x, y, n = 0;
    GetWindowRect(h, &r);
    r.right -= r.left; r.bottom -= r.top;
    b = CreateCompatibleBitmap(d, r.right, r.bottom);
    SelectObject(m, b);
    BitBlt(m, 0, 0, r.right, r.bottom, d, 0, 0, SRCCOPY);
    for (y = 0; y < r.bottom; y++)
        for (x = 0; x < r.right; x++) if (GetPixel(m, x, y) == c) n++;
    DeleteDC(m); DeleteObject(b); ReleaseDC(h, d);
    return n;
}

static INT_PTR CALLBACK dp(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)h; (void)w; (void)l;
    return m == WM_INITDIALOG;
}

static HWND g_ofn;
/* user32's own, read before the DLL wraps this program's imports: the
 * dialog is made as Windows makes its own */
typedef HWND (WINAPI *cdi_t)(HINSTANCE, LPCDLGTEMPLATEA, HWND, DLGPROC, LPARAM);
typedef HWND (WINAPI *cwe_t)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
static cdi_t u_cdi;
static cwe_t u_cwe;
static BOOL (WINAPI *u_show)(HWND, int);
static void foreign(void)
{
    struct { DLGTEMPLATE t; WORD z[4]; } T;
    HWND h, e, k;
    int a, b, c, d;
    char s[200];
    COLORREF today = g_today;
    EnableWindow(g_ofn, FALSE);
    memset(&T, 0, sizeof T);
    T.t.style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    T.t.x = 20; T.t.y = 20; T.t.cx = 160; T.t.cy = 90;
    h = u_cdi(GetModuleHandleA("shell32.dll"), &T.t, g_ofn, dp, 0);
    e = u_cwe(WS_EX_CLIENTEDGE, "Edit", "dsfdsfd", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 10, 10, 200, 24, h,
                        NULL, NULL, NULL);
    k = u_cwe(WS_EX_CLIENTEDGE, "ListBox", "", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 10, 50, 200, 60, h,
                        NULL, NULL, NULL);
    SendMessageA(k, LB_ADDSTRING, 0, (LPARAM)"one");
    SendMessageA(k, LB_SETCURSEL, 0, 0);
    u_show(h, SW_SHOW);
    SetForegroundWindow(h);
    SetActiveWindow(h);
    SetFocus(e);
    SendMessageA(e, EM_SETSEL, 0, -1);
    pump(400);
    a = count(e, RGB(0, 0, 0x80)); b = count(e, today);
    c = count(k, RGB(0, 0, 0x80)); d = count(k, today);
    sprintf(s, "B Windows' dialog: the edit navy %d (want 0), today's %d; the list navy %d (want 0), today's %d", a, b, c, d);
    check(!a && b > 50 && !c && d > 50, s);
    EnableWindow(g_ofn, TRUE);
    DestroyWindow(h);
    SetActiveWindow(g_ofn);
}

static int own_edit(const char *what)
{
    HWND e = GetDlgItem(g_ofn, 0x480);
    int n;
    char s[120];
    SetFocus(e);
    SendMessageA(e, EM_SETSEL, 0, -1);
    pump(300);
    n = count(e, RGB(0, 0, 0x80));
    sprintf(s, "%s: navy %d, today's %d", what, n, count(e, g_today));
    check(n > 50, s);
    return n;
}

static void CALLBACK go(HWND w, UINT m, UINT_PTR id, DWORD t)
{
    (void)m; (void)t;
    KillTimer(w, id);
    SetForegroundWindow(g_ofn);
    SetDlgItemTextA(g_ofn, 0x480, "C:\\WINDOWS");
    own_edit("A Choose Directory's path box");
    SendDlgItemMessageA(g_ofn, 0x40D, BM_CLICK, 0, 0);
    own_edit("C Choose Directory's path box after it");
    PostMessageA(g_ofn, WM_COMMAND, IDCANCEL, 0);
}

static UINT_PTR CALLBACK hook(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)l;
    if (m == WM_INITDIALOG) {
        g_ofn = h;
        SetTimer(h, 77, 800, go);
    }
    if (m == WM_COMMAND && LOWORD(w) == 0x40D) { foreign(); return 1; }
    return 0;
}

int main(int argc, char **argv)
{
    OPENFILENAMEA o;
    char f[MAX_PATH] = "";
    HWND bg;
    HMODULE u = GetModuleHandleA("user32.dll");
    g_today = GetSysColor(COLOR_HIGHLIGHT);
    u_cdi = (cdi_t)(void (*)(void))GetProcAddress(u, "CreateDialogIndirectParamA");
    u_cwe = (cwe_t)(void (*)(void))GetProcAddress(u, "CreateWindowExA");
    u_show = (BOOL (WINAPI *)(HWND, int))(void (*)(void))GetProcAddress(u, "ShowWindow");
    if (argc != 2 || !LoadLibraryA(argv[1])) { printf("usage: hlown <is3x86.dll>\n"); return 2; }
    LoadLibraryA("shell32.dll");
    if (g_today == RGB(0, 0, 0x80)) { printf("skip: the highlight is navy\n"); return 0; }
    bg = CreateWindowA("Static", "hlown", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 60, 60, 700, 500, NULL, NULL, NULL, NULL);
    memset(&o, 0, sizeof o);
    o.lStructSize = 76;
    o.hwndOwner = bg;
    o.lpstrFile = f;
    o.nMaxFile = sizeof f;
    o.Flags = OFN_ENABLEHOOK;
    o.lpfnHook = hook;
    GetOpenFileNameA(&o);
    printf("%s (%d failure(s))\n", fails ? "FAILED" : "PASSED", fails);
    return fails != 0;
}
