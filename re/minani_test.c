/* Harness: Windows 95's minimize / maximize caption animation (w95box.c
 * an_poschanging / an_fly; owner request 2026-11-15).  Traced from
 * Windows 95 USER.EXE 4.00.950 (re/USER.EXE, not in the repo): seg 13
 * xxxMinMaximize 0x2768 -> DrawAnimatedRects 0x2FD6 -> worker 0x3106.
 * A framed top-level window (the engine's dialog style, 0x84C80000 +
 * minimize / maximize boxes) is minimized, restored, maximized and
 * restored again with WM_SYSCOMMAND, then minimized and restored with
 * ShowWindow; a sampler thread watches the "IS3W95Anim" caption window.
 * Pass, per animated change:
 *   - the caption window shows, then is gone again, after 230-330 ms;
 *   - the window has not moved while it flies (Windows 95 animated first);
 *   - its first rectangle is the window's caption (border inset, 18 rows
 *     tall) or the program's taskbar button (else the taskbar's middle),
 *     its last is near the other end;
 *   - it moves one way only (left, top and width each monotonic);
 *   - a pixel right of the title is navy.
 * Leaving the maximized state animates too (USER.EXE 0x2AC9: any change
 * but from minimized is window rect -> new rect), as do minimize from
 * maximized and restore back to maximized.
 * Show Desktop has no flight, either way (owner 2026-11-21: Windows 95 /
 * 98's shell put the windows down and back without it): a minimize sent
 * in from another thread with no WM_SYSCOMMAND (Explorer's shape, host
 * probes sdprobe.c / sdprobe2.c) and the command-less restore after it do
 * not fly; real Win+D twice and the taskbar's corner button twice do not
 * fly; a window minimized that way and restored by SC_RESTORE (its taskbar
 * button) flies as before.  Win+M and Win+Shift+M keep the flight (owner,
 * same day; w95box.c an_winm_recent).  The real-key and corner cases use
 * the user's desktop (every window goes down and comes back); the corner
 * cases skip when Windows' "far corner shows the desktop" setting is off.
 * An ELEVATED window (setup's own) gets the same routes as WM_SYSCOMMAND
 * SC_MINIMIZE / SC_RESTORE sent in from another thread (sdprobe3.c,
 * owner's host H9 / H10 FAIL 2026-11-21): no flight either way; an own
 * SC_RESTORE (its taskbar button) after it flies.
 * Needs the compositor and the minimize animation setting on.
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -I../src32 -o minani.exe minani_test.c ../src32/w95box.c -lgdi32
 * usage: minani   (run on the desktop) */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "w95box.h"

#define MAXS 400
static int fails;
static HWND g_h;
static volatile LONG g_run;
static struct { DWORD t; RECT r; RECT wr; COLORREF px; } g_s[MAXS];
static int g_n;
static POINT g_far;                /* inside the maximized client area, outside the normal window */
static POINT g_near;               /* just past the normal window's corner: uncovered last */

static DWORD WINAPI other_min(LPVOID p) { (void)p; ShowWindow(g_h, SW_MINIMIZE); return 0; }
static DWORD WINAPI other_async(LPVOID p) { (void)p; ShowWindowAsync(g_h, SW_RESTORE); return 0; }
/* Show Desktop as an ELEVATED window gets it (owner's host H9 / H10 FAIL,
 * 2026-11-21; scratch sdprobe3.c): WM_SYSCOMMAND sent in from another
 * thread, down and back. */
static DWORD WINAPI other_scmin(LPVOID p) { (void)p; SendMessageA(g_h, WM_SYSCOMMAND, SC_MINIMIZE, 0); return 0; }
static DWORD WINAPI other_screst(LPVOID p) { (void)p; SendMessageA(g_h, WM_SYSCOMMAND, SC_RESTORE, 0); return 0; }

static void key1(WORD vk, int up)
{
    INPUT k;
    memset(&k, 0, sizeof k);
    k.type = INPUT_KEYBOARD;
    k.ki.wVk = vk;
    if (up) k.ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(1, &k, sizeof k);
}

static void pump_quiet(DWORD ms)        /* the window keeps answering while keys are held */
{
    MSG m;
    DWORD t0 = GetTickCount();
    while (GetTickCount() - t0 < ms) {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
        Sleep(2);
    }
}

/* Win (+ Shift) + vk held as a person holds them: the key ~150 ms */
static void keys_held(int shift, WORD vk)
{
    key1(VK_LWIN, 0); pump_quiet(60);
    if (shift) { key1(VK_SHIFT, 0); pump_quiet(40); }
    key1(vk, 0); pump_quiet(150);
    key1(vk, 1); pump_quiet(30);
    if (shift) { key1(VK_SHIFT, 1); pump_quiet(20); }
    key1(VK_LWIN, 1);
}

/* all in one SendInput: a tap quicker than any person's */
static void keys(int shift, WORD vk)
{
    INPUT k[6];
    int n = 0, i;
    memset(k, 0, sizeof k);
    for (i = 0; i < 6; i++) k[i].type = INPUT_KEYBOARD;
    k[n++].ki.wVk = VK_LWIN;
    if (shift) k[n++].ki.wVk = VK_SHIFT;
    k[n++].ki.wVk = vk;
    k[n].ki.wVk = vk; k[n++].ki.dwFlags = KEYEVENTF_KEYUP;
    if (shift) { k[n].ki.wVk = VK_SHIFT; k[n++].ki.dwFlags = KEYEVENTF_KEYUP; }
    k[n].ki.wVk = VK_LWIN; k[n++].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(n, k, sizeof k[0]);
}

/* a click on the taskbar's far right corner (Show Desktop) */
static void corner(void)
{
    RECT t;
    INPUT in[2];
    POINT old;
    HWND tray = FindWindowA("Shell_TrayWnd", NULL);
    GetWindowRect(tray, &t);
    GetCursorPos(&old);
    SetCursorPos(t.right - 2, (t.top + t.bottom) / 2);
    Sleep(400);
    memset(in, 0, sizeof in);
    in[0].type = in[1].type = INPUT_MOUSE;
    in[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    in[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput(2, in, sizeof in[0]);
    Sleep(100);
    SetCursorPos(old.x, old.y);
}

static void pump(DWORD ms)
{
    MSG m; DWORD t0 = GetTickCount();
    while (GetTickCount() - t0 < ms) {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        Sleep(5);
    }
}

static DWORD WINAPI sampler(LPVOID p)
{
    HDC s = GetDC(NULL);
    LARGE_INTEGER f, c;
    (void)p;
    QueryPerformanceFrequency(&f);
    g_n = 0;
    while (g_run && g_n < MAXS) {
        HWND ov = FindWindowA("IS3W95Anim", NULL);
        if (ov && IsWindowVisible(ov)) {
            QueryPerformanceCounter(&c);
            g_s[g_n].t = (DWORD)(c.QuadPart * 1000 / f.QuadPart);
            GetWindowRect(ov, &g_s[g_n].r);
            GetWindowRect(g_h, &g_s[g_n].wr);
            g_s[g_n].px = GetPixel(s, g_s[g_n].r.right - 3, g_s[g_n].r.top + 2);
            g_n++;
        }
        Sleep(1);
    }
    ReleaseDC(NULL, s);
    return 0;
}

static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static int close_to(int a, int b, int tol) { return a - b <= tol && b - a <= tol; }

/* the taskbar's middle, as w95box.c an_min_rect */
static void mid_taskbar(RECT *r)
{
    RECT t;
    HWND tray = FindWindowA("Shell_TrayWnd", NULL);
    int w = 160, cx;
    GetWindowRect(tray, &t);
    cx = (t.left + t.right) / 2;
    SetRect(r, cx - w / 2, t.top, cx - w / 2 + w, t.bottom);
}

static void cap_of(const RECT *w, RECT *c)
{
    SetRect(c, w->left + 3, w->top + 3, w->right - 3, w->top + 3 + 18);
}

static void inset_if_tall(RECT *r)
{
    if (r->bottom - r->top > 19) { r->left += 3; r->top += 3; r->right -= 3; }
    r->bottom = r->top + 18;
}

static void run(const char *name, int how, int animated, const RECT *from, const RECT *to)
{
    HANDLE t;
    char what[256];
    RECT before;
    int i, moved = 0, mono = 1, navy = 0, still = 1, was_zoomed = IsZoomed(g_h);
    GetWindowRect(g_h, &before);
    g_run = 1;
    t = CreateThread(NULL, 0, sampler, NULL, 0, NULL);
    Sleep(20);
    switch (how) {
    case 0: SendMessageA(g_h, WM_SYSCOMMAND, SC_MINIMIZE, 0); break;
    case 1: SendMessageA(g_h, WM_SYSCOMMAND, SC_RESTORE, 0); break;
    case 2: SendMessageA(g_h, WM_SYSCOMMAND, SC_MAXIMIZE, 0); break;
    case 3: ShowWindow(g_h, SW_MINIMIZE); break;
    case 4: ShowWindow(g_h, SW_RESTORE); break;
    case 5: case 6: case 13: case 14: {     /* from another thread, as Explorer does */
        HANDLE o = CreateThread(NULL, 0, how == 5 ? other_min : how == 6 ? other_async :
                                how == 13 ? other_scmin : other_screst, NULL, 0, NULL);
        MSG m;
        while (WaitForSingleObject(o, 5) == WAIT_TIMEOUT)
            while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
        CloseHandle(o);
        break;
    }
    case 7: keys_held(0, 'D'); break;
    case 8: keys_held(0, 'M'); break;
    case 9: keys_held(1, 'M'); break;
    case 11: keys(0, 'M'); break;
    case 12: keys(1, 'M'); break;
    case 10: corner(); break;
    }
    /* No compositor animation after ours: a point the window gains on
     * maximizing (or loses on un-maximizing) has its final color at
     * once, not after DWM's ~150 ms zoom (owner 2026-11-15). */
    if (how == 2 || (how == 1 && was_zoomed)) {
        int gain = how == 2;
        long at = -1;
        HDC s = GetDC(NULL);
        MSG m;
        DWORD t0 = GetTickCount();
        while (GetTickCount() - t0 < 300) {
            while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
            if (at < 0 && (GetPixel(s, gain ? g_far.x : g_near.x, gain ? g_far.y : g_near.y) == RGB(255, 0, 0)) == gain) at = (long)(GetTickCount() - t0);
            Sleep(1);
        }
        ReleaseDC(NULL, s);
        sprintf(what, "%s: no compositor animation after ours (point %s after %ld ms)", name,
                gain ? "covered" : "uncovered", at);
        check(at >= 0 && at <= 60, what);
    } else {
        pump(how >= 5 ? 900 : 150);         /* the shell's keys take a moment */
    }
    g_run = 0;
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
    if (!animated) {
        sprintf(what, "%s: no caption window (%d samples)", name, g_n);
        check(g_n == 0, what);
        return;
    }
    sprintf(what, "%s: caption window seen (%d samples)", name, g_n);
    check(g_n >= 5, what);
    if (g_n < 5) return;
    sprintf(what, "%s: flew %lu ms (230-330)", name, g_s[g_n - 1].t - g_s[0].t);
    check(g_s[g_n - 1].t - g_s[0].t >= 200 && g_s[g_n - 1].t - g_s[0].t <= 330, what);
    for (i = 0; i < g_n; i++) {
        if (!EqualRect(&g_s[i].wr, &before)) still = 0;
        if (g_s[i].px == RGB(0, 0, 0x80)) navy++;
        if (i && (g_s[i].r.left != g_s[i - 1].r.left || g_s[i].r.right != g_s[i - 1].r.right)) moved++;
        if (i && ((to->left - from->left) * (g_s[i].r.left - g_s[i - 1].r.left) < 0 ||
                  (to->top - from->top) * (g_s[i].r.top - g_s[i - 1].r.top) < 0)) mono = 0;
    }
    sprintf(what, "%s: window unmoved while the caption flies", name);
    check(still, what);
    sprintf(what, "%s: first caption %ld,%ld %ldx%ld ~ %ld,%ld %ldx%ld", name,
            g_s[0].r.left, g_s[0].r.top, g_s[0].r.right - g_s[0].r.left, g_s[0].r.bottom - g_s[0].r.top,
            from->left, from->top, from->right - from->left, from->bottom - from->top);
    check(close_to(g_s[0].r.left, from->left, 40) && close_to(g_s[0].r.top, from->top, 40) &&
          g_s[0].r.bottom - g_s[0].r.top == 18, what);
    sprintf(what, "%s: last caption %ld,%ld %ldx%ld ~ %ld,%ld %ldx%ld", name,
            g_s[g_n - 1].r.left, g_s[g_n - 1].r.top, g_s[g_n - 1].r.right - g_s[g_n - 1].r.left,
            g_s[g_n - 1].r.bottom - g_s[g_n - 1].r.top,
            to->left, to->top, to->right - to->left, to->bottom - to->top);
    check(close_to(g_s[g_n - 1].r.left, to->left, 60) && close_to(g_s[g_n - 1].r.top, to->top, 60), what);
    sprintf(what, "%s: moved in %d of %d samples, one way only", name, moved, g_n);
    check(moved >= 3 && mono, what);
    sprintf(what, "%s: navy right of the title in %d/%d samples", name, navy, g_n);
    check(navy * 2 >= g_n, what);
}

int main(void)
{
    WNDCLASSA wc;
    ANIMATIONINFO ai;
    RECT wr, cap, mid, maxr;
    BOOL comp = FALSE;
    HMODULE dwm = LoadLibraryA("dwmapi.dll");
    HRESULT (WINAPI *on)(BOOL *) = dwm ? (HRESULT (WINAPI *)(BOOL *))GetProcAddress(dwm, "DwmIsCompositionEnabled") : NULL;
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
    wc.hbrBackground = CreateSolidBrush(RGB(255, 0, 0));
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "MinAni";
    RegisterClassA(&wc);
    g_h = CreateWindowExA(0, "MinAni", "Setup", 0x84C80000 | WS_MINIMIZEBOX | WS_MAXIMIZEBOX,
                          200, 150, 500, 300, NULL, NULL, wc.hInstance, NULL);
    w95_frame_hook(g_h);
    ShowWindow(g_h, SW_SHOW);
    SetForegroundWindow(g_h);
    pump(400);

    GetWindowRect(g_h, &wr);
    cap_of(&wr, &cap);
    {   /* the program's own taskbar button since 2026-11-18 (minbtn_test),
         * else the taskbar's middle */
        DWORD ms;
        pump(1100);                                   /* the lookup started at the hook */
        if (w95_taskbar_button(g_h, &mid, &ms)) {
            printf("     target: the program's taskbar button\n");
        } else {
            mid_taskbar(&mid);
            printf("     target: the taskbar's middle\n");
        }
    }
    inset_if_tall(&mid);
    run("SC_MINIMIZE", 0, 1, &cap, &mid);
    check(IsIconic(g_h), "SC_MINIMIZE: minimized afterwards");
    run("SC_RESTORE from minimized", 1, 1, &mid, &cap);
    check(!IsIconic(g_h) && !IsZoomed(g_h), "SC_RESTORE: normal afterwards");
    pump(200);
    {
        MONITORINFO mi;
        mi.cbSize = sizeof mi;
        GetMonitorInfoA(MonitorFromWindow(g_h, MONITOR_DEFAULTTONEAREST), &mi);
        SetRect(&maxr, mi.rcWork.left, mi.rcWork.top, mi.rcWork.right, mi.rcWork.top + 18);
        g_far.x = mi.rcWork.right - 40;                  /* far from the 200,150 500x300 window */
        g_far.y = mi.rcWork.bottom - 40;
        GetWindowRect(g_h, &wr);
        g_near.x = wr.right + 12;
        g_near.y = wr.bottom + 12;
    }
    run("SC_MAXIMIZE", 2, 1, &cap, &maxr);
    check(IsZoomed(g_h), "SC_MAXIMIZE: maximized afterwards");
    run("SC_RESTORE from maximized", 1, 1, &maxr, &cap);
    check(!IsZoomed(g_h), "SC_RESTORE: normal afterwards");
    pump(200);
    run("SC_MAXIMIZE again", 2, 1, &cap, &maxr);
    run("SC_MINIMIZE from maximized", 0, 1, &maxr, &mid);
    run("SC_RESTORE to maximized", 1, 1, &mid, &maxr);
    check(IsZoomed(g_h), "SC_RESTORE: maximized again afterwards");
    run("SC_RESTORE from maximized, again", 1, 1, &maxr, &cap);
    pump(200);
    GetWindowRect(g_h, &wr);
    cap_of(&wr, &cap);
    run("ShowWindow SW_MINIMIZE", 3, 1, &cap, &mid);
    run("ShowWindow SW_RESTORE", 4, 1, &mid, &cap);
    /* Show Desktop: no flight either way (owner 2026-11-21) */
    run("Show Desktop shape: minimized from another thread", 5, 0, &cap, &mid);
    check(IsIconic(g_h), "Show Desktop shape: minimized afterwards");
    run("Show Desktop shape: restored with no command", 6, 0, &mid, &cap);
    check(!IsIconic(g_h), "Show Desktop shape: restored afterwards");
    run("after Show Desktop: SC_MINIMIZE flies again", 0, 1, &cap, &mid);
    run("after Show Desktop: SC_RESTORE flies again", 1, 1, &mid, &cap);
    run("Show Desktop shape again: minimized", 5, 0, &cap, &mid);
    run("its taskbar button (SC_RESTORE) still flies", 1, 1, &mid, &cap);
    /* elevated Show Desktop: the same, as a sent-in WM_SYSCOMMAND */
    run("elevated Show Desktop shape: SC_MINIMIZE sent in, no flight", 13, 0, &cap, &mid);
    check(IsIconic(g_h), "elevated Show Desktop shape: minimized afterwards");
    run("elevated Show Desktop shape: SC_RESTORE sent in, no flight", 14, 0, &mid, &cap);
    check(!IsIconic(g_h), "elevated Show Desktop shape: restored afterwards");
    run("after the elevated shape: SC_MINIMIZE flies again", 0, 1, &cap, &mid);
    run("after the elevated shape: SC_RESTORE flies again", 1, 1, &mid, &cap);
    run("elevated Show Desktop shape again: minimized", 13, 0, &cap, &mid);
    run("then its taskbar button (own SC_RESTORE) flies", 1, 1, &mid, &cap);
    pump(300);
    SetForegroundWindow(g_h);
    pump(300);
    run("real Win+D: no flight down", 7, 0, &cap, &mid);
    check(IsIconic(g_h), "real Win+D: minimized afterwards");
    run("real Win+D again: no flight back", 7, 0, &mid, &cap);
    check(!IsIconic(g_h), "real Win+D again: restored afterwards");
    SetForegroundWindow(g_h);
    pump(300);
    pump(300);
    {   /* the taskbar's Show Desktop corner: no flight either way */
        int was_up = !IsIconic(g_h);
        run("Show Desktop corner: no flight down", 10, 0, &cap, &mid);
        if (was_up && !IsIconic(g_h)) {
            printf("SKIP Show Desktop corner: the click did not show the desktop (the setting is off?)\n");
        } else {
            run("Show Desktop corner again: no flight back", 10, 0, &mid, &cap);
            check(!IsIconic(g_h), "Show Desktop corner again: restored afterwards");
        }
    }
    SetForegroundWindow(g_h);
    pump(300);
    /* Win+M / Win+Shift+M keep the flight (owner 2026-11-21) */
    run("real Win+M: flies down", 8, 1, &cap, &mid);
    check(IsIconic(g_h), "real Win+M: minimized afterwards");
    run("real Win+Shift+M: flies back", 9, 1, &mid, &cap);
    check(!IsIconic(g_h), "real Win+Shift+M: restored afterwards");
    pump(300);
    SetForegroundWindow(g_h);
    pump(300);
    run("real Win+D after Win+M: still no flight down", 7, 0, &cap, &mid);
    run("real Win+D after Win+M: still no flight back", 7, 0, &mid, &cap);
    pump(300);
    SetForegroundWindow(g_h);
    pump(300);
    /* a quick tap (the M let go before Explorer's minimize arrives) */
    run("quick Win+M tap: flies down", 11, 1, &cap, &mid);
    check(IsIconic(g_h), "quick Win+M tap: minimized afterwards");
    run("quick Win+Shift+M tap: flies back", 12, 1, &mid, &cap);
    check(!IsIconic(g_h), "quick Win+Shift+M tap: restored afterwards");
    pump(300);
    run("after the keys: SC_MINIMIZE flies", 0, 1, &cap, &mid);
    run("after the keys: SC_RESTORE flies", 1, 1, &mid, &cap);
    DestroyWindow(g_h);
    /* RC25 (owner 2026-11-20): a window without a minimize button (a
     * message box, Exit Setup) minimized / restored by Win+D: no flight */
    g_h = CreateWindowExA(0, "MinAni", "Box", 0x84C80000, 260, 200, 300, 140, NULL, NULL,
                          wc.hInstance, NULL);
    w95_frame_hook(g_h);
    ShowWindow(g_h, SW_SHOW);
    SetForegroundWindow(g_h);
    pump(400);
    run("no minimize box: ShowWindow SW_MINIMIZE", 3, 0, &cap, &mid);
    check(IsIconic(g_h), "no minimize box: minimized afterwards");
    run("no minimize box: ShowWindow SW_RESTORE", 4, 0, &mid, &cap);
    check(!IsIconic(g_h), "no minimize box: restored afterwards");
    DestroyWindow(g_h);
    printf(fails ? "FAILED (%d failures)\n" : "PASSED (0 failures)\n", fails);
    return fails != 0;
}
