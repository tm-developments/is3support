/* Harness for src32/tbar.c (owner decisions 2026-11-17): Windows 7+
 * taskbar progress and the About thumbnail button on the engine's main
 * window.  This exe makes a stand-in: a visible unowned popup (the
 * engine's main window, here class IS3TbMain) whose system menu has the
 * engine's item 1000 "&About...", and inside it an
 * ISBarCls gauge answering 0x492 with its percentage (as the engine's
 * does from window word 8).  The watcher runs one pass at a time
 * (tbar_test_tick) on this thread.
 *  P  no gauge: no progress; gauge at 40: green 40; a question box up:
 *     yellow; a Critical Stop box up: red; box closed: green again;
 *     another dialog up over the copy (the next-disk prompt): yellow;
 *     no gauge: no colors at all, a Critical Stop box included (owner
 *     2026-11-17: only while copying).
 *  L  the launcher's own gauge through tbar_direct: green 30, then off.
 *  B  the thumbnail gets the About button, and its click
 *     (WM_COMMAND THBN_CLICKED) reaches the window as WM_SYSCOMMAND 1000.
 * Needs the desktop and Windows 7 on (ITaskbarList3); on older Windows
 * everything is reported skipped.
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I../src32 -o tbar.exe
 *     tbar_test.c ../src32/tbar.c ../src32/w95box.c -lgdi32
 *  E  the taskbar's messages from a lower integrity level (the engine runs
 *     elevated, Explorer does not): a child at Low integrity sends the
 *     thumbnail and peek requests (0x323 / 0x326), a thumbnail click and
 *     TaskbarButtonCreated; all four arrive (HEAD: the two DWM requests
 *     were dropped by UIPI; owner's Sandbox 2026-11-17: no composed
 *     thumbnail, no buttons).
 *  R  the main window hidden and shown again is not subclassed twice
 *     (HEAD: its saved procedure became main_proc itself, and the next
 *     message recursed until the stack ran out).
 *  C / X / D  the Cancel button (owner's Sandbox 2026-11-17: it did
 *     nothing; the wizard's Cancel is id 9, not IDCANCEL): no caption on
 *     the background: the page's id 9 is pressed, never the hidden id 2
 *     "C"; a captioned background with an enabled Close: its X (SC_CLOSE);
 *     Close grayed: the page's Cancel again; background disabled under
 *     Exit Setup (id 2 = "Exit Setup", no id 9): grayed; under the
 *     next-disk prompt (id 9): enabled.
 *  H  a Cancel click grays both buttons at once, waking the watcher, before
 *     Exit Setup is up; a second click while held does nothing; with no
 *     Exit Setup, both live again after 2 s (owner's Sandbox 2026-11-17:
 *     a moment's delay).
 *  W  an About click grays both buttons at once, as Cancel's (owner
 *     2026-11-17); the About box keeps Cancel grayed, modal or not.
 *  MA About from the window menu, its box up with nothing focused: OK
 *     focused, as from the thumbnail (owner 2026-11-19).
 *  RS right after a restore from minimized the kept picture stays (none
 *     composed while cloaked or within 150 ms after), then a new one is
 *     taken (owner's Sandbox 2026-11-19, rapid Win+D: the minimized
 *     thumbnail kept a page composed before its bitmap was painted).
 *  Z  the thumbnail is handed to DWM before any request, at DWM's size,
 *     and again when the front window changes, with no invalidation
 *     (owner's Sandbox 2026-11-17: Alt+Tab still blank; Alt+Tab blanks a
 *     tile answered 60 ms late but shows one already set).
 *  F  a captioned background whose page has no Cancel (Finish): grayed
 *     (owner's Sandbox 2026-11-17: live, as the X).
 *  T  the thumbnail is exactly the page in front, at its own shape,
 *     drawn from the window itself (owner 2026-11-17: "explicitly map to
 *     the dialogs"); nothing in front: the whole background.
 *  S  left out of the thumbnail: a window with its own taskbar button
 *     (the engine's unowned Exit Setup: shown twice before, owner's Sandbox
 *     2026-11-17) and the About box (owner); an owned prompt is shown.
 *  Q  About grayed under Exit Setup (unowned), a dialog that has taken
 *     over a page (Browse: the page disabled) and any message box, with
 *     or without an icon; Cancel grayed under an iconless box too (HEAD:
 *     both live); an owned page or a dialog with the gauge grays nothing.
 *  J  the thumbnail with a page in front is answered without composing
 *     the scene (Windows 11's Alt+Tab blanks a tile answered after ~20
 *     ms; owner's Sandbox 2026-11-17).
 *  M  the later engines' main window: InstallShield_Win, with a hidden
 *     ISINSTALLSCLASS owned by it (HEAD: not found, so no bar, buttons or
 *     thumbnail at all; owner's Sandbox, Rugrats, 2026-11-17).
 *  U  UNINST.EXE's own bar (control 711): the three code patterns are
 *     found in the real ISX 2.12 UNINST.EXE ([0x423014], +0x2C / +0x28 /
 *     +0x38); on a stand-in dialog with id 711 and a structure of ours:
 *     not started: none; 15 of 60: green 25; "Remove Shared File?" up:
 *     yellow; an error box: red; all done: off.
 *  V  a thumbnail click while another program is the foreground (the
 *     taskbar's): setup comes to the front before what it opens is up
 *     (owner's Sandbox 2026-11-18: About from the thumbnail opened with a
 *     gray caption; HEAD: the other program stays in front); minimized:
 *     restored first, whole (restore_whole); Cancel the same (owner, same
 *     day: Exit Setup unfocused too).
 *  I  Notepad in the way (an ordinary window of another process over the
 *     background, in front): the shell's flyout has the front at the
 *     click, then hands it back to Notepad; setup must end up in front,
 *     whole (owner's RC4 Sandbox: Notepad stayed over setup).
 *     I2 / I3 also watch Exit Setup once it is up: the background must
 *     never go over it (owner's RC25 report, 2026-11-20: Exit Setup
 *     flickered after the thumbnail's Cancel; RC25's fwd_drop_tray made
 *     the background the foreground for an instant: I3 FAIL, under it
 *     once; RC26 drops the taskbar by z-order); deactivations and the
 *     longest gray moment are printed (TBAR_TRACE=1: each one, and who
 *     took the front).
 *  O  both buttons close the thumbnail on a click (THBF_DISMISSONCLICK,
 *     owner 2026-11-18: the thumbnail lingered over setup after About /
 *     Cancel), when added and after every update (grayed and live).
 *  G  (opt-in, TBAR_REALCLICK; real mouse and keyboard input) the
 *     thumbnail's About clicked for real, with another program in front
 *     and with Start open: the About box ends in front, Start closed
 *     (owner's Sandbox 2026-11-18; see case_g).
 * usage: tbar [UNINST.EXE]   (default: the repo root's)
 *        tbar -send <hwnd>      (case E's child, started by the harness)
 *        tbar -fgsend <hwnd>    (case V's child)
 *        tbar -notepad / -flyout (case I's children) */
#include <windows.h>
#include <sddl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tbar.h"

static int runs, fails;
static void check(const char *what, int ok)
{
    runs++;
    if (!ok) fails++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

static int g_about, g_page_cancel, g_page_c2, g_close, g_page_paints;
static WNDPROC g_page_prev;

static LRESULT CALLBACK page_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_PAINT || m == WM_NCPAINT || m == WM_ERASEBKGND || m == WM_PRINT ||
        m == WM_PRINTCLIENT) g_page_paints++;                                  /* flicker */
    if (m == WM_COMMAND && LOWORD(w) == 9) { g_page_cancel++; return 0; }     /* wizard Cancel */
    if (m == WM_COMMAND && LOWORD(w) == IDCANCEL) { g_page_c2++; return 0; }  /* hidden "C" */
    return CallWindowProcA(g_page_prev, h, m, w, l);
}

/* Case I2: the page's Cancel opens an unowned Exit Setup at once, as the
 * engine's does (its own taskbar button), before the follow-up's first
 * tick could raise the page. */
static WNDPROC g_ipage_prev;
static HWND g_iexit;
static int  g_iexit_on_close;           /* case I3: the background's X opens it */

/* Exit Setup flickering after the thumbnail's Cancel (owner's RC25 report,
 * 2026-11-20: "the cancel dialog briefly flickers"): once it has been the
 * active window, every later deactivation (its caption gray for a moment)
 * and every z-order change that leaves the background over it (the box
 * gone behind the background for a moment) is counted. */
static WNDPROC g_iexit_prev;
static int g_iexit_was_active, g_iexit_deacts, g_iexit_covered;
static double g_iexit_off_at, g_iexit_gray_max;          /* ms */
static int z_above(HWND w, HWND below);

static double now_ms(void)
{
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1000.0 / (double)f.QuadPart;
}

/* The shell's hand-back after the flyout closes (I2 / I3's Notepad) takes
 * the front once, which nothing in setup can refuse: its deactivation is
 * reported (with the longest gray moment), not judged; it measured 4-60 ms
 * on RC25 and RC26 alike, depending on the stand-in's timing. */

static LRESULT CALLBACK iexit_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_NCACTIVATE) {
        if (w) {
            if (g_iexit_off_at > 0) {
                double d = now_ms() - g_iexit_off_at;
                if (d > g_iexit_gray_max) g_iexit_gray_max = d;
                g_iexit_off_at = 0;
            }
            g_iexit_was_active = 1;
        } else if (g_iexit_was_active) {
            g_iexit_deacts++;
            g_iexit_off_at = now_ms();
        }
    }
    if (m == WM_ACTIVATE && getenv("TBAR_TRACE")) {     /* who takes it, who gives it */
        char t[64] = "";
        if (l) GetWindowTextA((HWND)l, t, sizeof t);
        printf("        [Exit Setup %s, other: \"%s\", t=%lu]\n",
               LOWORD(w) ? "activated" : "deactivated", t, GetTickCount() % 100000);
    }
    return CallWindowProcA(g_iexit_prev, h, m, w, l);
}

/* The engine's Exit Setup: unowned (its own taskbar button), shown with
 * activation; watched by iexit_proc from before it is shown. */
static HWND iexit_create(void)
{
    HWND x = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Exit Setup",
                             WS_POPUP | WS_CAPTION | WS_SYSMENU,
                             300, 250, 260, 120, NULL, NULL, NULL, NULL);
    g_iexit_was_active = g_iexit_deacts = g_iexit_covered = 0;
    g_iexit_off_at = g_iexit_gray_max = 0;
    if (!x) return NULL;
    g_iexit_prev = (WNDPROC)SetWindowLongPtrA(x, GWLP_WNDPROC, (LONG_PTR)iexit_proc);
    ShowWindow(x, SW_SHOW);
    return x;
}

static LRESULT CALLBACK ipage_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_COMMAND && LOWORD(w) == 9) {
        if (!g_iexit) g_iexit = iexit_create();
        return 0;
    }
    return CallWindowProcA(g_ipage_prev, h, m, w, l);
}

static HWND g_realbox;                  /* case G: About opens a box */
static int  g_realbox_on;
static int  g_about_fg_ours;             /* case DF: setup in front when About arrived */
static DWORD g_about_at;                 /* case DF: when it arrived */
static int  s_is_start(HWND w);
static HWND g_idlg;                     /* case I4: About opens a real dialog */
static int  g_idlg_on, g_idlg_unfocus;

static INT_PTR CALLBACK idlg_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)l;
    if (m == WM_INITDIALOG) return TRUE;                /* focus: its OK */
    if (m == WM_COMMAND && (LOWORD(w) == IDOK || LOWORD(w) == IDCANCEL)) {
        EnableWindow(GetWindow(h, GW_OWNER), TRUE);
        DestroyWindow(h);
        g_idlg = NULL;
        return TRUE;
    }
    return FALSE;
}

/* The engine's About as a dialog template: "About InstallShield", one
 * default OK button. */
static HWND idlg_create(HWND owner)
{
    static WORD t[128];
    WORD *p = t;
    DLGTEMPLATE *d = (DLGTEMPLATE *)t;
    DLGITEMTEMPLATE *it;
    const char *cap = "About InstallShield", *s;
    memset(t, 0, sizeof t);
    d->style = DS_MODALFRAME | WS_POPUP | WS_CAPTION | WS_SYSMENU;
    d->cdit = 1;
    d->x = 60; d->y = 60; d->cx = 180; d->cy = 80;
    p = (WORD *)(d + 1);
    *p++ = 0; *p++ = 0;                                 /* no menu, default class */
    for (s = cap; *s; s++) *p++ = (WORD)(unsigned char)*s;
    *p++ = 0;
    p = (WORD *)(((ULONG_PTR)p + 3) & ~(ULONG_PTR)3);
    it = (DLGITEMTEMPLATE *)p;
    it->style = WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON;
    it->x = 65; it->y = 55; it->cx = 50; it->cy = 14;
    it->id = IDOK;
    p = (WORD *)(it + 1);
    *p++ = 0xFFFF; *p++ = 0x0080;                       /* Button */
    *p++ = 'O'; *p++ = 'K'; *p++ = 0;
    *p++ = 0;                                           /* no creation data */
    return CreateDialogIndirectParamA(NULL, d, owner, idlg_proc, 0);
}

static LRESULT CALLBACK main_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_SYSCOMMAND && (w & 0xFFFF) == 1000 && g_idlg_on && !g_idlg) {
        g_about++;
        g_idlg = idlg_create(h);
        EnableWindow(h, FALSE);                     /* modal over the background */
        ShowWindow(g_idlg, SW_SHOWNORMAL);
        if (g_idlg_unfocus) SetFocus(NULL);         /* T2's box: up, nothing focused */
        return 0;
    }
    if (m == WM_SYSCOMMAND && (w & 0xFFFF) == 1000 && g_realbox_on) {
        /* as the engine's About: an owned dialog shown with activation */
        HWND fg = GetForegroundWindow();
        DWORD pid = 0;
        if (fg) GetWindowThreadProcessId(fg, &pid);
        g_about_fg_ours = pid == GetCurrentProcessId() && !s_is_start(fg);   /* case DF */
        g_about_at = GetTickCount();
        g_about++;
        g_realbox = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "About InstallShield",
                                    WS_POPUP | WS_CAPTION | WS_SYSMENU, 300, 250, 320, 160,
                                    h, NULL, NULL, NULL);
        EnableWindow(h, FALSE);                     /* modal over the background */
        ShowWindow(g_realbox, SW_SHOWNORMAL);
        return 0;
    }
    if (m == WM_SYSCOMMAND && (w & 0xFFFF) == 1000) { g_about++; return 0; }
    if (m == WM_SYSCOMMAND && (w & 0xFFF0) == SC_CLOSE) {
        g_close++;
        if (g_iexit_on_close && !g_iexit) {         /* case I3: the engine's Exit Setup */
            EnableWindow(h, FALSE);                 /* the engine disables it first */
            g_iexit = iexit_create();
        }
        return 0;
    }
    if (m == WM_WINDOWPOSCHANGED && g_iexit && g_iexit_was_active && IsWindowVisible(g_iexit) &&
        z_above(h, g_iexit))
        g_iexit_covered++;                          /* the background went over Exit Setup */
    return DefWindowProcA(h, m, w, l);
}

static LRESULT CALLBACK gauge_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == 0x491) { SetWindowLongA(h, 8, (LONG)w); return 0; }
    if (m == 0x492) return GetWindowLongA(h, 8);
    return DefWindowProcA(h, m, w, l);
}

/* A gauge on its own thread, set to 70, then 1.5 s busy without looking
 * at messages (the engine copying files). */
static DWORD WINAPI busy_gauge(LPVOID ev)
{
    HWND top = CreateWindowExA(WS_EX_TOOLWINDOW, "#32770", "copying", WS_POPUP, 0, 0, 220, 60,
                               NULL, NULL, NULL, NULL);
    HWND g = CreateWindowExA(0, "ISBarCls", "", WS_CHILD | WS_VISIBLE, 10, 10, 200, 20, top,
                             NULL, NULL, NULL);
    SendMessageA(g, 0x491, 70, 0);
    ShowWindow(top, SW_SHOWNOACTIVATE);
    SetEvent((HANDLE)ev);
    Sleep(1500);
    DestroyWindow(top);
    return 0;
}

/* Case E's child: send the four messages, report which arrived. */
static int send_child(HWND h)
{
    struct { UINT m; WPARAM w; LPARAM l; } msg[4] = {
        { 0x0323, 0, MAKELPARAM(120, 200) },            /* thumbnail, 200 x 120 */
        { 0x0326, 0, 0 },                               /* peek */
        { WM_COMMAND, MAKEWPARAM(1, 0x1800), 0 },       /* About, THBN_CLICKED */
        { 0, 0, 0 } };
    DWORD_PTR r;
    int i, bits = 0;
    msg[3].m = RegisterWindowMessageA("TaskbarButtonCreated");
    for (i = 0; i < 4; i++)
        if (SendMessageTimeoutA(h, msg[i].m, msg[i].w, msg[i].l, SMTO_ABORTIFHUNG, 3000, &r))
            bits |= 1 << i;
    return bits;
}

/* Case V's child: a window of its own in front (as the taskbar is when
 * its thumbnail is clicked), then the About click.  Exit code: 1 it was
 * in front, 2 the target's process was in front after the click. */
static int fgsend_child(HWND target, int id)
{
    HWND me = CreateWindowExA(WS_EX_TOPMOST, "STATIC", "tbar V child", WS_POPUP | WS_VISIBLE,
                              0, 0, 60, 30, NULL, NULL, NULL, NULL);
    DWORD_PTR r;
    DWORD pid = 0, tpid = 0;
    int bits = 0, i;
    MSG m;
    if (!me) return 0;
    for (i = 0; i < 50 && GetForegroundWindow() != me; i++) {
        HWND fg = GetForegroundWindow();
        DWORD ft = fg ? GetWindowThreadProcessId(fg, NULL) : 0;
        if (!SetForegroundWindow(me) && ft && AttachThreadInput(GetCurrentThreadId(), ft, TRUE)) {
            SetForegroundWindow(me);
            AttachThreadInput(GetCurrentThreadId(), ft, FALSE);
        }
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
        Sleep(20);
    }
    if (GetForegroundWindow() == me) bits |= 1;
    SendMessageTimeoutA(target, WM_COMMAND, MAKEWPARAM(id, 0x1800), 0, SMTO_ABORTIFHUNG, 3000, &r);
    for (i = 0; i < 10; i++) {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
        Sleep(20);
    }
    GetWindowThreadProcessId(target, &tpid);
    if (GetForegroundWindow()) GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    if (pid && pid == tpid) bits |= 2;
    DestroyWindow(me);
    return bits;
}

/* w is above below in the z-order. */
static int z_above(HWND w, HWND below)
{
    HWND a;
    for (a = GetWindow(below, GW_HWNDPREV); a; a = GetWindow(a, GW_HWNDPREV))
        if (a == w) return 1;
    return 0;
}

/* The harness's own window to the front (input attached if refused). */
static void take_front_test(HWND t)
{
    HWND fg = GetForegroundWindow();
    DWORD ft = fg ? GetWindowThreadProcessId(fg, NULL) : 0;
    if (SetForegroundWindow(t) && GetForegroundWindow() == t) return;
    if (ft && AttachThreadInput(GetCurrentThreadId(), ft, TRUE)) {
        SetForegroundWindow(t);
        AttachThreadInput(GetCurrentThreadId(), ft, FALSE);
    }
}

/* Case I3's captioned, monitor-sized background back to the harness's own. */
static void restore_i3(HWND mainw, LONG st, const RECT *r)
{
    EnableWindow(mainw, TRUE);
    SetWindowLongA(mainw, GWL_STYLE, st);
    SetWindowPos(mainw, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top,
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

/* Case I's children.  "Notepad": an ordinary program's window (not
 * topmost) over setup's background, taken to the front, kept until closed. */
static int notepad_child(int x, int y)
{
    HWND me = CreateWindowExA(0, "STATIC", "tbar I notepad", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                              x, y, 500, 400, NULL, NULL, NULL, NULL);
    MSG m;
    int i;
    if (!me) return 1;
    for (i = 0; i < 50 && GetForegroundWindow() != me; i++) {
        HWND fg = GetForegroundWindow();
        DWORD ft = fg ? GetWindowThreadProcessId(fg, NULL) : 0;
        if (!SetForegroundWindow(me) && ft && AttachThreadInput(GetCurrentThreadId(), ft, TRUE)) {
            SetForegroundWindow(me);
            AttachThreadInput(GetCurrentThreadId(), ft, FALSE);
        }
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
        Sleep(20);
    }
    while (IsWindow(me) && GetMessageA(&m, NULL, 0, 0) > 0) {
        if (m.message == WM_APP && m.hwnd == me) {      /* the flyout's hand-back */
            for (i = 0; i < 20 && GetForegroundWindow() != me; i++) {
                HWND fg = GetForegroundWindow();
                DWORD ft = fg ? GetWindowThreadProcessId(fg, NULL) : 0;
                if (!SetForegroundWindow(me) && ft && AttachThreadInput(GetCurrentThreadId(), ft, TRUE)) {
                    SetForegroundWindow(me);
                    AttachThreadInput(GetCurrentThreadId(), ft, FALSE);
                }
                Sleep(10);
            }
            /* Windows' hand-back raises it too: in front of setup's windows,
             * not only the foreground (without this the background stayed
             * over it, and I2 passed on HEAD) */
            SetWindowPos(me, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            continue;
        }
        DispatchMessageA(&m);
    }
    return 0;
}

/* The flyout: the shell's thumbnail window in front at the click, then gone
 * (THBF_DISMISSONCLICK), the front handed back to the program that had it,
 * as Explorer does (here that program takes it itself, on a WM_APP: a test
 * process is not allowed to give another the front).  Exit code: 1 it was in front, 2 the hand-back took. */
static int flyout_child(HWND target, int id, HWND back)
{
    HWND me = CreateWindowExA(WS_EX_TOPMOST, "STATIC", "tbar I flyout", WS_POPUP | WS_VISIBLE,
                              0, 0, 60, 30, NULL, NULL, NULL, NULL);
    DWORD_PTR r;
    int bits = 0, i;
    MSG m;
    if (!me) return 0;
    for (i = 0; i < 50 && GetForegroundWindow() != me; i++) {
        HWND fg = GetForegroundWindow();
        DWORD ft = fg ? GetWindowThreadProcessId(fg, NULL) : 0;
        if (!SetForegroundWindow(me) && ft && AttachThreadInput(GetCurrentThreadId(), ft, TRUE)) {
            SetForegroundWindow(me);
            AttachThreadInput(GetCurrentThreadId(), ft, FALSE);
        }
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
        Sleep(20);
    }
    if (GetForegroundWindow() == me) bits |= 1;
    SendMessageTimeoutA(target, WM_COMMAND, MAKEWPARAM(id, 0x1800), 0, SMTO_ABORTIFHUNG, 3000, &r);
    Sleep(100);
    DestroyWindow(me);
    PostMessageA(back, WM_APP, 0, 0);      /* Windows' hand-back, done by that program */
    for (i = 0; i < 30 && GetForegroundWindow() != back; i++) Sleep(10);
    if (GetForegroundWindow() == back) bits |= 2;
    return bits;
}

static HANDLE start_child(const char *args)
{
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char exe[MAX_PATH], cmd[MAX_PATH + 96];
    GetModuleFileNameA(NULL, exe, sizeof exe);
    sprintf(cmd, "\"%s\" %.80s", exe, args);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return NULL;
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

static HANDLE start_fgsend(HWND target, int id)
{
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char exe[MAX_PATH], cmd[MAX_PATH + 64];
    GetModuleFileNameA(NULL, exe, sizeof exe);
    sprintf(cmd, "\"%s\" -fgsend %lu %d", exe, (unsigned long)(ULONG_PTR)target, id);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return NULL;
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

/* Start this exe at Low integrity (below the harness's own level, as
 * Explorer is below the elevated engine). */
static HANDLE start_low(HWND target)
{
    HANDLE tok = NULL, dup = NULL, proc = NULL;
    PSID sid = NULL;
    TOKEN_MANDATORY_LABEL tml;
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char exe[MAX_PATH], cmd[MAX_PATH + 64];
    GetModuleFileNameA(NULL, exe, sizeof exe);
    sprintf(cmd, "\"%s\" -send %lu", exe, (unsigned long)(ULONG_PTR)target);
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_DUPLICATE | TOKEN_QUERY |
                          TOKEN_ADJUST_DEFAULT | TOKEN_ASSIGN_PRIMARY, &tok) ||
        !DuplicateTokenEx(tok, 0, NULL, SecurityImpersonation, TokenPrimary, &dup) ||
        !ConvertStringSidToSidA("S-1-16-4096", &sid))
        goto out;
    tml.Label.Attributes = SE_GROUP_INTEGRITY;
    tml.Label.Sid = sid;
    if (!SetTokenInformation(dup, TokenIntegrityLevel, &tml, sizeof tml + GetLengthSid(sid)))
        goto out;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (CreateProcessAsUserA(dup, NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        CloseHandle(pi.hThread);
        proc = pi.hProcess;
    }
out:
    if (sid) LocalFree(sid);
    if (dup) CloseHandle(dup);
    if (tok) CloseHandle(tok);
    return proc;
}

static void pump(DWORD ms)
{
    DWORD end = GetTickCount() + ms;
    MSG m;
    do {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
        Sleep(10);
    } while ((LONG)(end - GetTickCount()) > 0);
}

/* ---- case G (opt-in, real input: moves the mouse, opens Start) ----------
 * TBAR_REALCLICK="bx by ax ay n": bx,by the harness's taskbar button, ax,ay
 * the About button on its thumbnail (screen pixels; a scratch screenshot
 * finds them; TBAR_REALCLICK_SHOT=<prefix> saves screenshots), n rounds.
 * Each round: a window of another process (a copy of this exe,
 * tbar_hold.exe -hold: its own taskbar button) is clicked to the front,
 * Start is opened by the Windows key (second half of the rounds only),
 * setup's taskbar button hovered and the thumbnail's About clicked; 1.8 s
 * later the About box must be the foreground and Start closed (owner's
 * Sandbox 2026-11-18: "sometimes" the box stayed behind; with the taskbar
 * brought up by Start, Start and the taskbar stayed over it).  The rounds
 * without Start come first, and the holder is clicked before the last box
 * is closed: otherwise synthesized clicks on the
 * holder's caption often did not activate it (HEAD as well; harness only).
 * Host, 3440 x 1440, 2026-11-18: HEAD 0 / 3 with Start open (the box
 * behind, Start left open twice); fixed 3 / 3 (one Escape, one retake). */
static int hold_child(void)
{
    HWND w = CreateWindowExA(0, "STATIC", "tbar S holder", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                             900, 120, 400, 300, NULL, NULL, NULL, NULL);
    MSG m;
    if (!w) return 1;
    while (IsWindow(w) && GetMessageA(&m, NULL, 0, 0) > 0) DispatchMessageA(&m);
    return 0;
}

static void s_move(int x, int y)
{
    INPUT in;
    POINT c;
    int i;
    GetCursorPos(&c);
    for (i = 1; i <= 10; i++) {
        memset(&in, 0, sizeof in);
        in.type = INPUT_MOUSE;
        in.mi.dx = (c.x + (x - c.x) * i / 10) * 65535 / (GetSystemMetrics(SM_CXSCREEN) - 1);
        in.mi.dy = (c.y + (y - c.y) * i / 10) * 65535 / (GetSystemMetrics(SM_CYSCREEN) - 1);
        in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE;
        SendInput(1, &in, sizeof in);
        Sleep(15);
    }
}

static void s_click(void)
{
    INPUT in[2];
    memset(in, 0, sizeof in);
    in[0].type = in[1].type = INPUT_MOUSE;
    in[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    in[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput(2, in, sizeof in[0]);
}

static void s_key(WORD vk)
{
    INPUT in[2];
    memset(in, 0, sizeof in);
    in[0].type = in[1].type = INPUT_KEYBOARD;
    in[0].ki.wVk = in[1].ki.wVk = vk;
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, in, sizeof in[0]);
}

static int s_is_start(HWND w)
{
    char cls[64] = "";
    return w && GetClassNameA(w, cls, sizeof cls) && !strcmp(cls, "Windows.UI.Core.CoreWindow");
}

/* TBAR_REALCLICK_SHOT=<file.bmp>: the screen at the first hover, to find
 * the button positions. */
static void s_shot(const char *name)
{
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    HDC s = GetDC(NULL), m = CreateCompatibleDC(s);
    HBITMAP b = CreateCompatibleBitmap(s, sw, sh);
    BITMAPINFO bi;
    BITMAPFILEHEADER fh;
    DWORD *px = (DWORD *)malloc((size_t)sw * (size_t)sh * 4);
    FILE *f = fopen(name, "wb");
    SelectObject(m, b);
    BitBlt(m, 0, 0, sw, sh, s, 0, 0, SRCCOPY | CAPTUREBLT);
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = sw;
    bi.bmiHeader.biHeight = sh;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    if (px && f) {
        GetDIBits(m, b, 0, (UINT)sh, px, &bi, DIB_RGB_COLORS);
        memset(&fh, 0, sizeof fh);
        fh.bfType = 0x4D42;
        fh.bfOffBits = sizeof fh + sizeof bi.bmiHeader;
        fh.bfSize = fh.bfOffBits + (DWORD)sw * (DWORD)sh * 4;
        fwrite(&fh, sizeof fh, 1, f);
        fwrite(&bi.bmiHeader, sizeof bi.bmiHeader, 1, f);
        fwrite(px, 4, (size_t)sw * (size_t)sh, f);
    }
    if (f) fclose(f);
    free(px);
    DeleteObject(b);
    DeleteDC(m);
    ReleaseDC(NULL, s);
}

static void pump(DWORD ms);

static void s_pump_tick(DWORD ms)
{
    DWORD t0 = GetTickCount();
    while (GetTickCount() - t0 < ms) { tbar_test_tick(); pump(100); }
}

/* DF (RC49, owner's host recording 2026-11-21: with Start open, the
 * thumbnail's About / Cancel opened the box while Start still held the
 * front: gray caption, setup's button lit, then the follow-up took the
 * front).  Opt-in, real input: TBAR_STARTDEFER=<rounds> opens Start with
 * the Windows key, then sends the About click.  Each round: the About
 * command arrives with setup in front (HEAD: posted at the click, it came
 * while Start was still in front), and the box it opens is the foreground.
 * Then the attention rule: with Start in front, a plain dialog of setup's
 * shown -> its flash stopped; a message box with an icon -> kept.  Build
 * with -DTB_HEAD against HEAD's tbar.c / tbar.h for the old figures.
 * TBAR_STARTDEFER_LOSE=1 as well (owner's Host H6, 2026-11-21: the FIRST
 * About with Start open left Start / the taskbar up and the box gray): a
 * low-level keyboard hook swallows the first Escape setup injects after the
 * click, as a cold Start that never took it would.  The pre-fix code pressed
 * Escape once: Start stayed, About came at the 600 ms limit, box not in
 * front (FAIL); now Escape is pressed again while Start holds the front.
 * TBAR_STARTDEFER_LOSE=all (RC52z16, owner's Sandbox FD log 2026-11-26: a
 * cold Start ignored all four Escapes after the jump list's Close window):
 * EVERY injected Escape is swallowed; the second press is now the Windows
 * key, which closes Start (RC52z15: About at the limit, box not in front). */
static int g_eat_esc, g_eaten, g_eat_all;
static LRESULT CALLBACK eat_esc_proc(int code, WPARAM w, LPARAM l)
{
    const KBDLLHOOKSTRUCT *k = (const KBDLLHOOKSTRUCT *)l;
    if (code == HC_ACTION && g_eat_esc && k->vkCode == VK_ESCAPE && (k->flags & LLKHF_INJECTED)) {
        if (w == WM_KEYUP || w == WM_SYSKEYUP) { g_eat_esc = g_eat_all; g_eaten++; }
        return 1;                               /* the key never reaches Start */
    }
    return CallNextHookEx(NULL, code, w, l);
}

static void case_df(HWND mainw, int n)
{
    int i, rounds = 0, arrived_front = 0, box_front = 0, lose = getenv("TBAR_STARTDEFER_LOSE") != NULL;
    DWORD clk = 0, slowest = 0;
    HHOOK kh = lose ? SetWindowsHookExA(WH_KEYBOARD_LL, eat_esc_proc, GetModuleHandleA(NULL), 0) : NULL;
    g_eat_all = lose && !lstrcmpiA(getenv("TBAR_STARTDEFER_LOSE"), "all");
    if (lose) printf("        DF: %s Escape after each click swallowed (%s)\n", g_eat_all ? "EVERY" : "the first",
                     kh ? "hook set" : "NO HOOK");
    g_realbox_on = 1;
    if (n <= 0) n = 3;
    for (i = 0; i < n; i++) {
        int about = g_about;
        HWND fg;
        if (g_realbox) { DestroyWindow(g_realbox); g_realbox = NULL; EnableWindow(mainw, TRUE); }
        tbar_test_unhold();
        SetForegroundWindow(mainw);
        s_pump_tick(400);
        s_key(VK_LWIN);
        s_pump_tick(1200);
        if (!s_is_start(GetForegroundWindow())) {
            printf("        DF%d: Start not in front, round skipped\n", i);
            continue;
        }
        g_about_fg_ours = -1;
        g_eat_esc = kh != NULL;
        clk = GetTickCount();
        SendMessageA(mainw, WM_COMMAND, MAKEWPARAM(1, 0x1800), 0);   /* About, THBN_CLICKED */
        s_pump_tick(2000);
        g_eat_esc = 0;
        fg = GetForegroundWindow();
        if (g_about == about) {
            printf("        DF%d: About did not arrive\n", i);
            if (s_is_start(fg)) s_key(VK_ESCAPE);
            continue;
        }
        rounds++;
        arrived_front += g_about_fg_ours == 1;
        if (g_about_at - clk > slowest) slowest = g_about_at - clk;
        box_front += g_realbox && fg == g_realbox;
        printf("        DF%d: setup in front when About arrived %d (%lu ms after the click), box in front after %d\n",
               i, g_about_fg_ours, (unsigned long)(g_about_at - clk), g_realbox && fg == g_realbox);
        if (s_is_start(fg)) s_key(VK_ESCAPE);
    }
    if (g_realbox) { DestroyWindow(g_realbox); g_realbox = NULL; EnableWindow(mainw, TRUE); }
    g_realbox_on = 0;
    if (kh) { UnhookWindowsHookEx(kh); printf("        DF: Escapes swallowed %d\n", g_eaten); }
    if (!rounds) { printf("skip: DF (no round with Start in front)\n"); return; }
    {
        char m[96];
        sprintf(m, "DF About arrived with setup in front, %d of %d (RC49)", arrived_front, rounds);
        check(m, arrived_front == rounds);
        sprintf(m, "DF the box in front after, %d of %d", box_front, rounds);
        check(m, box_front == rounds);
        if (g_eat_all) {    /* RC52z16: Start closed by the Windows key, first press */
            sprintf(m, "DF every Escape lost: About within 200 ms (slowest %lu ms)", (unsigned long)slowest);
            check(m, slowest < 200);
        }
    }
#ifndef TB_HEAD
    {
        const tbar_probe *p = tbar_test_probe();
        HWND plain, alert, ic;
        int stops, kept;
        SetForegroundWindow(mainw);
        s_pump_tick(400);
        s_key(VK_LWIN);
        s_pump_tick(1200);
        if (!s_is_start(GetForegroundWindow())) { printf("skip: DF attention (no Start)\n"); return; }
        stops = p->attn_stops;
        kept = p->attn_kept;
        plain = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Exit Setup",
                                WS_POPUP | WS_CAPTION | WS_SYSMENU, 200, 200, 300, 120,
                                NULL, NULL, NULL, NULL);
        alert = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Question",
                                WS_POPUP | WS_CAPTION | WS_SYSMENU, 260, 260, 300, 120,
                                NULL, NULL, NULL, NULL);
        ic = CreateWindowExA(0, "Static", "", WS_CHILD | WS_VISIBLE | SS_ICON, 10, 10, 32, 32,
                             alert, (HMENU)20, NULL, NULL);
        SendMessageA(ic, STM_SETICON, (WPARAM)LoadIconA(NULL, IDI_QUESTION), 0);
        tbar_showing(plain);                    /* as the WM_SHOWWINDOW hook does */
        ShowWindow(plain, SW_SHOWNOACTIVATE);    /* no activation: Start keeps the front */
        tbar_showing(alert);
        ShowWindow(alert, SW_SHOWNOACTIVATE);
        if (!s_is_start(GetForegroundWindow())) {
            printf("skip: DF attention (Start closed under the show)\n");
        } else {
            pump(150);
            check("DF a plain dialog shown behind Start: its attention flash stopped (RC49)",
                  p->attn_stops == stops + 1);
            check("DF a message box with an icon: Windows' flash kept (RC49)",
                  p->attn_kept == kept + 1);
        }
        DestroyWindow(plain);
        DestroyWindow(alert);
        if (s_is_start(GetForegroundWindow())) s_key(VK_ESCAPE);
        s_pump_tick(400);
        printf("        DF probe: deferred %d, posted in front %d, at the limit %d\n",
               p->deferred, p->defer_front, p->defer_late);
    }
#endif
}

static void case_g(HWND mainw, const char *spec)
{
    const tbar_probe *p = tbar_test_probe();
    int bx, by, ax, ay, n, i, start_rounds = 0, start_ok = 0, plain_rounds = 0, plain_ok = 0;
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char exe[MAX_PATH], cmd[MAX_PATH + 16];
    POINT old;
    HWND holder = NULL, page;
    int page_rounds = 0, page_ok = 0;
    if (sscanf(spec, "%d %d %d %d %d", &bx, &by, &ax, &ay, &n) != 5) {
        printf("skip: G (TBAR_REALCLICK needs \"bx by ax ay n\")\n");
        return;
    }
    /* the holder as another exe, so it has a taskbar button of its own */
    GetModuleFileNameA(NULL, exe, sizeof exe);
    sprintf(cmd, "%.*stbar_hold.exe", (int)(strrchr(exe, '\\') + 1 - exe), exe);
    CopyFileA(exe, cmd, FALSE);
    strcpy(exe, cmd);
    sprintf(cmd, "\"%s\" -hold", exe);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        printf("skip: G (no holder)\n");
        return;
    }
    CloseHandle(pi.hThread);
    pump(800);
    holder = FindWindowA("STATIC", "tbar S holder");
    /* the engine's page: a dialog owned by the background, enabled */
    page = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "tbar G page",
                           WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, 150, 120, 520, 380,
                           mainw, NULL, NULL, NULL);
    g_realbox_on = 1;
    GetCursorPos(&old);
    for (i = 0; i < n; i++) {
        /* thirds: the holder in front; the holder, then Start; setup's
         * page, then Start (the owner's case: Start opened to reach the
         * taskbar over setup's background) */
        int kind = i * 3 / n, with_start = kind > 0, about = g_about, esc = p->fwd_escapes;
        HWND fg, front = kind == 2 ? page : holder;
        DWORD pid = 0;
        {   /* that window in front: a click on its caption, up to 3 tries;
             * before the last round's box goes (closed while in front, it
             * left no foreground, and the holder then did not activate) */
            int k;
            RECT hr;
            if (kind == 2 && g_realbox) {
                DestroyWindow(g_realbox); g_realbox = NULL; EnableWindow(mainw, TRUE);
                s_pump_tick(200);
            }
            for (k = 0; k < 3 && front && GetForegroundWindow() != front; k++) {
                /* with no foreground at all, clicks on the holder did not
                 * activate it: the page first, which is ours */
                if (!GetForegroundWindow() && front != page && !g_realbox) {
                    GetWindowRect(page, &hr);
                    s_move((hr.left + hr.right) / 2, hr.top + 12);
                    s_click();
                    s_pump_tick(300);
                }
                GetWindowRect(front, &hr);
                s_move((hr.left + hr.right) / 2, hr.top + 12);
                s_click();
                s_pump_tick(400);
            }
        }
        if (g_realbox) { DestroyWindow(g_realbox); g_realbox = NULL; EnableWindow(mainw, TRUE); }
        tbar_test_unhold();
        s_pump_tick(300);
        if (with_start) { s_key(VK_LWIN); s_pump_tick(1200); }
        fg = GetForegroundWindow();
        if (with_start ? !s_is_start(fg) : (!holder || fg != holder)) {
            char cls[64] = "";
            RECT hr = {0, 0, 0, 0};
            if (fg) GetClassNameA(fg, cls, sizeof cls);
            if (holder) GetWindowRect(holder, &hr);
            if (getenv("TBAR_REALCLICK_SHOT")) {
                char nm[MAX_PATH];
                sprintf(nm, "%.200sskip%d.bmp", getenv("TBAR_REALCLICK_SHOT"), i);
                s_shot(nm);
            }
            printf("        G%d: setup not as wanted before the click (front: %p %s; holder %p at "
                   "%ld,%ld, visible %d, iconic %d), round skipped\n", i, (void *)fg, cls,
                   (void *)holder, hr.left, hr.top, holder ? IsWindowVisible(holder) : 0,
                   holder ? IsIconic(holder) : 0);
            if (s_is_start(GetForegroundWindow())) s_key(VK_ESCAPE);
            continue;
        }
        s_move(bx, by); s_pump_tick(1300);
        s_move(ax, ay); s_pump_tick(500);
        if (i < 2 && getenv("TBAR_REALCLICK_SHOT")) {
            char nm[MAX_PATH];
            sprintf(nm, "%.200s%d.bmp", getenv("TBAR_REALCLICK_SHOT"), i);
            s_shot(nm);
        }
        s_click();
        s_pump_tick(1800);
        fg = GetForegroundWindow();
        if (fg) GetWindowThreadProcessId(fg, &pid);
        if (g_about == about) {
            printf("        G%d: the click did not arrive (coordinates?), round skipped\n", i);
            if (s_is_start(fg)) s_key(VK_ESCAPE);
            continue;
        }
        {
            HWND above = g_realbox ? GetWindow(g_realbox, GW_HWNDPREV) : NULL;
            int box_over_page = 1;
            for (; above; above = GetWindow(above, GW_HWNDPREV))
                if (above == page) box_over_page = 0;
            printf("        G%d (%s): front %s, box %s the page, Start %s, escapes %d, retakes %d, raises %d\n", i,
                   kind == 2 ? "setup, then Start" : kind ? "program, then Start" : "program in front",
                   fg && fg == g_realbox ? "the About box" : fg == page ? "the page" :
                   pid == GetCurrentProcessId() ? "setup" : "another program",
                   box_over_page ? "over" : "UNDER", s_is_start(fg) ? "open" : "closed",
                   p->fwd_escapes - esc, p->fwd_retakes, p->fwd_raises);
        }
        if (kind == 2)    { page_rounds++; page_ok += fg == g_realbox; }
        else if (kind)    { start_rounds++; start_ok += fg == g_realbox; }
        else              { plain_rounds++; plain_ok += fg == g_realbox; }
        if (s_is_start(fg)) s_key(VK_ESCAPE);
    }
    s_move(old.x, old.y);
    if (g_realbox) { DestroyWindow(g_realbox); g_realbox = NULL; }
    EnableWindow(mainw, TRUE);
    DestroyWindow(page);
    g_realbox_on = 0;
    tbar_test_unhold();
    if (holder) PostMessageA(holder, WM_CLOSE, 0, 0);
    WaitForSingleObject(pi.hProcess, 3000);
    TerminateProcess(pi.hProcess, 0);
    CloseHandle(pi.hProcess);
    if (start_rounds)
        check("G About from the thumbnail with Start open: the box in front, Start closed",
              start_ok == start_rounds);
    if (plain_rounds)
        check("G About from the thumbnail with another program in front: the box in front",
              plain_ok == plain_rounds);
    if (page_rounds)
        check("G About from the thumbnail, Start opened over setup's page: the box in front",
              page_ok == page_rounds);
    printf("        G: setup then Start %d / %d, program then Start %d / %d, program %d / %d\n",
           page_ok, page_rounds, start_ok, start_rounds, plain_ok, plain_rounds);
}

static int real_main(int argc, char **argv);

static HANDLE g_held;

static DWORD WINAPI hold_cache(LPVOID p)
{
    (void)p;
    tbar_test_cache_hold(1);
    SetEvent(g_held);
    Sleep(400);
    tbar_test_cache_hold(0);
    return 0;
}


/* ---- case UW (RC49, opt-in TBAR_UNWAKE=<rounds>) -------------------------
 * Owner, Sandbox G 2026-11-21: after Yes in the uninstaller and a quick
 * switch to Notepad, the uninstaller's dialog came forward "a brief split
 * second" late.  The real watcher thread (tbar_test_start_uninst) on a
 * stand-in structure; each round another program (the -notepad child) has
 * the front, a dialog with control 711 is shown without activation, and
 * the time until it is the foreground is measured.  Old: the 250 ms loop
 * (about 125 ms on average, up to 250); new: woken by the show. */
static double uw_ms(LARGE_INTEGER a, LARGE_INTEGER b, LARGE_INTEGER f)
{
    return (double)(b.QuadPart - a.QuadPart) * 1000.0 / (double)f.QuadPart;
}

static void case_uw(int rounds)
{
    static LONG fake[32];
    static LONG *fake_ptr = fake;
    static BYTE code[128];
    static const BYTE glob[] = { 0x68, 0xC7, 0x02, 0x00, 0x00, 0xFF, 0x35 };
    static const BYTE fill[] = { 0x8B, 0x40, 0x2C, 0x8B, 0x4D, 0x08, 0x0F, 0xAF, 0x41, 0x30,
                                 0x8B, 0x4D, 0x08, 0x99, 0xF7, 0x79, 0x28 };
    static const BYTE flag[] = { 0x68, 0xC7, 0x02, 0x00, 0x00, 0xFF, 0x75, 0x08, 0xE8, 1, 2,
                                 3, 4, 0x83, 0xC4, 0x0C, 0x8B, 0x45, 0x08, 0xC7, 0x40, 0x38,
                                 0x01, 0x00, 0x00, 0x00 };
    LONG **gp = &fake_ptr;
    HANDLE np;
    HWND npw = NULL;
    HINSTANCE hi = GetModuleHandleA(NULL);
    LARGE_INTEGER fq;
    double sum = 0, worst = 0;
    int i, r, fronts = 0, behind = 0;

    QueryPerformanceFrequency(&fq);
    memcpy(code, glob, sizeof glob);
    memcpy(code + 7, &gp, sizeof gp);
    memcpy(code + 20, fill, sizeof fill);
    memcpy(code + 50, flag, sizeof flag);
    check("UW stand-in structure found", tbar_uninst_layout(code, code + sizeof code));
    fake[0x28 / 4] = 60;  fake[0x2C / 4] = 0;  fake[0x38 / 4] = 0;
    np = start_child("-notepad 420 320");
    for (i = 0; np && i < 40 && !(npw = FindWindowA("STATIC", "tbar I notepad")); i++) pump(50);
    pump(600);
    tbar_test_start_uninst();
    pump(600);
    for (r = 0; r < rounds && npw; r++) {
        LARGE_INTEGER t0, t1;
        HWND d;
        MSG m;
        double dt = -1;
        PostMessageA(npw, WM_APP, 0, 0);                /* the user goes to "Notepad" */
        pump(400);
        if (GetForegroundWindow() != npw) { printf("     round %d: Notepad not in front, skipped\n", r); continue; }
        Sleep(r * 37 % 250);                            /* any phase of the old 250 ms loop */
        d = CreateWindowExA(0, "#32770", "Remove Programs From Your Computer",
                            WS_POPUP | WS_CAPTION | WS_SYSMENU, 150, 150, 320, 200, NULL, NULL,
                            hi, NULL);
        CreateWindowExA(0, "Static", "", WS_CHILD | WS_VISIBLE, 10, 100, 200, 12, d,
                        (HMENU)(ULONG_PTR)711, hi, NULL);
        QueryPerformanceCounter(&t0);
        ShowWindow(d, SW_SHOWNOACTIVATE);
        for (;;) {
            while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
            QueryPerformanceCounter(&t1);
            if (GetForegroundWindow() == d) { dt = uw_ms(t0, t1, fq); break; }
            if (uw_ms(t0, t1, fq) > 1500) break;
            Sleep(1);
        }
        if (dt < 0) { behind++; printf("     round %d: still behind after 1.5 s\n", r); }
        else {
            fronts++;
            sum += dt;
            if (dt > worst) worst = dt;
            printf("     round %d: in front after %.0f ms\n", r, dt);
        }
        DestroyWindow(d);
        pump(400);                                      /* the watcher sees no dialog */
    }
    printf("        UW: %d rounds in front, %d behind; average %.0f ms, worst %.0f ms\n",
           fronts, behind, fronts ? sum / fronts : 0.0, worst);
    check("UW every dialog given the front", fronts > 0 && behind == 0);
    check("UW ... within 80 ms of its showing, every round (RC49; old: up to 250)",
          fronts > 0 && worst <= 80.0);
    if (npw) PostMessageA(npw, WM_CLOSE, 0, 0);
    if (np) { WaitForSingleObject(np, 3000); CloseHandle(np); }
}


int main(int argc, char **argv)
{
    if (argc > 2 && !strcmp(argv[1], "-send"))
        return send_child((HWND)(ULONG_PTR)strtoul(argv[2], NULL, 10));
    if (argc > 1 && !strcmp(argv[1], "-hold"))
        return hold_child();
    if (argc > 3 && !strcmp(argv[1], "-notepad"))
        return notepad_child(atoi(argv[2]), atoi(argv[3]));
    if (argc > 4 && !strcmp(argv[1], "-flyout"))
        return flyout_child((HWND)(ULONG_PTR)strtoul(argv[2], NULL, 10), atoi(argv[3]),
                            (HWND)(ULONG_PTR)strtoul(argv[4], NULL, 10));
    if (argc > 3 && !strcmp(argv[1], "-fgsend"))
        return fgsend_child((HWND)(ULONG_PTR)strtoul(argv[2], NULL, 10), atoi(argv[3]));
    return real_main(argc, argv);
}

static int real_main(int argc, char **argv)
{
    const tbar_probe *p = tbar_test_probe();
    const char *uninst = argc > 1 ? argv[1] : "..\\UNINST.EXE";
    WNDCLASSA wc;
    HWND mainw, gauge;
    HMENU sm;
    LONG prev;
    int i;

    setvbuf(stdout, NULL, _IONBF, 0);       /* HEAD crashes in R */
    g_held = CreateEventA(NULL, FALSE, FALSE, NULL);

    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = main_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = "IS3TbMain";
    RegisterClassA(&wc);
    wc.lpfnWndProc = gauge_proc;
    wc.cbWndExtra = 12;
    wc.lpszClassName = "ISBarCls";
    RegisterClassA(&wc);

    mainw = CreateWindowExA(0, "IS3TbMain", "tbar harness", WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX,
                            40, 40, 900, 600, NULL, NULL, wc.hInstance, NULL);
    gauge = CreateWindowExA(0, "ISBarCls", "", WS_CHILD, 10, 40, 200, 20, mainw, NULL,
                            wc.hInstance, NULL);
    sm = GetSystemMenu(mainw, FALSE);
    AppendMenuA(sm, MF_SEPARATOR, 0, NULL);
    AppendMenuA(sm, MF_STRING, 1000, "&About...");
    ShowWindow(mainw, SW_SHOWNOACTIVATE);
    /* The engine's timing: the watcher sees the window at once, before
     * Explorer has made its taskbar button, where ThumbBarAddButtons
     * still answers S_OK but the buttons are lost (Sandbox, 2026-11-17). */
    tbar_test_class("IS3TbMain");
    tbar_test_tick();
    {
        int early = p->button;
        pump(800);                                      /* the taskbar button */
        for (i = 0; i < 30 && !p->button; i++) { tbar_test_tick(); pump(100); }
        if (p->taskbar) {
            check("B no buttons before the taskbar button exists", !early);
            check("B buttons added at TaskbarButtonCreated", p->button && p->tbc == 1);
        }
    }
    if (!p->taskbar) {
        printf("skip: no ITaskbarList3 (before Windows 7)\n");
        DestroyWindow(mainw);
        return 0;
    }
    check("found the main window", p->main == mainw);
    if (getenv("TBAR_STARTDEFER")) {                /* opt-in: case DF only */
        case_df(mainw, atoi(getenv("TBAR_STARTDEFER")));
        printf("%d checks, %d failed\n", runs, fails);
        DestroyWindow(mainw);
        return fails != 0;
    }
    if (getenv("TBAR_REALCLICK")) {                 /* opt-in: case G only */
        case_g(mainw, getenv("TBAR_REALCLICK"));
        printf("%d checks, %d failed\n", runs, fails);
        DestroyWindow(mainw);
        return fails != 0;
    }

    if (getenv("TBAR_UNWAKE")) {                    /* opt-in: case UW only (RC49) */
        DestroyWindow(mainw);
        case_uw(atoi(getenv("TBAR_UNWAKE")));
        printf("%d checks, %d failed\n", runs, fails);
        return fails != 0;
    }

    {   /* E: from a lower integrity level */
        HANDLE ch = start_low(mainw);
        DWORD code = 0;
        int thumbs = p->thumbs, about = g_about, tbc = p->tbc;
        if (!ch) {
            printf("skip: E (no Low-integrity child: %lu)\n", GetLastError());
        } else {
            while (MsgWaitForMultipleObjects(1, &ch, FALSE, 10000, QS_ALLINPUT) == WAIT_OBJECT_0 + 1)
                pump(0);
            GetExitCodeProcess(ch, &code);
            CloseHandle(ch);
            pump(200);
            tbar_test_tick();
            check("E thumbnail request (0x323) from Low arrives", (code & 1) != 0);
            check("E peek request (0x326) from Low arrives", (code & 2) != 0);
            check("E both made (thumbnail composed, peek drawn)",
                  p->thumbs >= thumbs + 1 && p->peek_w > 0);
            check("E thumbnail click from Low arrives: About", (code & 4) && g_about == about + 1);
            check("E TaskbarButtonCreated from Low arrives", (code & 8) && p->tbc == tbc + 1);
            tbar_test_unhold();      /* its About click opens nothing here */
        }
    }

    {   /* V: a click while the taskbar (here: a child) is in front */
        int pass;
        for (pass = 0; pass < 3; pass++) {   /* 0 About, 1 About minimized, 2 Cancel */
            HANDLE ch;
            DWORD code = 0;
            int about = g_about, fw = p->forwards, rs = p->restores, cl = g_close;
            LONG st = GetWindowLongA(mainw, GWL_STYLE);
            if (pass == 2) {                        /* captioned: Cancel is its X */
                SetWindowLongA(mainw, GWL_STYLE, st | WS_CAPTION);
                SetWindowPos(mainw, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                             SWP_NOACTIVATE | SWP_FRAMECHANGED);
                tbar_test_tick();
            }
            if (pass == 1) {
                ShowWindow(mainw, SW_MINIMIZE);
                pump(300);
            }
            ch = start_fgsend(mainw, pass == 2 ? 2 : 1);
            if (!ch) { printf("skip: V (no child: %lu)\n", GetLastError()); break; }
            while (MsgWaitForMultipleObjects(1, &ch, FALSE, 10000, QS_ALLINPUT) == WAIT_OBJECT_0 + 1)
                pump(0);
            GetExitCodeProcess(ch, &code);
            CloseHandle(ch);
            pump(200);
            tbar_test_unhold();
            if (!(code & 1)) { printf("skip: V%d (the child could not take the front)\n", pass); continue; }
            printf("        V%d: brought forward %s\n", pass,
                   p->forward_plain ? "(plain SetForegroundWindow worked once)" : "(by the attached input)");
            if (pass == 2) {
                SetWindowLongA(mainw, GWL_STYLE, st);
                SetWindowPos(mainw, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                             SWP_NOACTIVATE | SWP_FRAMECHANGED);
                check("V Cancel click with another program in front: setup comes to the front "
                      "before its X (Exit Setup)",
                      (code & 2) && p->forwards == fw + 1 && g_close == cl + 1);
                g_close = cl;                   /* C / X count from zero */
                continue;
            }
            check(pass ? "V minimized: About click restores setup and brings it to the front"
                       : "V About click with another program in front: setup comes to the front",
                  (code & 2) && p->forwards == fw + 1 && g_about == about + 1);
            if (pass)
                check("V minimized: the restore went through restore_whole, not iconic after",
                      p->restores == rs + 1 && !IsIconic(mainw));
        }
        ShowWindow(mainw, SW_SHOWNOACTIVATE);
        pump(100);
    }

    {   /* I: the engine's shape (page owned through a hidden window owned by
         * the background); Notepad over the background in front; at the
         * click the shell's flyout is the foreground, then it goes and hands
         * the front back to Notepad (owner's RC4 Sandbox: with Notepad in
         * the way, setup did not take over the screen; HEAD: the hand-back
         * looked like the user's own choice and ended the follow-up) */
        HWND mid = CreateWindowExA(0, "#32770", "", WS_POPUP, 0, 0, 10, 10, mainw, NULL, NULL, NULL);
        HWND page = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Welcome",
                                    WS_POPUP | WS_CAPTION | WS_VISIBLE, 200, 150, 400, 300, mid,
                                    NULL, NULL, NULL);
        RECT mr;
        char args[96];
        HANDLE np;
        HWND npw = NULL;
        int pass;
        GetWindowRect(mainw, &mr);
        sprintf(args, "-notepad %ld %ld", mr.left + 30, mr.top + 30);
        np = start_child(args);
        for (i = 0; np && i < 40 && !(npw = FindWindowA("STATIC", "tbar I notepad")); i++) pump(50);
        pump(500);
        for (pass = 0; npw && pass < 6; pass++) {
            /* 0 About, 1 Cancel (the page's), 2 Cancel opening an unowned
             * Exit Setup (owner's RC5 Sandbox: Exit Setup over Notepad, the
             * background and page left under it), 3 the same with a
             * captioned background as large as its monitor, whose X opens
             * Exit Setup (owner's RC6 Sandbox: the taskbar Notepad brought
             * up stayed over the background until Resume) */
            HWND cb = NULL;
            HANDLE ch;
            DWORD code = 0, pid = 0;
            int ok_before, groups = p->fwd_groups, trays = p->fwd_trays, close0 = g_close;
            HWND tray = FindWindowA("Shell_TrayWnd", NULL);
            LONG st3 = GetWindowLongA(mainw, GWL_STYLE);
            RECT r3;
            GetWindowRect(mainw, &r3);
            /* 4, 5: the same background minimized, then the thumbnail's
             * About opening a real dialog owned by it (owner's RC7
             * Sandbox, T2: the taskbar stayed over the background and the
             * About box's OK was not focused); 5 with the box up and
             * nothing in it focused, as T2's was */
            if (pass >= 3) {
                MONITORINFO mi;
                memset(&mi, 0, sizeof mi);
                mi.cbSize = sizeof mi;
                GetMonitorInfoA(MonitorFromWindow(mainw, MONITOR_DEFAULTTONEAREST), &mi);
                g_iexit = NULL;
                g_iexit_on_close = pass == 3;
                g_idlg_on = pass >= 4;
                g_idlg_unfocus = pass == 5;
                SetWindowLongA(mainw, GWL_STYLE, st3 | WS_CAPTION);
                SetWindowPos(mainw, NULL, mi.rcMonitor.left, mi.rcMonitor.top,
                             mi.rcMonitor.right - mi.rcMonitor.left,
                             mi.rcMonitor.bottom - mi.rcMonitor.top,
                             SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
                take_front_test(page);                  /* the taskbar goes behind it */
                pump(600);
                tbar_test_tick();
                if (pass >= 4) {
                    ShowWindow(mainw, SW_MINIMIZE);
                    pump(600);
                }
            }
            if (pass >= 1 && pass <= 3) {
                cb = CreateWindowExA(0, "Button", "Cancel", WS_CHILD | WS_VISIBLE, 150, 200, 80, 24,
                                     page, (HMENU)9, NULL, NULL);
                tbar_test_tick();
            }
            if (pass == 2) {
                g_iexit = NULL;
                g_ipage_prev = (WNDPROC)SetWindowLongPtrA(page, GWLP_WNDPROC, (LONG_PTR)ipage_proc);
            }
            for (i = 0; i < 3 && GetForegroundWindow() != npw; i++) {  /* Notepad in front */
                DWORD ft = GetWindowThreadProcessId(GetForegroundWindow(), NULL);
                if (ft && AttachThreadInput(GetCurrentThreadId(), ft, TRUE)) {
                    SetForegroundWindow(npw);
                    AttachThreadInput(GetCurrentThreadId(), ft, FALSE);
                } else {
                    SetForegroundWindow(npw);
                }
                pump(200);
            }
            ok_before = GetForegroundWindow() == npw &&
                        (pass >= 4 ? IsIconic(mainw) : z_above(npw, mainw) && z_above(npw, page));
            if (pass == 3 && ok_before && !(tray && z_above(tray, mainw))) {
                printf("skip: I3 (the taskbar is not over the background with Notepad in front)\n");
                ok_before = 0;
            }
            sprintf(args, "-flyout %lu %d %lu", (unsigned long)(ULONG_PTR)mainw,
                    pass >= 1 && pass <= 3 ? 2 : 1, (unsigned long)(ULONG_PTR)npw);
            ch = ok_before ? start_child(args) : NULL;
            if (!ch) {
                printf("skip: I%d (Notepad not in front over setup, or no flyout child)\n", pass);
                if (pass == 2) SetWindowLongPtrA(page, GWLP_WNDPROC, (LONG_PTR)g_ipage_prev);
                if (pass >= 3) {
                    g_iexit_on_close = g_idlg_on = g_idlg_unfocus = 0;
                    if (IsIconic(mainw)) ShowWindow(mainw, SW_SHOWNOACTIVATE);
                    restore_i3(mainw, st3, &r3);
                    g_close = close0;
                }
                if (cb) DestroyWindow(cb);
                continue;
            }
            while (MsgWaitForMultipleObjects(1, &ch, FALSE, 10000, QS_ALLINPUT) == WAIT_OBJECT_0 + 1)
                pump(0);
            GetExitCodeProcess(ch, &code);
            CloseHandle(ch);
            pump(2700);                                 /* the follow-up's time */
            tbar_test_unhold();
            if (cb) DestroyWindow(cb);
            if (pass == 2) SetWindowLongPtrA(page, GWLP_WNDPROC, (LONG_PTR)g_ipage_prev);
            if ((code & 3) != 3) {
                printf("skip: I%d (flyout child: %lu)\n", pass, code);
                if (g_iexit) { DestroyWindow(g_iexit); g_iexit = NULL; }
                if (g_idlg) { DestroyWindow(g_idlg); g_idlg = NULL; }
                if (pass >= 3) {
                    g_iexit_on_close = g_idlg_on = g_idlg_unfocus = 0;
                    if (IsIconic(mainw)) ShowWindow(mainw, SW_SHOWNOACTIVATE);
                    restore_i3(mainw, st3, &r3);
                    g_close = close0;
                }
                continue;
            }
            if (pass >= 4) {
                int up = g_idlg != NULL;
                HWND ok = up ? GetDlgItem(g_idlg, IDOK) : NULL, f = GetFocus();
                printf("        I%d: About up %d, in front %d, focus on OK %d, restored %d, "
                       "background over Notepad %d, taskbar over the background %d, dropped %d, "
                       "focus fixed %d\n", pass, up, up && GetForegroundWindow() == g_idlg,
                       ok && f == ok, !IsIconic(mainw), z_above(mainw, npw),
                       tray && z_above(tray, mainw), p->fwd_trays - trays, p->fwd_focus);
                check(pass == 4 ? "I4 minimized monitor-sized background, About from the thumbnail "
                                  "with Notepad in the way: setup restored, About in front"
                                : "I5 the same, the box up with nothing focused: About in front",
                      up && !IsIconic(mainw) && GetForegroundWindow() == g_idlg &&
                      z_above(mainw, npw));
                check(pass == 4 ? "I4 ... its OK button focused"
                                : "I5 ... its OK button focused",
                      ok && f == ok && (SendMessageA(ok, BM_GETSTATE, 0, 0) & BST_FOCUS));
                check(pass == 4 ? "I4 ... and the taskbar under the background"
                                : "I5 ... and the taskbar under the background",
                      up && !(tray && z_above(tray, mainw)));
                if (g_idlg) SendMessageA(g_idlg, WM_COMMAND, IDOK, 0);
                g_idlg_on = g_idlg_unfocus = 0;
                restore_i3(mainw, st3, &r3);
                pump(300);
                continue;
            }
            if (pass == 3) {
                int up = g_iexit != NULL;
                printf("        I3: Exit Setup up %d, in front %d, background over Notepad %d, "
                       "taskbar over the background %d, dropped %d\n", up,
                       up && GetForegroundWindow() == g_iexit, z_above(mainw, npw),
                       tray && z_above(tray, mainw), p->fwd_trays - trays);
                check("I3 captioned monitor-sized background, its X from the thumbnail with Notepad "
                      "in the way: Exit Setup in front, setup over Notepad",
                      up && GetForegroundWindow() == g_iexit && z_above(mainw, npw));
                check("I3 ... and the taskbar back under the background (HEAD: over it until Resume)",
                      up && !(tray && z_above(tray, mainw)));
                printf("        I3: Exit Setup deactivated %d (longest gray %.0f ms, the "
                       "shell's hand-back), under the background %d after it was up\n",
                       g_iexit_deacts, g_iexit_gray_max, g_iexit_covered);
                check("I3 ... with no flicker of Exit Setup: never under the background once up "
                      "(owner's RC25 report; RC25: fwd_drop_tray's two activations raised it)",
                      up && !g_iexit_covered);
                g_iexit_on_close = 0;
                if (g_iexit) { DestroyWindow(g_iexit); g_iexit = NULL; }
                restore_i3(mainw, st3, &r3);
                g_close = close0;                       /* C / X count from zero */
                pump(300);
                continue;
            }
            if (GetForegroundWindow()) GetWindowThreadProcessId(GetForegroundWindow(), &pid);
            printf("        I%d: front %s, background over Notepad %d, page over it %d, "
                   "way noted %d, retakes %d\n",
                   pass, pid == GetCurrentProcessId() ? "setup" : "another program",
                   z_above(mainw, npw), z_above(page, npw), p->fwd_way, p->fwd_retakes);
            if (pass == 2) {
                int up = g_iexit != NULL;
                printf("        I2: Exit Setup up %d, in front %d, over the page %d, "
                       "stacked %d\n", up, up && GetForegroundWindow() == g_iexit,
                       up && z_above(g_iexit, page), p->fwd_groups - groups);
                check("I Cancel opens an unowned Exit Setup, Notepad in the way: Exit Setup in front",
                      up && GetForegroundWindow() == g_iexit);
                check("I ... and the background and page over Notepad, under Exit Setup "
                      "(HEAD: left under Notepad)",
                      up && z_above(mainw, npw) && z_above(page, npw) && z_above(g_iexit, page));
                printf("        I2: Exit Setup deactivated %d (longest gray %.0f ms), under the "
                       "background %d after it was up\n",
                       g_iexit_deacts, g_iexit_gray_max, g_iexit_covered);
                check("I ... with no flicker of Exit Setup: never under the background once up",
                      up && !g_iexit_covered);
                if (g_iexit) { DestroyWindow(g_iexit); g_iexit = NULL; }
                pump(100);
                continue;
            }
            check(pass ? "I Cancel, Notepad in the way, flyout hands it the front: setup in front, whole"
                       : "I About, Notepad in the way, flyout hands it the front: setup in front, whole",
                  pid == GetCurrentProcessId() && z_above(mainw, npw) && z_above(page, npw));
        }
        if (np) {
            if (npw) PostMessageA(npw, WM_CLOSE, 0, 0);
            WaitForSingleObject(np, 3000);
            TerminateProcess(np, 0);
            CloseHandle(np);
        }
        if (!npw) printf("skip: I (no Notepad stand-in)\n");
        DestroyWindow(page);
        DestroyWindow(mid);
        pump(100);
    }

    {   /* R: hidden and shown again, then a click */
        int about = g_about;
        ShowWindow(mainw, SW_HIDE);
        tbar_test_tick();
        ShowWindow(mainw, SW_SHOWNOACTIVATE);
        for (i = 0; i < 30 && !p->button; i++) { tbar_test_tick(); pump(100); }
        SendMessageA(mainw, WM_COMMAND, MAKEWPARAM(1, 0x1800), 0);
        pump(100);
        tbar_test_unhold();          /* nothing it opens comes here */
        check("R shown again: found, one subclass (the click gives one About)",
              p->main == mainw && g_about == about + 1);
    }

    tbar_test_tick();
    check("P no gauge: no progress", p->state == 0);
    SendMessageA(gauge, 0x491, 40, 0);
    ShowWindow(gauge, SW_SHOW);
    tbar_test_tick();
    check("P gauge at 40: green 40", p->state == 2 && p->value == 40);
    SendMessageA(gauge, 0x491, 55, 0);
    tbar_test_tick();
    check("P follows the gauge: 55", p->state == 2 && p->value == 55);
    prev = tbar_box(MB_YESNO | MB_ICONQUESTION);
    tbar_test_tick();
    check("P a question box up: yellow (paused)", p->state == 8 && p->value == 55);
    tbar_box_end(prev);
    prev = tbar_box(MB_ICONHAND);
    tbar_test_tick();
    check("P a Critical Stop box up: red", p->state == 4 && p->value == 55);
    tbar_box_end(prev);
    tbar_test_tick();
    check("P box closed: green again", p->state == 2);
    prev = tbar_box(MB_OK);
    tbar_test_tick();
    check("P a box with no icon changes nothing", p->state == 2);
    tbar_box_end(prev);
    {
        HWND prompt = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Setup Needs The Next Disk",
                                      WS_POPUP | WS_CAPTION, 120, 120, 200, 80, mainw, NULL,
                                      wc.hInstance, NULL);
        ShowWindow(prompt, SW_SHOWNOACTIVATE);
        tbar_test_tick();
        check("P the next-disk prompt up during the copy: yellow", p->state == 8 && p->value == 55);
        DestroyWindow(prompt);
        tbar_test_tick();
        check("P prompt gone: green again", p->state == 2);
    }
    {   /* Y (owner 2026-11-17): yellow for a read-only or in-use file met
         * during the copy.  Read-only: the engine's DIALOG 10400 "Read Only
         * File Detected" (Yes / No / Cancel, _isres.dll); in use: no engine
         * prompt -- the script's own box ("A version of %s is currently in
         * use.", STRING 11624), unowned as the engine's boxes are, here
         * with no icon (an icon adds tbar_box's yellow too). */
        HWND ro = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Read Only File Detected",
                                  WS_POPUP | WS_CAPTION, 120, 120, 260, 120, mainw, NULL,
                                  wc.hInstance, NULL), box;
        CreateWindowExA(0, "Button", "&Yes", WS_CHILD | WS_VISIBLE, 10, 60, 60, 24, ro,
                        (HMENU)(ULONG_PTR)IDOK, wc.hInstance, NULL);
        CreateWindowExA(0, "Button", "Cancel", WS_CHILD | WS_VISIBLE, 150, 60, 60, 24, ro,
                        (HMENU)(ULONG_PTR)IDCANCEL, wc.hInstance, NULL);
        ShowWindow(ro, SW_SHOWNOACTIVATE);
        tbar_test_tick();
        check("Y \"Read Only File Detected\" during the copy: yellow",
              p->state == 8 && p->value == 55);
        DestroyWindow(ro);
        tbar_test_tick();
        check("Y read-only prompt answered: green again", p->state == 2);
        prev = tbar_box(MB_OK);                         /* no icon: no color of its own */
        box = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Setup", WS_POPUP | WS_CAPTION,
                              120, 120, 260, 100, NULL, NULL, wc.hInstance, NULL);
        ShowWindow(box, SW_SHOWNOACTIVATE);
        tbar_test_tick();
        check("Y \"currently in use\" box (no icon, unowned) during the copy: yellow",
              p->state == 8 && p->value == 55);
        DestroyWindow(box);
        tbar_box_end(prev);
        tbar_test_tick();
        check("Y in-use box answered: green again", p->state == 2);
    }
    ShowWindow(gauge, SW_HIDE);
    prev = tbar_box(MB_ICONSTOP);
    tbar_test_tick();
    check("P no gauge (not copying), Critical Stop box: no color", p->state == 0);
    tbar_box_end(prev);
    tbar_test_tick();
    check("P then no progress", p->state == 0);
    {   /* the engine's copy: its thread decompresses without pumping */
        HANDLE ev = CreateEventA(NULL, TRUE, FALSE, NULL);
        HANDLE th = CreateThread(NULL, 0, busy_gauge, ev, 0, NULL);
        DWORD t0;
        WaitForSingleObject(ev, 5000);
        t0 = GetTickCount();
        tbar_test_tick();
        check("P a busy engine thread's gauge at 70: green 70, no wait",
              p->state == 2 && p->value == 70 && GetTickCount() - t0 < 90);
        WaitForSingleObject(th, 5000);
        CloseHandle(th);
        CloseHandle(ev);
        tbar_test_tick();
        check("P busy gauge gone: no progress", p->state == 0);
    }

    tbar_direct(mainw, 30);
    check("L the launcher's gauge at 30: green 30", p->state == 2 && p->value == 30);
    prev = tbar_box(MB_ICONSTOP);
    check("L an error box while extracting: red", p->state == 4 && p->value == 30);
    tbar_box_end(prev);
    check("L box closed: green again", p->state == 2 && p->value == 30);
    tbar_direct(mainw, -1);
    check("L the launcher's dialog closing: off", p->state == 0);

    /* ---- C: the Cancel button; T: the thumbnail ---- */
    check("C no dialog with a Cancel: Cancel grayed", p->cancel_on == 0);
    {
        HWND page = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Welcome",
                                    WS_POPUP | WS_CAPTION, 160, 140, 220, 120, mainw, NULL,
                                    wc.hInstance, NULL);
        /* As _isres.dll's 12xxx pages: Cancel is id 9, and a hidden id 2 "C". */
        HWND cancel = CreateWindowExA(0, "Button", "Cancel", WS_CHILD | WS_VISIBLE, 120, 70, 80,
                                      24, page, (HMENU)(ULONG_PTR)9, wc.hInstance, NULL);
        int w = 0, h = 0, made, wakes0 = 0;
        CreateWindowExA(0, "Button", "C", WS_CHILD, 0, 0, 10, 10, page,
                        (HMENU)(ULONG_PTR)IDCANCEL, wc.hInstance, NULL);
        g_page_prev = (WNDPROC)SetWindowLongPtrA(page, GWLP_WNDPROC, (LONG_PTR)page_proc);
        ShowWindow(page, SW_SHOWNOACTIVATE);
        pump(300);
        tbar_test_tick();
        check("C a wizard page with Cancel up: Cancel enabled", p->cancel_on == 1);
        SendMessageA(mainw, WM_COMMAND, MAKEWPARAM(2, 0x1800), 0);
        pump(200);
        tbar_test_unhold();          /* nothing it opens comes here */
        check("C no caption (fullscreen background): its click presses the page's Cancel (id 9)",
              g_page_cancel == 1 && g_page_c2 == 0 && g_close == 0 && !p->cancel_close);
        {   /* X: a captioned background with Close: its X instead */
            LONG st = GetWindowLongA(mainw, GWL_STYLE);
            SetWindowLongA(mainw, GWL_STYLE, st | WS_CAPTION);
            SetWindowPos(mainw, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                         SWP_NOACTIVATE | SWP_FRAMECHANGED);
            tbar_test_tick();
            wakes0 = p->wakes;
            SendMessageA(mainw, WM_COMMAND, MAKEWPARAM(2, 0x1800), 0);
            pump(200);
            check("X captioned background: the click is its X (SC_CLOSE), not the page's Cancel",
                  p->cancel_on == 1 && g_close == 1 && g_page_cancel == 1 && p->cancel_close);
            {   /* H (owner's Sandbox 2026-11-17: a moment before both grayed):
                 * the click grays both at the watcher's next look, woken at
                 * once, before Exit Setup is up (here it never comes). */
                tbar_test_tick();
                check("H the Cancel click woke the watcher (HEAD: no wake)", p->wakes == wakes0 + 1);
                check("H right after the click: both grayed before Exit Setup is up (HEAD: both live)",
                      p->cancel_on == 0 && p->about_on == 0);
                SendMessageA(mainw, WM_COMMAND, MAKEWPARAM(2, 0x1800), 0);
                pump(50);
                check("H a second click while held passes nothing on", g_close == 1);
                pump(2100);
                tbar_test_tick();
                check("H nothing came of it: both live again after 2 s",
                      p->cancel_on == 1 && p->about_on == 1);
            }
            {   /* F (owner's Sandbox 2026-11-17): the Finish page has no Cancel */
                ShowWindow(cancel, SW_HIDE);
                tbar_test_tick();
                check("F captioned background, the page has no Cancel (Finish): Cancel grayed "
                      "(HEAD: live, the X)", p->cancel_on == 0);
                ShowWindow(cancel, SW_SHOW);
                tbar_test_tick();
                check("F its Cancel back: live again", p->cancel_on == 1);
            }
            {   /* K (owner's RC26 Sandbox, 2026-11-20): Rugrats' "Confirm New
                 * Directory" (_isres.dll 12004: Yes 6, No 7, no Cancel) over
                 * the Choose Destination page: Cancel stayed live.  Owned by
                 * the page (the page disabled), by the background, by
                 * nothing, and with the page hidden. */
                static const char *const how[4] = { "owned by the page", "owned by the background",
                                                    "unowned", "the page hidden" };
                int k;
                for (k = 0; k < 4; k++) {
                    HWND owner = k == 0 ? page : k == 1 ? mainw : NULL, cf;
                    char s[160];
                    cf = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Confirm New Directory",
                                         WS_POPUP | WS_CAPTION | WS_VISIBLE, 200, 170, 200, 100,
                                         owner, NULL, wc.hInstance, NULL);
                    CreateWindowExA(0, "Button", "&Yes", WS_CHILD | WS_VISIBLE, 10, 40, 60, 24, cf,
                                    (HMENU)(ULONG_PTR)6, wc.hInstance, NULL);
                    CreateWindowExA(0, "Button", "&No", WS_CHILD | WS_VISIBLE, 80, 40, 60, 24, cf,
                                    (HMENU)(ULONG_PTR)7, wc.hInstance, NULL);
                    if (k == 3) ShowWindow(page, SW_HIDE);
                    EnableWindow(page, FALSE);                    /* modal over the page */
                    pump(100);
                    tbar_test_tick();
                    sprintf(s, "K Confirm New Directory (Yes / No, no Cancel), %s: Cancel grayed",
                            how[k]);
                    check(s, p->cancel_on == 0);
                    DestroyWindow(cf);
                    EnableWindow(page, TRUE);
                    if (k == 3) ShowWindow(page, SW_SHOWNOACTIVATE);
                    pump(100);
                    tbar_test_tick();
                }
                {   /* K5: modal on the background (it disabled), the page
                     * enabled and raised over the box (z-order alone picked
                     * the page and its Cancel) */
                    HWND cf = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Confirm New Directory",
                                              WS_POPUP | WS_CAPTION | WS_VISIBLE, 200, 170, 200, 100,
                                              mainw, NULL, wc.hInstance, NULL);
                    CreateWindowExA(0, "Button", "&Yes", WS_CHILD | WS_VISIBLE, 10, 40, 60, 24, cf,
                                    (HMENU)(ULONG_PTR)6, wc.hInstance, NULL);
                    EnableWindow(mainw, FALSE);
                    SetWindowPos(page, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                    pump(100);
                    tbar_test_tick();
                    check("K5 the same, modal on the background, the page raised over it: Cancel "
                          "grayed (RC26: live, the page's)", p->cancel_on == 0);
                    DestroyWindow(cf);
                    EnableWindow(mainw, TRUE);
                    pump(100);
                    tbar_test_tick();
                }
                check("K closed: Cancel live again", p->cancel_on == 1);
            }
            EnableMenuItem(GetSystemMenu(mainw, FALSE), SC_CLOSE, MF_BYCOMMAND | MF_GRAYED);
            tbar_test_tick();
            SendMessageA(mainw, WM_COMMAND, MAKEWPARAM(2, 0x1800), 0);
            pump(200);
            tbar_test_unhold();          /* nothing it opens comes here */
            check("X its Close grayed: the page's Cancel again", g_close == 1 && g_page_cancel == 2);
            GetSystemMenu(mainw, TRUE);                     /* back to the default menu */
            sm = GetSystemMenu(mainw, FALSE);
            AppendMenuA(sm, MF_SEPARATOR, 0, NULL);
            AppendMenuA(sm, MF_STRING, 1000, "&About...");
            SetWindowLongA(mainw, GWL_STYLE, st);
            SetWindowPos(mainw, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                         SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }
        {   /* the background disabled under a modal prompt */
            HWND ex = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Exit Setup",
                                      WS_POPUP | WS_CAPTION, 200, 180, 200, 100, mainw, NULL,
                                      wc.hInstance, NULL);
            HWND ok;
            CreateWindowExA(0, "Button", "&Resume", WS_CHILD | WS_VISIBLE, 10, 40, 80, 24, ex,
                            (HMENU)(ULONG_PTR)IDOK, wc.hInstance, NULL);
            CreateWindowExA(0, "Button", "E&xit Setup", WS_CHILD | WS_VISIBLE, 100, 40, 80, 24, ex,
                            (HMENU)(ULONG_PTR)IDCANCEL, wc.hInstance, NULL);
            EnableWindow(mainw, FALSE);
            ShowWindow(ex, SW_SHOWNOACTIVATE);
            tbar_test_tick();
            check("D Exit Setup up (background disabled): Cancel grayed, never \"Exit Setup\"",
                  p->cancel_on == 0);
            DestroyWindow(ex);
            ex = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Setup Needs The Next Disk",
                                 WS_POPUP | WS_CAPTION, 200, 180, 200, 100, mainw, NULL,
                                 wc.hInstance, NULL);
            ok = CreateWindowExA(0, "Button", "Cancel", WS_CHILD | WS_VISIBLE, 100, 40, 80, 24, ex,
                                 (HMENU)(ULONG_PTR)9, wc.hInstance, NULL);
            (void)ok;
            ShowWindow(ex, SW_SHOWNOACTIVATE);
            tbar_test_tick();
            check("D the next-disk prompt (id 9 Cancel), background disabled: Cancel enabled",
                  p->cancel_on == 1);
            DestroyWindow(ex);
            EnableWindow(mainw, TRUE);
            tbar_test_tick();
        }
        prev = tbar_box(MB_YESNO | MB_ICONQUESTION);
        tbar_test_tick();
        check("C a message box up: Cancel grayed", p->cancel_on == 0);
        tbar_box_end(prev);
        tbar_test_tick();
        check("Q box closed: Cancel enabled again", p->cancel_on == 1);
        prev = tbar_box(MB_OK);                         /* no icon: no color, still a box */
        tbar_test_tick();
        check("Q a message box with no icon: Cancel grayed (HEAD: enabled)", p->cancel_on == 0);
        tbar_box_end(prev);
        tbar_test_tick();
        check("Q closed: Cancel enabled again", p->cancel_on == 1);
        EnableWindow(cancel, FALSE);
        tbar_test_tick();
        check("C the page's Cancel disabled: Cancel grayed", p->cancel_on == 0);
        EnableWindow(cancel, TRUE);

        check("T the main window's taskbar picture is ours (DWM)", p->iconic == 1);
        {   /* J (owner's Sandbox 2026-11-17: Alt+Tab blank): Windows 11's
             * Alt+Tab keeps a blank tile when the answer takes over ~20 ms
             * (host probe: 15 ms shown, 30 ms black), and composing a
             * monitor-sized background took 24 ms.  With a page in front
             * the answer draws the page alone: no composition. */
            int thumbs = p->thumbs;
            made = tbar_test_thumb(200, 120, 1, &w, &h);
            check("J page in front: the thumbnail is made without composing the scene (HEAD: composed)",
                  made && p->thumbs == thumbs && p->direct && p->drew == page);
        }
        {   /* J: ... nor waits while the watcher composes (its lock held
             * 400 ms on another thread) */
            HANDLE th = CreateThread(NULL, 0, hold_cache, NULL, 0, NULL);
            LARGE_INTEGER f, a, b;
            double ms;
            WaitForSingleObject(g_held, 2000);
            QueryPerformanceFrequency(&f);
            QueryPerformanceCounter(&a);
            made = tbar_test_thumb(200, 120, 1, &w, &h);
            QueryPerformanceCounter(&b);
            ms = (b.QuadPart - a.QuadPart) * 1000.0 / f.QuadPart;
            printf("     thumbnail with the composition lock held elsewhere: %.1f ms\n", ms);
            check("J ... nor waits for the watcher's composition (lock held 400 ms: answered in < 100 ms)",
                  made && p->drew == page && ms < 100.0);
            WaitForSingleObject(th, 3000);
            CloseHandle(th);
        }
        {   /* Z (owner's Sandbox 2026-11-17: Alt+Tab still blank): the watcher
             * hands DWM the thumbnail before it asks, at DWM's own size
             * (found by trying, here before any request), and again when
             * what is in front changes; nothing is invalidated meanwhile. */
            int pushes = p->pushes, invals = p->invals, asked = p->asked;
            int k;
            for (k = 0; k < 5; k++) tbar_test_tick();
            printf("     pushed %d, DWM size %dx%d, invalidated %d, asked %d\n",
                   p->pushes - pushes, p->cap_w, p->cap_h, p->invals - invals, p->asked - asked);
            check("Z the thumbnail is pushed ahead of any request (HEAD: only invalidated)",
                  p->pushes > pushes && p->cap_w > 0 && p->cap_h > 0 && p->cap_w <= 1024 &&
                  p->cap_h <= 1024);
            check("Z ... and the pictures are not invalidated meanwhile (no peek up)",
                  p->invals == invals);
            check("Z the pushed thumbnail is the page drawn by itself", p->drew == page);
            pushes = p->pushes;
            ShowWindow(page, SW_HIDE);
            tbar_test_tick();
            check("Z what is in front changed: pushed again at the next pass", p->pushes == pushes + 1);
            ShowWindow(page, SW_SHOWNOACTIVATE);
            pump(300);                  /* its repaint, before T counts paints */
            tbar_test_tick();
        }
        made = tbar_test_thumb(200, 120, 1, &w, &h);
        printf("     thumbnail %dx%d from a %dx%d composition; focus %ld,%ld-%ld,%ld crop %ld,%ld-%ld,%ld\n",
               w, h, p->cache_w, p->cache_h, p->focus.left, p->focus.top, p->focus.right,
               p->focus.bottom, p->crop.left, p->crop.top, p->crop.right, p->crop.bottom);
        check("T thumbnail made, within 200 x 120", made && w <= 200 && h <= 120 && w > 0 && h > 0);
        check("T exactly the page at its own shape (220 x 120 -> 200 x 109), drawn by itself",
              made && p->drawn.right - p->drawn.left == 200 &&
              (p->drawn.bottom - p->drawn.top == 109 || p->drawn.bottom - p->drawn.top == 110) &&
              p->direct);
        check("T the bitmap is exactly the size asked for (200 x 120: nothing to stretch)",
              made && w == 200 && h == 120);
        check("T the page centered, the rest transparent",
              p->drawn.top >= 4 && p->drawn.top <= 6 && p->corner_alpha == 0 &&
              p->centre_alpha == 255);
        {
            int before = g_page_paints, blits = p->blits;
            made = tbar_test_thumb(200, 120, 1, &w, &h);
            pump(100);
            check("T read from the windows' own surfaces: the page gets no paint message",
                  made && p->blits > blits && g_page_paints == before);
            printf("     paints to the page during the thumbnail: %d, surface reads %d, PrintWindow %d\n",
                   g_page_paints - before, p->blits - blits, p->prints);
        }
        check("T the foremost window is the page (its place in the composition)",
              p->focus.right - p->focus.left > 0 && p->focus.right - p->focus.left < p->cache_w);
        check("T no background around it", EqualRect(&p->crop, &p->focus));
        {   /* PK (owner, RC43 Sandbox 2R): the directory picker (an old-style
             * file dialog: lst2 0x461 + cmb2 0x471) is shown over its page;
             * any other box over the page still alone ("leave other rules
             * alone") */
            RECT pr, kr, u;
            HWND pk, bx;
            int pairs = p->pairs, uw, uh, dw, dh;
            GetWindowRect(page, &pr);
            pk = CreateWindowExA(0, "#32770", "Choose Directory", WS_POPUP | WS_CAPTION,
                                 pr.left + 60, pr.top + 40, 180, 140, page, NULL,
                                 wc.hInstance, NULL);
            CreateWindowExA(0, "ListBox", "", WS_CHILD | WS_VISIBLE, 10, 10, 100, 60, pk,
                            (HMENU)(ULONG_PTR)0x461, wc.hInstance, NULL);
            CreateWindowExA(0, "ComboBox", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
                            10, 80, 100, 100, pk, (HMENU)(ULONG_PTR)0x471, wc.hInstance, NULL);
            ShowWindow(pk, SW_SHOWNOACTIVATE);
            pump(300);
            GetWindowRect(pk, &kr);
            UnionRect(&u, &pr, &kr);
            uw = u.right - u.left;
            uh = u.bottom - u.top;
            made = tbar_test_thumb(200, 120, 1, &w, &h);
            dw = p->drawn.right - p->drawn.left;
            dh = p->drawn.bottom - p->drawn.top;
            printf("     picker over the page: union %dx%d, drawn %dx%d\n", uw, uh, dw, dh);
            check("PK the picker in front: drawn with its page (RC44; HEAD: the picker alone)",
                  made && p->pairs == pairs + 1 && p->drew == pk);
            check("PK ... at the shape of both together",
                  made && dw > 0 && dh > 0 &&
                  abs(dw * uh - dh * uw) <= 2 * (uw > uh ? uw : uh));
            {   /* NB (owner, SB-4 2026-12-01): Map Network Drive (owned by the
                 * picker, its own taskbar button) and its Browse For Folder:
                 * setup's thumbnail stays the picker over its page */
                HWND mn = CreateWindowExA(WS_EX_APPWINDOW, "Static", "Map Network Drive",
                                          WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_DISABLED,
                                          pr.left + 80, pr.top + 60, 160, 120, pk, NULL,
                                          wc.hInstance, NULL);
                HWND bf = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Browse For Folder",
                                          WS_POPUP | WS_CAPTION | WS_SYSMENU, pr.left + 100,
                                          pr.top + 80, 120, 140, mn, NULL, wc.hInstance, NULL);
                int pairs2 = p->pairs;
                EnableWindow(pk, FALSE);
                ShowWindow(mn, SW_SHOWNOACTIVATE);
                ShowWindow(bf, SW_SHOWNOACTIVATE);
                pump(300);
                made = tbar_test_thumb(200, 120, 1, &w, &h);
                check("NB Browse For Folder of a window with its own button: the picker is the "
                      "thumbnail (CHK52: Browse For Folder)",
                      made && p->drew == pk && p->pairs == pairs2 + 1);
                pairs += p->pairs - pairs2;               /* PK's count goes on */
                DestroyWindow(bf);
                DestroyWindow(mn);
                EnableWindow(pk, TRUE);
                pump(200);
            }
            DestroyWindow(pk);
            bx = CreateWindowExA(0, "#32770", "Confirm", WS_POPUP | WS_CAPTION,
                                 pr.left + 60, pr.top + 40, 180, 90, page, NULL,
                                 wc.hInstance, NULL);
            ShowWindow(bx, SW_SHOWNOACTIVATE);
            pump(300);
            made = tbar_test_thumb(200, 120, 1, &w, &h);
            check("PK another box over the page: still shown alone",
                  made && p->pairs == pairs + 1 && p->drew == bx);
            DestroyWindow(bx);
            pump(300);
            tbar_test_tick();
        }
        {   /* K: the peek (owner's Sandbox 2026-11-17: blurry, a ghost page,
             * not live).  Stale pixels on the background's surface, as
             * something once drawn there and never painted over: red,
             * drawn straight into its DC with nothing invalidated. */
            HDC dc = GetDC(mainw);
            HBRUSH red = CreateSolidBrush(RGB(255, 0, 0));
            RECT stale = { 100, 90, 320, 200 };
            COLORREF c = 0;
            int pw = 0, ph = 0, inv;
            FillRect(dc, &stale, red);
            ReleaseDC(mainw, dc);
            DeleteObject(red);
            GdiFlush();
            made = tbar_test_peek(&pw, &ph, 105, 95, &c);
            check("K the peek is the window's own size (900 x 600), not the 1280 cache or the client",
                  made && pw == 900 && ph == 600);
            check("K the peek's background is drawn fresh: no stale pixels (ghost)",
                  made && c != RGB(255, 0, 0));
            inv = p->invals;
            tbar_test_tick(); tbar_test_tick(); tbar_test_tick();
            check("K while the peek is up, a new picture is asked for every tick",
                  p->invals >= inv + 3);
            printf("     peek %dx%d, pixel at the stale spot %06lX, new pictures asked %d in 3 ticks\n",
                   pw, ph, (unsigned long)c, p->invals - inv);
            InvalidateRect(mainw, NULL, TRUE);
            pump(100);
        }
        {   /* N: the peek of a minimized setup (owner's Sandbox 2026-11-17:
             * the scene shrunk to a sliver at the screen's top left, sized
             * from the minimized window's rectangle).  The picture is taken
             * as it goes down and comes at the window's own size. */
            int pw = 0, ph = 0, thumbs = p->thumbs;
            COLORREF c = 0;
            RECT ir;
            RECT pagef = p->focus;
            SendMessageA(mainw, WM_SYSCOMMAND, SC_MINIMIZE, 0);  /* as the taskbar does */
            pump(200);
            GetWindowRect(mainw, &ir);
            check("N minimized: its picture was taken on the way down",
                  IsIconic(mainw) && p->thumbs == thumbs + 1 && p->full_w == 900 && p->full_h == 600);
            check("N ... with the page in it (taken before Windows hides owned windows)",
                  EqualRect(&p->focus, &pagef));
            made = tbar_test_peek(&pw, &ph, 450, 300, &c);
            check("N the minimized peek is the window's own size (900 x 600), not its icon's",
                  made && pw == 900 && ph == 600);
            printf("     minimized rect %ldx%ld, peek %dx%d, center %06lX, focus %ld,%ld-%ld,%ld, page %s\n",
                   ir.right - ir.left, ir.bottom - ir.top, pw, ph, (unsigned long)c,
                   p->focus.left, p->focus.top, p->focus.right, p->focus.bottom,
                   IsWindowVisible(page) ? "visible" : "hidden");
            ShowWindow(mainw, SW_RESTORE);
            pump(200);
            /* Minimized without SC_MINIMIZE (Show Desktop; owner's Sandbox
             * 2026-11-17: the bare background became the thumbnail): by
             * then Windows has hidden the page, so the picture must come
             * from the watcher's, under a second old.  The page moves
             * first, so the SC_MINIMIZE picture above is out of date. */
            {
                RECT moved;
                int kept = p->kept, i, tw = 0, th = 0;
                SetWindowPos(page, NULL, 400, 300, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                pump(100);
                for (i = 0; i < 4; i++) tbar_test_tick();
                check("N the watcher keeps a picture (once a second, 4 ticks)", p->kept == kept + 1);
                moved = p->focus;
                ShowWindow(mainw, SW_MINIMIZE);         /* as Show Desktop: no SC_MINIMIZE */
                pump(200);
                check("N minimized without SC_MINIMIZE: the page is still in the picture, where it moved",
                      IsIconic(mainw) && EqualRect(&p->focus, &moved) && moved.left != pagef.left);
                made = tbar_test_thumb(200, 120, 1, &tw, &th);
                check("N ... and the minimized thumbnail is that page, not the background",
                      made && EqualRect(&p->crop, &moved));
                made = tbar_test_peek(&pw, &ph, 450, 300, &c);
                check("N ... the peek full size (900 x 600)", made && pw == 900 && ph == 600);
                ShowWindow(mainw, SW_RESTORE);
                pump(200);
                SetWindowPos(page, NULL, 160, 140, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                pump(100);
            }
            made = tbar_test_thumb(200, 120, 1, &w, &h);    /* the page in front again */
        }
        {   /* S: windows the thumbnail leaves out */
            HWND ex = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Exit Setup",
                                      WS_POPUP | WS_CAPTION, 300, 200, 200, 100, NULL, NULL,
                                      wc.hInstance, NULL);       /* unowned, as the engine's */
            HWND ab;
            ShowWindow(ex, SW_SHOWNOACTIVATE);
            made = tbar_test_thumb(200, 120, 1, &w, &h);
            check("S an unowned Exit Setup (own taskbar button) is not in the main thumbnail",
                  made && p->drew == page);
            DestroyWindow(ex);
            ab = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "About InstallShield",
                                 WS_POPUP | WS_CAPTION, 300, 200, 200, 100, mainw, NULL,
                                 wc.hInstance, NULL);            /* owned by the background */
            ShowWindow(ab, SW_SHOWNOACTIVATE);
            made = tbar_test_thumb(200, 120, 1, &w, &h);
            check("S the About box does not take over the thumbnail",
                  made && p->drew == page);
            DestroyWindow(ab);
            ab = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Setup Needs The Next Disk",
                                 WS_POPUP | WS_CAPTION, 300, 200, 200, 100, mainw, NULL,
                                 wc.hInstance, NULL);            /* an owned prompt still is */
            ShowWindow(ab, SW_SHOWNOACTIVATE);
            made = tbar_test_thumb(200, 120, 1, &w, &h);
            check("S an owned prompt in front is the thumbnail",
                  made && p->drew == ab && p->direct);
            DestroyWindow(ab);
        }
        DestroyWindow(page);
        ShowWindow(gauge, SW_HIDE);
        made = tbar_test_thumb(200, 120, 1, &w, &h);
        check("T nothing in front: the whole background",
              made && p->crop.left == 0 && p->crop.top == 0 && p->crop.right == p->cache_w &&
              p->crop.bottom == p->cache_h);
    }

    check("B the About button is on the thumbnail", p->button);
    check("O both buttons close the thumbnail on a click (DISMISSONCLICK)",
          (p->about_flags & 0x2) && (p->cancel_flags & 0x2));
    {
        int about = g_about;                            /* E and R clicked too */
        SendMessageA(mainw, WM_COMMAND, MAKEWPARAM(1, 0x1800), 0);
        pump(200);
        tbar_test_unhold();          /* nothing it opens comes here */
        check("B its click reaches the window as WM_SYSCOMMAND 1000", g_about == about + 1);
    }
    {   /* A (owner's Sandbox 2026-11-17): About grayed while its box is up */
        HWND ab;
        int about;
        tbar_test_tick();
        check("A no About box: the About button is enabled", p->about_on == 1);
        ab = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "About InstallShield",
                             WS_POPUP | WS_CAPTION, 300, 200, 200, 100, mainw, NULL,
                             GetModuleHandleA(NULL), NULL);
        ShowWindow(ab, SW_SHOWNOACTIVATE);
        tbar_test_tick();
        check("A About box up: the About button is grayed", p->about_on == 0);
        about = g_about;
        SendMessageA(mainw, WM_COMMAND, MAKEWPARAM(1, 0x1800), 0);
        pump(200);
        tbar_test_unhold();          /* nothing it opens comes here */
        check("A a click while it is up opens no second About", g_about == about);
        DestroyWindow(ab);
        tbar_test_tick();
        check("A box closed: the About button is enabled again", p->about_on == 1);
        {   /* W (owner 2026-11-17: the delay fix for About and its box too):
             * an About click grays both at once, the box keeps both grayed
             * (also when not modal), closed: both live. */
            HWND pg = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Welcome",
                                      WS_POPUP | WS_CAPTION, 160, 140, 220, 120, mainw, NULL,
                                      GetModuleHandleA(NULL), NULL);
            int wk;
            CreateWindowExA(0, "Button", "Cancel", WS_CHILD | WS_VISIBLE, 120, 70, 80, 24, pg,
                            (HMENU)(ULONG_PTR)9, GetModuleHandleA(NULL), NULL);
            ShowWindow(pg, SW_SHOWNOACTIVATE);
            tbar_test_tick();
            check("W a page with Cancel, no About box: both live",
                  p->cancel_on == 1 && p->about_on == 1);
            wk = p->wakes;
            about = g_about;
            SendMessageA(mainw, WM_COMMAND, MAKEWPARAM(1, 0x1800), 0);
            pump(50);
            tbar_test_tick();
            check("W right after the About click: woken, both grayed before the box is up "
                  "(HEAD: Cancel live)", p->wakes == wk + 1 && p->cancel_on == 0 &&
                  p->about_on == 0 && g_about == about + 1);
            ab = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "About InstallShield",
                                 WS_POPUP | WS_CAPTION, 300, 200, 200, 100, mainw, NULL,
                                 GetModuleHandleA(NULL), NULL);
            ShowWindow(ab, SW_SHOWNOACTIVATE);
            tbar_test_tick();
            check("W About box up (background enabled): both grayed",
                  p->cancel_on == 0 && p->about_on == 0);
            DestroyWindow(ab);
            tbar_test_tick();
            check("W box closed: both live at once (no 2 s hold left)",
                  p->cancel_on == 1 && p->about_on == 1);
            DestroyWindow(pg);
            tbar_test_tick();
        }
        ab = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Aboutness",
                             WS_POPUP | WS_CAPTION, 300, 200, 200, 100, mainw, NULL,
                             GetModuleHandleA(NULL), NULL);       /* only begins like it */
        ShowWindow(ab, SW_SHOWNOACTIVATE);
        tbar_test_tick();
        check("A a dialog that only begins with the letters (\"Aboutness\") is not the About box",
              p->about_on == 1);
        DestroyWindow(ab);
    }
    {   /* Q (owner's Sandbox 2026-11-17): About grayed under Exit Setup (the
         * thumbnail's Cancel brings it up; the engine's is unowned) and under
         * message boxes; not under an owned page or a dialog with the gauge. */
        HWND ex, pg, gd, gg;
        LONG prev;
        int about;
        ex = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Exit Setup",
                             WS_POPUP | WS_CAPTION, 300, 200, 200, 100, NULL, NULL,
                             GetModuleHandleA(NULL), NULL);
        ShowWindow(ex, SW_SHOWNOACTIVATE);
        tbar_test_tick();
        check("Q Exit Setup (unowned) up: the About button is grayed (HEAD: enabled)",
              p->about_on == 0);
        about = g_about;
        SendMessageA(mainw, WM_COMMAND, MAKEWPARAM(1, 0x1800), 0);
        pump(200);
        tbar_test_unhold();          /* nothing it opens comes here */
        check("Q a click under Exit Setup opens no About", g_about == about);
        DestroyWindow(ex);
        tbar_test_tick();
        check("Q Exit Setup closed: the About button is enabled again", p->about_on == 1);
        prev = tbar_box(MB_YESNO | MB_ICONQUESTION);
        tbar_test_tick();
        check("Q a question box up: the About button is grayed (HEAD: enabled)", p->about_on == 0);
        tbar_box_end(prev);
        prev = tbar_box(MB_OK);
        tbar_test_tick();
        check("Q a box with no icon up: the About button is grayed", p->about_on == 0);
        tbar_box_end(prev);
        tbar_test_tick();
        check("Q boxes closed: the About button is enabled again", p->about_on == 1);
        pg = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Welcome",
                             WS_POPUP | WS_CAPTION, 300, 200, 200, 100, mainw, NULL,
                             GetModuleHandleA(NULL), NULL);
        ShowWindow(pg, SW_SHOWNOACTIVATE);
        tbar_test_tick();
        check("Q an owned wizard page: the About button stays enabled", p->about_on == 1);
        {   /* the page's Browse dialog: owned by the page, which it disables
             * (owner's Sandbox 2026-11-17: About stayed live) */
            HWND br = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Choose Directory",
                                      WS_POPUP | WS_CAPTION, 320, 220, 200, 150, pg, NULL,
                                      GetModuleHandleA(NULL), NULL);
            EnableWindow(pg, FALSE);
            ShowWindow(br, SW_SHOWNOACTIVATE);
            tbar_test_tick();
            check("Q Browse over the page (page disabled): the About button is grayed (HEAD: enabled)",
                  p->about_on == 0);
            about = g_about;
            SendMessageA(mainw, WM_COMMAND, MAKEWPARAM(1, 0x1800), 0);
            pump(200);
            tbar_test_unhold();          /* nothing it opens comes here */
            check("Q a click under Browse opens no About", g_about == about);
            DestroyWindow(br);
            EnableWindow(pg, TRUE);
            tbar_test_tick();
            check("Q Browse closed: the About button is enabled again", p->about_on == 1);
        }
        tbar_modal(1);                                  /* x86redir: the engine's picker */
        tbar_test_tick();
        check("Q a picker the engine opened (tbar_modal), any owner: the About button is grayed",
              p->about_on == 0);
        tbar_modal(0);
        tbar_test_tick();
        check("Q picker closed: the About button is enabled again", p->about_on == 1);
        DestroyWindow(pg);
        gd = CreateWindowExA(0, "#32770", "Copying", WS_POPUP | WS_CAPTION, 300, 200, 200, 100,
                             NULL, NULL, GetModuleHandleA(NULL), NULL);
        gg = CreateWindowExA(0, "ISBarCls", "", WS_CHILD | WS_VISIBLE, 10, 10, 150, 20, gd,
                             NULL, GetModuleHandleA(NULL), NULL);
        ShowWindow(gd, SW_SHOWNOACTIVATE);
        tbar_test_tick();
        check("Q an unowned dialog holding the gauge: the About button stays enabled",
              !gg || p->about_on == 1);
        DestroyWindow(gd);
        tbar_test_tick();
    }

    {   /* M: the later engines' layout (Rugrats 3.00.104, tbarwatch): the
         * background is InstallShield_Win, ISINSTALLSCLASS a hidden window
         * it owns; an owned visible window of the old class is not it. */
        HWND bg, hid, owned;
        WNDCLASSA mc;
        memset(&mc, 0, sizeof mc);
        mc.lpfnWndProc = main_proc;
        mc.hInstance = GetModuleHandleA(NULL);
        mc.lpszClassName = "InstallShield_Win";
        RegisterClassA(&mc);
        mc.lpszClassName = "ISINSTALLSCLASS";
        RegisterClassA(&mc);
        tbar_test_class("ISINSTALLSCLASS");             /* as in the DLL */
        ShowWindow(mainw, SW_HIDE);
        bg = CreateWindowExA(0, "InstallShield_Win", "Installing", WS_POPUP | WS_SYSMENU,
                             40, 40, 900, 600, NULL, NULL, mc.hInstance, NULL);
        hid = CreateWindowExA(0, "ISINSTALLSCLASS", "SETUP.INS", WS_POPUP, 0, 0, 0, 0, bg,
                              NULL, mc.hInstance, NULL);
        ShowWindow(bg, SW_SHOWNOACTIVATE);
        tbar_test_tick();
        check("M InstallShield_Win background found (hidden ISINSTALLSCLASS owned by it)",
              p->main == bg);
        owned = CreateWindowExA(0, "ISINSTALLSCLASS", "owned", WS_POPUP, 0, 0, 10, 10, bg,
                                NULL, mc.hInstance, NULL);
        ShowWindow(owned, SW_SHOWNOACTIVATE);
        ShowWindow(bg, SW_HIDE);
        tbar_test_tick();
        check("M an owned ISINSTALLSCLASS is not taken for the main window", p->main == NULL);
        DestroyWindow(owned);
        DestroyWindow(hid);
        DestroyWindow(bg);
        tbar_test_class("IS3TbMain");
        ShowWindow(mainw, SW_SHOWNOACTIVATE);
        tbar_test_tick();
    }
    check("O ... still after the updates (grayed and live along the way)",
          (p->about_flags & 0x2) && (p->cancel_flags & 0x2));

    {   /* RS: back from minimized, no new picture until the restore has
         * settled (owner's Sandbox 2026-11-19, rapid Win+D: the minimized
         * thumbnail kept a page composed before its bitmap was painted);
         * a page owned by the background, so what is in front changes */
        HWND pg = CreateWindowExA(0, "#32770", "Welcome", WS_POPUP | WS_CAPTION | WS_VISIBLE,
                                  120, 120, 300, 200, mainw, NULL, NULL, NULL);
        int th1, k1, rs0, j;
        for (j = 0; j < 5; j++) { pump(60); tbar_test_tick(); }
        ShowWindow(mainw, SW_MINIMIZE);
        pump(300);
        for (j = 0; j < 2; j++) { pump(60); tbar_test_tick(); }
        th1 = p->thumbs;
        k1 = p->settle_kept;
        rs0 = p->restores;
        SendMessageA(mainw, WM_SYSCOMMAND, SC_RESTORE, 0);
        if (p->restores != rs0 + 1 || IsIconic(mainw)) {
            printf("skip: RS (no restore_whole: no compositor?)\n");
            if (IsIconic(mainw)) ShowWindow(mainw, SW_SHOWNOACTIVATE);
        } else {
            tbar_test_tick();                   /* the page in front again: at once */
            check("RS right after a restore: the kept picture stays (no composition)",
                  p->thumbs == th1 && p->settle_kept > k1);
            pump(400);
            for (j = 0; j < 6; j++) { pump(60); tbar_test_tick(); }
            check("RS once settled: a new picture is taken", p->thumbs > th1);
        }
        DestroyWindow(pg);
        pump(100);
    }

    {   /* MA: About chosen from the window menu (the background's, or
         * Shift+right-click on the taskbar button), the box up with nothing
         * focused, as the engine's About from a menu: its OK gets the focus,
         * as from the thumbnail (owner, 2026-11-19) */
        int ma0 = p->menu_abouts, ab0 = g_about;
        HWND ok, f;
        if (IsIconic(mainw)) ShowWindow(mainw, SW_RESTORE);
        SetForegroundWindow(mainw);
        pump(200);
        if (GetForegroundWindow() != mainw) {
            printf("skip: MA (the harness window could not take the front)\n");
        } else {
            g_idlg_on = g_idlg_unfocus = 1;
            PostMessageA(mainw, WM_SYSCOMMAND, 1000, MAKELPARAM(60, 60));
            pump(1200);
            ok = g_idlg ? GetDlgItem(g_idlg, IDOK) : NULL;
            f = GetFocus();
            printf("        MA: About up %d, in front %d, focus on OK %d, followed up %d\n",
                   g_idlg != NULL, g_idlg && GetForegroundWindow() == g_idlg,
                   ok && f == ok, p->menu_abouts - ma0);
            check("MA About from the window menu: the box opens, in front",
                  g_about == ab0 + 1 && g_idlg && GetForegroundWindow() == g_idlg);
            check("MA ... its OK button focused, as from the thumbnail",
                  ok && f == ok && (SendMessageA(ok, BM_GETSTATE, 0, 0) & BST_FOCUS));
            check("MA ... one follow-up, from the menu", p->menu_abouts == ma0 + 1);
            if (g_idlg) { DestroyWindow(g_idlg); g_idlg = NULL; }
            EnableWindow(mainw, TRUE);
            g_idlg_on = g_idlg_unfocus = 0;
            tbar_test_unhold();
            pump(300);
        }
    }

    {   /* DS (2026-12-03, owner's Fontographer recording): the engine's
         * "Available Disk Space" (DIALOG 12023) is owned by the background
         * with the page disabled under it.  Hiding it makes Windows activate
         * the background from the box, and the engine gives the page the
         * front 30-45 ms later: the background's active caption is held
         * (HEAD: drawn navy for that moment).  DS2: an activation from a
         * window of ours the background does not own is not held. */
        HWND pg2, bx, other;
        int nh0;
        if (IsIconic(mainw)) ShowWindow(mainw, SW_RESTORE);
        take_front_test(mainw);
        pump(200);
        pg2 = bx = NULL;
        if (GetForegroundWindow() == mainw) {
            pg2 = idlg_create(mainw);                   /* its OK focused: active, hidden */
            bx = idlg_create(mainw);
        }
        if (!pg2 || !bx) {
            printf("skip: DS (page %p box %p, front %p, main %p vis %d iconic %d)\n", (void *)pg2, (void *)bx,
                   (void *)GetForegroundWindow(), (void *)mainw, IsWindowVisible(mainw), IsIconic(mainw));
        } else {
            ShowWindow(pg2, SW_SHOW);
            SetForegroundWindow(pg2);
            pump(150);
            EnableWindow(pg2, FALSE);                   /* the engine's modal shape */
            ShowWindow(bx, SW_SHOW);
            SetForegroundWindow(bx);
            pump(200);
            nh0 = p->nc_held;
            ShowWindow(bx, SW_HIDE);                    /* Windows: the background active */
            printf("        DS: after the hide, front %s\n",
                   GetForegroundWindow() == mainw ? "background" :
                   GetForegroundWindow() == pg2 ? "page" : "other");
            check("DS the box hidden: the background's active caption held",
                  p->nc_held == nh0 + 1);
            EnableWindow(pg2, TRUE);                    /* the engine: its page again */
            SetForegroundWindow(pg2);
            pump(400);
            check("DS ... the page in front after", GetForegroundWindow() == pg2);
            other = CreateWindowExA(0, "STATIC", "other", WS_POPUP | WS_VISIBLE | WS_CAPTION,
                                    40, 40, 200, 80, NULL, NULL, NULL, NULL);
            take_front_test(other);
            pump(150);
            nh0 = p->nc_held;
            take_front_test(mainw);
            pump(100);
            if (GetForegroundWindow() != mainw)
                printf("skip: DS2 (the background did not take the front)\n");
            else
                check("DS2 from an unowned window of ours: not held", p->nc_held == nh0);
            DestroyWindow(other);
        }
        if (bx) DestroyWindow(bx);
        if (pg2) DestroyWindow(pg2);
        pump(300);
    }

    DestroyWindow(mainw);

    /* ---- U: UNINST.EXE's own bar (control 711) ---- */
    {
        HMODULE ux = LoadLibraryExA(uninst, NULL, 0x20 /* LOAD_LIBRARY_AS_IMAGE_RESOURCE */);
        BYTE *base = (BYTE *)((ULONG_PTR)ux & ~(ULONG_PTR)3);
        static LONG fake[32];                /* the bar's structure */
        static LONG *fake_ptr = fake;
        static BYTE code[128];
        static const BYTE glob[] = { 0x68, 0xC7, 0x02, 0x00, 0x00, 0xFF, 0x35 };
        static const BYTE fill[] = { 0x8B, 0x40, 0x2C, 0x8B, 0x4D, 0x08, 0x0F, 0xAF, 0x41, 0x30,
                                     0x8B, 0x4D, 0x08, 0x99, 0xF7, 0x79, 0x28 };
        static const BYTE flag[] = { 0x68, 0xC7, 0x02, 0x00, 0x00, 0xFF, 0x75, 0x08, 0xE8, 1, 2,
                                     3, 4, 0x83, 0xC4, 0x0C, 0x8B, 0x45, 0x08, 0xC7, 0x40, 0x38,
                                     0x01, 0x00, 0x00, 0x00 };
        HWND dlg, other, okb;
        LONG **gp = &fake_ptr;
        if (!ux) {
            printf("skip U: cannot map %s\n", uninst);
        } else {
            IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
            IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
            int k, found = 0;
            for (k = 0; k < nt->FileHeader.NumberOfSections && !found; k++, sec++)
                if (sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)
                    found = tbar_uninst_layout(base + sec->VirtualAddress,
                                               base + sec->VirtualAddress + sec->Misc.VirtualSize);
            check("U the real UNINST.EXE: bar structure found", found);
            printf("     global %p, done +0x%X, total +0x%X, flag +0x%X\n", p->un_global,
                   (unsigned)p->un_done, (unsigned)p->un_total, (unsigned)p->un_flag);
            check("U ... at [0x423014], done +0x2C, total +0x28, flag +0x38",
                  p->un_global == (void *)0x423014 && p->un_done == 0x2C &&
                  p->un_total == 0x28 && p->un_flag == 0x38);
            FreeLibrary(ux);
        }
        /* the watcher on a stand-in: our own code bytes point at our structure */
        memcpy(code, glob, sizeof glob);
        memcpy(code + 7, &gp, sizeof gp);
        memcpy(code + 20, fill, sizeof fill);
        memcpy(code + 50, flag, sizeof flag);
        tbar_uninst_layout(code, code + sizeof code);
        {   /* RC47 (owner, RC46 B1 Z4): the dialog's first showing after the splash */
            WNDCLASSA sc;
            HANDLE np = start_child("-notepad 420 320");
            HWND npw = NULL, spl, d1, d2, holder = NULL;
            int i, lifts = p->un_lifts, firsts = p->un_firsts;
            memset(&sc, 0, sizeof sc);
            sc.lpfnWndProc = DefWindowProcA;
            sc.hInstance = wc.hInstance;
            sc.lpszClassName = "DeIsAbtClsName";
            RegisterClassA(&sc);
            for (i = 0; np && i < 40 && !(npw = FindWindowA("STATIC", "tbar I notepad")); i++) pump(50);
            pump(600);
            check("UF another program in front", npw && GetForegroundWindow() == npw);
            fake[0x28 / 4] = 60;  fake[0x2C / 4] = 0;  fake[0x38 / 4] = 0;
            d1 = CreateWindowExA(0, "#32770", "Remove Programs From Your Computer",
                                 WS_POPUP | WS_CAPTION | WS_SYSMENU, 150, 150, 320, 200, NULL, NULL,
                                 wc.hInstance, NULL);
            CreateWindowExA(0, "Static", "", WS_CHILD | WS_VISIBLE, 10, 100, 200, 12, d1,
                            (HMENU)(ULONG_PTR)711, wc.hInstance, NULL);
            ShowWindow(d1, SW_SHOWNOACTIVATE);
            tbar_test_tick_uninst();
            pump(200);
            check("UF the dialog's first showing: given the front (RC47)",
                  GetForegroundWindow() == d1 && p->un_lifts == lifts + 1 && p->un_firsts == firsts + 1);
            PostMessageA(npw, WM_APP, 0, 0);            /* the user goes back to the other program */
            pump(500);
            tbar_test_tick_uninst();
            pump(200);
            check("UF ... once only", p->un_lifts == lifts + 1);
            DestroyWindow(d1);
            tbar_test_tick_uninst();                    /* no dialog: the next one is new */
            tbar_test_un_reset();                       /* RC52z2: a fresh uninstaller */
            holder = tbar_test_un_holder();             /* RC52z5 */
            tbar_test_tick_uninst();
            check("UB before the splash: no shut-down block (the \"Are you sure\" question)", p->sd_state == 0);
            spl = CreateWindowExA(WS_EX_TOPMOST, "DeIsAbtClsName", "DeIsAbtWinName",
                                  WS_POPUP | WS_BORDER | WS_VISIBLE, 300, 300, 200, 100, NULL, NULL,
                                  wc.hInstance, NULL);
            SetForegroundWindow(spl);
            pump(200);
            check("UF the splash (ours, topmost) in front", GetForegroundWindow() == spl);
            tbar_test_tick_uninst();
            check("UB the splash up: a shut down asked to wait (RC52z2, owner)", p->sd_state == 1 && p->un_began);
            {
                typedef BOOL (WINAPI *q_t)(HWND, LPWSTR, DWORD *);
                q_t q = (q_t)(void (*)(void))GetProcAddress(GetModuleHandleA("user32.dll"), "ShutdownBlockReasonQuery");
                WCHAR wb[256];
                DWORD n = 256;
                char tt[128];
                DWORD_PTR rr = 99;
                int has = q && q(holder, wb, &n);
                SendMessageTimeoutA(holder, WM_QUERYENDSESSION, 0, 0, SMTO_NORMAL, 2000, &rr);
                GetWindowTextA(holder, tt, sizeof tt);
                printf("     holder %p \"%s\" hold %d reason %d answer %d\n", (void *)holder, tt, p->un_hold, has, (int)rr);
                check("UH the splash up: the watcher's holder answers \"not now\" with the sentence (RC52z5)",
                      holder && !IsWindowVisible(holder) && p->un_hold == 2 && has && rr == 0);
            }
            {   /* RC52z13 (owner, XP SP0: a shut down during the removal went
                 * ahead): as on XP (no reason API), the holder still says
                 * "not now", silently; no wait left for the Ding's OK */
                typedef BOOL (WINAPI *q_t)(HWND, LPWSTR, DWORD *);
                q_t q = (q_t)(void (*)(void))GetProcAddress(GetModuleHandleA("user32.dll"), "ShutdownBlockReasonQuery");
                typedef BOOL (WINAPI *d_t)(HWND);
                d_t d = (d_t)(void (*)(void))GetProcAddress(GetModuleHandleA("user32.dll"), "ShutdownBlockReasonDestroy");
                WCHAR wb[256];
                DWORD n = 256;
                DWORD_PTR rr = 99;
                int has, waits;
                if (d) d(holder);                       /* Vista's reason off, as XP never had one */
                tbar_test_no_sd_api(1);
                tbar_test_un_reset();
                tbar_test_tick_uninst();
                SendMessageTimeoutA(holder, WM_QUERYENDSESSION, 0, 0, SMTO_NORMAL, 2000, &rr);
                has = q && q(holder, wb, &n);
                waits = tbar_test_sd_waiting_get();
                printf("     XP: hold %d reason %d answer %d waiting %d block %d\n", p->un_hold, has, (int)rr, waits,
                       p->sd_state);
                check("UX as on XP, the splash up: the holder answers \"not now\", no sentence (RC52z13)",
                      p->un_hold == 1 && !has && rr == 0);
                check("UX ... no shut down left waiting (no auto OK at the Ding), no window block", !waits &&
                      p->sd_state == 0);
                tbar_test_no_sd_api(0);
                tbar_test_un_reset();
                tbar_test_tick_uninst();                /* back as on Vista+: the reason on again */
            }
            d2 = CreateWindowExA(0, "#32770", "Remove Programs From Your Computer",
                                 WS_POPUP | WS_CAPTION | WS_SYSMENU, 150, 150, 320, 200, NULL, NULL,
                                 wc.hInstance, NULL);
            CreateWindowExA(0, "Static", "", WS_CHILD | WS_VISIBLE, 10, 100, 200, 12, d2,
                            (HMENU)(ULONG_PTR)711, wc.hInstance, NULL);
            ShowWindow(d2, SW_SHOWNOACTIVATE);
            tbar_test_tick_uninst();
            pump(200);
            check("UF with the splash in front: the dialog given the front all the same (RC47)",
                  GetForegroundWindow() == d2 && p->un_lifts == lifts + 2);
            check("UH the dialog up: the holder still \"not now\", the sentence on the dialog only (RC52z5)",
                  p->un_hold == 1);
            DestroyWindow(spl);
            DestroyWindow(d2);
            tbar_test_tick_uninst();
            if (npw) PostMessageA(npw, WM_CLOSE, 0, 0);
            if (np) { WaitForSingleObject(np, 3000); CloseHandle(np); }
            pump(200);
        }
        dlg = CreateWindowExA(0, "#32770", "Remove Programs From Your Computer",
                              WS_POPUP | WS_CAPTION | WS_SYSMENU, 150, 150, 320, 200, NULL, NULL,
                              wc.hInstance, NULL);
        CreateWindowExA(0, "Static", "", WS_CHILD | WS_VISIBLE, 10, 100, 200, 12, dlg,
                        (HMENU)(ULONG_PTR)711, wc.hInstance, NULL);
        okb = CreateWindowExA(0, "Button", "OK", WS_CHILD | WS_VISIBLE | WS_DISABLED,
                              250, 160, 60, 20, dlg, (HMENU)(ULONG_PTR)IDOK, wc.hInstance, NULL);
        ShowWindow(dlg, SW_SHOWNOACTIVATE);
        pump(500);
        fake[0x28 / 4] = 60;  fake[0x2C / 4] = 0;  fake[0x38 / 4] = 0;
        tbar_test_tick_uninst();
        check("U dialog up, bar not started: no progress", p->main == dlg && p->state == 0);
        fake[0x2C / 4] = 15;                            /* removing: the end flag clear */
        tbar_test_tick_uninst();
        check("U 15 of 60 steps: green 25", p->state == 2 && p->value == 25);
        check("U ... a shut down asked to wait (4e)", p->sd_state == 1);
        other = CreateWindowExA(0, "#32770", "Remove Shared File?", WS_POPUP | WS_CAPTION,
                                200, 200, 200, 80, dlg, NULL, wc.hInstance, NULL);
        ShowWindow(other, SW_SHOWNOACTIVATE);
        tbar_test_tick_uninst();
        check("U \"Remove Shared File?\" over it: yellow", p->state == 8 && p->value == 25);
        DestroyWindow(other);
        prev = tbar_box(MB_ICONSTOP);
        tbar_test_tick_uninst();
        check("U an error box: red", p->state == 4);
        tbar_box_end(prev);
        tbar_test_tick_uninst();
        check("U back to green", p->state == 2 && p->value == 25);
        {   /* RC44 (owner): a new yellow prompt with another program in front */
            HANDLE np = start_child("-notepad 420 320");
            HWND npw = NULL, other2;
            int i, lifts = p->un_lifts;
            for (i = 0; np && i < 40 && !(npw = FindWindowA("STATIC", "tbar I notepad")); i++) pump(50);
            pump(600);
            check("U+ another program in front", npw && GetForegroundWindow() == npw);
            other2 = CreateWindowExA(0, "#32770", "Remove Shared File?", WS_POPUP | WS_CAPTION,
                                     200, 200, 200, 80, dlg, NULL, wc.hInstance, NULL);
            ShowWindow(other2, SW_SHOWNOACTIVATE);
            tbar_test_tick_uninst();
            pump(200);
            check("U+ a new yellow prompt: given the front (RC44)",
                  p->state == 8 && GetForegroundWindow() == other2 && p->un_lifts == lifts + 1);
            PostMessageA(npw, WM_APP, 0, 0);            /* the user goes back to the other program */
            pump(500);
            tbar_test_tick_uninst();
            pump(200);
            check("U+ ... the same prompt is not brought up again", p->un_lifts == lifts + 1);
            if (GetForegroundWindow() != npw) printf("     (the other program did not get the front back: host)\n");
            DestroyWindow(other2);
            tbar_test_tick_uninst();
            check("U+ prompt gone: green again", p->state == 2);
            {   /* owner, same day: on error and on completion too */
                HWND err;
                LONG pv;
                int ends = p->un_ends;
                PostMessageA(npw, WM_APP, 0, 0);        /* the other program in front again */
                pump(500);
                pv = tbar_box(MB_ICONSTOP);
                err = CreateWindowExA(0, "#32770", "Error", WS_POPUP | WS_CAPTION,
                                      220, 220, 200, 80, dlg, NULL, wc.hInstance, NULL);
                ShowWindow(err, SW_SHOWNOACTIVATE);
                tbar_test_tick_uninst();
                pump(200);
                check("U+ an error box (red): given the front (RC44)",
                      p->state == 4 && GetForegroundWindow() == err && p->un_lifts == lifts + 2);
                DestroyWindow(err);
                tbar_box_end(pv);
                tbar_test_tick_uninst();
                PostMessageA(npw, WM_APP, 0, 0);
                pump(500);
                fake[0x38 / 4] = 1;                     /* the closing text */
                tbar_test_tick_uninst();
                pump(200);
                check("U+ the closing text: the uninstaller given the front, once (RC44)",
                      p->state == 0 && p->un_ends == ends + 1 && p->un_lifts == lifts + 3 &&
                      GetForegroundWindow() == dlg);
                tbar_test_tick_uninst();
                check("U+ ... not again on the next pass", p->un_lifts == lifts + 3);
                fake[0x38 / 4] = 0;                     /* back to the run the checks below expect */
                tbar_test_tick_uninst();
                check("U+ back to the run: green 25", p->state == 2 && p->value == 25);
            }
            if (npw) PostMessageA(npw, WM_CLOSE, 0, 0);
            if (np) { WaitForSingleObject(np, 3000); CloseHandle(np); }
            pump(200);
        }
        /* RC43 (owner): the bar stays until the closing ding and text */
        fake[0x2C / 4] = 60;                            /* all steps counted, work goes on */
        tbar_test_tick_uninst();
        check("U all steps done, no closing text yet: held, full (RC43)",
              p->state == 2 && p->value == 100);
        check("U ... a shut down still asked to wait until the closing text (RC52z, owner)", p->sd_state == 1);
        prev = tbar_box(MB_ICONQUESTION);
        tbar_test_tick_uninst();
        check("U ... a box meanwhile: yellow, still full (RC43)", p->state == 8 && p->value == 100);
        tbar_box_end(prev);
        fake[0x38 / 4] = 1;                             /* the closing text (0x404097) */
        tbar_test_tick_uninst();
        check("U the end flag set: bar off", p->state == 0);
        check("U ... and the shut down no longer asked to wait from the closing text, the Ding (RC52z6, owner)", p->sd_state == 0 && p->un_hold == 0);
        fake[0x38 / 4] = 0;
        tbar_test_tick_uninst();
        check("U ... and it stays off", p->state == 0);
        fake[0x2C / 4] = 30;                            /* a second run, ended by OK alone */
        tbar_test_tick_uninst();
        check("U a new run: green 50", p->state == 2 && p->value == 50);
        fake[0x2C / 4] = 60;
        tbar_test_tick_uninst();
        check("U all steps done: held (RC43)", p->state == 2 && p->value == 100);
        tbar_test_sd_waiting(1);                        /* RC52z7: Windows' page waits on us */
        EnableWindow(okb, TRUE);                        /* the closing text's OK */
        tbar_test_tick_uninst();
        check("U OK enabled: bar off (RC43)", p->state == 0);
        {
            int before = p->un_auto_ok;
            tbar_test_tick_uninst();
            check("UA a shut down waiting, the Ding just now: OK not pressed yet (RC52z7)", p->un_auto_ok == before);
            pump(1600);
            tbar_test_tick_uninst();
            tbar_test_tick_uninst();
            check("UA ... 1.5 s after the Ding: the uninstaller's OK pressed, once (RC52z7, owner)",
                  p->un_auto_ok == before + 1);
            tbar_test_sd_waiting(0);
        }
        DestroyWindow(dlg);
    }

    printf("%d/%d passed\n", runs - fails, runs);
    return fails ? 1 : 0;
}
