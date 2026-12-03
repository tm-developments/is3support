/* Harness: a window move must not end the engine's script (owner field run
 * 2026-11-28, kit CHK4, Rugrats: "the progress is stalled when I move the
 * progress dialog", never resumed, with and without "Show window contents
 * while dragging").
 *
 * The engine steps its script by a chain of posted 0x432s to its
 * ISINSTALLSCLASS window: only its top loop recognizes them (it sets a flag
 * instead of dispatching; with the queue empty it calls the window
 * procedure with WM_TIMER 100, one slice, which posts the next 0x432).  The
 * window procedure has no case for 0x432, so a 0x432 that another loop
 * dispatches is lost (re/FINDINGS.md "how the engine steps its script";
 * Rugrats 3.00.104: cmp at 0x401452, post at 0x405474).  This harness plays
 * that loop and chain, and moves a framed "copy dialog" (w95box.c
 * w95_frame_hook, so fr_move runs the move) by the keyboard in the middle:
 *   F  full-window drag on: the slices go on after the move ends
 *   O  full-window drag off (the outline): the same
 *   Q  (security check 2026-11-29) outline on, the window is told to quit
 *      during the Move (PostQuitMessage from a sent message): the top loop
 *      gets WM_QUIT (its filtered peeks return it too; it was dropped)
 * Each prints the slices counted before, during and after the move.
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I../src32 -o scriptmove.exe scriptmove_test.c ../src32/w95box.c -lgdi32
 * usage: scriptmove   (run on the desktop; presses keys) */
#include <windows.h>
#include <stdio.h>
#include "w95box.h"

static volatile LONG g_slices;
static HWND g_eng, g_dlg;
static int fails;

static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static LRESULT CALLBACK eng_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_TIMER && w == 100) {                   /* one slice; then the next 0x432 */
        InterlockedIncrement(&g_slices);
        PostMessageA(h, 0x432, 100, 0);
        return 0;
    }
    if (m == WM_USER + 50) {                           /* nothing posted waiting: the filtered peek gets the quit */
        MSG x;
        while (PeekMessageA(&x, NULL, 0, 0, PM_REMOVE | PM_QS_POSTMESSAGE)) ;
        PostQuitMessage(7);
        return 1;
    }
    return DefWindowProcA(h, m, w, l);                 /* no case for 0x432, as the engine's */
}

static void key(BYTE vk)
{
    keybd_event(vk, 0, 0, 0);
    Sleep(30);
    keybd_event(vk, 0, KEYEVENTF_KEYUP, 0);
    Sleep(150);
}

static volatile LONG g_at[4];

static DWORD WINAPI driver(LPVOID p)
{
    (void)p;
    Sleep(600);
    g_at[0] = g_slices;
    PostMessageA(g_dlg, WM_SYSCOMMAND, SC_MOVE, 0);
    Sleep(400);
    key(VK_RIGHT); key(VK_RIGHT);
    g_at[1] = g_slices;
    key(VK_RETURN);
    Sleep(300);
    g_at[2] = g_slices;
    Sleep(600);
    g_at[3] = g_slices;
    PostMessageA(g_eng, WM_USER + 99, 0, 0);           /* the run is over */
    return 0;
}

static volatile LONG g_quit;
static DWORD WINAPI quitter(LPVOID p)
{
    (void)p;
    Sleep(600);
    PostMessageA(g_dlg, WM_SYSCOMMAND, SC_MOVE, 0);
    Sleep(400);
    key(VK_RIGHT);
    SendMessageA(g_eng, WM_USER + 50, 0, 0);           /* handled inside the move's peek */
    Sleep(400);
    if (!g_quit) key(VK_RETURN);                       /* the old loop: end the move */
    Sleep(600);
    PostMessageA(g_eng, WM_USER + 99, 0, 0);
    return 0;
}

/* the engine's top loop, sub_401000(0) */
static void top_loop(void)
{
    MSG msg;
    int flag = 0;
    HWND f = NULL;
    for (;;) {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_USER + 99) return;
            if (msg.message == WM_QUIT) { g_quit = (LONG)msg.wParam; continue; }
            if (msg.message == 0x432) { flag = 1; f = msg.hwnd; continue; }   /* not dispatched */
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (flag) { flag = 0; eng_proc(f, WM_TIMER, 100, 0); }
        else MsgWaitForMultipleObjects(0, NULL, FALSE, 10, QS_ALLINPUT);
    }
}

static void run(const char *name, BOOL full)
{
    char what[200];
    HANDLE th;
    SystemParametersInfoA(SPI_SETDRAGFULLWINDOWS, full, NULL, 0);
    g_dlg = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Copying files", 0x84C80000,
                            300, 250, 360, 160, NULL, NULL, NULL, NULL);
    w95_frame_hook(g_dlg);
    ShowWindow(g_dlg, SW_SHOW);
    SetForegroundWindow(g_dlg);
    g_slices = 0;
    if (name[0] != 'Q') PostMessageA(g_eng, 0x432, 100, 0);   /* the chain starts (Q: none, as at a page) */
    th = CreateThread(NULL, 0, name[0] == 'Q' ? quitter : driver, NULL, 0, NULL);
    top_loop();
    WaitForSingleObject(th, 5000);
    CloseHandle(th);
    if (name[0] == 'Q') {
        wsprintfA(what, "%s the quit reaches the top loop (code %ld)", name, g_quit);
        check(g_quit == 7, what);
        DestroyWindow(g_dlg);
        return;
    }
    wsprintfA(what, "%s slices go on after the move (before %ld, at Enter %ld, after %ld -> %ld)",
              name, g_at[0], g_at[1], g_at[2], g_at[3]);
    check(g_at[0] > 5 && g_at[3] > g_at[2] + 5, what);
    DestroyWindow(g_dlg);
}

int main(void)
{
    WNDCLASSA wc;
    BOOL was = TRUE;
    ZeroMemory(&wc, sizeof wc);
    wc.lpfnWndProc = eng_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "ISINSTALLSCLASS";
    RegisterClassA(&wc);
    g_eng = CreateWindowA("ISINSTALLSCLASS", "", WS_POPUP, 0, 0, 10, 10, NULL, NULL, wc.hInstance, NULL);
    SystemParametersInfoA(SPI_GETDRAGFULLWINDOWS, 0, &was, 0);
    run("F (full-window drag)", TRUE);
    run("O (outline)", FALSE);
    run("Q (quit in an outline Move)", FALSE);
    SystemParametersInfoA(SPI_SETDRAGFULLWINDOWS, was, NULL, 0);
    printf("%s (%d failure(s))\n", fails ? "FAILED" : "PASSED", fails);
    return fails ? 1 : 0;
}
