/* Harness: the minimize animation flies to the program's own taskbar
 * button (w95box.c an_button_rect; owner 2026-11-18, with the MSAA
 * wide-string exception).  Before: always the middle of the taskbar.
 * A framed window (the engine's dialog style + minimize box, through
 * w95_frame_hook, which also starts the lookup ahead) titled
 * "IS3 MinBtn Test":
 *  A  w95_taskbar_button finds a button within the 150 ms limit, and it is
 *     the one an independent accessibility walk in this harness finds for
 *     this program (named after the window, or after minbtn.exe as
 *     Windows 11 combines it: "minbtn.exe - 1 running window")
 *  B  later lookups (the kept button list) each take under 100 ms
 *  C  SC_MINIMIZE: the flying caption (IS3W95Anim) ends on that button
 *  D  SC_RESTORE: the caption starts from that button
 * C and D need the compositor and the minimize animation setting on.
 * The independent walk uses MSAA directly (harness only).
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I../src32 -o minbtn.exe minbtn_test.c
 *     ../src32/w95box.c -lgdi32 -loleacc -lole32 -loleaut32 -luuid
 * usage: minbtn   (run on the desktop, Windows 7 or later) */
#define COBJMACROS
#include <windows.h>
#include <oleacc.h>
#include <stdio.h>
#include <string.h>
#include "w95box.h"

static int fails, skips;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

#define TITLE "IS3 MinBtn Test"
static HWND g_h;

static void pump(DWORD ms)
{
    DWORD t = GetTickCount();
    MSG m;
    while (GetTickCount() - t < ms) {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        Sleep(1);
    }
}

/* ---- the independent walk ---- */
static RECT g_ref;
static int g_ref_found;

static int named_ours(const char *a)
{
    static const char *w[] = { TITLE, "minbtn.exe", "minbtn" };
    int i;
    for (i = 0; i < 3; i++) {
        size_t n = strlen(w[i]);
        if (!_strnicmp(a, w[i], n) && (a[n] == 0 || (a[n] == ' ' && a[n + 1] == '-'))) return 1;
    }
    return 0;
}

static void ref_walk(IAccessible *acc, int depth)
{
    long n = 0, got = 0, i;
    VARIANT kids[64];
    if (depth > 9 || g_ref_found) return;
    if (FAILED(IAccessible_get_accChildCount(acc, &n)) || n <= 0) return;
    if (n > 64) n = 64;
    if (FAILED(AccessibleChildren(acc, 0, n, kids, &got))) return;
    for (i = 0; i < got; i++) {
        VARIANT self;
        IAccessible *c = NULL, *on = acc;
        BSTR name = NULL;
        char a[260] = "";
        self.vt = VT_I4;
        self.lVal = CHILDID_SELF;
        if (kids[i].vt == VT_DISPATCH && kids[i].pdispVal) {
            IDispatch_QueryInterface(kids[i].pdispVal, &IID_IAccessible, (void **)&c);
            IDispatch_Release(kids[i].pdispVal);
            if (!c) continue;
            on = c;
        } else if (kids[i].vt == VT_I4) {
            self = kids[i];
        } else {
            continue;
        }
        if (!g_ref_found && SUCCEEDED(IAccessible_get_accName(on, self, &name)) && name) {
            WideCharToMultiByte(CP_ACP, 0, name, -1, a, sizeof a, NULL, NULL);
            SysFreeString(name);
            if (named_ours(a)) {
                long x, y, w, h;
                if (SUCCEEDED(IAccessible_accLocation(on, &x, &y, &w, &h, self)) && w > 0) {
                    SetRect(&g_ref, x, y, x + w, y + h);
                    g_ref_found = 1;
                }
            }
        }
        if (c) {
            ref_walk(c, depth + 1);
            IAccessible_Release(c);
        }
    }
}

static void ref_find(void)
{
    IAccessible *acc = NULL;
    HWND tray = FindWindowA("Shell_TrayWnd", NULL);
    g_ref_found = 0;
    if (tray && SUCCEEDED(AccessibleObjectFromWindow(tray, (DWORD)OBJID_CLIENT, &IID_IAccessible,
                                                     (void **)&acc)) && acc) {
        ref_walk(acc, 0);
        IAccessible_Release(acc);
    }
}

/* ---- the flying caption ---- */
#define MAXS 400
static volatile LONG g_run;
static RECT g_s[MAXS];
static int g_n;
static DWORD WINAPI sampler(LPVOID p)
{
    (void)p;
    g_n = 0;
    while (g_run) {
        HWND ov = FindWindowA("IS3W95Anim", NULL);
        RECT r;
        if (ov && IsWindowVisible(ov) && GetWindowRect(ov, &r) && g_n < MAXS) {
            if (!g_n || !EqualRect(&r, &g_s[g_n - 1])) g_s[g_n++] = r;
        }
        Sleep(1);
    }
    return 0;
}

static void fly(UINT sc)
{
    HANDLE t;
    g_run = 1;
    t = CreateThread(NULL, 0, sampler, NULL, 0, NULL);
    Sleep(20);
    SendMessageA(g_h, WM_SYSCOMMAND, sc, 0);
    pump(400);
    g_run = 0;
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
}

static int near_x(const RECT *cap, const RECT *btn)
{
    return cap->left >= btn->left - 12 && cap->left <= btn->left + 12 &&
           cap->top >= btn->top - 12 && cap->top <= btn->bottom;
}

int main(void)
{
    WNDCLASSA wc;
    RECT r, tr;
    DWORD ms = 0, worst = 0;
    ANIMATIONINFO ai;
    BOOL comp = FALSE;
    HMODULE dwm = LoadLibraryA("dwmapi.dll");
    HRESULT (WINAPI *iscomp)(BOOL *) = dwm ? (HRESULT (WINAPI *)(BOOL *))(void (*)(void))
        GetProcAddress(dwm, "DwmIsCompositionEnabled") : NULL;
    char what[256];
    int k, ok;

    CoInitialize(NULL);
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "MinBtn";
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    RegisterClassA(&wc);
    g_h = CreateWindowExA(0, "MinBtn", TITLE, 0x84C80000 | WS_MINIMIZEBOX | WS_MAXIMIZEBOX,
                          200, 200, 420, 300, NULL, NULL, wc.hInstance, NULL);
    w95_frame_hook(g_h);                     /* the lookup starts ahead, as for setup */
    ShowWindow(g_h, SW_SHOW);
    SetForegroundWindow(g_h);
    pump(1500);

    ref_find();
    if (!g_ref_found) {
        printf("skip: no taskbar button named after this window or minbtn.exe\n");
        return 3;
    }
    printf("     reference button %ld,%ld %ldx%ld\n", g_ref.left, g_ref.top,
           g_ref.right - g_ref.left, g_ref.bottom - g_ref.top);

    ok = w95_taskbar_button(g_h, &r, &ms);
    sprintf(what, "A found in %lu ms (limit 150): %ld,%ld %ldx%ld", ms, ok ? r.left : 0, ok ? r.top : 0,
            ok ? r.right - r.left : 0, ok ? r.bottom - r.top : 0);
    check(ok, what);
    check(ok && EqualRect(&r, &g_ref), "A it is this program's own button");
    GetWindowRect(FindWindowA("Shell_TrayWnd", NULL), &tr);
    for (k = 0; k < 5; k++) {
        if (!w95_taskbar_button(g_h, &r, &ms)) { worst = 9999; break; }
        if (ms > worst) worst = ms;
    }
    sprintf(what, "B later lookups under 100 ms (slowest %lu ms)", worst);
    check(worst < 100, what);

    memset(&ai, 0, sizeof ai);
    ai.cbSize = sizeof ai;
    SystemParametersInfoA(SPI_GETANIMATION, sizeof ai, &ai, 0);
    if (!iscomp || FAILED(iscomp(&comp)) || !comp || !ai.iMinAnimate) {
        printf("skip C / D: needs the compositor and the minimize animation on\n");
        skips++;
    } else {
        fly(SC_MINIMIZE);
        sprintf(what, "C minimize: %d caption positions, the last %ld,%ld near the button %ld,%ld",
                g_n, g_n ? g_s[g_n - 1].left : 0, g_n ? g_s[g_n - 1].top : 0, g_ref.left, g_ref.top);
        check(g_n >= 5 && near_x(&g_s[g_n - 1], &g_ref), what);
        fly(SC_RESTORE);
        sprintf(what, "D restore: %d caption positions, the first %ld,%ld near the button %ld,%ld",
                g_n, g_n ? g_s[0].left : 0, g_n ? g_s[0].top : 0, g_ref.left, g_ref.top);
        check(g_n >= 5 && near_x(&g_s[0], &g_ref), what);
    }
    DestroyWindow(g_h);
    printf("%s (%d failures)%s\n", fails ? "FAILED" : "PASSED", fails, skips ? " (some skipped)" : "");
    return fails ? 1 : 0;
}
