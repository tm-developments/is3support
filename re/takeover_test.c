/* Harness for the takeover (src32/tbar.c tk_*; owner, 2026-11-28, Sandbox
 * takeover trace: Win+D while DIALOG 7500 was up, and the engine's
 * background then showed UNDER the desktop, its first page too, until the
 * taskbar brought setup up; "make sure the background window takes
 * absolute focus").
 * This process plays the engine: its background (class InstallShield_Win,
 * unowned) is created hidden and made the foreground while hidden (the
 * trace: FOREGROUND on the hidden InstallShield_Win), then a cover window
 * of ANOTHER process (this exe in "cover" mode) takes the front over the
 * same area, then the background is shown with SW_SHOW, as the engine does.
 * tbar_showing is called at WM_SHOWWINDOW, as w95box.c's hook does.
 *  A  first show behind the cover: setup has the front, the background is
 *     above the cover, takeovers 1  (mode "off", no tbar_showing: FAIL)
 *  P  plain first show, setup already in front: stays so, nothing above
 *  S  a SECOND show of the same window (hidden, cover in front, shown):
 *     left alone, the cover keeps the front (later shows are not taken)
 *  F  a monitor-sized background behind the cover: in front, and the
 *     taskbar not above it (tray_drop_z); the taskbar is made topmost
 *     again at the end
 *  W  (TAKEOVER_WIND=1 only: a real Win+D) Show Desktop before the first
 *     show: setup in front, the background above the desktop window
 * On the owner's host the foreground lock timeout is 0 (any front is
 * granted), so A / F test the steps and the z-order, not a refused front:
 * the Sandbox judges that.
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I../src32 -o takeover.exe
 *     takeover_test.c ../src32/tbar.c ../src32/w95box.c -lgdi32
 * usage: takeover [A|P|F|W] [off]   (desktop, leave the mouse alone; A runs A and S) */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tbar.h"

static int fails, g_off;
static char g_case = 'A';
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    fflush(stdout);
    if (!ok) fails++;
}

static void pump(DWORD ms)
{
    DWORD t = GetTickCount();
    MSG m;
    while (GetTickCount() - t < ms) {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        Sleep(1);
    }
}

/* ---- cover mode: another program over the area, holding the front ---- */
static LRESULT CALLBACK cover_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_ERASEBKGND) {
        RECT r;
        GetClientRect(h, &r);
        FillRect((HDC)w, &r, (HBRUSH)GetStockObject(DKGRAY_BRUSH));
        return 1;
    }
    return DefWindowProcA(h, m, w, l);
}

static int cover_main(const char *ev_name, int x, int y, int cx, int cy)
{
    WNDCLASSA wc;
    HWND h;
    HANDLE ev = OpenEventA(SYNCHRONIZE, FALSE, ev_name), ready;
    INPUT in;
    MSG m;
    char rn[64];
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = cover_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "TkCover";
    wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    RegisterClassA(&wc);
    h = CreateWindowExA(0, "TkCover", "Another program", WS_POPUP | WS_VISIBLE,
                        x, y, cx, cy, NULL, NULL, wc.hInstance, NULL);
    memset(&in, 0, sizeof in);
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_MOVE;
    SendInput(1, &in, sizeof in);
    SetForegroundWindow(h);
    wsprintfA(rn, "%s_ready", ev_name);
    ready = OpenEventA(EVENT_MODIFY_STATE, FALSE, rn);
    if (ready) { SetEvent(ready); CloseHandle(ready); }
    while (MsgWaitForMultipleObjects(1, &ev, FALSE, 30000, QS_ALLINPUT) == WAIT_OBJECT_0 + 1)
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
    return 0;
}

static PROCESS_INFORMATION g_cov;
static HANDLE g_cov_ev;
static int g_cov_n;

static void cover_start(int x, int y, int cx, int cy)
{
    char self[MAX_PATH], cmd[MAX_PATH + 128], name[64], rn[64];
    STARTUPINFOA si;
    HANDLE ready;
    MSG m;
    wsprintfA(name, "TkCoverEv%lu_%d", GetCurrentProcessId(), ++g_cov_n);
    wsprintfA(rn, "%s_ready", name);
    g_cov_ev = CreateEventA(NULL, TRUE, FALSE, name);
    ready = CreateEventA(NULL, TRUE, FALSE, rn);
    GetModuleFileNameA(NULL, self, MAX_PATH);
    wsprintfA(cmd, "\"%s\" cover %s %d %d %d %d", self, name, x, y, cx, cy);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &g_cov)) {
        printf("cannot start the cover\n");
        return;
    }
    while (MsgWaitForMultipleObjects(1, &ready, FALSE, 5000, QS_ALLINPUT) == WAIT_OBJECT_0 + 1)
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
    CloseHandle(ready);
    pump(200);
}

static void cover_end(void)
{
    SetEvent(g_cov_ev);
    WaitForSingleObject(g_cov.hProcess, 5000);
    CloseHandle(g_cov.hProcess);
    CloseHandle(g_cov.hThread);
    CloseHandle(g_cov_ev);
    pump(100);
}

/* ---- the engine's background ---------------------------------------- */
static LRESULT CALLBACK bg_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_SHOWWINDOW && w && !g_off) tbar_showing(h);   /* w95box.c's hook does this */
    if (m == WM_ERASEBKGND) {
        RECT r;
        HBRUSH b = CreateSolidBrush(RGB(0, 0, 128));
        GetClientRect(h, &r);
        FillRect((HDC)w, &r, b);
        DeleteObject(b);
        return 1;
    }
    return DefWindowProcA(h, m, w, l);
}

static HWND bg_make(int x, int y, int cx, int cy)
{
    HWND h = CreateWindowExA(0, "InstallShield_Win", "Setup", WS_POPUP, x, y, cx, cy,
                             NULL, NULL, GetModuleHandleA(NULL), NULL);
    SetForegroundWindow(h);            /* activated while hidden, as the trace shows */
    pump(50);
    return h;
}

static int front_ours(void)
{
    DWORD pid = 0;
    HWND f = GetForegroundWindow();
    if (f) GetWindowThreadProcessId(f, &pid);
    return pid == GetCurrentProcessId();
}

/* 1: a window of process pid lies above h in the z-order, over it (the
 * topmost band left out: explorer's 1 x 1 ThumbnailDeviceHelperWnd) */
static int above_of(HWND h, DWORD pid)
{
    HWND a;
    RECT hr, ar, x;
    GetWindowRect(h, &hr);
    for (a = GetWindow(h, GW_HWNDPREV); a; a = GetWindow(a, GW_HWNDPREV)) {
        DWORD p = 0;
        if (!IsWindowVisible(a) || (GetWindowLongA(a, GWL_EXSTYLE) & WS_EX_TOPMOST)) continue;
        GetWindowThreadProcessId(a, &p);
        if (p == pid && GetWindowRect(a, &ar) && IntersectRect(&x, &hr, &ar)) return 1;
    }
    return 0;
}

static void list_above(HWND h, DWORD pid)
{
    HWND a;
    for (a = GetWindow(h, GW_HWNDPREV); a; a = GetWindow(a, GW_HWNDPREV)) {
        DWORD p = 0;
        char cls[64];
        RECT r;
        if (!IsWindowVisible(a)) continue;
        GetWindowThreadProcessId(a, &p);
        if (p != pid) continue;
        cls[0] = 0;
        GetClassNameA(a, cls, sizeof cls);
        GetWindowRect(a, &r);
        printf("     above: %p '%s'%s %ld,%ld-%ld,%ld\n", (void *)a, cls,
               (GetWindowLongA(a, GWL_EXSTYLE) & WS_EX_TOPMOST) ? " topmost" : "",
               r.left, r.top, r.right, r.bottom);
    }
}

static int tray_above(HWND h)
{
    HWND t = FindWindowA("Shell_TrayWnd", NULL), a;
    if (!t) return 0;
    for (a = GetWindow(h, GW_HWNDPREV); a; a = GetWindow(a, GW_HWNDPREV))
        if (a == t) return 1;
    return 0;
}

static void tray_topmost_again(void)
{
    HWND t = FindWindowA("Shell_TrayWnd", NULL);
    if (t && !(GetWindowLongA(t, GWL_EXSTYLE) & WS_EX_TOPMOST))
        SetWindowPos(t, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static void press_win_d(void)
{
    INPUT k[4];
    memset(k, 0, sizeof k);
    k[0].type = k[1].type = k[2].type = k[3].type = INPUT_KEYBOARD;
    k[0].ki.wVk = VK_LWIN; k[1].ki.wVk = 'D';
    k[2].ki.wVk = 'D'; k[2].ki.dwFlags = KEYEVENTF_KEYUP;
    k[3].ki.wVk = VK_LWIN; k[3].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(4, k, sizeof k[0]);
}

int main(int argc, char **argv)
{
    WNDCLASSA wc;
    HWND bg;
    int before;
    char line[160];
    if (argc >= 7 && !strcmp(argv[1], "cover"))
        return cover_main(argv[2], atoi(argv[3]), atoi(argv[4]), atoi(argv[5]), atoi(argv[6]));
    {
        int i;
        for (i = 1; i < argc; i++) {
            if (!strcmp(argv[i], "off")) g_off = 1;
            else g_case = argv[i][0];
        }
    }
    if (g_off) printf("mode off: no tbar_showing (as HEAD)\n");

    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = bg_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "InstallShield_Win";
    wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    RegisterClassA(&wc);

    if (g_case == 'P') {               /* plain: setup already in front */
        bg = bg_make(100, 100, 700, 500);
        before = tbar_test_probe()->takeovers;
        ShowWindow(bg, SW_SHOW);
        UpdateWindow(bg);
        pump(800);
        check(front_ours() && GetForegroundWindow() == bg, "P the background in front");
        check(g_off || tbar_test_probe()->takeovers - before == 1, "P takeover done (nothing to take)");
        DestroyWindow(bg);
        goto out;
    }
    if (g_case == 'F' || g_case == 'W') {   /* monitor-sized, behind the cover / the desktop */
        int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
        HWND desk;
        DWORD dpid = 0;
        if (g_case == 'W' && !getenv("TAKEOVER_WIND")) {
            printf("skip: W (TAKEOVER_WIND=1 for a real Win+D)\n");
            goto out;
        }
        bg = bg_make(0, 0, sw, sh);
        if (g_case == 'F') cover_start(100, 100, 600, 400);
        else { press_win_d(); pump(800); }
        desk = GetForegroundWindow();
        if (desk) GetWindowThreadProcessId(desk, &dpid);
        check(!front_ours(), g_case == 'F' ? "F setup: the cover has the front"
                                           : "W setup: the desktop has the front");
        ShowWindow(bg, SW_SHOW);
        UpdateWindow(bg);
        pump(1600);
        check(front_ours(), g_case == 'F' ? "F in front after the first show"
                                          : "W in front after the first show");
        check(!above_of(bg, dpid), g_case == 'F' ? "F the background above the cover"
                                                 : "W the background above the desktop");
        list_above(bg, dpid);
        check(!tray_above(bg), g_case == 'F' ? "F the taskbar behind the background"
                                             : "W the taskbar behind the background");
        if (g_case == 'F') cover_end();
        DestroyWindow(bg);
        pump(200);
        goto out;
    }

    /* A: first show behind another program's window */
    bg = bg_make(100, 100, 700, 500);
    cover_start(80, 80, 760, 560);
    before = tbar_test_probe()->takeovers;
    check(!front_ours(), "A setup: the cover has the front before the show");
    ShowWindow(bg, SW_SHOW);
    UpdateWindow(bg);
    pump(1200);
    check(front_ours(), "A setup: in front after the first show");
    check(!above_of(bg, g_cov.dwProcessId), "A setup: the background above the cover");
    wsprintfA(line, "A takeovers %d (1 expected)", tbar_test_probe()->takeovers - before);
    check(tbar_test_probe()->takeovers - before == 1, line);

    /* S: the same window hidden and shown again behind the cover: left alone */
    ShowWindow(bg, SW_HIDE);
    cover_end();
    cover_start(80, 80, 760, 560);
    before = tbar_test_probe()->takeovers;
    ShowWindow(bg, SW_SHOWNA);
    pump(800);
    check(!front_ours(), "S a second show: the cover keeps the front");
    check(tbar_test_probe()->takeovers == before, "S no second takeover");
    cover_end();
    DestroyWindow(bg);
    pump(100);

    printf("note: P / F / W need a fresh process each (one takeover per process)\n");
out:
    tray_topmost_again();
    printf("%s (%d failed)\n", fails ? "FAILED" : "PASSED", fails);
    return fails ? 1 : 0;
}
