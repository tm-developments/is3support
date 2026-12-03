/* Harness: the engine's broadcasts must not wait for a window that does
 * not answer (owner 2026-11-14: while ShadowPlay recorded, setup stalled;
 * wait chain "_INS0432._MP is waiting for nvcontainer.exe").  This exe
 * plays the engine image (is3x86.dll patches its SendMessageA import).
 *  - a "busy" top-level window on a thread that stops pumping (the
 *    nvcontainer window);
 *  - a receiver window on a pumping thread (the launcher's dialog),
 *    counting the registered message;
 *  - the "engine" broadcasts the registered message 50 times
 *    (LOGO_MSG_LOGOSTATUS_30's way), then WM_NULL once (a system
 *    broadcast), each from a worker with a watchdog.
 * Checks: the 50 broadcasts finish within 2 s and all 50 arrive in
 * order; the WM_NULL broadcast returns within 3 s.
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o bcast.exe bcast_test.c
 * usage: bcast <is3x86.dll | none>   (run on the desktop) */
#include <windows.h>
#include <stdio.h>
#include <string.h>

/* The engines push -1 (the 16-bit HWND_BROADCAST sign-extended), not
 * 0xFFFF: v116 0x401724 / 0x4019B1 / 0x402FB1 / 0x4043A5.  Until
 * 2026-11-15 this harness sent HWND_BROADCAST and so missed that the
 * hook never saw the real engine broadcasts. */
#define ENGINE_BCAST ((HWND)(LONG_PTR)-1)

static int fails;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static UINT g_msg;
static volatile LONG g_got, g_order_ok = 1, g_last = -1;
static HANDLE g_busy_ready, g_recv_ready;
static volatile LONG g_stop;

static LRESULT CALLBACK recv_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == g_msg && g_msg) {
        if ((LONG)l != g_last + 1) g_order_ok = 0;
        g_last = (LONG)l;
        InterlockedIncrement(&g_got);
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

static DWORD WINAPI busy_thread(LPVOID p)
{
    HWND h = CreateWindowExA(WS_EX_TOOLWINDOW, "BcastBusy", "busy", WS_POPUP, 0, 0, 10, 10,
                             NULL, NULL, GetModuleHandleA(NULL), NULL);
    (void)p; (void)h;
    SetEvent(g_busy_ready);
    while (!g_stop) Sleep(50);              /* never pumps: does not answer */
    DestroyWindow(h);
    return 0;
}

static DWORD WINAPI recv_thread(LPVOID p)
{
    MSG msg;
    HWND h = CreateWindowExA(WS_EX_TOOLWINDOW, "BcastRecv", "launcher", WS_POPUP, 0, 0, 10, 10,
                             NULL, NULL, GetModuleHandleA(NULL), NULL);
    (void)p; (void)h;
    SetEvent(g_recv_ready);
    while (!g_stop) {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        MsgWaitForMultipleObjects(0, NULL, FALSE, 20, QS_ALLINPUT);
    }
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
    DestroyWindow(h);
    return 0;
}

static DWORD WINAPI engine_registered(LPVOID p)
{
    int i;
    (void)p;
    for (i = 0; i < 50; i++) SendMessageA(ENGINE_BCAST, g_msg, 0, (LPARAM)i);
    return 0;
}

static DWORD WINAPI engine_system(LPVOID p)
{
    (void)p;
    SendMessageA(ENGINE_BCAST, WM_NULL, 0, 0);
    return 0;
}

static DWORD timed(LPTHREAD_START_ROUTINE fn, DWORD limit, int *done)
{
    DWORD t0 = GetTickCount();
    HANDLE th = CreateThread(NULL, 0, fn, NULL, 0, NULL);
    *done = WaitForSingleObject(th, limit) == WAIT_OBJECT_0;
    CloseHandle(th);                          /* a stuck one is left behind */
    return GetTickCount() - t0;
}

int main(int argc, char **argv)
{
    WNDCLASSA wc;
    HANDLE tb, tr;
    DWORD t;
    int done;

    if (argc != 2) { printf("usage: bcast <is3x86.dll | none>\n"); return 2; }
    if (lstrcmpiA(argv[1], "none") && !LoadLibraryA(argv[1])) {
        printf("load failed %lu\n", GetLastError());
        return 2;
    }
    g_msg = RegisterWindowMessageA("IS3X86_BcastTest");
    memset(&wc, 0, sizeof wc);
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpfnWndProc = DefWindowProcA;
    wc.lpszClassName = "BcastBusy";
    RegisterClassA(&wc);
    wc.lpfnWndProc = recv_proc;
    wc.lpszClassName = "BcastRecv";
    RegisterClassA(&wc);
    g_busy_ready = CreateEventA(NULL, TRUE, FALSE, NULL);
    g_recv_ready = CreateEventA(NULL, TRUE, FALSE, NULL);
    tb = CreateThread(NULL, 0, busy_thread, NULL, 0, NULL);
    tr = CreateThread(NULL, 0, recv_thread, NULL, 0, NULL);
    WaitForSingleObject(g_busy_ready, 2000);
    WaitForSingleObject(g_recv_ready, 2000);

    t = timed(engine_registered, 4000, &done);
    {   /* delivery is asynchronous now: let the receiver drain, up to 2 s */
        DWORD t1 = GetTickCount();
        while (g_got < 50 && GetTickCount() - t1 < 2000) Sleep(20);
    }
    printf("     registered: 50 broadcasts %s in %lu ms; %ld arrived, order %s\n",
           done ? "returned" : "STUCK", (unsigned long)t, (long)g_got, g_order_ok ? "kept" : "broken");
    check(done && t < 2000, "50 broadcasts past a window that does not answer finish within 2 s");
    check(g_got == 50 && g_order_ok, "the launcher's window gets all 50, in order");

    t = timed(engine_system, 4000, &done);
    printf("     WM_NULL broadcast %s in %lu ms\n", done ? "returned" : "STUCK", (unsigned long)t);
    check(done && t < 3000, "a system broadcast returns within 3 s");

    g_stop = 1;
    WaitForSingleObject(tr, 2000);
    printf("%s (%d failure%s)\n", fails ? "FAILED" : "PASSED", fails, fails == 1 ? "" : "s");
    fflush(stdout);
    ExitProcess(fails ? 1 : 0);               /* a stuck broadcast thread may still be waiting */
    (void)tb;
    return 0;
}
