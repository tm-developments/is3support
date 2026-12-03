/* Harness: a message box brought up alone brings setup's background with it
 * (owner, 2026-11-19: "make clicking a message box thumbnail always
 * restore/focus with it the setup background").  src32/tbar.c box_active /
 * ba_tick, called from w95box.c mb_proc's WM_ACTIVATE.
 * A main window (class IS3BoxMain, taken as the engine's background), a
 * NULL-owner message box drawn by w95_message_box on a thread of its own
 * (the engine's kind), and a cover window in another process (a copy of
 * this exe, bcover.exe).  The box is activated from yet another process
 * (bhelper.exe, which sends an input first so Windows lets it), as the
 * shell does for a click on the box's thumbnail.
 *  A  background minimized, cover in front: the box activated -> the
 *     background restored, directly under the box, over the cover; the
 *     box keeps the front
 *  B  background up but under the cover: the same, not minimized
 *  C  a monitor-sized background, minimized: restored under the box, and
 *     the taskbar behind it; C2 (RC41) another program then chosen: the
 *     taskbar topmost again, over it (RC40: left out of the topmost band,
 *     owner's RC40 Sandbox R1; FAIL)
 *  D  a box owned by the background: left to Windows (not counted)
 *  E  the other way (RC23): the background disabled under an unowned box,
 *     the cover in front, the background activated (its button, thumbnail
 *     or Alt+Tab) -> the box raised over it and given the front
 *  E2 (RC53, owner's Vista x64 RC52) the disabled background raised
 *     (no activation): the box stays over it at once, not only after
 *     bd_tick (Vista without a compositor drew the gap).  RC52: FAIL.
 *  E3 (RC52g, owner's Vista diagnostic log) the same with the engine's
 *     shape: a hidden window owned by the background (ISINSTALLSCLASS)
 *     owning the page.  The activation raise moves them together and the
 *     background is told to go under the hidden window; the box must be
 *     over the background and the page when the raise returns.  Passes on
 *     RC52f here too: this Windows does not order the raise as Vista did
 *     (judged on Vista).
 *  E4 (RC52i, owner's Windows 7 log: after the thumbnail's Cancel the page
 *     was hidden behind the background) the background moved under its
 *     hidden window WITHOUT its owned windows (SWP_NOOWNERZORDER): the page
 *     stays over it.  RC52i before the fix: FAIL.
 *  R  (RC53, Vista recording) no cloak: background and box minimized, the
 *     background restored -> the box back over it at once.  RC52c: FAIL.
 *     R2 the same without SWP_STATECHANGED (Vista sends none).  RC52d: FAIL.
 *     R4 there, the background's first paint comes before the box is
 *     brought back (Vista recording: dialogs on the wallpaper for 7
 *     frames).  RC52e: FAIL.
 *  F..I  the background enabled under a page it owns (RC24, owner's RC23
 *     Sandbox: "if the last active window within setup is the background
 *     window, switching back or restoring should auto-focus ... that"):
 *     F activated from another process -> the page gets the front; H a
 *     real click on the background keeps the front there; H2 clicked last,
 *     away and back -> the page; I the same from minimized; G a box owned
 *     by the page (Confirm Directory, the page disabled) -> the box.
 *     RC23's tbar.c: F, H2, I, G FAIL (4); RC24: all pass.  Uses the mouse
 *     (H, I, G click the background's lower right).
 *  J  (RC42, owner's RC41 Sandbox 2, X1) the same as A / C for an unowned
 *     dialog that is not a message box (Exit Setup, with its own taskbar
 *     button): J1 background minimized, J2 monitor-sized under the cover
 *     with the taskbar behind it, J3 the cover chosen again: the taskbar
 *     back on top.  RC41's tbar.c: J1 and J2 FAIL (only message boxes).
 *  K  (RC48, owner's RC47 Sandbox D2) the background disabled under an
 *     unowned dialog, another program over part of both: a left (K1) or
 *     right (K2) click on its visible part raises the dialog and gives it
 *     the front; K3 with the dialog in front nothing changes.  RC47's
 *     tbar.c: K2, K3 FAIL.  K1 passes on RC47 too where the foreground
 *     lock timeout is 0 (the owner's host): Windows brings the dialog on a
 *     left click itself there; in the Sandbox (default lock) it did not,
 *     which no host run shows.  Uses the mouse (the background's lower
 *     left).
 *  X  (RC50, owner's XP x64 round X3b) XP's shape: the background disabled
 *     under an unowned dialog with its page up; the PAGE given the front
 *     (XP never activates a disabled window; the main window only gets
 *     WM_ACTIVATEAPP): X1 the dialog takes the front; X2 the dialog itself
 *     chosen: nothing done.  RC49's tbar.c: X1 FAIL.  X3 (RC51, owner:
 *     "briefly flickers upon refocusing"): meanwhile the framed page's
 *     activation and rise are held (RC50: X3 FAIL).  X4 (RC52z11, owner's
 *     XP x64 XA4: Exit Setup flashed behind on some taskbar clicks; DIAG
 *     log: XP raised the page over the box and it painted there before the
 *     box was lifted back) the engine's shape (page owned through a hidden
 *     window), the page given the front: at no moment of the raise is the
 *     page over the box (counted in its own procedure), and the background
 *     stays under the page.  RC52z10: X4 FAIL.
 *  M  (RC52z16, owner's Sandbox FD3) Win+Shift+M's shape: a monitor-sized
 *     background restored without activation while the desktop has the
 *     front -> the page gets the front, the taskbar behind the background.
 *     RC52z15's tbar.c: 3 FAIL.
 * Mode "off": the watcher is not started (no callback = HEAD); A..C, E FAIL.
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I../src32 -o boxup.exe
 *     boxup_test.c ../src32/tbar.c ../src32/w95box.c -lgdi32
 * usage: boxup [off]   (desktop, Windows 7 or later; leave the mouse alone) */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tbar.h"
#include "w95box.h"

static int fails;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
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

static char g_helper[MAX_PATH];

static void helper(const char *args)
{
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char cmd[MAX_PATH + 64];
    MSG m;
    wsprintfA(cmd, "\"%s\" do %s", g_helper, args);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return;
    while (MsgWaitForMultipleObjects(1, &pi.hProcess, FALSE, 10000, QS_ALLINPUT) == WAIT_OBJECT_0 + 1)
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
}

/* the helper: the front for a window, as the shell gives it on a click */
static int do_main(char **argv)
{
    HWND c = (HWND)(ULONG_PTR)strtoul(argv[3], NULL, 10);
    INPUT in;
    memset(&in, 0, sizeof in);
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_MOVE;
    SendInput(1, &in, sizeof in);
    if (IsIconic(c)) ShowWindow(c, SW_RESTORE);
    if (!SetForegroundWindow(c) || GetForegroundWindow() != c) {
        /* attached input only as a fallback: attached, the box's thread
         * got no WM_ACTIVATE (a shared active window), unlike a click */
        HWND fg = GetForegroundWindow();
        DWORD ft = fg ? GetWindowThreadProcessId(fg, NULL) : 0, me = GetCurrentThreadId();
        if (ft) AttachThreadInput(me, ft, TRUE);
        SetForegroundWindow(c);
        BringWindowToTop(c);
        if (ft) AttachThreadInput(me, ft, FALSE);
    }
    return 0;
}

static HWND g_ui_main;
static volatile LONG g_watch_paint, g_plain_at_paint = -1;   /* R4 */

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_CLOSE) return 0;
    if (m == WM_PAINT && h == g_ui_main && InterlockedExchange(&g_watch_paint, 0))
        g_plain_at_paint = tbar_test_probe()->ub_plain;     /* boxes back before this paint? */
    return DefWindowProcA(h, m, w, l);
}

static HWND make(const char *cls, const char *title)
{
    WNDCLASSA wc;
    HWND h;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = cls;
    RegisterClassA(&wc);
    h = CreateWindowA(cls, title, WS_OVERLAPPEDWINDOW, 100, 100, 520, 380, NULL, NULL, wc.hInstance, NULL);
    ShowWindow(h, SW_SHOWNORMAL);
    return h;
}

static int cover_main(void)
{
    HWND h = make("IS3BoxCover", "IS3 BoxUp Cover");
    SetWindowPos(h, NULL, 40, 40, 900, 600, SWP_NOZORDER);
    SetForegroundWindow(h);
    pump(120000);
    return 0;
}

/* The UI thread: the main window and its boxes on one thread, as in the
 * engine (its background and its NULL-owner boxes).  A box is asked for
 * by a thread message and runs its modal loop there. */
#define UI_BOX (WM_APP + 1)
#define UI_PAGE (WM_APP + 2)            /* a modeless page owned by the main window */
#define UI_PAGEBOX (WM_APP + 3)         /* a box owned by the page (Confirm Directory) */
#define UI_FREEDLG (WM_APP + 4)         /* an unowned dialog, not a box (Exit Setup) */
#define UI_HIDPAGE (WM_APP + 5)         /* E3: hidden owned window + a page owned by it */
static DWORD g_ui_tid;
static HWND g_ui_page, g_ui_free, g_ui_hid, g_ui_hpage;
static HANDLE g_ui_ready;

static int above(HWND a, HWND b);
static HWND g_x4_box;                   /* X4: the box the page must stay under */
static volatile LONG g_x4_over;         /* X4: times the page was over it */

static volatile LONG g_page_ncact;    /* M: WM_NCACTIVATE TRUE seen by a page */

static INT_PTR CALLBACK page_dlg(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)w; (void)l;
    if (m == WM_NCACTIVATE && w) InterlockedIncrement(&g_page_ncact);
    if (g_x4_box && h == g_ui_hpage && (m == WM_WINDOWPOSCHANGED || m == WM_ERASEBKGND || m == WM_NCPAINT ||
                     m == WM_PAINT || m == WM_NCACTIVATE) && above(h, g_x4_box))
    {
        if (!g_x4_over && getenv("BU_TRACE")) {
            HWND w;
            printf("X4 first over: msg 0x%04X, top down:", m);
            for (w = GetTopWindow(NULL); w; w = GetWindow(w, GW_HWNDNEXT)) {
                char t[40];
                if (!IsWindowVisible(w) && w != g_ui_hid) continue;
                GetWindowTextA(w, t, sizeof t);
                printf(" [%s%s]", t, IsWindowVisible(w) ? "" : " hidden");
                if (w == g_ui_main) break;
            }
            printf("\n");
        }
        InterlockedIncrement(&g_x4_over);
    }
    return m == WM_INITDIALOG;
}

static HWND make_dlg(HWND owner, const WCHAR *title)
{
    struct { DLGTEMPLATE t; WORD menu, cls; WCHAR title[16]; } tpl;
    HWND p;
    memset(&tpl, 0, sizeof tpl);
    tpl.t.style = WS_POPUP | WS_CAPTION | DS_MODALFRAME;
    tpl.t.cx = 120; tpl.t.cy = 60;
    lstrcpyW(tpl.title, title);
    p = CreateDialogIndirectParamA(GetModuleHandleA(NULL), &tpl.t, owner, page_dlg, 0);
    if (p) {
        SetWindowPos(p, NULL, 140, 150, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        ShowWindow(p, SW_SHOW);
    }
    return p;
}

static HWND make_page(HWND owner) { return make_dlg(owner, L"IS3 BoxUp Page"); }

static HWND make(const char *cls, const char *title);
static DWORD WINAPI ui_thread(LPVOID p)
{
    MSG m;
    (void)p;
    g_ui_main = make("IS3BoxMain", "IS3 BoxUp Main");
    w95_frame_hook(g_ui_main);
    PeekMessageA(&m, NULL, 0, 0, PM_NOREMOVE);
    SetEvent(g_ui_ready);
    while (GetMessageA(&m, NULL, 0, 0) > 0) {
        if (!m.hwnd && m.message == UI_BOX) {
            w95_message_box(MessageBoxA, m.wParam ? g_ui_main : NULL, "Insert the next disk.",
                            (const char *)m.lParam, MB_OKCANCEL | MB_ICONQUESTION);
            continue;
        }
        if (!m.hwnd && m.message == UI_PAGE) {
            if (m.wParam) g_ui_page = make_page(g_ui_main);
            else if (g_ui_page) { DestroyWindow(g_ui_page); g_ui_page = NULL; }
            continue;
        }
        if (!m.hwnd && m.message == UI_FREEDLG) {
            if (m.wParam) g_ui_free = make_dlg(NULL, L"IS3 BoxUp Exit");
            else if (g_ui_free) { DestroyWindow(g_ui_free); g_ui_free = NULL; }
            continue;
        }
        if (!m.hwnd && m.message == UI_HIDPAGE) {
            if (m.wParam) {
                g_ui_hid = CreateWindowA("STATIC", "IS3 BoxUp hidden", WS_POPUP, 0, 0, 10, 10,
                                         g_ui_main, NULL, GetModuleHandleA(NULL), NULL);
                g_ui_hpage = make_dlg(g_ui_hid, L"IS3 BoxUp Page");
            } else {
                if (g_ui_hpage) DestroyWindow(g_ui_hpage);
                if (g_ui_hid) DestroyWindow(g_ui_hid);
                g_ui_hpage = g_ui_hid = NULL;
            }
            continue;
        }
        if (!m.hwnd && m.message == UI_PAGEBOX) {
            w95_message_box(MessageBoxA, g_ui_page, "The directory does not exist. Create it?",
                            (const char *)m.lParam, MB_YESNO | MB_ICONQUESTION);
            continue;
        }
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    return 0;
}

static HWND open_box(HWND owner, const char *caption, HANDLE *th)
{
    HWND b = NULL;
    int i;
    *th = NULL;
    PostThreadMessageA(g_ui_tid, UI_BOX, owner != NULL, (LPARAM)caption);
    for (i = 0; i < 50 && !(b = FindWindowA("#32770", caption)); i++) pump(100);
    pump(400);
    return b;
}

static void close_box(HWND b, HANDLE th)
{
    int i;
    (void)th;
    PostMessageA(b, WM_COMMAND, IDCANCEL, 0);
    for (i = 0; i < 30 && IsWindow(b); i++) pump(100);
    pump(300);
}

static int above(HWND a, HWND b)
{
    HWND w;
    for (w = GetTopWindow(NULL); w; w = GetWindow(w, GW_HWNDNEXT)) {
        if (w == a) return 1;
        if (w == b) return 0;
    }
    return 0;
}

/* the first visible window under the box is the main window */
static int right_under(HWND box, HWND mainw)
{
    HWND w;
    for (w = GetWindow(box, GW_HWNDNEXT); w; w = GetWindow(w, GW_HWNDNEXT))
        if (IsWindowVisible(w)) return w == mainw;
    return 0;
}

static void front(HWND h)
{
    char a[32];
    wsprintfA(a, "front %lu", (unsigned long)(ULONG_PTR)h);
    helper(a);
    pump(500);
}

int main(int argc, char **argv)
{
    int off = 0, i, ups;
    const tbar_probe *pr = tbar_test_probe();
    char self[MAX_PATH], cmd[MAX_PATH + 16], *slash;
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    HWND mainw, cover = NULL, box;
    HANDLE th;

    if (argc > 1 && !strcmp(argv[1], "cover")) return cover_main();
    if (argc > 3 && !strcmp(argv[1], "do")) return do_main(argv);
    for (i = 1; i < argc; i++) if (!strcmp(argv[i], "off")) off = 1;

    tbar_test_class("IS3BoxMain");
    g_ui_ready = CreateEventA(NULL, TRUE, FALSE, NULL);
    CloseHandle(CreateThread(NULL, 0, ui_thread, NULL, 0, &g_ui_tid));
    WaitForSingleObject(g_ui_ready, 5000);
    mainw = g_ui_main;
    if (!off) tbar_init(NULL);
    pump(1500);

    GetModuleFileNameA(NULL, self, sizeof self);
    lstrcpyA(g_helper, self);
    slash = strrchr(g_helper, '\\');
    lstrcpyA(slash ? slash + 1 : g_helper, "bhelper.exe");
    CopyFileA(self, g_helper, FALSE);
    lstrcpyA(cmd, self);
    slash = strrchr(cmd, '\\');
    lstrcpyA(slash ? slash + 1 : cmd, "bcover.exe");
    CopyFileA(self, cmd, FALSE);
    lstrcpyA(self, cmd);
    wsprintfA(cmd, "\"%s\" cover", self);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        printf("FAIL cannot start the cover\n");
        return 1;
    }
    for (i = 0; i < 50 && !(cover = FindWindowA("IS3BoxCover", NULL)); i++) pump(100);
    pump(600);
    if (!cover) { printf("FAIL no cover\n"); fails++; goto out; }
    if (!off && !pr->taskbar) { printf("skip: no ITaskbarList3\n"); goto out; }

    /* A */
    box = open_box(NULL, "IS3 BoxUp A", &th);
    if (!box) { printf("FAIL no box\n"); fails++; goto out; }
    front(cover);
    ShowWindow(mainw, SW_MINIMIZE);                     /* not active: nothing moves */
    pump(500);
    check(IsIconic(mainw) && GetForegroundWindow() == cover, "A setup: background minimized, cover in front");
    ups = pr->ba_ups;
    front(box);
    pump(500);
    check(!IsIconic(mainw), "A minimized background restored by the box's activation");
    check(right_under(box, mainw), "A ... directly under the box");
    check(above(mainw, cover), "A ... over the other program");
    check(GetForegroundWindow() == box, "A ... the box keeps the front");
    check(off || pr->ba_ups == ups + 1, "A ... counted once");

    /* B */
    front(cover);
    check(above(cover, mainw), "B setup: the cover over the background");
    front(box);
    pump(500);
    check(right_under(box, mainw) && above(mainw, cover), "B background under the cover comes up under the box");
    check(GetForegroundWindow() == box, "B ... the box keeps the front");
    close_box(box, th);

    /* C */
    {
        HMONITOR mon = MonitorFromWindow(mainw, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi;
        HWND tray = FindWindowA("Shell_TrayWnd", NULL);
        mi.cbSize = sizeof mi;
        GetMonitorInfoA(mon, &mi);
        SetWindowLongA(mainw, GWL_STYLE, WS_POPUP | WS_VISIBLE | WS_MINIMIZEBOX | WS_SYSMENU);
        SetWindowPos(mainw, NULL, mi.rcMonitor.left, mi.rcMonitor.top,
                     mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
                     SWP_NOZORDER | SWP_FRAMECHANGED);
        pump(300);
        box = open_box(NULL, "IS3 BoxUp C", &th);
        front(cover);
        ShowWindow(mainw, SW_MINIMIZE);
        pump(500);
        check(IsIconic(mainw) && GetForegroundWindow() == cover, "C setup: background minimized, cover in front");
        front(box);
        pump(700);
        check(!IsIconic(mainw) && right_under(box, mainw), "C monitor-sized background restored under the box");
        check(!tray || !above(tray, mainw), "C ... the taskbar behind it");
        check(GetForegroundWindow() == box, "C ... the box keeps the front");
        /* C2 (owner, RC40 Sandbox 1, R1: "Taskbar does not reappear when
         * switching back from ownerless box to other window (i.e.
         * Notepad)"): the drop by z-order took the taskbar out of the
         * topmost band, and the shell, which never saw a full-screen
         * window in front, did not put it back. */
        front(cover);
        pump(400);
        check(!tray || ((GetWindowLongA(tray, GWL_EXSTYLE) & WS_EX_TOPMOST) && above(tray, cover)),
              "C2 another program chosen: the taskbar topmost again, over it");
        close_box(box, th);
        SetWindowLongA(mainw, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        SetWindowPos(mainw, NULL, 100, 100, 520, 380, SWP_NOZORDER | SWP_FRAMECHANGED);
        pump(300);
    }

    /* E */
    {
        int bd = pr->bd_boxes;
        box = open_box(NULL, "IS3 BoxUp E", &th);
        EnableWindow(mainw, FALSE);                     /* as the engine does */
        front(cover);
        check(above(cover, box) && above(cover, mainw), "E setup: the cover over the box and the background");
        front(mainw);
        pump(500);
        check(GetForegroundWindow() == box, "E disabled background activated: the box gets the front");
        check(above(box, mainw) && above(box, cover), "E ... the box over the background and the cover");
        check(off || pr->bd_boxes == bd + 1, "E ... counted once");
        /* E2 (RC52 Vista x64, owner 2026-11-23: "Exit Setup vanishes behind
         * the background for a moment and comes back", every time, on a
         * click of the background's taskbar button): with no compositor the
         * raise itself is drawn, so the box must never be under the
         * disabled background, not even until bd_tick runs.  The raise as
         * the shell's activation does it, checked as soon as it returns. */
        front(cover);
        pump(300);
        SetWindowPos(mainw, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        if (getenv("BU_TRACE"))
            printf("E2 trace: bd_under %d enabled %d box %p main %p top %p\n", off ? -1 : pr->bd_under,
                   IsWindowEnabled(mainw), (void *)box, (void *)mainw, (void *)GetTopWindow(NULL));
        check(above(box, mainw), "E2 disabled background raised: the box over it at once");
        pump(300);
        check(above(box, mainw), "E2 ... and after");
        front(box);                         /* E's end state for F..I: the box last active */
        pump(300);
        EnableWindow(mainw, TRUE);
        close_box(box, th);
    }

    /* E3: the engine's shape (see the header); the page made before the
     * box, whose modal loop then runs the UI thread */
    PostThreadMessageA(g_ui_tid, UI_HIDPAGE, 1, 0);
    pump(400);
    {
        int bu = pr->bd_under;
        box = open_box(NULL, "IS3 BoxUp E3", &th);
        EnableWindow(mainw, FALSE);
        front(box);
        pump(300);
        front(cover);
        pump(300);
        check(g_ui_hpage && above(cover, box) && above(cover, g_ui_hpage) && above(cover, mainw),
              "E3 setup: page owned through a hidden window, all under the cover");
        SetForegroundWindow(mainw);         /* the shell's activation raise */
        if (getenv("BU_TRACE"))
            printf("E3 trace: bd_under %d -> %d\n", off ? -1 : bu, off ? -1 : pr->bd_under);
        check(above(box, mainw) && above(box, g_ui_hpage),
              "E3 raised with its owned windows: the box over the background and the page at once");
        pump(400);
        check(above(box, mainw) && above(box, g_ui_hpage), "E3 ... and after");
        /* E4 (RC52i, owner's Windows 7 diagnostic log 2026-11-24: after the
         * thumbnail's Cancel the page was hidden behind the background,
         * only Exit Setup showing): a move of the background under its own
         * hidden window WITHOUT its owned windows (SWP_NOOWNERZORDER, flags
         * 0x0213 in the log) was taken for the activation raise, and the
         * background went right under the box, over the page. */
        front(box);
        pump(300);
        {
            int bu4 = off ? 0 : pr->bd_under;
            SetWindowPos(mainw, g_ui_hid, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
            pump(300);
            if (getenv("BU_TRACE"))
                printf("E4 trace: bd_under %d -> %d\n", off ? -1 : bu4, off ? -1 : pr->bd_under);
            check(above(g_ui_hpage, mainw) && above(box, mainw),
                  "E4 background moved without its owned windows: the page stays over it");
        }
        front(box);
        pump(300);
        EnableWindow(mainw, TRUE);
        close_box(box, th);
    }
    PostThreadMessageA(g_ui_tid, UI_HIDPAGE, 0, 0);
    pump(300);

    /* R (RC53, owner's Vista x64 recording, frame 531): with no cloak
     * (Vista / 7 without Aero, XP; here by tbar_test_no_cloak), the
     * disabled background and its unowned box minimized as Show Desktop
     * does, then the background restored: the box must come back over it
     * at once, not a beat later.  RC52c: FAIL (box left minimized). */
    {
        int up = pr->ub_plain;
        tbar_test_no_cloak(1);
        box = open_box(NULL, "IS3 BoxUp R", &th);
        EnableWindow(mainw, FALSE);
        ShowWindowAsync(box, SW_MINIMIZE);
        ShowWindow(mainw, SW_MINIMIZE);
        pump(500);
        check(IsIconic(mainw) && IsIconic(box), "R setup: background and box minimized");
        ShowWindow(mainw, SW_RESTORE);
        pump(150);
        check(!IsIconic(box), "R background restored with no cloak: the box back too");
        check(above(box, mainw), "R ... over the background");
        check(off || pr->ub_plain > up, "R ... counted");
        /* R2 (RC53, owner's Vista recording -0630, frames 478 / 658: RC52d's
         * fix never ran there): the same with no SWP_STATECHANGED in the
         * restore's WINDOWPOS, as Vista sends it.  RC52d: FAIL. */
        up = pr->ub_plain;
        tbar_test_no_statechanged(1);
        ShowWindowAsync(box, SW_MINIMIZE);
        ShowWindow(mainw, SW_MINIMIZE);
        pump(500);
        check(IsIconic(mainw) && IsIconic(box), "R2 setup: background and box minimized again");
        /* R4 (RC53, owner's Vista recording -0705, frames 197-203: the
         * dialogs back on the wallpaper, the background painted up to 7
         * frames later): the background's first paint after the restore
         * comes before the boxes are brought back.  RC52e: FAIL. */
        g_plain_at_paint = -1;
        InterlockedExchange(&g_watch_paint, 1);
        ShowWindow(mainw, SW_RESTORE);
        pump(150);
        check(g_plain_at_paint == up, "R4 the background painted before the box came back");
        check(!IsIconic(box), "R2 restored, no STATECHANGED flag (Vista): the box back too");
        check(above(box, mainw), "R2 ... over the background");
        check(off || pr->ub_plain > up, "R2 ... counted");
        tbar_test_no_statechanged(0);
        tbar_test_no_cloak(0);
        front(box);                         /* E's end state for F..I */
        pump(300);
        EnableWindow(mainw, TRUE);
        close_box(box, th);
    }

    /* F..I: the enabled background activated other than by a click on it
     * (owner, RC23 Sandbox: the page or its box must take the front, as
     * the last-clicked background kept it) */
    {
        HWND page = NULL, pbox = NULL;
        int bf = pr->bf_dialogs;
        RECT mr;
        POINT pt;
        INPUT in[2];
        PostThreadMessageA(g_ui_tid, UI_PAGE, 1, 0);
        for (i = 0; i < 30 && !(page = FindWindowA("#32770", "IS3 BoxUp Page")); i++) pump(100);
        pump(400);
        if (!page) { printf("FAIL no page\n"); fails++; goto out; }

        /* F: the page up, the background active (clicked), cover in front;
         * then the background's button / thumbnail / Alt+Tab */
        front(cover);
        front(mainw);
        check(GetForegroundWindow() == page, "F enabled background activated: the page gets the front");
        check(off || pr->bf_dialogs > bf, "F ... counted");

        /* H: a click on the background itself keeps it */
        front(page);
        GetWindowRect(mainw, &mr);
        pt.x = mr.right - 60; pt.y = mr.bottom - 40;
        SetCursorPos(pt.x, pt.y);
        memset(in, 0, sizeof in);
        in[0].type = in[1].type = INPUT_MOUSE;
        in[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        in[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
        SendInput(2, in, sizeof in[0]);
        pump(600);
        check(GetForegroundWindow() == mainw, "H a click on the background: it keeps the front");

        /* H2: clicked last, then away and back */
        front(cover);
        front(mainw);
        check(GetForegroundWindow() == page, "H2 clicked last, switched away and back: the page gets it");

        /* I: from minimized, the background clicked last */
        SetCursorPos(pt.x, pt.y);
        SendInput(2, in, sizeof in[0]);
        pump(400);
        ShowWindow(mainw, SW_MINIMIZE);
        pump(500);
        front(mainw);                                   /* the helper restores, then the front */
        pump(300);
        check(!IsIconic(mainw) && GetForegroundWindow() == page, "I restored from minimized: the page gets it");

        /* G: a box owned by the page (Confirm Directory), the page disabled */
        PostThreadMessageA(g_ui_tid, UI_PAGEBOX, 0, (LPARAM)"IS3 BoxUp G");
        for (i = 0; i < 30 && !(pbox = FindWindowA("#32770", "IS3 BoxUp G")); i++) pump(100);
        pump(400);
        if (!pbox) { printf("FAIL no page box\n"); fails++; }
        else {
            SetCursorPos(pt.x, pt.y);
            SendInput(2, in, sizeof in[0]);             /* the background clicked (no Ding) */
            pump(400);
            check(GetForegroundWindow() == mainw, "G setup: the background clicked over its page's box");
            front(cover);
            front(mainw);
            check(GetForegroundWindow() == pbox, "G ... switched back: the page's box gets the front");
            PostMessageA(pbox, WM_COMMAND, IDNO, 0);
            for (i = 0; i < 30 && IsWindow(pbox); i++) pump(100);
        }

        /* M (RC52z16, owner's Sandbox FD3: Win+M, then Win+Shift+M: the
         * taskbar stayed over the background; RC52z15 DIAG log: the
         * desktop kept the front through the restore): a monitor-sized
         * background, the page in front, the desktop given the front, the
         * background minimized and restored without activation (as
         * Windows 11's "undo minimize all" does) -> the page gets the
         * front and the taskbar goes behind the background. */
        {
            HWND desk = FindWindowA("Progman", NULL), tray = FindWindowA("Shell_TrayWnd", NULL);
            HMONITOR mon = MonitorFromWindow(mainw, MONITOR_DEFAULTTONEAREST);
            MONITORINFO mi;
            int rd = pr->rest_desk;
            mi.cbSize = sizeof mi;
            GetMonitorInfoA(mon, &mi);
            SetWindowLongA(mainw, GWL_STYLE, WS_POPUP | WS_VISIBLE | WS_MINIMIZEBOX | WS_SYSMENU);
            SetWindowPos(mainw, NULL, mi.rcMonitor.left, mi.rcMonitor.top,
                         mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
                         SWP_NOZORDER | SWP_FRAMECHANGED);
            pump(300);
            front(page);
            if (!desk) printf("skip M: no Progman\n");
            else {
                front(desk);
                check(GetForegroundWindow() == desk, "M setup: the desktop in front (Win+M)");
                ShowWindow(mainw, SW_SHOWMINNOACTIVE);
                pump(500);
                check(IsIconic(mainw) && GetForegroundWindow() == desk, "M setup: background minimized, desktop in front");
                g_page_ncact = 0;
                ShowWindow(mainw, SW_SHOWNOACTIVATE);       /* Win+Shift+M */
                pump(1200);
                check(!IsIconic(mainw) && GetForegroundWindow() == page,
                      "M restored with the desktop in front: the page gets the front");
                check(g_page_ncact > 0, "M ... drawn active (WM_NCACTIVATE TRUE: caption navy)");
                check(!tray || !above(tray, mainw), "M ... the taskbar behind the background");
                check(off || pr->rest_desk > rd, "M ... counted");
            }
            SetWindowLongA(mainw, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
            SetWindowPos(mainw, NULL, 100, 100, 520, 380, SWP_NOZORDER | SWP_FRAMECHANGED);
            pump(300);
        }
        PostThreadMessageA(g_ui_tid, UI_PAGE, 0, 0);
        pump(300);
    }

    /* J: an unowned dialog that is not a message box (Exit Setup) */
    {
        HWND dlg = NULL, tray = FindWindowA("Shell_TrayWnd", NULL);
        HMONITOR mon = MonitorFromWindow(mainw, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi;
        PostThreadMessageA(g_ui_tid, UI_FREEDLG, 1, 0);
        for (i = 0; i < 30 && !(dlg = FindWindowA("#32770", "IS3 BoxUp Exit")); i++) pump(100);
        pump(800);                                      /* the watcher subclasses it */
        if (!dlg) { printf("FAIL no unowned dialog\n"); fails++; goto out; }
        front(cover);
        ShowWindow(mainw, SW_MINIMIZE);
        pump(500);
        check(IsIconic(mainw) && GetForegroundWindow() == cover, "J1 setup: background minimized, cover in front");
        ups = pr->ba_ups;
        front(dlg);
        pump(500);
        check(!IsIconic(mainw) && right_under(dlg, mainw) && above(mainw, cover),
              "J1 unowned dialog activated: the background restored right under it, over the cover");
        check(GetForegroundWindow() == dlg, "J1 ... the dialog keeps the front");
        check(off || pr->ba_ups > ups, "J1 ... counted");

        mi.cbSize = sizeof mi;
        GetMonitorInfoA(mon, &mi);
        SetWindowLongA(mainw, GWL_STYLE, WS_POPUP | WS_VISIBLE | WS_MINIMIZEBOX | WS_SYSMENU);
        SetWindowPos(mainw, NULL, mi.rcMonitor.left, mi.rcMonitor.top,
                     mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
                     SWP_NOZORDER | SWP_FRAMECHANGED);
        pump(300);
        front(cover);
        check(above(cover, mainw), "J2 setup: the cover over the monitor-sized background");
        front(dlg);
        pump(700);
        check(right_under(dlg, mainw) && above(mainw, cover),
              "J2 the dialog activated: the monitor-sized background right under it");
        check(!tray || !above(tray, mainw), "J2 ... the taskbar behind it");
        check(GetForegroundWindow() == dlg, "J2 ... the dialog keeps the front");
        front(cover);
        pump(400);
        check(!tray || ((GetWindowLongA(tray, GWL_EXSTYLE) & WS_EX_TOPMOST) && above(tray, cover)),
              "J3 the cover chosen again: the taskbar topmost, over it");
        PostThreadMessageA(g_ui_tid, UI_FREEDLG, 0, 0);
        pump(300);
        SetWindowLongA(mainw, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        SetWindowPos(mainw, NULL, 100, 100, 520, 380, SWP_NOZORDER | SWP_FRAMECHANGED);
        pump(300);
    }

    /* K (RC48, owner's RC47 Sandbox D2, Z7): the background disabled under
     * an unowned dialog (Exit Setup), another program over part of both;
     * a click on the background's visible part, left (K1) or right (K2),
     * raises the dialog and gives it the front; with the dialog already in
     * front a click changes nothing (K3: Windows' Ding) */
    {
        HWND dlg = NULL;
        RECT mr, dr;
        POINT pt;
        INPUT in[2];
        int bc = pr->bc_boxes;
        PostThreadMessageA(g_ui_tid, UI_FREEDLG, 1, 0);
        for (i = 0; i < 30 && !(dlg = FindWindowA("#32770", "IS3 BoxUp Exit")); i++) pump(100);
        pump(800);
        if (!dlg) { printf("FAIL no unowned dialog (K)\n"); fails++; goto out; }
        EnableWindow(mainw, FALSE);                     /* as the engine does */
        GetWindowRect(mainw, &mr);
        GetWindowRect(dlg, &dr);
        /* the cover over the right part: the dialog half under it, the
         * background's left strip in view */
        SetWindowPos(cover, NULL, dr.left + (dr.right - dr.left) / 2, mr.top - 20, 700, 600,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        front(cover);
        pt.x = mr.left + 12; pt.y = mr.bottom - 30;
        check(above(cover, dlg) && above(cover, mainw) && WindowFromPoint(pt) == mainw,
              "K setup: the cover over part of the dialog and the background, its left strip in view");
        memset(in, 0, sizeof in);
        in[0].type = in[1].type = INPUT_MOUSE;
        in[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        in[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
        SetCursorPos(pt.x, pt.y);
        SendInput(2, in, sizeof in[0]);
        pump(600);
        check(GetForegroundWindow() == dlg && above(dlg, cover),
              "K1 left click on the disabled background: the dialog raised, in front");
        check(above(mainw, cover), "K1 ... the background up under it");
        /* where the foreground lock is 0 (this host) Windows itself gives
         * the dialog the front on a left click, before WM_SETCURSOR: then
         * click_box finds it in front and does nothing */
        check(off || pr->bc_boxes <= bc + 1, "K1 ... counted at most once");
        front(cover);
        check(above(cover, dlg), "K2 setup: the cover in front again");
        in[0].mi.dwFlags = MOUSEEVENTF_RIGHTDOWN;
        in[1].mi.dwFlags = MOUSEEVENTF_RIGHTUP;
        SetCursorPos(pt.x, pt.y);
        SendInput(2, in, sizeof in[0]);
        pump(600);
        check(GetForegroundWindow() == dlg && above(dlg, cover),
              "K2 right click on the disabled background: the dialog raised, in front");
        bc = pr->bc_boxes;
        SetCursorPos(pt.x, pt.y);
        in[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        in[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
        SendInput(2, in, sizeof in[0]);
        pump(500);
        check(GetForegroundWindow() == dlg && pr->bc_boxes == bc,
              "K3 the dialog already in front: a click changes nothing");
        EnableWindow(mainw, TRUE);
        PostThreadMessageA(g_ui_tid, UI_FREEDLG, 0, 0);
        pump(300);
        SetWindowPos(cover, NULL, 40, 40, 900, 600, SWP_NOZORDER | SWP_NOACTIVATE);
        pump(300);
    }

    /* X (RC50, owner's XP x64 round X3b, 2026-11-22): XP's shape.  The
     * background disabled under an unowned dialog (Exit Setup) with its
     * page up; XP never activates the disabled background (its taskbar
     * button or a click on it gives the front to the page) and sends it
     * only WM_ACTIVATEAPP.  Here the page is given the front from another
     * process: the dialog must take it.  RC49's tbar.c: X1 FAIL. */
    {
        HWND page = NULL, freed = NULL;
        int bd = pr->bd_boxes;
        PostThreadMessageA(g_ui_tid, UI_PAGE, 1, 0);
        for (i = 0; i < 30 && !(page = FindWindowA("#32770", "IS3 BoxUp Page")); i++) pump(100);
        PostThreadMessageA(g_ui_tid, UI_FREEDLG, 1, 0);
        for (i = 0; i < 30 && !(freed = FindWindowA("#32770", "IS3 BoxUp Exit")); i++) pump(100);
        pump(300);
        if (!page || !freed) { printf("FAIL X: no page or dialog\n"); fails++; }
        else {
            int held = pr->bd_held;
            w95_frame_hook(page);                          /* the page framed, as the engine's */
            EnableWindow(mainw, FALSE);
            front(cover);
            pump(300);
            front(page);                                   /* as XP's taskbar does */
            pump(600);
            check(GetForegroundWindow() == freed,
                  "X1 the page given the front with the background disabled: the dialog takes it");
            check(off || pr->bd_boxes > bd, "X1 ... counted");
            check(off || pr->bd_held > held,
                  "X3 (RC51) the page's navy caption / rise held during the hand-over");
            front(freed);
            bd = pr->bd_boxes;
            front(cover);
            front(freed);                                  /* the dialog itself chosen */
            pump(600);
            check(GetForegroundWindow() == freed && (off || pr->bd_boxes == bd),
                  "X2 the dialog itself chosen: it keeps the front, nothing done");
            EnableWindow(mainw, TRUE);
        }
        PostThreadMessageA(g_ui_tid, UI_FREEDLG, 0, 0);
        PostThreadMessageA(g_ui_tid, UI_PAGE, 0, 0);
        pump(400);
    }

    /* X4 (RC52z11, owner's XP x64 XA4 DIAG log): the page's own rise kept
     * under the box from its first move, not lifted back after */
    PostThreadMessageA(g_ui_tid, UI_HIDPAGE, 1, 0);
    pump(400);
    {
        HWND freed = NULL;
        int n;
        PostThreadMessageA(g_ui_tid, UI_FREEDLG, 1, 0);
        for (i = 0; i < 30 && !(freed = FindWindowA("#32770", "IS3 BoxUp Exit")); i++) pump(100);
        pump(300);
        if (!g_ui_hpage || !freed) { printf("FAIL X4: no page or dialog\n"); fails++; }
        else {
            int over_total = 0, runs = 5, kept = pr->bd_kept;
            w95_frame_hook(g_ui_hpage);
            EnableWindow(mainw, FALSE);
            for (n = 0; n < runs; n++) {
                front(freed);
                pump(200);
                front(cover);
                pump(300);
                g_x4_over = 0;
                g_x4_box = freed;
                front(g_ui_hpage);                         /* XP's taskbar click */
                pump(600);
                g_x4_box = NULL;
                over_total += g_x4_over;
                if (getenv("BU_TRACE"))
                    printf("X4 trace run %d: over %ld fg %s kept %d under %d page>main %d\n", n,
                           (long)g_x4_over, GetForegroundWindow() == freed ? "box" : "other",
                           pr->bd_kept - kept, pr->bd_under, above(g_ui_hpage, mainw));
            }
            if (getenv("BU_TRACE"))
                printf("X4 end: fg box %d, box>page %d, page>main %d, box>main %d\n",
                       GetForegroundWindow() == freed, above(freed, g_ui_hpage),
                       above(g_ui_hpage, mainw), above(freed, mainw));
            check(over_total == 0, "X4 the page given the front: never over the box during the raise");
            check(GetForegroundWindow() == freed && above(freed, g_ui_hpage) &&
                  above(g_ui_hpage, mainw),
                  "X4 ... the box in front, the page under it, the background under the page");
            check(off || pr->bd_kept > kept, "X4 ... counted");
            EnableWindow(mainw, TRUE);
        }
        PostThreadMessageA(g_ui_tid, UI_FREEDLG, 0, 0);
    }
    PostThreadMessageA(g_ui_tid, UI_HIDPAGE, 0, 0);
    pump(400);

    /* D */
    if (!off) {
        box = open_box(mainw, "IS3 BoxUp D", &th);
        front(cover);
        ups = pr->ba_ups;
        front(box);
        pump(500);
        check(pr->ba_ups == ups, "D a box owned by the background: left to Windows");
        close_box(box, th);
    }

out:
    {   /* whatever the result, leave the host's taskbar topmost */
        HWND tray = FindWindowA("Shell_TrayWnd", NULL);
        if (tray && !(GetWindowLongA(tray, GWL_EXSTYLE) & WS_EX_TOPMOST))
            SetWindowPos(tray, HWND_TOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    }
    if (cover) {
        TerminateProcess(pi.hProcess, 0);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
    printf("probe: ups %d trays %d boxes %d dialogs %d clicks %d\n", pr->ba_ups, pr->ba_trays,
           pr->bd_boxes, pr->bf_dialogs, pr->bc_boxes);
    printf("%s: %d FAIL\n", fails ? "FAILED" : "PASSED", fails);
    return fails ? 1 : 0;
}
