/* Harness: the look DLL's own window-move loop (w95box.c fr_move; owner
 * 2026-11-28: the "(None)" pointers during a move too).
 *
 * Drives the setup tool (picker\is3pick.exe, look-only mode: the same
 * frame code as setup's and the uninstaller's windows) from outside, with
 * real input:
 *   M1  keyboard Move (SC_MOVE), Right three times, Enter: the pointer is
 *       Windows 95's four-way arrow (user32's "(None)" resource 109)
 *       until the first key, then Windows 95's arrow (USER.EXE 13:4216:
 *       the first key sends WM_SETCURSOR, HTNOWHERE; owner 2026-12-01), the
 *       window ends 24 px to the right
 *   M2  keyboard Move, Down twice, Escape: the window is back where it was
 *   M3  a drag on the caption by the mouse, +40 / +30 in steps: the pointer
 *       is Windows 95's arrow (resource 100) during the drag, the window
 *       ends 40 / 30 px away (with full-window drag on, it follows during
 *       the drag too)
 *   M4-M6 with "Show window contents while dragging" off for the run
 *       (owner 2026-11-28: Windows 95's outline, fr_outline): a column of
 *       the screen across the window is read for the gray halftone's
 *       alternating pixels (counted as color changes along it)
 *   M4  keyboard Move, Right x3: the outline 24 px right (the column at
 *       +24 alternates), the window not moved yet; Enter: moved 24 px, the
 *       column (now the window's own left edge) plain
 *   M5  caption drag +40 / +30: outline during, window unmoved; let go:
 *       moved 40 / 30
 *   M6  keyboard Move, Right x2, Escape: back, nothing left on screen (the
 *       column at +16 as before the move)
 *   M7  (owner field runs; then "match Windows 95": its outline loop takes
 *       only mouse and key messages, USER.EXE 13:4073) keyboard Move, Right
 *       x2, then a posted Browse... click: it waits in the queue, no dialog
 *       during the move; Enter: moved 16, then the dialog opens (the click
 *       not lost) and the desktop is not locked while it is up (this
 *       harness can lock a window of its own); after it closes a keyboard
 *       Move still works (Right, Enter: +8)
 *   M8  (owner, XP SP0 2026-11-28: Move from the window menu left the
 *       page's bitmap blank until the move ended) a child repaint pending
 *       when an outline Move starts (InvalidateRect, then SC_MOVE posted,
 *       which comes off the queue before WM_PAINT): painted before the
 *       loop, not held until the move ends
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o moveloop.exe moveloop_test.c -lgdi32
 * usage: moveloop <folder with is3pick.exe and IS3.UninstLook\version.dll>
 *        (run on the desktop; moves the mouse) */
#include <windows.h>
#include <stdio.h>
#include <string.h>

static int fails;
static DWORD g_pid;
static HWND g_main;

static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static BOOL CALLBACK top(HWND h, LPARAM l)
{
    DWORD pid;
    (void)l;
    GetWindowThreadProcessId(h, &pid);
    if (pid == g_pid && IsWindowVisible(h)) { g_main = h; return FALSE; }
    return TRUE;
}

static int bits(HCURSOR c, BYTE *b, int n)
{
    ICONINFO ii;
    int r;
    if (!GetIconInfo(c, &ii)) return -1;
    r = GetBitmapBits(ii.hbmMask, n, b);
    if (ii.hbmColor) { r += GetBitmapBits(ii.hbmColor, n - r, b + r); DeleteObject(ii.hbmColor); }
    DeleteObject(ii.hbmMask);
    return r;
}

static int same(HCURSOR a, HCURSOR b)
{
    static BYTE x[65536], y[65536];
    int na = bits(a, x, sizeof x), nb = bits(b, y, sizeof y);
    return na > 0 && na == nb && !memcmp(x, y, na);
}

static HCURSOR shown(void)
{
    CURSORINFO ci;
    memset(&ci, 0, sizeof ci);
    ci.cbSize = sizeof ci;
    GetCursorInfo(&ci);
    return ci.hCursor;
}

/* color changes down the screen column x, rows y0..y1 */
static int changes(int x, int y0, int y1)
{
    HDC dc = GetDCEx(GetDesktopWindow(), NULL, DCX_WINDOW | DCX_CACHE | DCX_LOCKWINDOWUPDATE);
    COLORREF prev = CLR_INVALID, c;
    int y, n = 0;
    for (y = y0; y <= y1; y++) {
        c = GetPixel(dc, x, y);
        if (prev != CLR_INVALID && c != prev) n++;
        prev = c;
    }
    ReleaseDC(GetDesktopWindow(), dc);
    return n;
}

static BOOL g_full_was = TRUE;
static HWND g_dlg;

static BOOL CALLBACK other_dlg(HWND h, LPARAM l)
{
    DWORD pid;
    char cls[16];
    (void)l;
    GetWindowThreadProcessId(h, &pid);
    if (pid == g_pid && h != g_main && IsWindowVisible(h) && GetClassNameA(h, cls, sizeof cls)
        && !strcmp(cls, "#32770")) { g_dlg = h; return FALSE; }
    return TRUE;
}
static void full_drag(BOOL on) { SystemParametersInfoA(SPI_SETDRAGFULLWINDOWS, on, NULL, 0); }

static void key(BYTE vk)
{
    keybd_event(vk, 0, 0, 0);
    Sleep(30);
    keybd_event(vk, 0, KEYEVENTF_KEYUP, 0);
    Sleep(150);
}

int main(int argc, char **argv)
{
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char exe[MAX_PATH + 32], what[160];
    HCURSOR w95_all, w95_arrow, during, after;
    RECT a, b;
    int i, x, y;

    if (argc < 2) { printf("usage: moveloop <folder>\n"); return 2; }
    w95_all = (HCURSOR)LoadImageA(GetModuleHandleA("user32.dll"), MAKEINTRESOURCEA(109), IMAGE_CURSOR, 0, 0,
                                  LR_DEFAULTSIZE);
    w95_arrow = (HCURSOR)LoadImageA(GetModuleHandleA("user32.dll"), MAKEINTRESOURCEA(100), IMAGE_CURSOR, 0, 0,
                                    LR_DEFAULTSIZE);
    wsprintfA(exe, "%s\\is3pick.exe", argv[1]);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(exe, NULL, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        printf("cannot start %s\n", exe);
        return 2;
    }
    g_pid = pi.dwProcessId;
    WaitForInputIdle(pi.hProcess, 5000);
    Sleep(1500);
    EnumWindows(top, 0);
    if (!g_main) { printf("no window\n"); TerminateProcess(pi.hProcess, 0); return 2; }
    SetForegroundWindow(g_main);
    Sleep(300);

    /* M1 */
    GetWindowRect(g_main, &a);
    PostMessageA(g_main, WM_SYSCOMMAND, SC_MOVE, 0);
    Sleep(500);
    during = shown();
    key(VK_RIGHT); key(VK_RIGHT); key(VK_RIGHT);
    Sleep(300);
    after = shown();
    key(VK_RETURN);
    Sleep(300);
    GetWindowRect(g_main, &b);
    check(same(during, w95_all), "M1 keyboard Move: Windows 95's four-way arrow during the move");
    check(same(after, w95_arrow), "M1 after the first arrow key: Windows 95's arrow (USER.EXE 13:4216)");
    wsprintfA(what, "M1 Right x3, Enter: moved %ld / %ld (want 24 / 0)", b.left - a.left, b.top - a.top);
    check(b.left - a.left == 24 && b.top == a.top, what);

    /* M2 */
    GetWindowRect(g_main, &a);
    PostMessageA(g_main, WM_SYSCOMMAND, SC_MOVE, 0);
    Sleep(500);
    key(VK_DOWN); key(VK_DOWN);
    key(VK_ESCAPE);
    Sleep(300);
    GetWindowRect(g_main, &b);
    wsprintfA(what, "M2 Down x2, Escape: back where it was (%ld / %ld)", b.left - a.left, b.top - a.top);
    check(EqualRect(&a, &b), what);

    /* M3 */
    GetWindowRect(g_main, &a);
    x = a.left + 120;
    y = a.top + GetSystemMetrics(SM_CYFRAME) + GetSystemMetrics(SM_CYCAPTION) / 2;
    SetCursorPos(x, y);
    Sleep(200);
    mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
    Sleep(100);
    for (i = 1; i <= 10; i++) { SetCursorPos(x + 4 * i, y + 3 * i); Sleep(40); }
    Sleep(300);
    during = shown();
    mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
    Sleep(400);
    GetWindowRect(g_main, &b);
    check(same(during, w95_arrow), "M3 caption drag: Windows 95's arrow during the drag");
    wsprintfA(what, "M3 drag +40 / +30: moved %ld / %ld", b.left - a.left, b.top - a.top);
    check(b.left - a.left == 40 && b.top - a.top == 30, what);

    /* M4-M6: outline */
    SystemParametersInfoA(SPI_GETDRAGFULLWINDOWS, 0, &g_full_was, 0);
    full_drag(FALSE);
    {
        int pre, dur, aft, y0, y1;
        GetWindowRect(g_main, &a);
        y0 = a.top + 40; y1 = a.bottom - 10;
        pre = changes(a.left + 24, y0, y1);
        PostMessageA(g_main, WM_SYSCOMMAND, SC_MOVE, 0);
        Sleep(500);
        key(VK_RIGHT); key(VK_RIGHT); key(VK_RIGHT);
        Sleep(200);
        dur = changes(a.left + 24, y0, y1);
        GetWindowRect(g_main, &b);
        wsprintfA(what, "M4 outline at +24 during the Move (%d color changes, %d before)", dur, pre);
        check(dur > pre + (y1 - y0) / 4, what);
        check(EqualRect(&a, &b), "M4 the window itself not moved during the Move");
        key(VK_RETURN);
        Sleep(400);
        GetWindowRect(g_main, &b);
        aft = changes(b.left, y0, y1);
        wsprintfA(what, "M4 Enter: moved %ld / %ld (want 24 / 0), left edge plain (%d changes)",
                  b.left - a.left, b.top - a.top, aft);
        check(b.left - a.left == 24 && b.top == a.top && aft <= 4, what);

        GetWindowRect(g_main, &a);
        x = a.left + 120;
        y = a.top + GetSystemMetrics(SM_CYFRAME) + GetSystemMetrics(SM_CYCAPTION) / 2;
        y0 = a.top + 40; y1 = a.bottom - 40;
        pre = changes(a.left + 40, y0 + 30, y1 + 30);
        SetCursorPos(x, y);
        Sleep(200);
        mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
        Sleep(100);
        for (i = 1; i <= 10; i++) { SetCursorPos(x + 4 * i, y + 3 * i); Sleep(40); }
        Sleep(300);
        dur = changes(a.left + 40, y0 + 30, y1 + 30);
        GetWindowRect(g_main, &b);
        wsprintfA(what, "M5 outline at +40 / +30 during the drag (%d changes, %d before)", dur, pre);
        check(dur > pre + (y1 - y0) / 4, what);
        check(EqualRect(&a, &b), "M5 the window itself not moved during the drag");
        mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
        Sleep(400);
        GetWindowRect(g_main, &b);
        wsprintfA(what, "M5 let go: moved %ld / %ld (want 40 / 30)", b.left - a.left, b.top - a.top);
        check(b.left - a.left == 40 && b.top - a.top == 30, what);

        GetWindowRect(g_main, &a);
        y0 = a.top + 40; y1 = a.bottom - 10;
        pre = changes(a.left + 16, y0, y1);
        PostMessageA(g_main, WM_SYSCOMMAND, SC_MOVE, 0);
        Sleep(500);
        key(VK_RIGHT); key(VK_RIGHT);
        Sleep(200);
        dur = changes(a.left + 16, y0, y1);
        key(VK_ESCAPE);
        Sleep(400);
        aft = changes(a.left + 16, y0, y1);
        GetWindowRect(g_main, &b);
        wsprintfA(what, "M6 Escape: back (%ld / %ld), outline gone (%d changes; %d during, %d before)",
                  b.left - a.left, b.top - a.top, aft, dur, pre);
        check(EqualRect(&a, &b) && dur > pre + (y1 - y0) / 4 && aft <= pre + 2, what);
    }
    /* M7 */
    {
        HWND mine = CreateWindowA("STATIC", "", WS_POPUP, 0, 0, 10, 10, NULL, NULL, NULL, NULL);
        BOOL could;
        int t;
        GetWindowRect(g_main, &a);
        PostMessageA(g_main, WM_SYSCOMMAND, SC_MOVE, 0);
        Sleep(500);
        key(VK_RIGHT); key(VK_RIGHT);
        PostMessageA(g_main, WM_COMMAND, MAKEWPARAM(102, BN_CLICKED), (LPARAM)GetDlgItem(g_main, 102));
        Sleep(1000);
        g_dlg = NULL;
        EnumWindows(other_dlg, 0);
        check(g_dlg == NULL, "M7 the posted Browse... click waits during the outline Move (no dialog)");
        key(VK_RETURN);
        for (t = 0; t < 40 && !g_dlg; t++) { Sleep(100); EnumWindows(other_dlg, 0); }
        GetWindowRect(g_main, &b);
        wsprintfA(what, "M7 Enter: moved %ld / %ld (want 16 / 0)", b.left - a.left, b.top - a.top);
        check(b.left - a.left == 16 && b.top == a.top, what);
        check(g_dlg != NULL, "M7 then Browse... opens (the click kept, not lost)");
        could = LockWindowUpdate(mine);
        if (could) LockWindowUpdate(NULL);
        check(could, "M7 the desktop not locked while the dialog is up");
        if (g_dlg) {
            PostMessageA(g_dlg, WM_COMMAND, IDCANCEL, 0);
            for (t = 0; t < 30 && IsWindow(g_dlg) && IsWindowVisible(g_dlg); t++) Sleep(100);
        }
        Sleep(500);
        SetForegroundWindow(g_main);
        Sleep(300);
        GetWindowRect(g_main, &a);
        PostMessageA(g_main, WM_SYSCOMMAND, SC_MOVE, 0);
        Sleep(500);
        key(VK_RIGHT);
        key(VK_RETURN);
        Sleep(400);
        GetWindowRect(g_main, &b);
        wsprintfA(what, "M7 then a keyboard Move still works: moved %ld (want 8)", b.left - a.left);
        check(b.left - a.left == 8 && b.top == a.top, what);
        DestroyWindow(mine);
    }
    /* M8 */
    {
        HWND btn = GetDlgItem(g_main, 1);             /* Start (102, Browse..., went with CHK10's "...") */
        RECT u;
        int pending;
        SetForegroundWindow(g_main);
        Sleep(300);
        InvalidateRect(btn, NULL, TRUE);
        PostMessageA(g_main, WM_SYSCOMMAND, SC_MOVE, 0);
        Sleep(500);
        pending = GetUpdateRect(btn, &u, FALSE);
        key(VK_ESCAPE);
        Sleep(300);
        check(btn != NULL && !pending, "M8 a repaint pending at an outline Move's start is done before the loop");
    }
    full_drag(g_full_was);

    TerminateProcess(pi.hProcess, 0);
    printf("%s (%d failure(s))\n", fails ? "FAILED" : "PASSED", fails);
    return fails ? 1 : 0;
}
