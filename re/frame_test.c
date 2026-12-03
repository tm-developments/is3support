/* Harness: Windows 95 title bars and frames on top-level windows (w95box.c
 * w95_frame_hook, owner decision 2026-11-14).  This exe plays the engine
 * image when is3x86.dll is given (the DLL patches its IAT at load).
 *   A  a dialog hooked directly (w95_frame_hook linked in: the launcher's
 *      path, setup32.exe's DIALOG 7500 and its message boxes)
 *   B  a gray wizard dialog through the DLL (DialogBoxIndirectParamA)
 *   C  a captioned top-level window the engine creates (CreateWindowExA:
 *      a setup background with BACKGROUNDCAPTION)
 *   D  the old-style file picker (Browse / Choose Directory)
 * Each: caption navy #000080 while active, the window's top-left pixel
 * the face #C0C0C0 and (1,1) white (the bevel; Windows 11's rounded
 * corner would show what is behind), the bottom-right pixel black, and
 * the close button raised (its top-left white, its middle the face or
 * the glyph).  A also: #808080 caption once another window is active.
 * Points under another program's window are reported as skips.
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -I../src32 -o frame.exe frame_test.c ../src32/w95box.c -lgdi32 -lcomdlg32
 * usage: frame <is3x86.dll | none>   (run on the desktop) */
#include <windows.h>
#include <commdlg.h>
#include <stdio.h>
#include <string.h>
#include "w95box.h"

static int fails, skips;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

#define NAVY  RGB(0, 0, 0x80)
#define FACE  RGB(0xC0, 0xC0, 0xC0)
#define DARK  RGB(0x80, 0x80, 0x80)

static int ours(POINT p)
{
    DWORD pid = 0;
    HWND w = WindowFromPoint(p);
    if (w) GetWindowThreadProcessId(w, &pid);
    return pid == GetCurrentProcessId();
}

static COLORREF px(int x, int y)
{
    HDC s = GetDC(NULL);
    COLORREF c = GetPixel(s, x, y);
    ReleaseDC(NULL, s);
    return c;
}

typedef struct { const char *who; int active_navy, inactive_grey, bevel, corner_br, button; } probe;

/* Inspect a shown top-level window w; inactive_check: also deactivate it. */
static void inspect(HWND w, probe *q, int inactive_check)
{
    TITLEBARINFO ti;
    RECT wr;
    POINT cp, c0, c1, cbr;
    char what[160];

    memset(&ti, 0, sizeof ti);
    ti.cbSize = sizeof ti;
    /* the owner's desktop may hold the foreground (Windows' foreground lock
     * keeps a background process from taking it): measure on top, with the
     * active / inactive caption set as Windows sets it, by WM_NCACTIVATE */
    SetWindowPos(w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SendMessageA(w, WM_NCACTIVATE, TRUE, 0);
    {
        MSG m;
        DWORD t0;
        for (t0 = GetTickCount(); GetTickCount() - t0 < 250; Sleep(10))
            while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
    }
    GetWindowRect(w, &wr);
    GetTitleBarInfo(w, &ti);
    cp.x = ti.rcTitleBar.left + 6; cp.y = ti.rcTitleBar.top + 1;      /* above the title text */
    c0.x = wr.left; c0.y = wr.top;
    c1.x = wr.left + 1; c1.y = wr.top + 1;
    cbr.x = wr.right - 1; cbr.y = wr.bottom - 1;
    if (!ours(cp) || !ours(c1) || !ours(cbr)) {
        if (getenv("FRAME_DEBUG")) {
            POINT pts[3];
            int k;
            pts[0] = cp; pts[1] = c1; pts[2] = cbr;
            for (k = 0; k < 3; k++) {
                HWND u = WindowFromPoint(pts[k]);
                char cls[64] = "", t[64] = "";
                DWORD pid = 0;
                GetClassNameA(u, cls, sizeof cls);
                GetWindowTextA(GetAncestor(u, GA_ROOT), t, sizeof t);
                GetWindowThreadProcessId(u, &pid);
                printf("     point %d (%ld,%ld): [%s] \"%s\" pid %lu (ours %lu)\n", k, (long)pts[k].x,
                       (long)pts[k].y, cls, t, (unsigned long)pid, (unsigned long)GetCurrentProcessId());
            }
        }
        printf("skip %s (covered by another program's window)\n", q->who);
        skips++;
        return;
    }
    q->active_navy = px(cp.x, cp.y) == NAVY;
    q->bevel = px(c0.x, c0.y) == FACE && px(c1.x, c1.y) == RGB(0xFF, 0xFF, 0xFF);
    q->corner_br = px(cbr.x, cbr.y) == RGB(0, 0, 0);
    {   /* the close button: the rightmost raised square in the caption */
        int x, y = ti.rcTitleBar.top + (ti.rcTitleBar.bottom - ti.rcTitleBar.top) / 2, found = 0;
        for (x = ti.rcTitleBar.right - 1; x > ti.rcTitleBar.right - 40 && !found; x--)
            if (px(x, y) == FACE) found = x;
        q->button = found > 0;
    }
    if (getenv("FRAME_DEBUG"))
        printf("     %s: caption %06lx, (0,0) %06lx (1,1) %06lx, br %06lx\n", q->who,
               (unsigned long)px(cp.x, cp.y), (unsigned long)px(c0.x, c0.y),
               (unsigned long)px(c1.x, c1.y), (unsigned long)px(cbr.x, cbr.y));
    sprintf(what, "%s: navy caption while active", q->who);          check(q->active_navy, what);
    sprintf(what, "%s: Windows 95 bevel, square corner", q->who);     check(q->bevel, what);
    sprintf(what, "%s: black bottom-right edge", q->who);             check(q->corner_br, what);
    sprintf(what, "%s: raised gray caption button", q->who);          check(q->button, what);
    if (inactive_check) {
        MSG m;
        DWORD t0;
        SendMessageA(w, WM_NCACTIVATE, FALSE, 0);
        for (t0 = GetTickCount(); GetTickCount() - t0 < 250; Sleep(10))
            while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
        q->inactive_grey = px(cp.x, cp.y) == DARK;
        sprintf(what, "%s: #808080 caption while inactive", q->who);
        check(q->inactive_grey, what);
    }
}

/* ---- second version (owner 2026-11-14): Windows 95 sizes, no flicker,
 * the held close button the port's own ---- */
static volatile LONG g_samp_run, g_samp_bad, g_samp_n;
static POINT g_samp_pt;
static DWORD WINAPI sampler(LPVOID p)
{
    HDC s = GetDC(NULL);
    (void)p;
    while (g_samp_run) {
        InterlockedIncrement(&g_samp_n);
        if (GetPixel(s, g_samp_pt.x, g_samp_pt.y) != NAVY) InterlockedIncrement(&g_samp_bad);
    }
    ReleaseDC(NULL, s);
    return 0;
}

static void pump(DWORD ms)
{
    MSG m;
    DWORD t0;
    for (t0 = GetTickCount(); GetTickCount() - t0 < ms; Sleep(5))
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
}

/* w: a shown, hooked, topmost window (C's).  close_ok: SC_CLOSE destroys it. */
static void second_version(HWND w, const char *who, int close_ok)
{
    RECT wr, closeb;
    POINT o = { 0, 0 }, cc, out;
    int dpi, k, i;
    HDC dc = GetDC(NULL);
    char what[160];
    HANDLE th;

    dpi = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(NULL, dc);
    GetWindowRect(w, &wr);
    ClientToScreen(w, &o);
    printf("     %s: border %ld px, caption + border %ld px\n", who, (long)(o.x - wr.left), (long)(o.y - wr.top));
    /* 18 navy rows + the separator, as the owner's Windows 95 message box
     * screenshot (2026-11-15) */
    sprintf(what, "%s: Windows 95 caption, 3 + 19 px above the client", who);
    check(o.y - wr.top == MulDiv(22, dpi, 96) && o.x - wr.left == MulDiv(3, dpi, 96), what);

    /* the close button: 16x14 at 2 px from the caption's top and right */
    k = MulDiv(3, dpi, 96);
    SetRect(&closeb, wr.right - k - MulDiv(2, dpi, 96) - MulDiv(16, dpi, 96), wr.top + k + MulDiv(2, dpi, 96),
            wr.right - k - MulDiv(2, dpi, 96), wr.top + k + MulDiv(2, dpi, 96) + MulDiv(14, dpi, 96));
    cc.x = (closeb.left + closeb.right) / 2; cc.y = (closeb.top + closeb.bottom) / 2;
    out.x = wr.left + (wr.right - wr.left) / 2; out.y = wr.top + 1;

    /* hover and title changes: the caption never shows anything but navy */
    g_samp_pt.x = wr.left + k + 30; g_samp_pt.y = wr.top + k + 1;
    g_samp_bad = g_samp_n = 0;
    g_samp_run = 1;
    th = CreateThread(NULL, 0, sampler, NULL, 0, NULL);
    for (i = 0; i < 60; i++) {
        POINT a = (i & 1) ? cc : g_samp_pt;
        SendMessageA(w, WM_NCMOUSEMOVE, (i & 1) ? HTCLOSE : HTCAPTION, MAKELPARAM(a.x, a.y));
        if (i % 6 == 0) SetWindowTextA(w, (i % 12) ? "Reading Blaster Ages 9-12 Setup" : "Reading Blaster Setup");
        pump(10);
    }
    SendMessageA(w, WM_NCMOUSELEAVE, 0, 0);
    pump(100);
    g_samp_run = 0;
    WaitForSingleObject(th, 2000);
    CloseHandle(th);
    printf("     %s: hover and title changes: %ld of %ld caption samples not navy\n", who,
           (long)g_samp_bad, (long)g_samp_n);
    sprintf(what, "%s: no flicker while hovering or retitling", who);
    check(g_samp_n > 50 && g_samp_bad == 0, what);

    /* the held close button */
    SendMessageA(w, WM_NCLBUTTONDOWN, HTCLOSE, MAKELPARAM(cc.x, cc.y));
    pump(150);
    sprintf(what, "%s: close held: sunken (black top-left), not user32's", who);
    check(px(closeb.left, closeb.top) == RGB(0, 0, 0) && GetCapture() == w, what);
    {
        POINT c = out;
        ScreenToClient(w, &c);
        SendMessageA(w, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM((short)c.x, (short)c.y));
        pump(100);
        sprintf(what, "%s: dragged off: raised again", who);
        check(px(closeb.left, closeb.top) == RGB(0xFF, 0xFF, 0xFF) && px(closeb.left + 1, closeb.top + 1) == FACE, what);   /* BF_SOFT, USER.EXE seg 6 0x509A */
        SendMessageA(w, WM_LBUTTONUP, 0, MAKELPARAM((short)c.x, (short)c.y));
        pump(150);
        sprintf(what, "%s: released off it: nothing closes", who);
        check(IsWindow(w) && GetCapture() != w, what);
    }
    if (close_ok) {
        POINT c = cc;
        SendMessageA(w, WM_NCLBUTTONDOWN, HTCLOSE, MAKELPARAM(cc.x, cc.y));
        ScreenToClient(w, &c);
        SendMessageA(w, WM_LBUTTONUP, 0, MAKELPARAM((short)c.x, (short)c.y));
        pump(200);
        sprintf(what, "%s: released on it: closes", who);
        check(!IsWindow(w), what);
    }
}

static WORD g_tmpl[256];
static WORD *put_str(WORD *p, const char *s) { while (*s) *p++ = (WORD)*s++; *p++ = 0; return p; }
static void make_tmpl(void)
{
    DLGTEMPLATE *t = (DLGTEMPLATE *)g_tmpl;
    WORD *p;
    t->style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_SETFONT;
    t->cdit = 0; t->x = 40; t->y = 40; t->cx = 200; t->cy = 90;
    p = (WORD *)(t + 1);
    *p++ = 0; *p++ = 0;
    p = put_str(p, "Setup");
    *p++ = 8;
    put_str(p, "MS Sans Serif");
}

static int g_direct, g_inactive;
static probe *g_q;
static INT_PTR CALLBACK dproc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)w; (void)l;
    if (m == WM_INITDIALOG) {
        if (g_direct) w95_frame_hook(h);
        SetTimer(h, 1, 300, NULL);          /* shown by then (DialogBox shows it when idle) */
        return TRUE;
    }
    if (m == WM_TIMER) { KillTimer(h, 1); inspect(h, g_q, g_inactive); EndDialog(h, 0); return TRUE; }
    return FALSE;
}

static UINT_PTR CALLBACK ofn_hook(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)w; (void)l;
    if (m == WM_INITDIALOG) SetTimer(h, 1, 300, NULL);
    if (m == WM_TIMER) { KillTimer(h, 1); inspect(h, g_q, 0); PostMessageA(h, WM_COMMAND, IDCANCEL, 0); return 1; }
    return 0;
}

int main(int argc, char **argv)
{
    probe a, b, c, d;
    int dll;
    if (argc != 2) { printf("usage: frame <is3x86.dll | none>\n"); return 2; }
    dll = lstrcmpiA(argv[1], "none") != 0;
    if (dll && !LoadLibraryA(argv[1])) { printf("load failed %lu\n", GetLastError()); return 2; }
    if (!w95_classic_ok()) { printf("skip: High Contrast is on\n"); return 0; }
    make_tmpl();

    memset(&a, 0, sizeof a); a.who = "A dialog, w95_frame_hook directly";
    g_q = &a; g_direct = 1; g_inactive = 1;
    DialogBoxIndirectParamA(GetModuleHandleA(NULL), (LPCDLGTEMPLATEA)g_tmpl, NULL, dproc, 0);

    memset(&b, 0, sizeof b); b.who = "B gray wizard dialog through the DLL";
    g_q = &b; g_direct = 0; g_inactive = 0;
    DialogBoxIndirectParamA(GetModuleHandleA(NULL), (LPCDLGTEMPLATEA)g_tmpl, NULL, dproc, 0);

    memset(&c, 0, sizeof c); c.who = "C captioned background (CreateWindowExA)";
    {
        WNDCLASSA wc;
        HWND w;
        MSG m;
        DWORD t0;
        memset(&wc, 0, sizeof wc);
        wc.lpfnWndProc = DefWindowProcA;
        wc.hInstance = GetModuleHandleA(NULL);
        wc.hbrBackground = CreateSolidBrush(RGB(0, 0, 0xA0));
        wc.lpszClassName = "FrameBg";
        RegisterClassA(&wc);
        w = CreateWindowExA(0, "FrameBg", "Reading Blaster Ages 9-12 Setup",
                            WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_VISIBLE,
                            60, 60, 640, 420, NULL, NULL, wc.hInstance, NULL);
        for (t0 = GetTickCount(); GetTickCount() - t0 < 300; Sleep(10))
            while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
        inspect(w, &c, 0);
        if (dll && c.active_navy) second_version(w, "C captioned background", 1);
        if (IsWindow(w)) DestroyWindow(w);
    }

    memset(&d, 0, sizeof d); d.who = "D old-style picker (Browse)";
    {
        OPENFILENAMEA o;
        char file[MAX_PATH] = "";
        memset(&o, 0, sizeof o);
        o.lStructSize = sizeof o;
        o.lpstrFile = file;
        o.nMaxFile = sizeof file;
        o.lpstrTitle = "Choose Directory";
        o.Flags = OFN_HIDEREADONLY | OFN_ENABLEHOOK;
        o.lpfnHook = ofn_hook;
        g_q = &d;
        GetOpenFileNameA(&o);
    }

    if (!dll) printf("(no DLL: B, C and D show what Windows draws)\n");
    if (skips) printf("(%d window(s) skipped: covered by another program)\n", skips);
    printf("%s (%d failure%s)\n", fails ? "FAILED" : "PASSED", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
