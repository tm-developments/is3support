/* Harness: holding the mouse button on a framed caption (w95box.c fr_proc;
 * owner field round 3, 2026-11-15, Magaya: "when maximized, clicking and
 * holding causes the window buttons on the top right to be overridden
 * with the OS's own").  As a press on the caption starts a move, user32
 * sends the window WM_NCUAHDRAWCAPTION (0xAE, undocumented), on which
 * DefWindowProc draws today's caption buttons straight to the screen;
 * fr_proc now answers 0xAE / 0xAF itself.
 * The window is the engine's captioned background: CreateWindowExA
 * 0x86030000 at 0,0 screen-sized, then style |= 0xCB0000 (3.00.104
 * INSTALL.EXE 0x404D8E, 0x405E68).  For each of normal and maximized:
 * press with real input (SendInput: this moves the mouse) on the caption,
 * sample the close button's top-left highlight for 2.5 s, release.
 * Both ways the caption can come: in CreateWindowExA (fails at HEAD:
 * user32 draws its buttons from 16 ms on) and added by SetWindowLongA as
 * 3.00.104 does (user32 did not draw over it here).
 * Pass: the pixel stays white (#FFFFFF) and the caption stays navy.
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -I../src32 -o caphold.exe caphold_test.c ../src32/w95box.c -lgdi32
 * usage: caphold   (run on the desktop, hands off the mouse) */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "w95box.h"

static int fails;
static HWND g_h;
static POINT g_btn, g_cap;
static int g_bad, g_n, g_capbad;

static void pump(DWORD ms)
{
    MSG m; DWORD t0 = GetTickCount();
    while (GetTickCount() - t0 < ms) {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        Sleep(5);
    }
}

static void mouse(int x, int y, DWORD fl)
{
    INPUT in;
    memset(&in, 0, sizeof in);
    in.type = INPUT_MOUSE;
    in.mi.dx = MulDiv(x, 65536, GetSystemMetrics(SM_CXSCREEN)) + 1;
    in.mi.dy = MulDiv(y, 65536, GetSystemMetrics(SM_CYSCREEN)) + 1;
    in.mi.dwFlags = MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_MOVE | fl;
    SendInput(1, &in, sizeof in);
}

/* The move loop runs inside the window's thread: press, sample and
 * release from here. */
static DWORD WINAPI holder(LPVOID p)
{
    HDC s = GetDC(NULL);
    DWORD t0;
    (void)p;
    g_bad = g_n = g_capbad = 0;
    mouse(g_cap.x, g_cap.y, MOUSEEVENTF_LEFTDOWN);
    for (t0 = GetTickCount(); GetTickCount() - t0 < 2500; g_n++) {
        if (GetPixel(s, g_btn.x, g_btn.y) != RGB(255, 255, 255)) { if (!g_bad) printf("     first miss at %lu ms\n", GetTickCount() - t0); g_bad++; }
        if (GetPixel(s, g_cap.x + 40, g_cap.y) != RGB(0, 0, 0x80)) g_capbad++;
    }
    mouse(g_cap.x, g_cap.y, MOUSEEVENTF_LEFTUP);
    ReleaseDC(NULL, s);
    return 0;
}

static void run(int maxi, int late)
{
    int W = GetSystemMetrics(SM_CXSCREEN), H = GetSystemMetrics(SM_CYSCREEN);
    RECT wr;
    HANDLE t;
    char what[160];
    g_h = CreateWindowExA(0, "CapHold", "Setup", late ? 0x86030000 : 0x86030000 | 0xCB0000, 0, 0, W, H,
                          NULL, NULL, GetModuleHandleA(NULL), NULL);
    if (late) SetWindowLongA(g_h, GWL_STYLE, GetWindowLongA(g_h, GWL_STYLE) | 0xCB0000);
    w95_frame_hook(g_h);
    ShowWindow(g_h, maxi ? SW_SHOWMAXIMIZED : SW_SHOW);
    SetWindowPos(g_h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    SetForegroundWindow(g_h);
    SendMessageA(g_h, WM_NCACTIVATE, TRUE, 0);
    pump(400);
    GetWindowRect(g_h, &wr);
    /* close button: 3 px border, 2 px in from the caption's top and right,
     * 16 px wide; its white highlight is the outer row and column (BF_SOFT,
     * Windows 95 USER.EXE seg 6 0x509A; re/FINDINGS.md, 2026-11-15) */
    g_btn.x = wr.right - 3 - 2 - 16;
    g_btn.y = wr.top + 3 + 2;
    g_cap.x = wr.left + (wr.right - wr.left) / 3;
    g_cap.y = wr.top + 3 + 9;
    if (g_btn.y < 0) g_btn.y = 0;
    if (g_cap.y < 0) g_cap.y = 0;
    {
        HDC s = GetDC(NULL);
        COLORREF b = GetPixel(s, g_btn.x, g_btn.y);
        ReleaseDC(NULL, s);
        sprintf(what, "%s, %s: close button highlight white before the press (%06lX)",
                late ? "caption added" : "caption at creation", maxi ? "maximized" : "normal", (unsigned long)b);
        printf("%s %s\n", b == RGB(255, 255, 255) ? "ok  " : "FAIL", what);
        if (b != RGB(255, 255, 255)) fails++;
    }
    t = CreateThread(NULL, 0, holder, NULL, 0, NULL);
    while (WaitForSingleObject(t, 0) == WAIT_TIMEOUT) pump(20);
    CloseHandle(t);
    pump(200);
    sprintf(what, "%s, %s: held on the caption, close button ours in %d/%d samples",
            late ? "caption added" : "caption at creation", maxi ? "maximized" : "normal", g_n - g_bad, g_n);
    printf("%s %s\n", g_bad ? "FAIL" : "ok  ", what);
    if (g_bad) fails++;
    sprintf(what, "%s, %s: held on the caption, caption navy in %d/%d samples",
            late ? "caption added" : "caption at creation", maxi ? "maximized" : "normal", g_n - g_capbad, g_n);
    printf("%s %s\n", g_capbad ? "FAIL" : "ok  ", what);
    if (g_capbad) fails++;
    DestroyWindow(g_h);
    pump(200);
}

int main(void)
{
    WNDCLASSA wc;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "CapHold";
    RegisterClassA(&wc);
    run(0, 0);
    run(1, 0);
    run(0, 1);
    run(1, 1);
    printf(fails ? "FAILED (%d failures)\n" : "PASSED (0 failures)\n", fails);
    return fails != 0;
}

