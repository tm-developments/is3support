/* Harness: no compositor fade on any popup the engine opens (owner
 * 2026-11-14: "the Choose Directory popup and other similar or related
 * popups" still animate).  This exe plays the engine image (is3x86.dll
 * patches its IAT at load) and opens, over a white backdrop, in turn:
 *   A  old-style GetOpenFileNameA
 *   B  Explorer-style GetOpenFileNameA (comdlg32 creates that dialog
 *      itself, past every IAT wrapper)
 *   C  MessageBoxA
 *   D  a gray DialogBoxIndirectParamA (the wizard's kind)
 *   E  a dialog of its own window class (BWCC-like, not gray)
 *   G  _ISRES.DLL DIALOG 10500 as the old-style template with an engine
 *      hook: IS3's own Choose Directory (v104 0x41CBB5; when an
 *      _isres.dll is given)
 *   H  Windows' own Map Network Drive (mpr, as Network... opens it), over a
 *      black backdrop: the compositor's effects kept (owner 2026-11-30; at
 *      least 3 blends showing or hiding; HEAD: 0)
 * A watcher thread finds each popup as soon as it is visible, samples a
 * pixel on its left edge every ~2 ms for 300 ms, closes it (IDCANCEL),
 * and samples again: samples that are neither the first nor the last
 * color are a fade's blends (a fade: 8..20 of them; 1 or 2 are the
 * dialog painting in).  Each popup must show fewer than 3 on both.  Without
 * the DLL, A, B and G fade every run; C, D and E did in some runs only
 * (Windows 11 does not always animate them), so they are no control.
 * With composition off: "skip".
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o popfade.exe popfade_test.c -lgdi32 -lcomdlg32
 * usage: popfade <is3x86.dll | none> [_isres.dll]   (run on the desktop) */
#include <windows.h>
#include <commdlg.h>
#include <stdio.h>
#include <string.h>

static int fails;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static DWORD g_ui_tid;
static HWND g_back;
static HMODULE g_res;
static volatile LONG g_in, g_out, g_found, g_cov;
static int g_own;                            /* case H */
static WORD g_tmpl[256], g_tmpl_own[256];
static char g_file[MAX_PATH];

static int blends(HDC s, POINT pt)
{
    HDC m = CreateCompatibleDC(s);
    HBITMAP b = CreateCompatibleBitmap(s, 1, 1), ob = (HBITMAP)SelectObject(m, b);
    COLORREF seq[400];
    int n = 0, k, mid = 0;
    DWORD t0;
    for (t0 = GetTickCount(); GetTickCount() - t0 < 300 && n < 400; Sleep(2)) {
        BitBlt(m, 0, 0, 1, 1, s, pt.x, pt.y, SRCCOPY | CAPTUREBLT);
        seq[n++] = GetPixel(m, 0, 0);
    }
    for (k = 0; k < n; k++)
        if (seq[k] != seq[0] && seq[k] != seq[n - 1]) mid++;
    SelectObject(m, ob);
    DeleteObject(b);
    DeleteDC(m);
    return mid;
}

static BOOL CALLBACK find_one(HWND w, LPARAM l)
{
    HWND *found = (HWND *)l;
    if (w != g_back && IsWindowVisible(w) && !(GetWindowLongA(w, GWL_STYLE) & WS_CHILD)) {
        char cls[64] = "";
        GetClassNameA(w, cls, sizeof cls);
        if (lstrcmpA(cls, "IS3X86_PageCover")) { *found = w; return FALSE; }
    }
    return TRUE;
}

static DWORD WINAPI watcher(LPVOID p)
{
    HDC s = GetDC(NULL);
    HWND w = NULL;
    DWORD t0 = GetTickCount();
    RECT r;
    POINT pt;
    (void)p;
    while (!w && GetTickCount() - t0 < 5000) {
        EnumThreadWindows(g_ui_tid, find_one, (LPARAM)&w);
        if (!w) Sleep(1);
    }
    if (w) {
        GetWindowRect(w, &r);
        pt.x = r.left + 12;               /* left edge: frame / face, never a control */
        pt.y = r.top + (r.bottom - r.top) / 2;
        g_in = blends(s, pt);
        {   /* another program's window over the sample point: not a fade */
            DWORD pid = 0;
            HWND at = WindowFromPoint(pt);
            if (at) GetWindowThreadProcessId(at, &pid);
            g_cov = pid != GetCurrentProcessId();
        }
        if (g_own) { Sleep(700); PostMessageA(w, WM_CLOSE, 0, 0); }
        else PostMessageA(w, WM_COMMAND, IDCANCEL, 0);
        g_out = blends(s, pt);
        InterlockedExchange(&g_found, 1);
    }
    ReleaseDC(NULL, s);
    return 0;
}

static void run(const char *what, void (*open)(void))
{
    HANDLE th;
    char line[160];
    g_in = g_out = -1;
    g_found = 0;
    g_cov = 0;
    th = CreateThread(NULL, 0, watcher, NULL, 0, NULL);
    open();
    WaitForSingleObject(th, 8000);
    CloseHandle(th);
    printf("     %s: %ld blended samples showing, %ld hiding\n", what, (long)g_in, (long)g_out);
    sprintf(line, "%s: no fade in or out", what);
    if (g_cov) {
        printf("skip %s (covered by another program's window)\n", line);
        return;
    }
    /* a fade gives 8..20 in-between samples; 1 or 2 are the dialog
     * painting itself in (seen with the DLL on and off alike) */
    if (g_own) {
        sprintf(line, "%s: the compositor's effects kept", what);
        check(g_found && (g_in >= 3 || g_out >= 3), line);
        return;
    }
    check(g_found && g_in >= 0 && g_in < 3 && g_out >= 0 && g_out < 3, line);
}

static void ofn(DWORD flags)
{
    OPENFILENAMEA o;
    memset(&o, 0, sizeof o);
    o.lStructSize = sizeof o;
    o.hwndOwner = g_back;
    o.lpstrFilter = "All files\0*.*\0";
    g_file[0] = 0;
    o.lpstrFile = g_file;
    o.nMaxFile = sizeof g_file;
    o.lpstrTitle = "Choose Directory";
    o.Flags = flags | OFN_HIDEREADONLY;
    GetOpenFileNameA(&o);
}
static void open_a(void) { ofn(0); }
static void open_b(void) { ofn(OFN_EXPLORER); }
static void open_c(void) { MessageBoxA(g_back, "Setup has finished.", "Setup", MB_OK | MB_ICONINFORMATION); }
static INT_PTR CALLBACK dproc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)l;
    if (m == WM_INITDIALOG) return TRUE;
    if (m == WM_COMMAND && LOWORD(w) == IDCANCEL) { EndDialog(h, 0); return TRUE; }
    return FALSE;
}
static void open_d(void)
{ DialogBoxIndirectParamA(GetModuleHandleA(NULL), (LPCDLGTEMPLATEA)g_tmpl, g_back, dproc, 0); }
static void open_e(void)
{ DialogBoxIndirectParamA(GetModuleHandleA(NULL), (LPCDLGTEMPLATEA)g_tmpl_own, g_back, dproc, 0); }
static UINT_PTR CALLBACK engine_hook(HWND h, UINT m, WPARAM w, LPARAM l)
{ (void)h; (void)w; (void)l; return m == WM_INITDIALOG; }
static void open_h(void)
{
    typedef DWORD (WINAPI *W_t)(HWND, DWORD);
    HMODULE m = LoadLibraryA("mpr.dll");
    W_t f = m ? (W_t)(void (*)(void))GetProcAddress(m, "WNetConnectionDialog") : NULL;
    if (f) f(g_back, 1 /* RESOURCETYPE_DISK */);
}
static void open_g(void)
{
    OPENFILENAMEA o;
    memset(&o, 0, sizeof o);
    o.lStructSize = sizeof o;
    o.hwndOwner = g_back;
    o.hInstance = (HINSTANCE)g_res;
    o.lpTemplateName = MAKEINTRESOURCEA(10500);
    g_file[0] = 0;
    o.lpstrFile = g_file;
    o.nMaxFile = sizeof g_file;
    o.lpstrInitialDir = "C:\\";
    o.Flags = OFN_ENABLETEMPLATE | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | OFN_ENABLEHOOK;
    o.lpfnHook = engine_hook;
    GetOpenFileNameA(&o);
}

static WORD *put_str(WORD *p, const char *s) { while (*s) *p++ = (WORD)*s++; *p++ = 0; return p; }

/* a plain modal dialog template: caption, one button; cls NULL = #32770 */
static void make_tmpl(WORD *buf, const char *cls)
{
    DLGTEMPLATE *t = (DLGTEMPLATE *)buf;
    DLGITEMTEMPLATE *it;
    WORD *p;
    t->style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_CENTER | DS_SETFONT;
    t->cdit = 1;
    t->cx = 200; t->cy = 100;
    p = (WORD *)(t + 1);
    *p++ = 0;                             /* menu */
    if (cls) p = put_str(p, cls); else *p++ = 0;
    p = put_str(p, "Setup");
    *p++ = 8;
    p = put_str(p, "MS Sans Serif");
    p = (WORD *)(((ULONG_PTR)p + 3) & ~(ULONG_PTR)3);
    it = (DLGITEMTEMPLATE *)p;
    it->style = WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON;
    it->x = 75; it->y = 70; it->cx = 50; it->cy = 14; it->id = IDCANCEL;
    p = (WORD *)(it + 1);
    *p++ = 0xFFFF; *p++ = 0x0080;
    p = put_str(p, "Cancel");
    *p++ = 0;
}

int main(int argc, char **argv)
{
    WNDCLASSA wc;
    MSG msg;
    DWORD t0;
    int composed;

    if (argc < 2) { printf("usage: popfade <is3x86.dll | none> [_isres.dll]\n"); return 2; }
    if (argc > 2 && !(g_res = LoadLibraryExA(argv[2], NULL, LOAD_LIBRARY_AS_DATAFILE))) {
        printf("_isres load failed %lu\n", GetLastError());
        return 2;
    }
    {
        typedef HRESULT (WINAPI *comp_t)(BOOL *);
        HMODULE d = LoadLibraryA("dwmapi.dll");
        comp_t f = d ? (comp_t)(void (*)(void))GetProcAddress(d, "DwmIsCompositionEnabled") : NULL;
        BOOL on = FALSE;
        composed = f && f(&on) == S_OK && on;
    }
    if (!composed) { printf("skip: no desktop composition\n"); return 0; }
    if (lstrcmpiA(argv[1], "none") && !LoadLibraryA(argv[1])) {
        printf("load failed %lu\n", GetLastError());
        return 2;
    }
    g_ui_tid = GetCurrentThreadId();

    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    wc.lpszClassName = "PopfadeBack";
    RegisterClassA(&wc);
    wc.lpfnWndProc = DefDlgProcA;
    wc.cbWndExtra = DLGWINDOWEXTRA;
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = "PopfadeDlg";
    RegisterClassA(&wc);
    g_back = CreateWindowExA(WS_EX_TOOLWINDOW, "PopfadeBack", "", WS_POPUP | WS_VISIBLE,
                             0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
                             NULL, NULL, wc.hInstance, NULL);
    for (t0 = GetTickCount(); GetTickCount() - t0 < 300; Sleep(10))
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
    make_tmpl(g_tmpl, NULL);
    make_tmpl(g_tmpl_own, "PopfadeDlg");

    run("A old-style picker", open_a);
    run("B Explorer-style picker", open_b);
    run("C message box", open_c);
    run("D gray wizard dialog", open_d);
    run("E dialog of its own class", open_e);
    if (g_res) run("G Choose Directory (_ISRES.DLL DIALOG 10500, engine hook)", open_g);
    else printf("skip G: no _isres.dll given\n");

    SetClassLongPtrA(g_back, GCLP_HBRBACKGROUND, (LONG_PTR)GetStockObject(BLACK_BRUSH));
    InvalidateRect(g_back, NULL, TRUE);
    UpdateWindow(g_back);
    Sleep(200);
    g_own = 1;
    run("H Map Network Drive", open_h);
    g_own = 0;

    DestroyWindow(g_back);
    printf("%s (%d failure%s)\n", fails ? "FAILED" : "PASSED", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
