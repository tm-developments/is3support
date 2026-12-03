/* Harness for w95box.c w95_serve_icon_asks (RC45; owner's recording of
 * the RC44 Sandbox: UNINST.EXE's taskbar button drawn empty for a third of
 * a second after Yes, while its splash's thread worked without looking at
 * its queue and the taskbar's WM_GETICON waited).  This exe plays the
 * uninstaller's thread: it shows a window with a class icon and then stays
 * busy 800 ms; a second thread plays the taskbar and times its
 * WM_GETICON (ICON_SMALL2), sent 5 ms after the window is shown.
 *   A  without the call: the answer waits for the busy stretch (~800 ms)
 *   B  w95_serve_icon_asks right after ShowWindow: answered at once
 *      (< 100 ms), and the call returns 1 (asked) well before its 500 ms
 *   C  a second call for the same window does nothing (once per window)
 *   D  an owned window (no taskbar button of its own): not served
 *   E  posted messages are left in the queue
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I../src32 -o iconask.exe
 *     iconask_test.c ../src32/w95box.c ../src32/tbar.c -lgdi32 */
#include <windows.h>
#include <stdio.h>
#include "w95box.h"

static int runs, fails;
static void check(const char *what, int ok)
{
    runs++;
    if (!ok) fails++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

static HWND g_target;
static HANDLE g_go;
static volatile double g_ms;

static double now_ms(void)
{
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return c.QuadPart * 1000.0 / f.QuadPart;
}

static DWORD WINAPI taskbar(LPVOID p)
{
    DWORD_PTR r = 0;
    double t;
    (void)p;
    WaitForSingleObject(g_go, INFINITE);
    Sleep(5);
    t = now_ms();
    SendMessageTimeoutA(g_target, WM_GETICON, 2 /* ICON_SMALL2 */, 0, SMTO_NORMAL, 3000, &r);
    g_ms = now_ms() - t;
    return 0;
}

static double one(HWND h, int serve, int *asked, double *serve_ms)
{
    HANDLE th;
    double t0;
    MSG m;
    g_target = h;
    g_go = CreateEventA(NULL, FALSE, FALSE, NULL);
    th = CreateThread(NULL, 0, taskbar, NULL, 0, NULL);
    ShowWindow(h, SW_SHOWNOACTIVATE);
    SetEvent(g_go);
    t0 = now_ms();
    *asked = serve ? w95_serve_icon_asks(h, 500) : 0;
    *serve_ms = now_ms() - t0;
    while (now_ms() - t0 < 800) { }                     /* the uninstaller's work */
    while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
    WaitForSingleObject(th, 5000);
    CloseHandle(th);
    CloseHandle(g_go);
    return g_ms;
}

int main(void)
{
    WNDCLASSA c;
    HWND a, b, own;
    int asked;
    double ms, sms;
    memset(&c, 0, sizeof c);
    c.lpfnWndProc = DefWindowProcA;
    c.hInstance = GetModuleHandleA(NULL);
    c.hIcon = LoadIconA(NULL, (LPCSTR)IDI_WARNING);
    c.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    c.lpszClassName = "IconAskProbe";
    RegisterClassA(&c);

    a = CreateWindowExA(0, "IconAskProbe", "A", WS_POPUP | WS_BORDER, 100, 100, 200, 80, NULL, NULL, c.hInstance, NULL);
    ms = one(a, 0, &asked, &sms);
    printf("     A: answered after %.0f ms\n", ms);
    check("A without the call: the request waits for the busy thread (HEAD behavior)", ms > 600);
    DestroyWindow(a);

    b = CreateWindowExA(0, "IconAskProbe", "B", WS_POPUP | WS_BORDER, 100, 100, 200, 80, NULL, NULL, c.hInstance, NULL);
    PostMessageA(b, WM_APP + 7, 0, 0);
    ms = one(b, 1, &asked, &sms);
    printf("     B: answered after %.0f ms; served %.0f ms, asked %d\n", ms, sms, asked);
    check("B served: the request answered at once (< 100 ms)", ms < 100);
    check("B ... the call saw the request and ended early (< 200 ms)", asked && sms < 200);
    {
        MSG m;
        /* one() drained the queue after the busy stretch; post again and check
         * serving leaves it there */
        PostMessageA(b, WM_APP + 8, 0, 0);
        check("C a second call for the same window does nothing", !w95_serve_icon_asks(b, 300));
        check("E posted messages left in the queue", PeekMessageA(&m, b, WM_APP + 8, WM_APP + 8, PM_REMOVE));
    }
    own = CreateWindowExA(0, "IconAskProbe", "D", WS_POPUP | WS_BORDER, 100, 100, 200, 80, b, NULL, c.hInstance, NULL);
    ShowWindow(own, SW_SHOWNOACTIVATE);
    check("D an owned window (no button of its own): not served", !w95_serve_icon_asks(own, 300));
    DestroyWindow(own);
    DestroyWindow(b);
    printf("%d/%d passed\n", runs - fails, runs);
    return fails;
}
