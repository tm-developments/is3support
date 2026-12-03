/* Harness: owned windows stay up during the owner's minimize flight
 * (w95box.c an_hold_hide / an_release_for; owner request 2026-11-20, RC26:
 * "keep main dialog(s) during the minimize animation of background window
 * instead of disappearing immediately beforehand").
 * user32 hides a minimizing window's owned popups (WM_SHOWWINDOW FALSE,
 * SW_PARENTCLOSING) before the owner's WM_WINDOWPOSCHANGING, where
 * an_poschanging flies the caption (scratch ownprobe.c, Windows 11).
 * The engine's shape: a framed background with a minimize box (0x84C80000
 * + WS_MINIMIZEBOX), a hidden window owned by it (ISINSTALLSCLASS), a page
 * owned by that hidden window, and a second page owned directly; both
 * pages framed.  A sampler thread watches the "IS3W95Anim" caption.
 *  A  SC_MINIMIZE: the caption flies; both pages are shown in every sample
 *     of the flight (RC25: hidden before it); afterwards the background is
 *     minimized and both pages hidden; nothing of setup has the front
 *  B  SC_RESTORE: both pages shown again (user32's SW_PARENTOPENING still
 *     finds them marked)
 *  C  the same by ShowWindow(SW_MINIMIZE) / ShowWindow(SW_RESTORE)
 *  D  an owner without a minimize box (no flight, RC25's rule): its owned
 *     page hides at once, as before, and comes back on restore
 *  E  a hide held with no minimize following (a minimize refused): dropped,
 *     the page stays shown; a real minimize and restore afterwards work
 * Needs the compositor and the minimize animation setting on.
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I../src32 -o ownfly.exe ownfly_test.c ../src32/w95box.c -lgdi32
 * usage: ownfly   (run on the desktop) */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "w95box.h"

static int fails, runs;
static HWND g_bg, g_mid, g_p1, g_p2;
static volatile LONG g_run;
static volatile LONG g_samples, g_both, g_first_ms;

static void check(const char *what, int ok)
{
    runs++;
    if (!ok) fails++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

static void pump(DWORD ms)
{
    MSG m;
    DWORD t0 = GetTickCount();
    do {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        Sleep(5);
    } while (GetTickCount() - t0 < ms);
}

static DWORD WINAPI sampler(LPVOID p)
{
    (void)p;
    while (g_run) {
        HWND ov = FindWindowA("IS3W95Anim", NULL);
        if (ov && IsWindowVisible(ov)) {
            int a = IsWindowVisible(g_p1), b = IsWindowVisible(g_p2);
            InterlockedIncrement(&g_samples);
            if (a && b) InterlockedIncrement(&g_both);
        }
        Sleep(1);
    }
    return 0;
}

static void sample_begin(void)
{
    g_samples = g_both = 0;
}

static int ours_in_front(void)
{
    HWND f = GetForegroundWindow();
    return f && (f == g_bg || f == g_p1 || f == g_p2);
}

/* A real Win+D (Show Desktop), for case W. */
static void win_d(void)
{
    INPUT k[4];
    memset(k, 0, sizeof k);
    k[0].type = k[1].type = k[2].type = k[3].type = INPUT_KEYBOARD;
    k[0].ki.wVk = VK_LWIN; k[1].ki.wVk = 'D';
    k[2].ki.wVk = 'D'; k[2].ki.dwFlags = KEYEVENTF_KEYUP;
    k[3].ki.wVk = VK_LWIN; k[3].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(4, k, sizeof k[0]);
}

/* One minimize + restore by the given means (1 SC_, 0 ShowWindow, 2 a
 * real Win+D each way); tag names it. */
static void round_trip(const char *tag, int by_cmd)
{
    char s[200];
    int fly_n, fly_both, front;
    SetForegroundWindow(g_p1);
    pump(300);
    sample_begin();
    if (by_cmd == 2) { win_d(); pump(600); }
    else if (by_cmd) SendMessageA(g_bg, WM_SYSCOMMAND, SC_MINIMIZE, 0);
    else ShowWindow(g_bg, SW_MINIMIZE);
    pump(400);
    fly_n = (int)g_samples;
    fly_both = (int)g_both;
    front = ours_in_front();
    printf("     [%s: bg iconic %d visible %d, p1 %d, p2 %d]\n", tag, IsIconic(g_bg),
           IsWindowVisible(g_bg), IsWindowVisible(g_p1), IsWindowVisible(g_p2));
    if (by_cmd == 2) {
        /* Show Desktop: no flight (owner 2026-11-21, Windows 95 / 98's
         * Minimize All); the held hides must still go through */
        sprintf(s, "%s minimize: no caption flies (%d samples)", tag, fly_n);
        check(s, fly_n == 0);
    } else {
        sprintf(s, "%s minimize: the caption flies (%d samples)", tag, fly_n);
        check(s, fly_n > 0);
        /* the last sample may straddle the end of the flight and the hides */
        sprintf(s, "%s ... both pages shown while it flies (%d of %d samples; RC25: hidden first)",
                tag, fly_both, fly_n);
        check(s, fly_n > 0 && fly_both >= fly_n - 1);
    }
    sprintf(s, "%s ... then the background minimized, both pages hidden", tag);
    check(s, IsIconic(g_bg) && !IsWindowVisible(g_p1) && !IsWindowVisible(g_p2));
    sprintf(s, "%s ... and no window of setup left with the front", tag);
    check(s, !front);
    if (by_cmd == 2) { win_d(); pump(600); }
    else if (by_cmd) SendMessageA(g_bg, WM_SYSCOMMAND, SC_RESTORE, 0);
    else ShowWindow(g_bg, SW_RESTORE);
    pump(500);
    sprintf(s, "%s restore: the background back, both pages shown again", tag);
    check(s, !IsIconic(g_bg) && IsWindowVisible(g_bg) && IsWindowVisible(g_p1) &&
             IsWindowVisible(g_p2));
}

int main(void)
{
    WNDCLASSA wc;
    ANIMATIONINFO ai;
    BOOL comp = FALSE;
    HANDLE th;
    HMODULE dwm = LoadLibraryA("dwmapi.dll");
    HRESULT (WINAPI *on)(BOOL *) = dwm ? (HRESULT (WINAPI *)(BOOL *))GetProcAddress(dwm, "DwmIsCompositionEnabled") : NULL;
    memset(&ai, 0, sizeof ai);
    ai.cbSize = sizeof ai;
    SystemParametersInfoA(SPI_GETANIMATION, sizeof ai, &ai, 0);
    if (on) on(&comp);
    if (!ai.iMinAnimate || !comp) {
        printf("SKIP: minimize animation %d, compositor %d\n", ai.iMinAnimate, comp);
        return 0;
    }
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hbrBackground = CreateSolidBrush(RGB(0, 0, 160));
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "OwnFly";
    RegisterClassA(&wc);
    g_bg = CreateWindowExA(0, "OwnFly", "Setup", 0x84C80000 | WS_MINIMIZEBOX,
                           150, 100, 640, 440, NULL, NULL, wc.hInstance, NULL);
    g_mid = CreateWindowExA(0, "OwnFly", "", WS_POPUP, 0, 0, 10, 10, g_bg, NULL, wc.hInstance, NULL);
    g_p1 = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Welcome", 0x84C80000,
                           230, 180, 400, 260, g_mid, NULL, NULL, NULL);
    g_p2 = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Owned box", 0x84C80000,
                           500, 330, 240, 120, g_bg, NULL, NULL, NULL);
    w95_frame_hook(g_bg);
    w95_frame_hook(g_p1);
    w95_frame_hook(g_p2);
    ShowWindow(g_bg, SW_SHOW);
    ShowWindow(g_p1, SW_SHOW);
    ShowWindow(g_p2, SW_SHOWNOACTIVATE);
    SetForegroundWindow(g_p1);
    pump(1500);                                       /* the taskbar button lookup */

    g_run = 1;
    th = CreateThread(NULL, 0, sampler, NULL, 0, NULL);

    round_trip("A/B SC_MINIMIZE", 1);
    round_trip("C ShowWindow", 0);
    /* W (opt-in, OWNFLY_WIND=1; real input, the whole desktop shown for a
     * moment): Win+D / Show Desktop (owner's RC26 request: the fix for
     * Win+D too).  Probe (scratch windprobe.c): Show Desktop sends the
     * same SW_PARENTCLOSING hides before the owner's state change. */
    if (getenv("OWNFLY_WIND")) round_trip("W Win+D", 2);
    else printf("skip: W (OWNFLY_WIND=1 for real Win+D presses)\n");

    {   /* D: no minimize box, no flight: the page hides first, as before */
        HWND box = CreateWindowExA(0, "OwnFly", "Box", 0x84C80000, 260, 200, 300, 160,
                                   NULL, NULL, wc.hInstance, NULL);
        HWND pg = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Owned", 0x84C80000,
                                  300, 260, 200, 90, box, NULL, NULL, NULL);
        int hid_at_once;
        w95_frame_hook(box);
        w95_frame_hook(pg);
        ShowWindow(box, SW_SHOW);
        ShowWindow(pg, SW_SHOW);
        pump(300);
        sample_begin();
        ShowWindow(box, SW_MINIMIZE);
        hid_at_once = !IsWindowVisible(pg);
        pump(400);
        check("D no minimize box: no caption flight", g_samples == 0);
        check("D ... its owned page hidden with it, at once", hid_at_once && IsIconic(box));
        ShowWindow(box, SW_RESTORE);
        pump(300);
        check("D ... and shown again on restore", IsWindowVisible(pg) && !IsIconic(box));
        DestroyWindow(box);
    }

    {   /* E: a held hide with no minimize after it */
        SendMessageA(g_p1, WM_SHOWWINDOW, FALSE, SW_PARENTCLOSING);
        check("E a hide with no minimize after it: held (page still shown at once)",
              IsWindowVisible(g_p1));
        pump(300);
        check("E ... dropped once nothing came: the page stays shown",
              IsWindowVisible(g_p1) && !IsIconic(g_bg));
        round_trip("E afterwards", 1);
    }

    g_run = 0;
    WaitForSingleObject(th, 2000);
    DestroyWindow(g_bg);
    printf("%s (%d of %d checks failed)\n", fails ? "FAILED" : "PASSED", fails, runs);
    return fails ? 1 : 0;
}
