/* Harness: a framed window's activation where no compositor runs (XP;
 * Vista / 7 without Aero) must not paint what else waits to be painted
 * (owner's XP recording 2026-12-02, Let's Start Learning: as PRG_REQ.DLL's
 * box closed, the setup background was activated, and w95box.c fr_proc's
 * WM_NCACTIVATE (XP x64 Luna band fix, RedrawWindow ... RDW_UPDATENOW)
 * painted the background's whole update region at once: its blue where the
 * box had been, before the Welcome page showed over it.  The original
 * leaves the box's pixels until the page paints.)
 * w95box.c is linked with W95_TEST_NOCOMP, which makes an_composed() 0:
 * the XP path runs on the host.  A background window (WM_PAINT counted)
 * is framed by w95_frame_hook.
 *   X1  pending paint in its middle (where a box closed): WM_NCACTIVATE
 *       paints nothing then (no WM_PAINT, the region still pending)
 *   X2  that pending paint still covers the box's spot afterwards
 *   X3  nothing pending: the client's top strip IS painted at once (the
 *       Luna band fix kept: one WM_PAINT, nothing left pending)
 *   T1-T4  w95_rt_themed (x86redir.c nd_run: a script DLL's own DialogBox,
 *       owner 2026-12-02 "regain the themed title bar"): frames unthemed
 *       here, the call runs with STAP_ALLOW_NONCLIENT on, our framed
 *       window's own message inside it still sees it off, off after.  The
 *       rule only: the caption itself is XP's to judge.
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -DW95_TEST_NOCOMP -I../src32 -o xpact_test.exe xpact_test.c ../src32/w95box.c -lgdi32 -lcomdlg32
 * usage: xpact_test   (run on the desktop) */
#include <windows.h>
#include <stdio.h>
#include "w95box.h"

static int fails;
static void check(int ok, const char *what, const char *det)
{
    printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", what, det ? "  -- " : "", det ? det : "");
    if (!ok) fails++;
}

static volatile LONG g_paints;

/* GetThemeAppProperties: bit 1 = STAP_ALLOW_NONCLIENT, the frame-theme switch */
static DWORD stap(void)
{
    typedef DWORD (WINAPI *get_t)(void);
    static get_t get;
    if (!get) {
        HMODULE ux = LoadLibraryA("uxtheme.dll");
        get = ux ? (get_t)(void (*)(void))GetProcAddress(ux, "GetThemeAppProperties") : NULL;
    }
    return get ? get() : 0xFFFFFFFF;
}

/* T: a script DLL's DialogBox call, as x86redir.c nd_run runs it */
static HWND g_tback;
static DWORD g_in_fn, g_in_ours;
static INT_PTR themed_fn(void *ctx)
{
    (void)ctx;
    g_in_fn = stap();
    g_in_ours = (DWORD)SendMessageA(g_tback, WM_APP, 0, 0);
    return 42;
}

static LRESULT CALLBACK back_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_APP) return (LRESULT)stap();   /* the switch as our framed window's own message sees it */
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        HBRUSH b = CreateSolidBrush(RGB(0, 0, 0xA0));
        FillRect(dc, &ps.rcPaint, b);
        DeleteObject(b);
        EndPaint(h, &ps);
        InterlockedIncrement(&g_paints);
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

static void pump(DWORD ms)
{
    MSG msg;
    DWORD t0 = GetTickCount();
    do {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        Sleep(5);
    } while (GetTickCount() - t0 < ms);
}

int main(void)
{
    WNDCLASSA wc;
    HWND back;
    RECT box = { 250, 200, 450, 330 }, pend;
    char det[160];
    LONG n;
    int has;

    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = back_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "XpactBackdrop";
    RegisterClassA(&wc);
    back = CreateWindowExA(0, "XpactBackdrop", "Setup", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
                           100, 100, 700, 560, NULL, NULL, wc.hInstance, NULL);
    w95_frame_hook(back);
    ShowWindow(back, SW_SHOW);
    UpdateWindow(back);
    pump(300);

    /* X1 / X2: a box closed in the middle, the background activated */
    InvalidateRect(back, &box, TRUE);
    g_paints = 0;
    SendMessageA(back, WM_NCACTIVATE, TRUE, 0);
    n = g_paints;
    has = GetUpdateRect(back, &pend, FALSE);
    wsprintfA(det, "%ld WM_PAINT during the activation; pending %d (%ld,%ld)-(%ld,%ld)",
              n, has, pend.left, pend.top, pend.right, pend.bottom);
    check(n == 0 && has, "X1 the activation painted nothing with a paint pending", det);
    check(has && pend.left <= box.left && pend.top <= box.top &&
          pend.right >= box.right && pend.bottom >= box.bottom,
          "X2 the box's spot still waits for the next paint", det);
    pump(200);

    /* X3: nothing pending, the strip painted at once */
    g_paints = 0;
    SendMessageA(back, WM_NCACTIVATE, FALSE, 0);
    n = g_paints;
    has = GetUpdateRect(back, &pend, FALSE);
    wsprintfA(det, "%ld WM_PAINT, pending %d", n, has);
    check(n == 1 && !has, "X3 no paint pending: the top strip painted at once", det);

    /* T1-T4: w95_rt_themed (a script DLL's own dialog keeps XP's themed caption) */
    {
        DWORD before = stap(), after;
        INT_PTR r;
        g_tback = back;
        r = w95_rt_themed(themed_fn, NULL);
        after = stap();
        wsprintfA(det, "STAP before %lx, in the call %lx, in our window's message %lx, after %lx; returned %d",
                  before, g_in_fn, g_in_ours, after, (int)r);
        check(!(before & 1), "T1 frames unthemed here (w95_untheme_frames, no compositor)", det);
        check((g_in_fn & 1) && r == 42, "T2 the DLL's dialog call runs with the frame theme on", det);
        check(!(g_in_ours & 1), "T3 our framed window's own message still sees it off", det);
        check(!(after & 1), "T4 off again after the call", det);
    }

    DestroyWindow(back);
    printf(fails ? "FAILED (%d)\n" : "PASSED\n", fails);
    return fails;
}
