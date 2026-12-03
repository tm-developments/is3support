/* Harness: menus open without today's fade-in (w95box.c mw_proc, owner
 * 2026-11-15: "remove fade in when opening context menus").  With "fade
 * or slide menus into view" on, user32 fades a mouse-opened menu: the
 * menu window turns WS_EX_LAYERED, gets WM_PRINT, and is faded by
 * UpdateLayeredWindow over ~160 ms (6 color steps at a point inside it,
 * navy -> #C0C0C0).  mw_proc takes the layered style off at that WM_PRINT.
 * Windows 95 animated no menu (its USER.EXE: MinAnimate only).
 * The window menu of a framed window, opened by a real right-click on the
 * caption (SendInput: this moves the mouse), with w95box.c linked in
 * ("none") or through is3x86.dll (this exe plays the engine image).
 * Pass: at a point inside the menu the color changes at most twice
 * and ends #C0C0C0 (the Windows 95 face); the menu window is not layered
 * once shown.  Skips when the system's menu fade is off.
 * B..D (2026-11-16, owner: no fade-out on a clicked item): an item clicked
 * in a TrackPopupMenu(TPM_RETURNCMD) menu (B), the window menu (C) and,
 * linked in only, an attached edit's context menu (D, Select All): the
 * command arrives (return value, WM_SYSCOMMAND, the selection) and the
 * item's spot changes color at most 3 times in 600 ms (the fade: about 20).
 * Skipped when "fade out menu items after clicking" is off.
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -I../src32 -o menufade.exe menufade_test.c ../src32/w95box.c -lgdi32
 * usage: menufade <is3x86.dll | none>   (run on the desktop, hands off the mouse) */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "w95box.h"

static int fails;
static volatile LONG g_run;
static POINT g_at;
static int g_changes, g_layered, g_shown;
static COLORREF g_final;

static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static DWORD WINAPI sampler(LPVOID p)
{
    HDC s = GetDC(NULL);
    DWORD t0 = GetTickCount(), shown_at = 0;
    COLORREF last = GetPixel(s, g_at.x, g_at.y);
    (void)p;
    g_changes = g_layered = g_shown = 0;
    while (g_run && GetTickCount() - t0 < 800) {
        COLORREF c = GetPixel(s, g_at.x, g_at.y);
        HWND mw = FindWindowA("#32768", NULL);
        if (mw && IsWindowVisible(mw)) {
            if (!g_shown) { g_shown = 1; shown_at = GetTickCount(); }
            /* past the first frame: user32 would still be fading */
            if (GetTickCount() - shown_at > 30 && (GetWindowLongA(mw, GWL_EXSTYLE) & WS_EX_LAYERED)) g_layered++;
        }
        if (c != last) { g_changes++; last = c; }
    }
    g_final = last;
    ReleaseDC(NULL, s);
    return 0;
}

static DWORD WINAPI closer(LPVOID p)
{
    Sleep(900);
    keybd_event(VK_ESCAPE, 0, 0, 0);
    keybd_event(VK_ESCAPE, 0, KEYEVENTF_KEYUP, 0);
    (void)p;
    return 0;
}

static void pump(DWORD ms)
{
    MSG m; DWORD t0 = GetTickCount();
    while (GetTickCount() - t0 < ms) { while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m); Sleep(2); }
}

/* -- B..D: a clicked item, no fade-out (owner 2026-11-16) --
 * With "fade out menu items after clicking" on, user32 fades a copy of
 * the clicked item for ~300 ms (about 20 color steps at a point inside it).
 * mw_proc turns the click into a keyboard choice, which does not fade.
 * Each part clicks an item with SendInput, samples the screen at the
 * item's center for 600 ms, and checks the command arrived. */
#define SYS_TEST_ID 0x0110
static int g_syscmd;
static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_SYSCOMMAND && (w & 0xFFF0) == SYS_TEST_ID) { g_syscmd++; return 0; }
    return DefWindowProcA(h, m, w, l);
}

static void mouse(int x, int y, DWORD down, DWORD up)
{
    INPUT in[2];
    memset(in, 0, sizeof in);
    in[0].type = in[1].type = INPUT_MOUSE;
    in[0].mi.dx = in[1].mi.dx = MulDiv(x, 65536, GetSystemMetrics(SM_CXSCREEN)) + 1;
    in[0].mi.dy = in[1].mi.dy = MulDiv(y, 65536, GetSystemMetrics(SM_CYSCREEN)) + 1;
    in[0].mi.dwFlags = MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_MOVE | down;
    in[1].mi.dwFlags = MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_MOVE | up;
    SendInput(1, &in[0], sizeof in[0]);
    Sleep(60);
    SendInput(1, &in[1], sizeof in[0]);
}

static HWND visible_menu(DWORD ms)
{
    DWORD t0 = GetTickCount();
    do {
        HWND mw = FindWindowA("#32768", NULL);
        if (mw && IsWindowVisible(mw)) return mw;
        Sleep(5);
    } while (GetTickCount() - t0 < ms);
    return NULL;
}

typedef struct { UINT id; int clicked, changes; COLORREF final, at_click; } clickjob;

/* Waits for the menu, clicks the item with id j->id, samples its center. */
static DWORD WINAPI click_item(LPVOID p)
{
    clickjob *j = (clickjob *)p;
    HWND mw;
    HMENU hm;
    RECT r;
    HDC s;
    POINT at;
    COLORREF last;
    DWORD t0;
    int i, n;
    Sleep(250);                                  /* past any fade-in */
    if (!(mw = visible_menu(2000))) return 0;
    hm = (HMENU)SendMessageA(mw, 0x01E1 /* MN_GETHMENU */, 0, 0);
    n = hm ? GetMenuItemCount(hm) : 0;
    for (i = 0; i < n && GetMenuItemID(hm, i) != j->id; i++) ;
    if (i == n || !GetMenuItemRect(NULL, hm, (UINT)i, &r)) { keybd_event(VK_ESCAPE, 0, 0, 0); keybd_event(VK_ESCAPE, 0, KEYEVENTF_KEYUP, 0); return 0; }
    at.x = (r.left + r.right) / 2;
    at.y = (r.top + r.bottom) / 2;
    mouse(at.x, at.y, 0, 0);                     /* hover: the item turns navy */
    Sleep(150);
    s = GetDC(NULL);
    j->at_click = last = GetPixel(s, at.x, at.y);
    mouse(at.x, at.y, MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_LEFTUP);
    j->clicked = 1;
    t0 = GetTickCount();
    while (GetTickCount() - t0 < 600) {
        COLORREF c = GetPixel(s, at.x, at.y);
        if (c != last) { j->changes++; last = c; }
    }
    j->final = last;
    ReleaseDC(NULL, s);
    return 0;
}

static void report(const char *part, clickjob *j, int delivered)
{
    char what[240];
    snprintf(what, sizeof what, "%s: item clicked", part);
    check(j->clicked, what);
    snprintf(what, sizeof what, "%s: command delivered", part);
    check(delivered, what);
    snprintf(what, sizeof what, "%s: color steps at the item after the click: %d (a fade-out takes about 20)",
             part, j->changes);
    check(j->clicked && j->changes <= 3, what);
    snprintf(what, sizeof what, "%s: item color %06lX, after %06lX (the menu gone)", part,
             (unsigned long)j->at_click, (unsigned long)j->final);
    check(j->clicked && j->final != j->at_click && j->final != RGB(0xC0, 0xC0, 0xC0), what);
}

/* B: TrackPopupMenu(TPM_RETURNCMD) of the framed window: the id comes back */
static void part_b(HWND h)
{
    clickjob j = { 2, 0, 0, 0, 0 };
    HMENU m = CreatePopupMenu();
    RECT wr;
    HANDLE t;
    int cmd;
    AppendMenuA(m, MF_STRING, 1, "&First item");
    AppendMenuA(m, MF_STRING, 2, "&Second item");
    AppendMenuA(m, MF_STRING, 3, "&Third item");
    GetWindowRect(h, &wr);
    SetForegroundWindow(h);
    t = CreateThread(NULL, 0, click_item, &j, 0, NULL);
    cmd = (int)TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, wr.left + 150, wr.top + 80, 0, h, NULL);
    pump(700);
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
    DestroyMenu(m);
    printf("B: TrackPopupMenu returned %d\n", cmd);
    report("B (TPM_RETURNCMD)", &j, cmd == 2);
}

/* C: the window menu (right-click on the caption): WM_SYSCOMMAND arrives */
static void part_c(HWND h, RECT wr)
{
    clickjob j = { SYS_TEST_ID, 0, 0, 0, 0 };
    HMENU sm = GetSystemMenu(h, FALSE);
    HANDLE t;
    AppendMenuA(sm, MF_STRING, SYS_TEST_ID, "&Test item");
    g_syscmd = 0;
    SetForegroundWindow(h);
    pump(200);
    t = CreateThread(NULL, 0, click_item, &j, 0, NULL);
    mouse(wr.left + 100, wr.top + 12, MOUSEEVENTF_RIGHTDOWN, MOUSEEVENTF_RIGHTUP);
    pump(1600);
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
    pump(200);
    report("C (window menu)", &j, g_syscmd == 1);
    GetSystemMenu(h, TRUE);
}

/* D: an edit control's context menu, w95_menu_attach'ed: Select All */
static void part_d(HWND h)
{
    clickjob j = { 0x00B1 /* EM_SETSEL: user32's Select All */, 0, 0, 0, 0 };
    HWND e = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "C:\\Program Files\\Adobe", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                             20, 20, 300, 24, h, (HMENU)100, GetModuleHandleA(NULL), NULL);
    RECT er;
    HANDLE t;
    DWORD s0 = 0, s1 = 0;
    w95_menu_attach(e);
    SetForegroundWindow(h);
    SetFocus(e);
    SendMessageA(e, EM_SETSEL, 0, 0);
    pump(200);
    GetWindowRect(e, &er);
    t = CreateThread(NULL, 0, click_item, &j, 0, NULL);
    mouse(er.left + 40, er.top + 10, MOUSEEVENTF_RIGHTDOWN, MOUSEEVENTF_RIGHTUP);
    pump(1600);
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
    pump(200);
    SendMessageA(e, EM_GETSEL, (WPARAM)&s0, (LPARAM)&s1);
    printf("D: selection %lu..%lu of %d\n", s0, s1, GetWindowTextLengthA(e));
    report("D (edit context menu)", &j, s0 == 0 && (int)s1 == GetWindowTextLengthA(e) && s1 > 0);
    DestroyWindow(e);
}

int main(int argc, char **argv)
{
    WNDCLASSA wc;
    HWND h;
    HANDLE t, c;
    INPUT in[2];
    RECT wr;
    BOOL fade = FALSE, anim = FALSE;
    int dll;
    char what[200];
    if (argc != 2) { printf("usage: menufade <is3x86.dll | none>\n"); return 2; }
    dll = lstrcmpiA(argv[1], "none") != 0;
    SystemParametersInfoA(SPI_GETMENUANIMATION, 0, &anim, 0);
    SystemParametersInfoA(SPI_GETMENUFADE, 0, &fade, 0);
    if (!anim || !fade) { printf("SKIP: menu animation %d, fade %d\n", anim, fade); return 0; }
    if (dll && !LoadLibraryA(argv[1])) { printf("load failed %lu\n", GetLastError()); return 2; }
    if (!w95_classic_ok()) { printf("SKIP: High Contrast is on\n"); return 0; }
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = wndproc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "MenuFadeT";
    RegisterClassA(&wc);
    h = CreateWindowExA(WS_EX_TOPMOST, "MenuFadeT", "Setup", 0x84C80000 | WS_VISIBLE,
                        300, 200, 600, 400, NULL, NULL, wc.hInstance, NULL);
    if (!dll) w95_frame_hook(h);
    SetForegroundWindow(h);
    pump(400);
    GetWindowRect(h, &wr);
    /* the menu opens at the pointer, 100 px into the caption */
    g_at.x = wr.left + 100 + 40;
    g_at.y = wr.top + 12 + 8;
    memset(in, 0, sizeof in);
    in[0].type = in[1].type = INPUT_MOUSE;
    in[0].mi.dx = in[1].mi.dx = MulDiv(wr.left + 100, 65536, GetSystemMetrics(SM_CXSCREEN)) + 1;
    in[0].mi.dy = in[1].mi.dy = MulDiv(wr.top + 12, 65536, GetSystemMetrics(SM_CYSCREEN)) + 1;
    in[0].mi.dwFlags = MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_MOVE | MOUSEEVENTF_RIGHTDOWN;
    in[1].mi.dwFlags = MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_MOVE | MOUSEEVENTF_RIGHTUP;
    g_run = 1;
    t = CreateThread(NULL, 0, sampler, NULL, 0, NULL);
    c = CreateThread(NULL, 0, closer, NULL, 0, NULL);
    SendInput(2, in, sizeof in[0]);
    pump(1200);
    g_run = 0;
    WaitForSingleObject(t, INFINITE);
    WaitForSingleObject(c, INFINITE);
    CloseHandle(t);
    CloseHandle(c);
    printf("%s\n", dll ? "through is3x86.dll" : "w95box.c linked in");
    check(g_shown, "the window menu opened");
    sprintf(what, "color steps inside the menu: %d (a fade takes about 6)", g_changes);
    check(g_changes >= 1 && g_changes <= 2, what);
    sprintf(what, "final color %06lX (#C0C0C0)", (unsigned long)g_final);
    check(g_final == RGB(0xC0, 0xC0, 0xC0), what);
    sprintf(what, "menu window layered in %d samples once shown", g_layered);
    check(g_layered == 0, what);
    {
        BOOL sel = FALSE;
        SystemParametersInfoA(SPI_GETSELECTIONFADE, 0, &sel, 0);
        if (!sel) printf("SKIP B..D: the item fade-out is off\n");
        else {
            part_b(h);
            part_c(h, wr);
            if (!dll) part_d(h);
        }
    }
    DestroyWindow(h);
    printf(fails ? "FAILED (%d failures)\n" : "PASSED (0 failures)\n", fails);
    return fails != 0;
}
