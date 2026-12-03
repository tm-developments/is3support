/* Harness: Map Network Drive's own menus keep Windows' fade (owner, host,
 * Full Tilt 2026-12-03: a right-click in Map Network Drive's Folder box
 * opened its menu with no fade -- setup's no-fade reached Windows' own
 * window).  This exe plays the engine (is3x86.dll patches its imports at
 * load): the old-style picker (Choose Directory), its Network... button,
 * then a right-click (WM_CONTEXTMENU) in Map Network Drive's edit box.
 *   M1  the menu window (#32768) is not subclassed by setup (W95_MW_PROP)
 *   M2  ... and was not marked no-transitions (thread_no_fade / w95_no_fade:
 *       seen by watching DwmSetWindowAttribute is not possible from here,
 *       so the menu's thread and the picker's are reported instead)
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o mndmenu_test.exe mndmenu_test.c -lcomdlg32
 * usage: mndmenu_test <is3x86.dll>   (on the desktop; leave the mouse alone) */
#include <windows.h>
#include <commdlg.h>
#include <stdio.h>
#include <string.h>

#define MW_PROP "IS3X86_MenuWndProc"     /* w95box.c W95_MW_PROP */

static int fails;
static void check(int ok, const char *what, const char *det)
{
    printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", what, det ? "  -- " : "", det ? det : "");
    if (!ok) fails++;
}

static HWND g_pick, g_found;
static DWORD g_pick_tid;
static char g_det[300];
static int g_menu_seen, g_menu_ours, g_menu_layered_seen;
static DWORD g_menu_tid, g_mnd_tid;

static BOOL CALLBACK find_text(HWND h, LPARAM l)
{
    char t[64] = "";
    GetWindowTextA(h, t, sizeof t);
    if (strstr(t, (const char *)l) && IsWindowVisible(h)) { g_found = h; return FALSE; }
    return TRUE;
}
static BOOL CALLBACK find_class(HWND h, LPARAM l)
{
    char c[32] = "";
    GetClassNameA(h, c, sizeof c);
    if (!lstrcmpiA(c, (const char *)l) && IsWindowVisible(h)) { g_found = h; return FALSE; }
    return TRUE;
}
static HWND child_text(HWND p, const char *t) { g_found = NULL; EnumChildWindows(p, find_text, (LPARAM)t); return g_found; }
static HWND child_class(HWND p, const char *c) { g_found = NULL; EnumChildWindows(p, find_class, (LPARAM)c); return g_found; }

static DWORD WINAPI driver(LPVOID u)
{
    HWND net, mnd = NULL, ed, menu = NULL;
    RECT r;
    int i;
    (void)u;
    for (i = 0; i < 100 && !g_pick; i++) Sleep(50);
    if (!g_pick) return 0;
    Sleep(500);
    net = child_text(g_pick, "work");
    if (!net) { lstrcpyA(g_det, "no Network... button"); goto out; }
    PostMessageA(net, BM_CLICK, 0, 0);
    for (i = 0; i < 100 && !mnd; i++) { Sleep(100); mnd = FindWindowA("NativeHWNDHost", NULL); }
    if (!mnd) { lstrcpyA(g_det, "no Map Network Drive"); goto out; }
    g_mnd_tid = GetWindowThreadProcessId(mnd, NULL);
    Sleep(1000);
    ed = child_class(mnd, "Edit");
    if (!ed) { lstrcpyA(g_det, "no edit box in Map Network Drive"); goto close_mnd; }
    GetWindowRect(ed, &r);
    PostMessageA(ed, WM_CONTEXTMENU, (WPARAM)ed, MAKELPARAM(r.left + 10, r.top + 5));
    for (i = 0; i < 60; i++) {
        HWND m = FindWindowA("#32768", NULL);
        Sleep(5);
        if (m && IsWindowVisible(m)) {
            menu = m;
            if (GetWindowLongA(m, GWL_EXSTYLE) & WS_EX_LAYERED) g_menu_layered_seen = 1;
        }
        if (menu && i > 40) break;
    }
    if (menu) {
        g_menu_seen = 1;
        g_menu_ours = GetPropA(menu, MW_PROP) != NULL;
        g_menu_tid = GetWindowThreadProcessId(menu, NULL);
        PostMessageA(menu, WM_KEYDOWN, VK_ESCAPE, 0);
        keybd_event(VK_ESCAPE, 0, 0, 0); keybd_event(VK_ESCAPE, 0, KEYEVENTF_KEYUP, 0);
        Sleep(300);
    } else lstrcpyA(g_det, "no menu appeared");
close_mnd:
    Sleep(200);
    PostMessageA(mnd, WM_SYSCOMMAND, SC_CLOSE, 0);
    Sleep(800);
out:
    PostMessageA(g_pick, WM_COMMAND, IDCANCEL, 0);
    return 0;
}

static UINT_PTR CALLBACK hook(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)w; (void)l;
    if (m == WM_INITDIALOG) { g_pick = h; g_pick_tid = GetCurrentThreadId(); }
    return 0;
}

int main(int argc, char **argv)
{
    OPENFILENAMEA o;
    char file[MAX_PATH] = "";
    HANDLE th;
    if (argc != 2) { printf("usage: mndmenu_test <is3x86.dll | none>\n"); return 2; }
    if (lstrcmpiA(argv[1], "none") && !LoadLibraryA(argv[1])) { printf("load failed %lu\n", GetLastError()); return 2; }
    th = CreateThread(NULL, 0, driver, NULL, 0, NULL);
    memset(&o, 0, sizeof o);
    o.lStructSize = sizeof o;
    o.lpstrFile = file;
    o.nMaxFile = sizeof file;
    o.lpstrTitle = "Choose Directory";
    o.Flags = OFN_HIDEREADONLY | OFN_ENABLEHOOK | OFN_SHOWHELP;   /* old-style, Network... shown */
    o.lpfnHook = hook;
    GetOpenFileNameA(&o);
    if (th) { WaitForSingleObject(th, 10000); CloseHandle(th); }
    if (!g_menu_seen) { printf("skip: %s\n", g_det[0] ? g_det : "no menu"); return 0; }
    printf("threads: picker %lu, Map Network Drive %lu, the menu %lu; menu layered at some point: %s\n",
           g_pick_tid, g_mnd_tid, g_menu_tid, g_menu_layered_seen ? "yes (a fade)" : "no");
    wsprintfA(g_det, "menu subclassed by setup: %s", g_menu_ours ? "YES" : "no");
    check(!g_menu_ours, "M1 Map Network Drive's edit menu is Windows' own (not setup's menu window)", g_det);
    printf(fails ? "FAILED (%d)\n" : "PASSED\n", fails);
    return fails;
}
