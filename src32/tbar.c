/* tbar.c -- Windows 7+ taskbar progress and an About thumbnail button.
 *
 * PORT ADDITION (owner decisions 2026-11-17).  Windows 95 had neither;
 * both live on today's taskbar only and change nothing in setup's own
 * windows.  Engine image only (is3x86.dll); no progress or buttons on XP
 * or Vista, where ITaskbarList3 does not exist (CoCreateInstance /
 * QueryInterface fail).  Since RC49 the watcher keeps running there all
 * the same (XP x64 field run 2026-11-21: the uninstaller was not brought
 * forward and About's OK not focused): only the taskbar calls are left
 * out; the main window's subclass, the box bring-ups, the uninstaller's
 * lifts and Vista's shutdown block are not taskbar extras.
 *
 * Progress.  The engine's gauge is its ISBarCls window: 0x491 sets the
 * percentage (wParam, clamped to 0..100, kept in window word 8) and
 * 0x492 returns it (v116 0x492536..0x4923F5; the status window's proc
 * 0x45E266 passes its own 0x491 / 0x492 on).  A watcher thread looks
 * every 250 ms for the engine's main window (the visible, unowned
 * InstallShield_Win or, in the early engines, ISINSTALLSCLASS: the one
 * with the taskbar button) and a visible ISBarCls in any of this
 * process's windows, reads the gauge's window word 8 (what 0x492 returns; a
 * busy engine thread never holds the watcher long) and mirrors it on the
 * main window's button: green while it shows, nothing when no gauge is
 * up.  Colors only while it shows, i.e. while files are copied (owner,
 * 2026-11-17): red while a Critical Stop message box is open (tbar_box,
 * from x86redir's MessageBoxA wrapper), yellow (paused) while any other
 * box with an icon is, or while any other dialog of the engine is up
 * over the copy -- the next-disk prompt, Exit Setup's question.
 *
 * The launcher's own gauge (DIALOG 7500, extracting the engine) is ours,
 * so statusdlg.c passes each step to tbar_direct for that dialog's
 * button; an error box while it runs turns that button red (main.c's
 * error reporter).  An error before the gauge has started (Error 102,
 * 103, a bad package path) shows no bar at all.
 *
 * UNINST.EXE (through the look's version.dll, the file itself untouched;
 * owner 2026-11-17).  Its "Remove Programs From Your Computer" dialog
 * (1001) paints its own bar, control 711 (SS_OWNERDRAW), from one
 * structure behind a global pointer (ISX 2.12's 2.20.924: [0x423014]):
 * the paint (0x4129F6) fills done * width / total, done at +0x2C, total
 * at +0x28; the step routine (0x4122E7) adds one to done, capped at
 * total; the total is set as the removal starts (0x412102 command 1,
 * from 0x403015).  +0x38 is the end: set to 1 (0x412410) only from the
 * closing routine 0x404097, after the last step, with the closing text
 * (strings 0x1F6 / 0x1F7), and back to 0 by 0x4123A3; each repaints 711.
 * (Read the other way round before 2026-11-17, so the bar never showed:
 * owner, Sandbox, Rugrats.)  None of these is taken on trust: the global
 * comes from "push 711 / push [global]", the two offsets from the fill
 * sum, the flag's from "push 711 ... mov [eax+flag],1"; if any is not
 * found in the exe's code, nothing is shown.  The structure is read with
 * ReadProcessMemory (a bad pointer cannot fault the uninstaller).  While
 * the flag is clear and 0 < done < total, done / total goes on the dialog's
 * button, with the engine's colors: red for a Critical Stop box, yellow
 * for any other box with an icon or another dialog over it ("Remove
 * Shared File?").  UNINST.EXE has no gauge (its dialog ticks off steps), so it
 * gets nothing.
 *
 * Cancel button (owner 2026-11-17, icon: the owner's w2k_forbidden.ico,
 * built in as W95_ICO_CANCEL, else Windows' stop icon).  What a user
 * would click to cancel, so the engine's own "Exit Setup?" question
 * follows (owner's Sandbox 2026-11-17): a background with a caption and
 * an enabled Close gets its X (WM_SYSCOMMAND SC_CLOSE); a true fullscreen
 * background (no caption) gets the foremost dialog's Cancel pressed --
 * id 9 on the wizard pages and the next-disk prompt (_isres.dll 10102..
 * 12033; the 12xxx pages also carry a hidden id 2 "C"), else id 2 on the
 * copy dialog (10301 / 10303).  A minimized setup is restored first.
 * Grayed while any message box is up (with or without an icon), and
 * while the background is
 * disabled with no id 9 Cancel in front: Exit Setup itself (10300, whose
 * id 2 is "Exit Setup") can never be pressed.  Grayed too while the
 * window in front has no Cancel of its own, even where the background's
 * X still works (the Finish page; owner 2026-11-17).  A click grays both
 * buttons at once (About: itself), woken out of the watcher's 250 ms
 * wait, until Exit Setup (the About box) is seen or 2 s pass.  Its
 * tooltip is the pressed button's own text, else "Cancel".
 *
 * Thumbnail (owner 2026-11-17: "both", following what is in front).  The
 * main window takes over its taskbar picture (DWMWA_FORCE_ICONIC_
 * REPRESENTATION, DWMWA_HAS_ICONIC_BITMAP; Windows 7 on): on DWM's
 * request the screen is composed as setup shows it -- the main window
 * with every visible window of ours on it, back to front, each read from
 * its own surface (capture: no repaint, and another program over setup
 * does not show) -- and the thumbnail is the foremost of them (a message
 * box, the wizard page or a prompt, else the copy dialog) exactly, at its
 * own shape, centered in a bitmap of exactly the size asked for with the
 * rest transparent (owner 2026-11-17: no stretching), or the whole
 * background when nothing is in front; windows with their own taskbar
 * button and the About box are left out; Aero Peek
 * gets the whole composition.  While setup is minimized the last
 * composition is used.  The picture is asked for again when what is in
 * front changes, the gauge moves, or every second.
 *
 * About button.  The engine adds "About InstallShield" to its main
 * window's system menu, id 1000 (v116 0x405E90..0x405EEB, string 11182).
 * When that item is there, the thumbnail gets one button with the
 * Windows 95 Information icon (owner's pick) and the item's own text as
 * its tooltip; a click posts WM_SYSCOMMAND 1000, as choosing the item in
 * the window menu does.  The tooltip is a WCHAR field of THUMBBUTTON:
 * the project's second wide-string exception (owner-approved with the
 * button, 2026-11-17); the text is converted from the menu's own ANSI
 * string.  The engine runs elevated and Explorer does not, so WM_COMMAND
 * is let through to that window (ChangeWindowMessageFilterEx, Windows 7
 * on) for the click to arrive. */
#include "tbar.h"
#include "w95icons.h"
#include "w95box.h"             /* w95_on_box_active (a message box brings the main window) */
#include <string.h>
#include <stdlib.h>             /* atexit (tray_exit) */

/* Scratch diagnostics (owner, 2026-11-21: "try a scratch build then retry
 * it, for me to test in a Sandbox"): built only with -DTB_DIAG (make win
 * DIAG=-DTB_DIAG), never in a release.  Lines go to
 * %USERPROFILE%\Desktop\is3diag.log: the thumbnail About / Cancel follow-up
 * (H6: the first About with Start open left the taskbar up and the box
 * unfocused) and the peek requests (the hover flash, decision 4f). */
#ifdef TB_DIAG
#include <stdarg.h>
#include <stdio.h>
void tb_log(const char *fmt, ...)
{
    static DWORD t0;
    char path[MAX_PATH], line[512];
    DWORD n, now = GetTickCount();
    HANDLE f;
    va_list ap;
    int k;
    if (!t0) t0 = now ? now : 1;
    n = GetEnvironmentVariableA("USERPROFILE", path, MAX_PATH - 32);
    if (!n || n >= MAX_PATH - 32) return;
    lstrcatA(path, "\\Desktop\\is3diag.log");
    k = _snprintf(line, sizeof line - 3, "%7lu pid %lu tid %lu  ", (unsigned long)(now - t0),
                  GetCurrentProcessId(), GetCurrentThreadId());
    if (k < 0) k = 0;
    va_start(ap, fmt);
    _vsnprintf(line + k, sizeof line - 3 - (size_t)k, fmt, ap);
    va_end(ap);
    line[sizeof line - 3] = 0;
    lstrcatA(line, "\r\n");
    f = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                    OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    WriteFile(f, line, (DWORD)lstrlenA(line), &n, NULL);
    CloseHandle(f);
}
#define TB_LOG(...) tb_log(__VA_ARGS__)
/* Vista x64 RC52f diagnostic (2026-11-24, scratch): the restore / Show
 * Desktop path of the background and its unowned boxes. */
static const char *tb_cls(HWND h)
{
    static char c[4][48];
    static int i;
    char *p = c[i++ & 3];
    p[0] = 0;
    if (h && !GetClassNameA(h, p, 48)) p[0] = 0;
    return p;
}
static void tb_dmsg(const char *tag, HWND h, UINT m, WPARAM w, LPARAM l)
{
    HWND fg = GetForegroundWindow();
    if ((m == WM_WINDOWPOSCHANGING || m == WM_WINDOWPOSCHANGED) && l) {
        const WINDOWPOS *p = (const WINDOWPOS *)l;
        if ((p->flags & (SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_SHOWWINDOW | SWP_HIDEWINDOW |
                         0x8000)) == (SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER))
            return;                                     /* nothing that matters here */
        TB_LOG("%s %p %s flags %04X after %p (%s) xy %d,%d cx %d iconic %d vis %d en %d fg %p (%s)",
               tag, (void *)h, m == WM_WINDOWPOSCHANGED ? "POSCHANGED" : "POSCHANGING",
               p->flags, (void *)p->hwndInsertAfter, tb_cls(p->hwndInsertAfter), p->x, p->y, p->cx,
               IsIconic(h) ? 1 : 0, IsWindowVisible(h) ? 1 : 0, IsWindowEnabled(h) ? 1 : 0,
               (void *)fg, tb_cls(fg));
        return;
    }
    TB_LOG("%s %p msg 0x%04X w %08lX l %08lX iconic %d vis %d en %d fg %p (%s)", tag, (void *)h, m,
           (unsigned long)w, (unsigned long)l, IsIconic(h) ? 1 : 0, IsWindowVisible(h) ? 1 : 0,
           IsWindowEnabled(h) ? 1 : 0, (void *)fg, tb_cls(fg));
}
static int tb_dwant(UINT m)
{
    return m == WM_WINDOWPOSCHANGING || m == WM_WINDOWPOSCHANGED || m == WM_SHOWWINDOW ||
           m == WM_PAINT || m == WM_ERASEBKGND || m == WM_QUERYOPEN || m == WM_SIZE ||
           m == WM_ACTIVATE || m == WM_NCACTIVATE || m == WM_ACTIVATEAPP || m == WM_SYSCOMMAND;
}
/* A screen sampler: after the background changes state, three screen
 * points (the background's lower left, the unowned box's caption and
 * middle) every 4 ms for 1.5 s, logged when one changes color. */
static HWND volatile g_smp_bg, g_smp_box;
static volatile LONG g_smp_on;
static DWORD WINAPI tb_smp_thread(LPVOID p)
{
    HDC dc = GetDC(NULL);
    DWORD t0 = GetTickCount();
    COLORREF last[3] = { CLR_INVALID, CLR_INVALID, CLR_INVALID };
    POINT pt[3];
    RECT r;
    int i;
    (void)p;
    POINT seen[3];
    (void)r;
    memset(pt, 0, sizeof pt);
    memset(seen, 0, sizeof seen);
    while (GetTickCount() - t0 < 1500) {
        /* positions read each pass: the window may still be minimized at the start */
        if (g_smp_bg && !IsIconic(g_smp_bg) && GetWindowRect(g_smp_bg, &r)) {
            pt[0].x = r.left + 30; pt[0].y = r.bottom - 60;
        }
        if (g_smp_box && !IsIconic(g_smp_box) && GetWindowRect(g_smp_box, &r)) {
            pt[1].x = (r.left + r.right) / 2; pt[1].y = r.top + 8;
            pt[2].x = (r.left + r.right) / 2; pt[2].y = (r.top + r.bottom) / 2;
        }
        if (memcmp(pt, seen, sizeof pt)) {
            TB_LOG("sampler +%lu points: bg %ld,%ld  boxcap %ld,%ld  boxmid %ld,%ld",
                   (unsigned long)(GetTickCount() - t0), pt[0].x, pt[0].y, pt[1].x, pt[1].y,
                   pt[2].x, pt[2].y);
            memcpy(seen, pt, sizeof pt);
        }
        for (i = 0; i < 3; i++) {
            COLORREF c = (i && !g_smp_box) ? CLR_INVALID : GetPixel(dc, pt[i].x, pt[i].y);
            if (c != last[i]) {
                TB_LOG("sampler +%lu %s %06lX", (unsigned long)(GetTickCount() - t0),
                       i == 0 ? "bg" : i == 1 ? "boxcap" : "boxmid", (unsigned long)c);
                last[i] = c;
            }
        }
        Sleep(4);
    }
    ReleaseDC(NULL, dc);
    InterlockedExchange(&g_smp_on, 0);
    return 0;
}
static BOOL CALLBACK tb_smp_box(HWND w, LPARAM lp)
{
    DWORD pid = 0;
    if (w == (HWND)lp || !IsWindowVisible(w) || GetWindow(w, GW_OWNER)) return TRUE;
    GetWindowThreadProcessId(w, &pid);
    if (pid != GetCurrentProcessId()) return TRUE;
    if (!lstrcmpA(tb_cls(w), "#32770")) { g_smp_box = w; return FALSE; }
    return TRUE;
}
static void tb_smp_start(HWND bg)
{
    HANDLE t;
    if (InterlockedExchange(&g_smp_on, 1)) return;
    g_smp_bg = bg;
    g_smp_box = NULL;
    EnumWindows(tb_smp_box, (LPARAM)bg);
    t = CreateThread(NULL, 0, tb_smp_thread, NULL, 0, NULL);
    if (t) CloseHandle(t); else InterlockedExchange(&g_smp_on, 0);
}
/* Vista RC52g diagnostic (2026-11-24, scratch: "Start open, then setup's
 * taskbar button": setup's windows half drawn for 0.6 s): every message the
 * engine's thread gets or is sent, for 1.5 s after any foreground change,
 * and a sampler on Exit Setup's text, the page and the Start menu. */
static HWND g_main;                     /* (defined below; a tentative definition) */
static volatile DWORD g_dl_until;
static DWORD g_dl_tid;
static int tb_dl_on(void) { return g_dl_until && (LONG)(g_dl_until - GetTickCount()) > 0; }
static LRESULT CALLBACK tb_dl_gm(int c, WPARAM w, LPARAM l)
{
    if (c >= 0 && l && w == PM_REMOVE && tb_dl_on()) {
        const MSG *m = (const MSG *)l;
        if (m->message != WM_MOUSEMOVE && m->message != WM_NCMOUSEMOVE)
            TB_LOG("GM  %p (%s) 0x%04X w %08lX l %08lX", (void *)m->hwnd, tb_cls(m->hwnd), m->message,
                   (unsigned long)m->wParam, (unsigned long)m->lParam);
    }
    return CallNextHookEx(NULL, c, w, l);
}
static LRESULT CALLBACK tb_dl_cw(int c, WPARAM w, LPARAM l)
{
    if (c >= 0 && l && (((const CWPSTRUCT *)l)->message == WM_QUERYENDSESSION ||
                        ((const CWPSTRUCT *)l)->message == WM_ENDSESSION ||
                        ((const CWPSTRUCT *)l)->message == 0x003B)) {
        const CWPSTRUCT *s = (const CWPSTRUCT *)l;
        TB_LOG("SD  CW %p (%s) 0x%04X w %08lX l %08lX proc %p", (void *)s->hwnd, tb_cls(s->hwnd), s->message,
               (unsigned long)s->wParam, (unsigned long)s->lParam,
               (void *)GetWindowLongPtrA(s->hwnd, GWLP_WNDPROC));
    } else if (c >= 0 && l && tb_dl_on()) {
        const CWPSTRUCT *s = (const CWPSTRUCT *)l;
        if (s->message != WM_SETCURSOR && s->message != WM_NCHITTEST && s->message != WM_GETTEXT &&
            s->message != WM_GETTEXTLENGTH && s->message != WM_CTLCOLORSTATIC &&
            s->message != WM_CTLCOLORBTN && s->message != WM_CTLCOLORDLG)
            TB_LOG("CW%s %p (%s) 0x%04X w %08lX l %08lX", w ? "*" : " ", (void *)s->hwnd, tb_cls(s->hwnd),
                   s->message, (unsigned long)s->wParam, (unsigned long)s->lParam);
    }
    return CallNextHookEx(NULL, c, w, l);
}
/* 8.1 x64 RC52k (2026-11-24, scratch): the shutdown block never showed;
 * what each window answered Windows' end-session question. */
static LRESULT CALLBACK tb_dl_cwr(int c, WPARAM w, LPARAM l)
{
    if (c >= 0 && l) {
        const CWPRETSTRUCT *s = (const CWPRETSTRUCT *)l;
        if (s->message == WM_QUERYENDSESSION || s->message == WM_ENDSESSION)
            TB_LOG("SD  RET %p (%s) 0x%04X w %08lX l %08lX -> %ld", (void *)s->hwnd, tb_cls(s->hwnd),
                   s->message, (unsigned long)s->wParam, (unsigned long)s->lParam, (long)s->lResult);
    }
    return CallNextHookEx(NULL, c, w, l);
}
static void tb_dl_install(HWND main)
{
    DWORD tid = GetWindowThreadProcessId(main, NULL);
    if (!tid || tid == g_dl_tid) return;
    g_dl_tid = tid;
    SetWindowsHookExA(WH_GETMESSAGE, tb_dl_gm, NULL, tid);
    SetWindowsHookExA(WH_CALLWNDPROC, tb_dl_cw, NULL, tid);
    SetWindowsHookExA(WH_CALLWNDPROCRET, tb_dl_cwr, NULL, tid);
    TB_LOG("diag hooks on thread %lu", (unsigned long)tid);
}
static BOOL CALLBACK tb_dl_page(HWND w, LPARAM lp)
{
    HWND *io = (HWND *)lp;
    if (!IsWindowVisible(w) || !GetWindow(w, GW_OWNER) || GetAncestor(w, GA_ROOTOWNER) != io[0] ||
        lstrcmpA(tb_cls(w), "#32770"))
        return TRUE;
    io[1] = w;
    return FALSE;
}
static DWORD WINAPI tb_dl_smp(LPVOID p)
{
    HDC dc = GetDC(NULL);
    DWORD t0 = GetTickCount();
    HWND main = (HWND)p, io[2], box = NULL, start, w;
    COLORREF last[4] = { CLR_INVALID, CLR_INVALID, CLR_INVALID, CLR_INVALID };
    int lastst = -1, i;
    POINT pt[4];
    RECT r;
    io[0] = main; io[1] = NULL;
    EnumWindows(tb_dl_page, (LPARAM)io);
    EnumWindows(tb_smp_box, (LPARAM)main);
    box = g_smp_box;
    memset(pt, 0, sizeof pt);
    if (box && GetWindowRect(box, &r)) {
        pt[0].x = r.left + 25; pt[0].y = r.top + 40;       /* Exit Setup's text, left */
        pt[1].x = r.left + 4;  pt[1].y = r.top + 60;       /* its gray, left */
    }
    if (io[1] && GetWindowRect(io[1], &r)) {
        pt[2].x = r.left + 60; pt[2].y = r.top + 110;      /* the page's picture */
    }
    if (GetWindowRect(main, &r)) { pt[3].x = r.left + 160; pt[3].y = r.top + 200; }
    TB_LOG("dsmp: box %p page %p pts %ld,%ld %ld,%ld %ld,%ld %ld,%ld", (void *)box, (void *)io[1],
           pt[0].x, pt[0].y, pt[1].x, pt[1].y, pt[2].x, pt[2].y, pt[3].x, pt[3].y);
    while (GetTickCount() - t0 < 1500) {
        int st = 0;
        start = FindWindowA("DV2ControlHost", NULL);
        if (start && IsWindowVisible(start)) {
            st = 1;
            if (box) for (w = GetWindow(box, GW_HWNDPREV); w; w = GetWindow(w, GW_HWNDPREV))
                if (w == start) { st = 2; break; }              /* above the box */
            if (GetWindowLongA(start, GWL_EXSTYLE) & WS_EX_LAYERED) st += 10;
        }
        if (st != lastst) {
            TB_LOG("dsmp +%lu start %s%s", (unsigned long)(GetTickCount() - t0),
                   st % 10 == 0 ? "hidden" : st % 10 == 1 ? "visible, under the box" : "visible, over the box",
                   st >= 10 ? " (layered)" : "");
            lastst = st;
        }
        for (i = 0; i < 4; i++) {
            COLORREF c = (pt[i].x || pt[i].y) ? GetPixel(dc, pt[i].x, pt[i].y) : CLR_INVALID;
            if (c != last[i]) {
                static const char *nm[4] = { "boxtext", "boxgray", "pagepic", "bg" };
                TB_LOG("dsmp +%lu %s %06lX", (unsigned long)(GetTickCount() - t0), nm[i], (unsigned long)c);
                last[i] = c;
            }
        }
        Sleep(4);
    }
    ReleaseDC(NULL, dc);
    return 0;
}
static void tb_dl_event(HWND h)
{
    static volatile DWORD smp_busy_until;
    HANDLE th;
    DWORD now = GetTickCount();
    if (!g_main) return;
    tb_dl_install(g_main);
    g_dl_until = (now + 1500) ? now + 1500 : 1;
    (void)h;
    if (smp_busy_until && (LONG)(smp_busy_until - now) > 0) return;
    smp_busy_until = now + 1500;
    th = CreateThread(NULL, 0, tb_dl_smp, (LPVOID)g_main, 0, NULL);
    if (th) CloseHandle(th);
}
#else
#define TB_LOG(...) ((void)0)
#endif

typedef void (*tb_anyfn)(void);

#define TB_GAUGE_SET  0x491
#define TB_GAUGE_GET  0x492
#define TB_ABOUT_ID   1000
#define TB_BUTTON_ID  1                 /* About */
#define TB_CANCEL_ID  2                 /* Cancel */
#define TB_THBF_DISABLED 0x1
#define TB_THBF_HIDDEN   0x8
/* Owner 2026-11-18: the thumbnail closes on a click of either button, so
 * what the click opens (the About box, Exit Setup) has the attention, not
 * the thumbnail lingering over setup. */
#define TB_THBF_DISMISSONCLICK 0x2
#define TB_WM_DWMSENDICONICTHUMBNAIL         0x0323
#define TB_WM_DWMSENDICONICLIVEPREVIEWBITMAP 0x0326
#define TB_THBN_CLICKED 0x1800

enum { TBPF_NOPROGRESS = 0, TBPF_INDETERMINATE = 1, TBPF_NORMAL = 2, TBPF_ERROR = 4,
       TBPF_PAUSED = 8 };

/* ITaskbarList3, declared here: the headers only have it for
 * _WIN32_WINNT >= 0x0601 and the port builds for XP. */
typedef struct {
    DWORD dwMask;
    UINT  iId;
    UINT  iBitmap;
    HICON hIcon;
    WCHAR szTip[260];
    DWORD dwFlags;
} tb_thumbbutton;
#define TB_THB_ICON    0x2
#define TB_THB_TOOLTIP 0x4
#define TB_THB_FLAGS   0x8

typedef struct tb_list tb_list;
typedef struct {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(tb_list *, REFIID, void **);
    ULONG   (STDMETHODCALLTYPE *AddRef)(tb_list *);
    ULONG   (STDMETHODCALLTYPE *Release)(tb_list *);
    HRESULT (STDMETHODCALLTYPE *HrInit)(tb_list *);
    HRESULT (STDMETHODCALLTYPE *AddTab)(tb_list *, HWND);
    HRESULT (STDMETHODCALLTYPE *DeleteTab)(tb_list *, HWND);
    HRESULT (STDMETHODCALLTYPE *ActivateTab)(tb_list *, HWND);
    HRESULT (STDMETHODCALLTYPE *SetActiveAlt)(tb_list *, HWND);
    HRESULT (STDMETHODCALLTYPE *MarkFullscreenWindow)(tb_list *, HWND, BOOL);
    HRESULT (STDMETHODCALLTYPE *SetProgressValue)(tb_list *, HWND, ULONGLONG, ULONGLONG);
    HRESULT (STDMETHODCALLTYPE *SetProgressState)(tb_list *, HWND, int);
    HRESULT (STDMETHODCALLTYPE *RegisterTab)(tb_list *, HWND, HWND);
    HRESULT (STDMETHODCALLTYPE *UnregisterTab)(tb_list *, HWND);
    HRESULT (STDMETHODCALLTYPE *SetTabOrder)(tb_list *, HWND, HWND);
    HRESULT (STDMETHODCALLTYPE *SetTabActive)(tb_list *, HWND, HWND, DWORD);
    HRESULT (STDMETHODCALLTYPE *ThumbBarAddButtons)(tb_list *, HWND, UINT, tb_thumbbutton *);
    HRESULT (STDMETHODCALLTYPE *ThumbBarUpdateButtons)(tb_list *, HWND, UINT, tb_thumbbutton *);
} tb_vtbl;
struct tb_list { const tb_vtbl *v; };

static const GUID tb_clsid = { 0x56FDF344, 0xFD6D, 0x11D0,
    { 0x95, 0x8A, 0x00, 0x60, 0x97, 0xC9, 0xA0, 0x90 } };
static const GUID tb_iid3 = { 0xEA1AFB91, 0x9E28, 0x4B86,
    { 0x90, 0xE9, 0x9E, 0x9F, 0x8A, 0x5E, 0xEF, 0xAF } };

typedef HRESULT (WINAPI *CoInitializeEx_t)(LPVOID, DWORD);
typedef HRESULT (WINAPI *CoCreateInstance_t)(REFCLSID, LPUNKNOWN, DWORD, REFIID, LPVOID *);
typedef BOOL (WINAPI *ChangeWindowMessageFilterEx_t)(HWND, UINT, DWORD, void *);
typedef HRESULT (WINAPI *DwmSetWindowAttribute_t)(HWND, DWORD, LPCVOID, DWORD);
typedef HRESULT (WINAPI *DwmSetIconicThumbnail_t)(HWND, HBITMAP, DWORD);
typedef HRESULT (WINAPI *DwmSetIconicLivePreviewBitmap_t)(HWND, HBITMAP, POINT *, DWORD);
typedef HRESULT (WINAPI *DwmInvalidateIconicBitmaps_t)(HWND);

static LONG       g_started;
static HMODULE    g_icon_mod;
static volatile LONG g_box;            /* 0 none, TBPF_PAUSED, TBPF_ERROR */
static volatile LONG g_boxes;          /* message boxes (with or without an icon) and
                                        * pickers up (tbar_modal) */
static char       g_class[64] = "ISINSTALLSCLASS";
static tbar_probe g_probe;

static tb_list   *g_tb;
static int        g_tb_tried;
static HWND       g_main;              /* the window the bar / button are on */
/* The windows main_proc is on, each with the procedure it replaced: a
 * main window hidden and shown again is found again by the watcher, and
 * must not be subclassed a second time (its "previous" procedure would be
 * main_proc itself, which then calls itself). */
#define TB_MAXSUB 16                    /* the main window and its unowned boxes */
static struct { HWND h; WNDPROC prev; } g_sub[TB_MAXSUB];
static UINT       g_about_id;
static int        g_last_state = -1, g_last_value = -1, g_button_tries;
static int        g_cancel_on = -1;    /* the Cancel button's last enabled state */
static int        g_about_on = -1;     /* the About button's (grayed while its box is up) */
static int        g_buttons;           /* both buttons are on the thumbnail */
static DWORD      g_tb_tid;            /* the watcher's thread (woken by a click) */
/* A thumbnail click grays at once (owner's Sandbox 2026-11-17: Cancel
 * grayed both only a moment later, at the watcher's next pass, after Exit
 * Setup had come up).  GetTickCount at the click, 0 none: both buttons
 * (a Cancel or an About click) held grayed until what the click opens is
 * seen, or TB_HOLD_MS if it never comes.  g_hold_about (About alone) is no
 * longer set by a click. */
static volatile LONG g_hold_both, g_hold_about;
static int g_about_posted;      /* the thumbnail's WM_SYSCOMMAND About is on its way */
#define TB_HOLD_MS 2000
static volatile LONG g_cap_w, g_cap_h; /* DWM's thumbnail size (push_thumb) */
static UINT       g_tbc_msg;           /* "TaskbarButtonCreated" */
static volatile LONG g_tbc_seen;       /* it came since the last tick */
static int        g_main_ticks;
static HWND       g_main_setup;        /* hook_main has run for this g_main */        /* ticks since g_main was found */
static unsigned   g_thumb_sig;         /* what the thumbnail last showed */
static int        g_thumb_ticks;
static HBITMAP    g_thumb_cache;       /* the last composition, for a minimized setup */
static int        g_cache_w, g_cache_h;
static HBITMAP    g_full_cache;        /* the same at the window's own size (minimized peek) */
static int        g_full_w, g_full_h;
static int        g_keep_ticks;        /* ticks since the watcher's last picture */
/* The compositions are made on the window's thread (DWM's requests,
 * SC_MINIMIZE) and on the watcher's (kept fresh each second), so the
 * caches are handed out under a lock. */
static CRITICAL_SECTION g_cs;
static volatile LONG    g_cs_state;    /* 0 none, 1 being set up, 2 ready */

static void cache_lock(void)
{
    if (g_cs_state != 2) {
        if (InterlockedCompareExchange(&g_cs_state, 1, 0) == 0) {
            InitializeCriticalSection(&g_cs);
            InterlockedExchange(&g_cs_state, 2);
        } else {
            while (g_cs_state != 2) Sleep(0);
        }
    }
    EnterCriticalSection(&g_cs);
}

static void cache_unlock(void) { LeaveCriticalSection(&g_cs); }

/* The About-caption cache has a lock of its own: the thumbnail's quick
 * answer looks up the window in front (is_about) while the watcher may
 * be composing under g_cs, and must not wait for it (Alt+Tab, see
 * thumb_bitmap). */
static CRITICAL_SECTION g_acs;
static volatile LONG    g_acs_state;

static void about_lock(void)
{
    if (g_acs_state != 2) {
        if (InterlockedCompareExchange(&g_acs_state, 1, 0) == 0) {
            InitializeCriticalSection(&g_acs);
            InterlockedExchange(&g_acs_state, 2);
        } else {
            while (g_acs_state != 2) Sleep(0);
        }
    }
    EnterCriticalSection(&g_acs);
}

static void about_unlock(void) { LeaveCriticalSection(&g_acs); }
static RECT       g_cache_focus;       /* the foremost window in it */
static HWND       g_cache_front;       /* that window (RC36) */

/* RC38 (owner's RC37 screenshot, 2026-11-21: the minimized thumbnail was
 * the bare background again, "sometimes"): RC36 / RC37 remembered only the
 * last composition's front dialog, and one composition with nothing in
 * front (between pages, a restore's moment) forgot it.  The last few
 * dialogs that were in front are remembered; a composition with nothing in
 * front keeps the picture while any of them still exists, only hidden. */
#define TB_FRONTS 8
static HWND g_fronts[TB_FRONTS];

static void fronts_note(HWND f)
{
    int i;
    if (!f) return;
    for (i = 0; i < TB_FRONTS; i++) if (g_fronts[i] == f) return;
    memmove(g_fronts + 1, g_fronts, (TB_FRONTS - 1) * sizeof g_fronts[0]);
    g_fronts[0] = f;
}

static int fronts_hidden(void)
{
    int i;
    for (i = 0; i < TB_FRONTS; i++) {
        HWND f = g_fronts[i];
        if (!f) continue;
        if (!IsWindow(f)) { g_fronts[i] = NULL; continue; }
        if (!IsWindowVisible(f)) return 1;
    }
    return 0;
}
static DwmSetIconicThumbnail_t         dwm_thumb;
static DwmSetIconicLivePreviewBitmap_t dwm_peek;
static DwmInvalidateIconicBitmaps_t    dwm_inval;
static HWND       g_direct;            /* the launcher's dialog while its gauge runs */
/* UNINST.EXE's bar (tbar_init_uninst): where its structure is. */
static void     **g_un_global;
static int        g_un_done = -1, g_un_total = -1, g_un_flag = -1;
static HWND       g_un_dlg;
static int        g_direct_pct;

static void show(tb_list *t, HWND h, int state, int value);
static LRESULT restore_whole(WNDPROC prev, HWND h, UINT m, WPARAM w, LPARAM l);
static int  open_begin(HWND h);
static void open_end(HWND h);
static UINT g_open_msg;                 /* "IS3TbRestoreShown": open_end's turn */
static int  g_open_on;                  /* cloaked by open_begin, until open_end */
static tb_list *taskbar(void);

static WNDPROC sub_prev(HWND h)
{
    int i;
    for (i = 0; i < TB_MAXSUB; i++)
        if (g_sub[i].h == h) return g_sub[i].prev;
    return NULL;
}

/* The launcher: its dialog's bar takes the box's color at once (its
 * boxes are on the thread that owns the bar; there is no watcher). */
static void direct_colour(LONG box)
{
    tb_list *t;
    if (!g_direct || !(t = taskbar())) return;
    show(t, g_direct, box ? (int)box : TBPF_NORMAL, g_direct_pct);
}

/* ---- the message-box state ------------------------------------------- */

LONG tbar_box(UINT flags)
{
    LONG s;
    InterlockedIncrement(&g_boxes);           /* both buttons grayed while it is up */
    switch (flags & MB_ICONMASK) {
    case MB_ICONHAND:        s = TBPF_ERROR;  break;
    case MB_ICONQUESTION:
    case MB_ICONEXCLAMATION:
    case MB_ICONASTERISK:    s = TBPF_PAUSED; break;
    default:                 s = 0;           break;
    }
    if (!s) return g_box;
    s = InterlockedExchange(&g_box, s);
    direct_colour(g_box);
    return s;
}

void tbar_modal(int on)
{
    if (on) InterlockedIncrement(&g_boxes);
    else InterlockedDecrement(&g_boxes);
}

void tbar_box_end(LONG prev)
{
    InterlockedDecrement(&g_boxes);
    InterlockedExchange(&g_box, prev);
    direct_colour(prev);
}

/* ---- COM -------------------------------------------------------------- */

static HMODULE sys_lib(const char *name)
{
    char p[MAX_PATH + 32];
    UINT n = GetSystemDirectoryA(p, MAX_PATH);
    if (!n || n >= MAX_PATH) return NULL;
    lstrcatA(p, "\\");
    lstrcatA(p, name);
    return LoadLibraryA(p);                         /* System32 only */
}

static tb_list *taskbar(void)
{
    HMODULE ole;
    CoInitializeEx_t init;
    CoCreateInstance_t create;
    tb_list *t = NULL;

    if (g_tb || g_tb_tried) return g_tb;
    g_tb_tried = 1;
    ole = sys_lib("ole32.dll");
    if (!ole) return NULL;
    init = (CoInitializeEx_t)(tb_anyfn)GetProcAddress(ole, "CoInitializeEx");
    create = (CoCreateInstance_t)(tb_anyfn)GetProcAddress(ole, "CoCreateInstance");
    if (!init || !create) return NULL;
    init(NULL, 2 /* COINIT_APARTMENTTHREADED */);
    if (FAILED(create(&tb_clsid, NULL, CLSCTX_INPROC_SERVER, &tb_iid3, (void **)&t)) || !t)
        return NULL;                                    /* XP, Vista */
    if (FAILED(t->v->HrInit(t))) {
        t->v->Release(t);
        return NULL;
    }
    g_tb = t;
    g_probe.taskbar = 1;
    return g_tb;
}

/* ---- the main window -------------------------------------------------- */

typedef struct { DWORD pid; HWND found; } find_ctx;

static BOOL CALLBACK find_main(HWND h, LPARAM lp)
{
    find_ctx *c = (find_ctx *)lp;
    DWORD pid = 0;
    char cls[64];
    GetWindowThreadProcessId(h, &pid);
    if (pid != c->pid || !IsWindowVisible(h) || GetWindow(h, GW_OWNER)) return TRUE;
    /* The engine's background, the window with the taskbar button: class
     * ISINSTALLSCLASS in the early engines (3.00.077 / 078), InstallShield_
     * Win from about 3.00.10x on, where ISINSTALLSCLASS is a hidden window
     * it owns (tbarwatch, Rugrats 3.00.104, owner's Sandbox 2026-11-17:
     * the watcher looked for ISINSTALLSCLASS only and found nothing). */
    if (!GetClassNameA(h, cls, sizeof cls) ||
        (lstrcmpiA(cls, g_class) && lstrcmpiA(cls, "InstallShield_Win")))
        return TRUE;
    c->found = h;
    return FALSE;
}

static BOOL CALLBACK find_gauge(HWND h, LPARAM lp)
{
    char cls[32];
    if (!IsWindowVisible(h) || !GetClassNameA(h, cls, sizeof cls) || lstrcmpiA(cls, "ISBarCls"))
        return TRUE;
    *(HWND *)lp = h;
    return FALSE;
}

/* A visible ISBarCls in any visible top-level window of this process. */
static BOOL CALLBACK find_gauge_top(HWND h, LPARAM lp)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h)) return TRUE;
    EnumChildWindows(h, find_gauge, lp);
    return *(HWND *)lp == NULL;
}

/* Another dialog of this process up over the copy (the next-disk prompt,
 * Exit Setup's question, a message box): a visible top-level #32770 that
 * does not hold the gauge. */
typedef struct { HWND gauge_root; int found; HWND w; } prompt_ctx;

static BOOL CALLBACK find_prompt(HWND h, LPARAM lp)
{
    prompt_ctx *c = (prompt_ctx *)lp;
    DWORD pid = 0;
    char cls[16];
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || h == c->gauge_root || !IsWindowVisible(h)) return TRUE;
    if (!GetClassNameA(h, cls, sizeof cls) || lstrcmpA(cls, "#32770")) return TRUE;
    c->found = 1;
    c->w = h;                                       /* EnumWindows: the front-most */
    return FALSE;
}

/* ---- what is in front -------------------------------------------------
 * Our visible top-level windows in z-order, front first, the main window
 * left out, and the page-cover snapshots (layered) too. */
#define TB_MAXWIN 24
typedef struct { HWND w[TB_MAXWIN]; int n; int shown; char about[128]; } zlist;

static int is_dialog(HWND h)
{
    char cls[16];
    return GetClassNameA(h, cls, sizeof cls) && !lstrcmpA(cls, "#32770");
}

/* A window with a taskbar button of its own: unowned and not a tool
 * window, or WS_EX_APPWINDOW.  The engine's Exit Setup and its message
 * boxes are unowned (as on Windows 95; FINDINGS "MessageBox"). */
static int own_button(HWND h)
{
    LONG ex = GetWindowLongA(h, GWL_EXSTYLE);
    if (ex & WS_EX_APPWINDOW) return 1;
    return !GetWindow(h, GW_OWNER) && !(ex & WS_EX_TOOLWINDOW);
}

/* "&About..." -> "About" (the engine's About dialog 10106, "About
 * InstallShield", begins with the item's words). */
static void menu_plain(const char *in, char *out, int cap)
{
    int i, j;
    for (i = j = 0; in[i] && j < cap - 1; i++) {
        if (in[i] == '&') continue;
        if (in[i] == '\t') break;
        out[j++] = in[i];
    }
    while (j > 0 && (out[j - 1] == '.' || out[j - 1] == ' ')) j--;
    out[j] = '\0';
}

/* The engine's About box (DIALOG 10106 in every engine): an owned dialog
 * whose caption is the background's About item.  Only owned dialogs are
 * asked (the About box is the background's; an unowned window has its own
 * button and is left out anyway), each once: the answer is kept per
 * window.  The text is read with a time limit, as the engine's thread may
 * be busy copying (a wait there held the watcher: tbar_test P). */
#define TB_ABOUTCACHE 8
static struct { HWND h; int about; } g_aboutc[TB_ABOUTCACHE];
static int g_aboutc_next;

static int is_about_nl(HWND h, const char *about)
{
    char cap[128];
    DWORD_PTR got = 0;
    int i;
    if (!about[0] || !GetWindow(h, GW_OWNER) || !is_dialog(h)) return 0;
    for (i = 0; i < TB_ABOUTCACHE; i++)
        if (g_aboutc[i].h == h) return g_aboutc[i].about;
    cap[0] = '\0';
    if (!SendMessageTimeoutA(h, WM_GETTEXT, sizeof cap, (LPARAM)cap, SMTO_ABORTIFHUNG, 100, &got))
        return 0;
    cap[sizeof cap - 1] = '\0';
    i = g_aboutc_next++ % TB_ABOUTCACHE;
    g_aboutc[i].h = h;
    /* The caption begins with the item's words: the item is _isres.dll's
     * STRING 11182 / 11412, "About..." in every package seen ("About"
     * plain), the box the engine image's own DIALOG 10106 "About
     * InstallShield" (owner's Sandbox 2026-11-17: an exact match never
     * held, so the button stayed live). */
    {
        int n = lstrlenA(about), ok = 0;
        if (n > 0 && lstrlenA(cap) >= n) {
            char c = cap[n];
            cap[n] = '\0';
            ok = !lstrcmpiA(cap, about) && (c == '\0' || c == ' ');
        }
        g_aboutc[i].about = ok;
    }
    return g_aboutc[i].about;
}

static void about_lock(void);
static void about_unlock(void);

static int is_about(HWND h, const char *about)        /* both threads ask */
{
    int r;
    about_lock();
    r = is_about_nl(h, about);
    about_unlock();
    return r;
}

static UINT about_item(HWND h, char *text, int cap);

/* The About box is up (owner, Sandbox 2026-11-17: the About thumbnail
 * button grayed while it is, as the Cancel button is under a prompt). */
typedef struct { const char *about; int found; } about_ctx;

static BOOL CALLBACK find_about(HWND h, LPARAM lp)
{
    about_ctx *c = (about_ctx *)lp;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || h == g_main || !IsWindowVisible(h)) return TRUE;
    if (!is_about(h, c->about)) return TRUE;
    c->found = 1;
    return FALSE;
}

static int about_shown(void)
{
    char raw[128], plain[128];
    about_ctx c;
    int i;
    about_lock();
    for (i = 0; i < TB_ABOUTCACHE; i++)                 /* closed ones, as z_list */
        if (g_aboutc[i].h && !IsWindow(g_aboutc[i].h)) g_aboutc[i].h = NULL;
    about_unlock();
    if (!g_main || !about_item(g_main, raw, sizeof raw)) return 0;
    menu_plain(raw, plain, sizeof plain);
    c.about = plain;
    c.found = 0;
    EnumWindows(find_about, (LPARAM)&c);
    return c.found;
}

/* A question of the engine's over the page (owner, Sandbox 2026-11-17:
 * About grayed once the thumbnail's Cancel has brought up Exit Setup, and
 * under message boxes): a visible top-level dialog of this process with a
 * taskbar button of its own -- Exit Setup (10300) and the engine's
 * unowned message boxes are (FINDINGS "MessageBox"); the wizard pages,
 * the copy dialog and the About box are owned by the background.  Or a
 * visible dialog of ours that is disabled: something modal is up over it
 * (Browse, Choose Directory, a picker).  The dialog holding the gauge is
 * never one. */
static BOOL CALLBACK find_question(HWND h, LPARAM lp)
{
    DWORD pid = 0;
    HWND gauge = NULL;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || h == g_main || !IsWindowVisible(h) || IsIconic(h))
        return TRUE;
    /* own_button: a question of its own; disabled: a dialog has taken
     * over from it (owner, Sandbox 2026-11-17: the Browse dialog over the
     * destination page; any picker or prompt a page opens disables it,
     * while the page in use is enabled). */
    if (!is_dialog(h) || (!own_button(h) && IsWindowEnabled(h))) return TRUE;
    EnumChildWindows(h, find_gauge, (LPARAM)&gauge);
    if (gauge) return TRUE;
    *(int *)lp = 1;
    return FALSE;
}

/* About grayed: its box is up, a message box is, or a question is. */
static int about_blocked(void)
{
    int q = 0;
    if (g_box || g_boxes > 0) return 1;
    EnumWindows(find_question, (LPARAM)&q);
    return q || about_shown();
}

/* A click's hold (g_hold_both / g_hold_about) is still on. */
static int held(volatile LONG *at)
{
    LONG t = *at;
    if (!t) return 0;
    if (GetTickCount() - (DWORD)t < TB_HOLD_MS) return 1;
    InterlockedCompareExchange(at, 0, t);
    return 0;
}

/* On a click (the window's thread): hold, and wake the watcher now. */
static void hold(volatile LONG *at)
{
    DWORD now = GetTickCount();
    InterlockedExchange(at, (LONG)(now ? now : 1));
    g_probe.wakes++;
    if (g_tb_tid) PostThreadMessageA(g_tb_tid, WM_NULL, 0, 0);
}

/* What the click opened is up (Exit Setup, the About box): the real state
 * grays from here on, and the hold goes, so closing it frees at once. */
static void holds_settle(void)
{
    if (held(&g_hold_both) && about_blocked()) InterlockedExchange(&g_hold_both, 0);
    if (held(&g_hold_about) && about_shown()) InterlockedExchange(&g_hold_about, 0);
}

/* Owned, at any depth, by a visible owned window with a button of its own
 * (WS_EX_APPWINDOW): Windows' Map Network Drive, whose Browse For Folder
 * (owned by it; host probe 2026-12-01: -> NativeHWNDHost, APPWINDOW ->
 * the picker) belongs to that window, not to setup's thumbnail (owner,
 * Sandbox SB-4). */
static int of_own_button(HWND h)
{
    int n;
    for (n = 0; n < 16 && (h = GetWindow(h, GW_OWNER)) != NULL && h != g_main; n++)
        if ((GetWindowLongA(h, GWL_EXSTYLE) & WS_EX_APPWINDOW) && IsWindowVisible(h)) return 1;
    return 0;
}

/* Our visible top-level windows in z-order, front first, the main window
 * left out, and the page-cover snapshots (layered) too.  For what the
 * thumbnail and peek show (z->shown), also windows with a taskbar button
 * of their own (they have their own thumbnail: shown here too they were
 * duplicated, owner's Sandbox 2026-11-17), what those own, and the About box (owner: it
 * should not take over the thumbnail). */
static BOOL CALLBACK z_collect(HWND h, LPARAM lp)
{
    zlist *z = (zlist *)lp;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || h == g_main || !IsWindowVisible(h) || IsIconic(h))
        return TRUE;
    if (GetWindowLongA(h, GWL_EXSTYLE) & WS_EX_LAYERED) return TRUE;
    if (z->shown && (own_button(h) || of_own_button(h) || is_about(h, z->about))) return TRUE;
    if (z->n < TB_MAXWIN) z->w[z->n++] = h;
    return TRUE;
}

static void z_list(zlist *z, int shown)
{
    z->n = 0;
    z->shown = shown;
    z->about[0] = '\0';
    {   /* forget closed windows (a handle may come back as another one) */
        int i;
        about_lock();
        for (i = 0; i < TB_ABOUTCACHE; i++)
            if (g_aboutc[i].h && !IsWindow(g_aboutc[i].h)) g_aboutc[i].h = NULL;
        about_unlock();
    }
    if (shown && g_main) {
        char raw[128];
        if (about_item(g_main, raw, sizeof raw)) menu_plain(raw, z->about, sizeof z->about);
    }
    EnumWindows(z_collect, (LPARAM)z);
}

/* The foremost thing setup shows: a top-level dialog or box of ours,
 * else the copy dialog (the gauge's parent), else NULL (the background).
 * shown: for the thumbnail (see z_collect); 0 for the Cancel button. */
static HWND foremost_of(int shown)
{
    zlist z;
    HWND gauge = NULL;
    int i;
    z_list(&z, shown);
    for (i = 0; i < z.n; i++)
        if (is_dialog(z.w[i])) return z.w[i];
    EnumWindows(find_gauge_top, (LPARAM)&gauge);
    return gauge ? GetParent(gauge) : NULL;
}

static HWND foremost(void) { return foremost_of(0); }
static HWND foremost_shown(void) { return foremost_of(1); }

#define TB_WIZ_CANCEL 9                 /* the wizard pages' Cancel */

static HWND usable_button(HWND d, int id)
{
    HWND b = GetDlgItem(d, id);
    return b && IsWindowVisible(b) && IsWindowEnabled(b) ? b : NULL;
}

/* A modal dialog of ours up without a Cancel of its own (owner's RC26
 * Sandbox, 2026-11-20: Cancel stayed live under Rugrats' "Confirm New
 * Directory", _isres.dll 12004, Yes 6 / No 7 only).  Modal: its owner
 * disabled, or unowned with the main window disabled.  It holds the
 * input whatever the z-order (the page, enabled, raised over it was
 * taken as the front by foremost(): harness `tbar` K5). */
static BOOL CALLBACK find_modal_nocancel(HWND h, LPARAM lp)
{
    DWORD pid = 0;
    HWND o;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || h == g_main || !IsWindowVisible(h) || IsIconic(h) ||
        !IsWindowEnabled(h) || !is_dialog(h) || (GetWindowLongA(h, GWL_EXSTYLE) & WS_EX_LAYERED))
        return TRUE;
    o = GetWindow(h, GW_OWNER);
    if (o ? IsWindowEnabled(o) : (!g_main || IsWindowEnabled(g_main))) return TRUE;
    if (usable_button(h, TB_WIZ_CANCEL) || usable_button(h, IDCANCEL)) return TRUE;
    *(int *)lp = 1;
    return FALSE;
}

/* What the thumbnail's Cancel acts on: returns the window to send to
 * (NULL: nothing, grayed), with *button the dialog button to press, or
 * NULL for the background's own Close. */
static HWND cancel_target(char *text, int cap, HWND *button)
{
    HWND d, b = NULL;
    LONG st;
    HMENU sm;
    UINT ms;
    if (button) *button = NULL;
    if (text && cap > 0) lstrcpynA(text, "Cancel", cap);
    if (g_box || g_boxes > 0 || !g_main) return NULL;
    /* Grayed under the About box as under Exit Setup (owner, 2026-11-17),
     * whether or not the engine's About is modal on the background. */
    if (about_shown()) return NULL;
    {
        int modal = 0;
        EnumWindows(find_modal_nocancel, (LPARAM)&modal);
        if (modal) return NULL;
    }
    d = foremost();
    st = GetWindowLongA(g_main, GWL_STYLE);
    if (!IsWindowEnabled(g_main)) {                     /* a modal prompt is up */
        if (!d || !IsWindowEnabled(d) || !(b = usable_button(d, TB_WIZ_CANCEL))) return NULL;
    } else if ((st & WS_CAPTION) == WS_CAPTION && (st & WS_SYSMENU) &&
               (sm = GetSystemMenu(g_main, FALSE)) != NULL &&
               (ms = GetMenuState(sm, SC_CLOSE, MF_BYCOMMAND)) != (UINT)-1 &&
               !(ms & (MF_GRAYED | MF_DISABLED))) {
        /* Its X, but only while what is in front has a Cancel of its own
         * (owner's Sandbox 2026-11-17: live on the Finish page, which has
         * none, though the X there still asks Exit Setup). */
        if (d && !usable_button(d, TB_WIZ_CANCEL) && !usable_button(d, IDCANCEL)) return NULL;
        return g_main;
    } else {
        if (!d || !IsWindowEnabled(d)) return NULL;
        if (!(b = usable_button(d, TB_WIZ_CANCEL)) && !(b = usable_button(d, IDCANCEL)))
            return NULL;
    }
    if (button) *button = b;
    if (text) {
        int i, j;
        char raw[64];
        DWORD_PTR got = 0;
        /* Not GetWindowText: for a window of this process it sends
         * WM_GETTEXT and waits, unbounded, for the engine's thread, which
         * looks at no messages while it copies (the watcher stood still). */
        raw[0] = '\0';
        if (!SendMessageTimeoutA(b, WM_GETTEXT, sizeof raw, (LPARAM)raw, SMTO_ABORTIFHUNG, 100,
                                 &got) || !got || !raw[0])
            lstrcpyA(raw, "Cancel");
        raw[sizeof raw - 1] = '\0';
        for (i = j = 0; raw[i] && j < cap - 1; i++)
            if (raw[i] != '&') text[j++] = raw[i];
        text[j] = '\0';
    }
    return d;
}

/* ---- the thumbnail ----------------------------------------------------- */

static HBITMAP dib(HDC dc, int w, int h, DWORD **bits)
{
    BITMAPINFO bi;
    void *p = NULL;
    HBITMAP hb;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;                       /* top-down */
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    hb = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &p, NULL, 0);
    if (bits) *bits = (DWORD *)p;
    return hb;
}

static void opaque(DWORD *bits, int n)
{
    int i;
    for (i = 0; i < n; i++) bits[i] |= 0xFF000000u;
}

/* A window's picture without asking it to paint.  Under the compositor a
 * BitBlt from its window DC reads its own surface: right where other
 * windows cover it, and with no message to the window (scratch probe
 * 2026-11-17: 0 messages; PrintWindow, with flags 0 or
 * PW_RENDERFULLCONTENT alike, sends WM_PAINT, WM_NCPAINT and
 * WM_ERASEBKGND, and the repaint of setup's frame and page showed as
 * flicker while the thumbnail was asked for: owner's Sandbox).  Without
 * the compositor (XP, Vista / 7 basic) there is no such surface:
 * PrintWindow. */
typedef HRESULT (WINAPI *DwmIsCompositionEnabled_t)(BOOL *);
static DwmIsCompositionEnabled_t dwm_comp;

static void capture(HWND h, HDC dst, int w, int hgt)
{
    BOOL on = FALSE;
    if (dwm_comp && SUCCEEDED(dwm_comp(&on)) && on) {
        HDC wdc = GetWindowDC(h);
        if (wdc) {
            BitBlt(dst, 0, 0, w, hgt, wdc, 0, 0, SRCCOPY);
            ReleaseDC(h, wdc);
            g_probe.blits++;
            return;
        }
    }
    PrintWindow(h, dst, 0);
    g_probe.prints++;
}

/* src's (sx, sy, sw, sh) scaled to fit max_w x max_h at its own shape.
 * pad (the taskbar thumbnail): the bitmap is exactly max_w x max_h, the
 * picture centered and the rest transparent -- the taskbar stretches a
 * bitmap of any other size to the one it asked for (owner's Sandbox
 * 2026-11-17).  Otherwise (the peek) the bitmap is the fitted size.
 * grow: whether the picture may be enlarged. */
static HBITMAP fit_into(HDC src, int sx, int sy, int sw, int sh, int max_w, int max_h,
                        int pad, int grow)
{
    HDC sdc, dst;
    HBITMAP out, od;
    DWORD *bits = NULL;
    int w, hh, bw, bh, ox, oy, x, y;
    if (sw <= 0 || sh <= 0 || max_w <= 0 || max_h <= 0) return NULL;
    w = max_w;
    hh = (int)((LONGLONG)sh * w / sw);
    if (hh > max_h) { hh = max_h; w = (int)((LONGLONG)sw * hh / sh); }
    if (!grow && (w > sw || hh > sh)) { w = sw; hh = sh; }
    if (w < 1) w = 1;
    if (hh < 1) hh = 1;
    bw = pad ? max_w : w;
    bh = pad ? max_h : hh;
    ox = (bw - w) / 2;
    oy = (bh - hh) / 2;
    sdc = GetDC(NULL);
    dst = CreateCompatibleDC(sdc);
    out = dib(sdc, bw, bh, &bits);                      /* zeroed: transparent */
    if (dst && out && bits) {
        od = (HBITMAP)SelectObject(dst, out);
        SetStretchBltMode(dst, HALFTONE);
        SetBrushOrgEx(dst, 0, 0, NULL);
        StretchBlt(dst, ox, oy, w, hh, src, sx, sy, sw, sh, SRCCOPY);
        SelectObject(dst, od);
        GdiFlush();
        for (y = oy; y < oy + hh; y++)                  /* the picture opaque */
            for (x = ox; x < ox + w; x++) bits[y * bw + x] |= 0xFF000000u;
        g_probe.out_w = bw;
        g_probe.out_h = bh;
        SetRect(&g_probe.drawn, ox, oy, ox + w, oy + hh);
        g_probe.corner_alpha = (int)(bits[0] >> 24);
        g_probe.centre_alpha = (int)(bits[(bh / 2) * bw + bw / 2] >> 24);
    } else if (out) {
        DeleteObject(out);
        out = NULL;
    }
    if (dst) DeleteDC(dst);
    ReleaseDC(NULL, sdc);
    return out;
}

/* The scene as setup shows it, into big (the main window's size): the
 * main window, then every visible window of ours on it, back to front.
 * fresh_bg: the background drawn anew (PrintWindow) rather than read from
 * its surface -- the surface can hold pixels drawn under a dialog and
 * never painted over, since the dialog hides them on screen (a ghost
 * page in the peek, owner's Sandbox 2026-11-17).  Only the peek asks for
 * it: while the peek shows, Windows shows our picture in the window's
 * place, so the repaint is not seen. */
typedef HRESULT (WINAPI *DwmGetWindowAttribute_t)(HWND, DWORD, PVOID, DWORD);
static DwmGetWindowAttribute_t g_dwm_get;

static void draw_scene(HDC big, const RECT *mr, int fresh_bg)
{
    HDC sdc = GetDC(NULL);
    zlist z;
    int i;
    if (fresh_bg) {
        PrintWindow(g_main, big, 0);
        g_probe.prints++;
    } else {
        capture(g_main, big, mr->right - mr->left, mr->bottom - mr->top);
    }
    z_list(&z, 1);
    for (i = z.n - 1; i >= 0; i--) {                  /* back to front */
        RECT r;
        HDC wdc;
        HBITMAP wb, owb;
        int w, h;
        if (!GetWindowRect(z.w[i], &r)) continue;
        w = r.right - r.left;
        h = r.bottom - r.top;
        if (w <= 0 || h <= 0) continue;
        wdc = CreateCompatibleDC(sdc);
        wb = dib(sdc, w, h, NULL);
        if (wdc && wb) {
            owb = (HBITMAP)SelectObject(wdc, wb);
            capture(z.w[i], wdc, w, h);
            BitBlt(big, r.left - mr->left, r.top - mr->top, w, h, wdc, 0, 0, SRCCOPY);
            SelectObject(wdc, owb);
        }
        if (wb) DeleteObject(wb);
        if (wdc) DeleteDC(wdc);
    }
    ReleaseDC(NULL, sdc);
}

/* The peek (Aero Peek's live preview): the scene at the window's own
 * size -- not the 1280 px cache stretched back up, nor squeezed into the
 * client area (both blurred it) -- with a fresh background.  Minimized:
 * the cache, at the size it was taken. */
static DWORD g_peek_tick;
static HBITMAP peek_bitmap(void)
{
    RECT mr;
    HDC sdc, big;
    HBITMAP bb = NULL, ob;
    DWORD *bits = NULL;
    int mw, mh;
    g_peek_tick = GetTickCount();
    if (!g_main || IsIconic(g_main) || !GetWindowRect(g_main, &mr)) return NULL;
    mw = mr.right - mr.left;
    mh = mr.bottom - mr.top;
    if (mw <= 0 || mh <= 0) return NULL;
    sdc = GetDC(NULL);
    big = CreateCompatibleDC(sdc);
    if (big && (bb = dib(sdc, mw, mh, &bits)) != NULL && bits) {
        ob = (HBITMAP)SelectObject(big, bb);
        draw_scene(big, &mr, 1);
        SelectObject(big, ob);
        GdiFlush();
        opaque(bits, mw * mh);
        g_probe.peek_w = mw;
        g_probe.peek_h = mh;
    }
    if (big) DeleteDC(big);
    ReleaseDC(NULL, sdc);
    return bb;
}

/* The screen as setup shows it (draw_scene), at most 1280 px wide (kept
 * as the cache, for the thumbnail of a minimized setup), and at its own
 * size (kept for the peek of a minimized setup).  focus: the foremost
 * window's rectangle in it.  minimizing: the window is iconic already but
 * still where it was (WM_WINDOWPOSCHANGING with SWP_STATECHANGED), the
 * last moment its picture can be read. */
static HWND picker_under(HWND f);

static int compose_at_nl(int minimizing)
{
    RECT mr;
    HDC sdc, big, small;
    HBITMAP bb, sb, ob, os;
    int mw, mh, cw, ch;
    HWND front;

    if (!g_main || (IsIconic(g_main) && !minimizing) || !GetWindowRect(g_main, &mr) ||
        mr.left <= -32000)
        return g_thumb_cache != NULL;
    mw = mr.right - mr.left;
    mh = mr.bottom - mr.top;
    if (mw <= 0 || mh <= 0) return g_thumb_cache != NULL;
    /* RC36 (owner's RC35 screenshot, 2026-11-20: after Show Desktop the
     * thumbnail was the bare background, the Welcome page missing): Show
     * Desktop hides the owned pages first and minimizes the main window a
     * moment later, and a composition taken in between had no dialog in
     * front.  While the dialog in front of the kept picture still exists
     * but is hidden (its owner on the way down), the kept picture stays. */
    if (g_thumb_cache && fronts_hidden() && !foremost_shown()) {
        g_probe.front_kept++;
        return 1;
    }
    sdc = GetDC(NULL);
    big = CreateCompatibleDC(sdc);
    small = CreateCompatibleDC(sdc);
    bb = dib(sdc, mw, mh, NULL);
    if (!big || !small || !bb) goto fail;
    ob = (HBITMAP)SelectObject(big, bb);
    draw_scene(big, &mr, 0);
    front = foremost_shown();
    g_cache_front = front;                              /* RC36: see the check above */
    fronts_note(front);
    cw = mw > 1280 ? 1280 : mw;
    ch = (int)((LONGLONG)mh * cw / mw);
    if (ch < 1) ch = 1;
    {
        DWORD *bits = NULL;
        sb = dib(sdc, cw, ch, &bits);
        if (!sb) { SelectObject(big, ob); goto fail; }
        os = (HBITMAP)SelectObject(small, sb);
        SetStretchBltMode(small, HALFTONE);
        SetBrushOrgEx(small, 0, 0, NULL);
        StretchBlt(small, 0, 0, cw, ch, big, 0, 0, mw, mh, SRCCOPY);
        SelectObject(small, os);
        GdiFlush();
        opaque(bits, cw * ch);
    }
    SelectObject(big, ob);
    if (g_thumb_cache) DeleteObject(g_thumb_cache);
    g_thumb_cache = sb;
    g_cache_w = cw;
    g_cache_h = ch;
    SetRect(&g_cache_focus, 0, 0, cw, ch);
    if (front) {
        RECT r, ru;
        HWND under = picker_under(front);               /* RC44: the picker with its page */
        if (GetWindowRect(front, &r)) {
            if (under && GetWindowRect(under, &ru)) UnionRect(&r, &r, &ru);
            g_cache_focus.left   = (int)((LONGLONG)(r.left - mr.left) * cw / mw);
            g_cache_focus.top    = (int)((LONGLONG)(r.top - mr.top) * ch / mh);
            g_cache_focus.right  = (int)((LONGLONG)(r.right - mr.left) * cw / mw);
            g_cache_focus.bottom = (int)((LONGLONG)(r.bottom - mr.top) * ch / mh);
            IntersectRect(&g_cache_focus, &g_cache_focus, &(RECT){ 0, 0, cw, ch });
            if (IsRectEmpty(&g_cache_focus)) SetRect(&g_cache_focus, 0, 0, cw, ch);
        }
    }
    g_probe.thumbs++;
    g_probe.focus = g_cache_focus;
    g_probe.cache_w = cw;
    g_probe.cache_h = ch;
    if (g_full_cache) DeleteObject(g_full_cache);
    g_full_cache = bb;                                  /* kept: the minimized peek */
    g_full_w = mw;
    g_full_h = mh;
    g_probe.full_w = mw;
    g_probe.full_h = mh;
    DeleteDC(big);
    DeleteDC(small);
    ReleaseDC(NULL, sdc);
    return 1;
fail:
    if (bb) DeleteObject(bb);
    if (big) DeleteDC(big);
    if (small) DeleteDC(small);
    ReleaseDC(NULL, sdc);
    return g_thumb_cache != NULL;
}

/* No new picture while a restore is under way (cloaked) or settling after
 * it (owner's Sandbox 2026-11-19, rapid Win+D runs: the minimized
 * thumbnail showed the page without its picture on the left).  Back from
 * minimized, the page in front changes, and thumb_refresh composed at
 * once, before the engine had painted the page's bitmap; Win+D again
 * within the second minimized setup with that half-drawn scene kept, as
 * the composition is only renewed while setup is on screen.  (That was
 * RC10, where a Win+D restore was neither cloaked nor repainted at once;
 * since RC11 both restore paths repaint this thread's windows before they
 * are uncloaked, so the gap is the cloaked stretch itself.)  So, while a
 * picture is kept, it stays while the restore is cloaked and for
 * TB_SETTLE_MS after (another thread's paints); a minimize in between
 * keeps the picture from before (what setup showed, whole).  Longer
 * would cost: a page moved soon after a restore, then Win+D, would keep
 * its old place (tbar_test N with 600 ms). */
#define TB_SETTLE_MS 150
static volatile LONG g_rest_cloaked, g_settle_on, g_settle_start;

static int settling(void)       /* wrap-safe: elapsed time, never a deadline */
{
    return g_rest_cloaked ||
           (g_settle_on && GetTickCount() - (DWORD)g_settle_start < TB_SETTLE_MS);
}

static int compose_at(int minimizing)
{
    int r;
    if (g_thumb_cache && settling()) {
        g_probe.settle_kept++;
        return 1;
    }
    cache_lock();
    r = compose_at_nl(minimizing);
    cache_unlock();
    return r;
}

static int compose(void) { return compose_at(0); }
static HBITMAP thumb_bitmap(int max_w, int max_h, int crop);

/* The peek of a minimized setup: DWM shows it where the window will come
 * back to, at the bitmap's size, so it is the scene at the window's own
 * size as last composed (taken at the moment of minimizing too).  Owner,
 * Sandbox 2026-11-17: the minimized window's rectangle (a caption's
 * size) was used, and the scene showed shrunk to a sliver at the
 * screen's top left. */
static HBITMAP peek_minimized_nl(void)
{
    HDC sdc, src;
    HBITMAP out = NULL, os;
    WINDOWPLACEMENT wp;
    if (g_full_cache && g_full_w > 0 && g_full_h > 0) {
        sdc = GetDC(NULL);
        src = CreateCompatibleDC(sdc);
        if (src) {
            os = (HBITMAP)SelectObject(src, g_full_cache);
            out = fit_into(src, 0, 0, g_full_w, g_full_h, g_full_w, g_full_h, 1, 0);
            SelectObject(src, os);
            DeleteDC(src);
        }
        ReleaseDC(NULL, sdc);
        if (out) {
            g_probe.peek_w = g_full_w;
            g_probe.peek_h = g_full_h;
            return out;
        }
    }
    /* none kept: the small cache, enlarged to the size it comes back at */
    memset(&wp, 0, sizeof wp);
    wp.length = sizeof wp;
    if (!g_main || !GetWindowPlacement(g_main, &wp)) return NULL;
    out = thumb_bitmap(wp.rcNormalPosition.right - wp.rcNormalPosition.left,
                       wp.rcNormalPosition.bottom - wp.rcNormalPosition.top, 0);
    return out;
}

static HBITMAP peek_minimized(void)
{
    HBITMAP b;
    cache_lock();
    b = peek_minimized_nl();
    cache_unlock();
    return b;
}

/* One window by itself (capture: no repaint under the compositor), fitted
 * into the thumbnail at its own shape, never enlarged. */
static HBITMAP window_bitmap(HWND h, int max_w, int max_h)
{
    RECT r;
    HDC sdc, big;
    HBITMAP bb, out = NULL, ob;
    int ww, wh;
    if (!GetWindowRect(h, &r)) return NULL;
    ww = r.right - r.left;
    wh = r.bottom - r.top;
    if (ww <= 0 || wh <= 0 || max_w <= 0 || max_h <= 0) return NULL;
    sdc = GetDC(NULL);
    big = CreateCompatibleDC(sdc);
    bb = dib(sdc, ww, wh, NULL);
    if (big && bb) {
        ob = (HBITMAP)SelectObject(big, bb);
        capture(h, big, ww, wh);
        out = fit_into(big, 0, 0, ww, wh, max_w, max_h, 1, 0);
        SelectObject(big, ob);
        if (out) {
            g_probe.crop = g_cache_focus;               /* what was shown */
            g_probe.direct = 1;
            g_probe.drew = h;
        }
    }
    if (bb) DeleteObject(bb);
    if (big) DeleteDC(big);
    ReleaseDC(NULL, sdc);
    return out;
}

/* RC44 (owner, RC43 Sandbox 2R: "have the directory selector dialog
 * overlay the main dialog within the thumbnail but leave other rules
 * alone"): with the Choose Directory picker in front the thumbnail showed
 * the picker alone.  The picker is an old-style common file dialog
 * (_ISRES DIALOG 10500 as GetOpenFileNameA's template: FINDINGS "Choose
 * Directory"), known by its folder list (lst2, 0x461) and drives combo
 * (cmb2, 0x471).  With it in front, the thumbnail is the page under it
 * with the picker drawn over it where it sits: the smallest rectangle
 * holding both.  Any other window in front is shown alone, as before. */
static int is_dir_picker(HWND h)
{
    return h && is_dialog(h) && GetDlgItem(h, 0x461) && GetDlgItem(h, 0x471);
}

/* The dialog of ours the picker sits on: its owner, else the next dialog
 * below it in z-order (never the main window). */
static HWND picker_under(HWND f)
{
    HWND o;
    zlist z;
    int i;
    if (!is_dir_picker(f)) return NULL;
    o = GetWindow(f, GW_OWNER);
    if (o && o != g_main && IsWindowVisible(o) && !IsIconic(o) && is_dialog(o)) {
        DWORD pid = 0;
        GetWindowThreadProcessId(o, &pid);
        if (pid == GetCurrentProcessId()) return o;
    }
    z_list(&z, 1);
    for (i = 0; i < z.n; i++)
        if (z.w[i] == f) break;
    for (i++; i < z.n; i++)
        if (is_dialog(z.w[i])) return z.w[i];
    return NULL;
}

/* The page and the picker over it, in one picture (capture: no repaint). */
static HBITMAP pair_bitmap(HWND under, HWND f, int max_w, int max_h)
{
    RECT ru, rf, u;
    HDC sdc, big;
    HBITMAP bb, out = NULL, ob;
    HWND w[2];
    int k, uw, uh;
    if (!GetWindowRect(under, &ru) || !GetWindowRect(f, &rf)) return NULL;
    UnionRect(&u, &ru, &rf);
    uw = u.right - u.left;
    uh = u.bottom - u.top;
    if (uw <= 0 || uh <= 0 || uw > 16384 || uh > 16384 || max_w <= 0 || max_h <= 0) return NULL;
    sdc = GetDC(NULL);
    big = CreateCompatibleDC(sdc);
    bb = dib(sdc, uw, uh, NULL);
    if (big && bb) {
        ob = (HBITMAP)SelectObject(big, bb);
        PatBlt(big, 0, 0, uw, uh, BLACKNESS);
        w[0] = under;
        w[1] = f;
        for (k = 0; k < 2; k++) {                       /* back to front */
            RECT r;
            HDC wdc;
            HBITMAP wb, owb;
            int ww, wh;
            if (!GetWindowRect(w[k], &r)) continue;
            ww = r.right - r.left;
            wh = r.bottom - r.top;
            if (ww <= 0 || wh <= 0) continue;
            wdc = CreateCompatibleDC(sdc);
            wb = dib(sdc, ww, wh, NULL);
            if (wdc && wb) {
                owb = (HBITMAP)SelectObject(wdc, wb);
                capture(w[k], wdc, ww, wh);
                BitBlt(big, r.left - u.left, r.top - u.top, ww, wh, wdc, 0, 0, SRCCOPY);
                SelectObject(wdc, owb);
            }
            if (wb) DeleteObject(wb);
            if (wdc) DeleteDC(wdc);
        }
        out = fit_into(big, 0, 0, uw, uh, max_w, max_h, 1, 0);
        SelectObject(big, ob);
        if (out) {
            g_probe.direct = 1;
            g_probe.drew = f;
            g_probe.pairs++;
        }
    }
    if (bb) DeleteObject(bb);
    if (big) DeleteDC(big);
    ReleaseDC(NULL, sdc);
    return out;
}

/* The part of the cache the thumbnail shows: the foremost window with a
 * margin of the background around it (the whole screen when nothing is
 * in front), scaled to fit max_w x max_h. */
static HBITMAP thumb_bitmap_nl(int max_w, int max_h, int crop)
{
    RECT c;
    HDC sdc, src;
    HBITMAP out, os;

    if (max_w <= 0 || max_h <= 0) return NULL;
    g_probe.direct = 0;
    /* The background alone (thumb_bitmap tried the window in front), or
     * setup minimized: the watcher's composition (renewed each second, as
     * what is in front changes, and at SC_MINIMIZE), composed here only
     * when there is none yet. */
    if (!(crop && g_thumb_cache) && !compose()) return NULL;
    if (!g_thumb_cache) return NULL;
    SetRect(&c, 0, 0, g_cache_w, g_cache_h);
    /* minimized: the window that was in front as it went down; on screen
     * with nothing in front: the whole background */
    /* RC37: also while the window in front is only hidden (Show Desktop's
     * gap before the minimize: the whole scene showed for a moment) */
    if (crop && g_main && !EqualRect(&g_cache_focus, &c) && (IsIconic(g_main) || fronts_hidden()))
        c = g_cache_focus;
    sdc = GetDC(NULL);
    src = CreateCompatibleDC(sdc);
    out = NULL;
    if (src) {
        os = (HBITMAP)SelectObject(src, g_thumb_cache);
        out = fit_into(src, c.left, c.top, c.right - c.left, c.bottom - c.top, max_w, max_h,
                       crop, 1);
        SelectObject(src, os);
        DeleteDC(src);
    }
    ReleaseDC(NULL, sdc);
    g_probe.crop = c;
    return out;
}

static HBITMAP thumb_bitmap(int max_w, int max_h, int crop)
{
    HBITMAP b;
    if (crop && max_w > 0 && max_h > 0) {
        /* Exactly the window in front, at its own shape (owner 2026-11-17:
         * "explicitly map to the dialogs, so they show properly"; a crop
         * with background around it, reshaped, was stretched), drawn from
         * the window itself while it is on screen (sharp).
         * Quick, and outside the composition lock: Windows 11's Alt+Tab
         * takes the picture once and keeps a blank tile for good when the
         * answer comes later than about 20 ms (host probe 2026-11-17: 15
         * ms shown, 30 ms black; owner's Sandbox: blank).  Composing the
         * monitor-sized background first took 24 ms on the host, and the
         * watcher composes under that lock each second. */
        HWND front = (g_main && !IsIconic(g_main)) ? foremost_shown() : NULL, under;
        g_probe.direct = 0;
        b = NULL;
        if (front && (under = picker_under(front)) != NULL)    /* RC44: picker over its page */
            b = pair_bitmap(under, front, max_w, max_h);
        if (!b && front) b = window_bitmap(front, max_w, max_h);
        if (b) return b;
    }
    cache_lock();
    b = thumb_bitmap_nl(max_w, max_h, crop);
    cache_unlock();
    return b;
}

/* ---- the main window's own messages ------------------------------------ */

/* A thumbnail click brings setup to the front before what it opens comes
 * up (owner's Sandbox 2026-11-18: About from the thumbnail opened with a
 * gray caption, not focused).  The click is Explorer's input, and the
 * taskbar passes setup no right to take the foreground, so the box was
 * created behind the foreground lock.  A click on setup's own thumbnail
 * button is the user asking for setup, as a click on its taskbar button
 * is: minimized, it is restored (SC_RESTORE: whole, restore_whole), then
 * the window Windows itself would activate for it (the last active
 * popup: the page) is made the foreground; where Windows refuses, the
 * same with this thread's input attached for that moment to the
 * foreground window's thread (the taskbar's).  Nothing else changes. */
/* Make t the foreground: plainly, else with this thread's input attached to
 * the foreground thread's for that moment.  1: done. */
static int take_front(HWND t)
{
    HWND fg = GetForegroundWindow();
    DWORD me = GetCurrentThreadId(), ft = fg ? GetWindowThreadProcessId(fg, NULL) : 0;
    if (SetForegroundWindow(t) && GetForegroundWindow() == t) return 1;
    if (ft && ft != me && AttachThreadInput(me, ft, TRUE)) {
        SetForegroundWindow(t);
        AttachThreadInput(me, ft, FALSE);
    }
    return GetForegroundWindow() == t;
}

/* RC46 (owner, RC45 Sandbox A Z4: "Taskbar button just flashes yellow.  I
 * want it to forcefully come front (like I'm alt+tabbing)").  RC44's
 * un_lift used take_front, which every host harness passed: on the
 * owner's PC the live foreground lock timeout is 0 (SPI_GETFOREGROUND-
 * LOCKTIMEOUT, 2026-11-21), so any SetForegroundWindow works there.  In
 * the Sandbox (Windows' default lock, the uninstaller elevated, Notepad
 * clicked last) it was refused and Windows flashed the button instead.
 * Not reproduced on the host even with the default lock set for a probe
 * (scratch fgprobe: plain and attached both took the front, elevated
 * too), so the order follows field evidence: RC16 / RC17's zero-pixel
 * mouse move took the front from the elevated engine in the Sandbox
 * (right-click rounds); then take_front; then SwitchToThisWindow, the
 * call Alt+Tab makes. */
typedef void (WINAPI *sttw_t)(HWND, BOOL);

int tbar_force_front(HWND t)
{
    static sttw_t sttw;
    static int looked;
    HWND root;
    INPUT in;
    if (!t || !IsWindow(t)) return 0;
    root = GetAncestor(t, GA_ROOTOWNER);
    if (root && IsIconic(root)) ShowWindow(root, SW_RESTORE);
    if (IsIconic(t)) ShowWindow(t, SW_RESTORE);
    if (GetForegroundWindow() == t) return 1;
    memset(&in, 0, sizeof in);
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_MOVE;                /* zero pixels: moves nothing */
    SendInput(1, &in, sizeof in);
    if (SetForegroundWindow(t) && GetForegroundWindow() == t) return 1;
    if (take_front(t)) return 1;
    if (!looked) {
        sttw = (sttw_t)(void (*)(void))GetProcAddress(GetModuleHandleA("user32.dll"),
                                                     "SwitchToThisWindow");
        looked = 1;
    }
    if (sttw) sttw(t, TRUE);
    return GetForegroundWindow() == t;
}

/* The follow-up after a click (owner's Sandbox 2026-11-18: "sometimes" the
 * box a thumbnail button opened stayed behind; and with the taskbar brought
 * up by Start, Start and the taskbar stayed over it).  Host probe (real
 * clicks, scratch fgprobe.c): with Start open at the click, Windows refused
 * setup the front in 3 to 4 clicks of 5 -- plainly, by SwitchToThisWindow,
 * and with the input attached to the taskbar's thread; attaching to Start's
 * own (AppContainer) thread is refused outright (error 5).  Start gives the
 * front back to the program it was opened over once it closes (setup
 * itself, when Start was opened to reach the taskbar over setup's
 * background).  So: for TB_FWD_MS after the click, on this thread's timer,
 * until setup has held the front for TB_FWD_HOLD_MS, the front is taken
 * back from what was in the way at the click (that program, the shell,
 * Start); Start itself, when it is in front, is closed once by an Escape
 * pressed for it (only while its own window is the foreground, so the key
 * reaches nothing else).  Once Start is closed, any program it handed the
 * front to counts as in the way.  A program the user picks after that keeps
 * the front: the follow-up takes it only from these.
 * The goal is the window the click opened, not just setup (owner's RC3
 * Sandbox: Start closed, but the About box / Exit Setup stayed under the
 * page): created while Start had the front, the box was not activated and
 * stayed below the page, and Start handed the front back to the page.
 * So the follow-up notes setup's windows at the click; a visible dialog
 * not among them is what the click opened, and the follow-up runs until
 * that one (or a window it owns) has held the front, making it the
 * foreground when setup has the front but another window of setup is in
 * front.  When nothing new comes up, it only keeps setup in front until
 * time is up. */
/* RC49 (owner's Host H6, 2026-11-21: the FIRST thumbnail About with Start
 * open left the taskbar up and the About box unfocused; later tries were
 * right): Escape was pressed for Start once per click, and an Escape that
 * a slow (cold) Start never took left Start, and with it the taskbar, up;
 * the box then opened at defer_tick's limit behind the foreground lock.
 * Now Escape is pressed again every TB_FWD_ESC_GAP while Start still holds
 * the front, at most TB_FWD_ESC_MAX times; the held command waits up to
 * TB_DEFER_MS (was 600 ms) and, once Start was in the way, the follow-up
 * up to TB_FWD_MS_START (else TB_FWD_MS as before: a longer follow-up
 * would also take the front back from a program in the way for longer). */
#define TB_FWD_TIMER   0x1E53
#define TB_FWD_TICK    50
#define TB_FWD_MS      2500
#define TB_FWD_MS_START 4000            /* once Start was in the way (an Escape pressed) */
#define TB_FWD_HOLD_MS 300
#define TB_FWD_KNOWN   256
#define TB_FWD_ESC_MAX 4
#define TB_FWD_ESC_GAP 300

static HWND  g_fwd_win;                 /* the main window the timer runs on */
static DWORD g_fwd_start, g_fwd_ours, g_fwd_from_pid, g_fwd_shell_pid, g_fwd_way_pid;
static int   g_fwd_escaped;             /* Escapes pressed for Start (0 = none yet) */
static DWORD g_fwd_esc_at;
static HWND  g_fwd_known[TB_FWD_KNOWN]; /* setup's windows at the click */
static int   g_fwd_nknown;

static BOOL CALLBACK fwd_note(HWND h, LPARAM lp)
{
    DWORD pid = 0;
    (void)lp;
    GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId() && g_fwd_nknown < TB_FWD_KNOWN)
        g_fwd_known[g_fwd_nknown++] = h;
    return TRUE;
}

static BOOL CALLBACK fwd_find_new(HWND h, LPARAM lp)
{
    DWORD pid = 0;
    int i;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || IsIconic(h) || !is_dialog(h) ||
        (GetWindowLongA(h, GWL_EXSTYLE) & WS_EX_LAYERED))
        return TRUE;
    for (i = 0; i < g_fwd_nknown; i++)
        if (g_fwd_known[i] == h) return TRUE;
    *(HWND *)lp = h;                    /* z-order: the frontmost new one */
    return FALSE;
}

/* The program in the way under the shell (owner's RC4 Sandbox: with Notepad
 * in front, a thumbnail click left Notepad over setup).  At the click the
 * foreground is often the taskbar's thumbnail flyout, the shell's; the
 * flyout closes at the click (THBF_DISMISSONCLICK) and Windows hands the
 * front back to the program that had it, which then looked like the user's
 * own choice and ended the follow-up.  This is that program: the frontmost
 * ordinary window of another process (visible, not minimized, not topmost,
 * not a tool window, not cloaked, not the shell's). */

static BOOL CALLBACK fwd_find_way(HWND h, LPARAM lp)
{
    DWORD pid = 0, cloaked = 0;
    LONG ex;
    RECT r;
    GetWindowThreadProcessId(h, &pid);
    if (!IsWindowVisible(h) || IsIconic(h) || pid == GetCurrentProcessId() ||
        pid == g_fwd_shell_pid || !GetWindowRect(h, &r) || r.right <= r.left || r.bottom <= r.top)
        return TRUE;
    ex = GetWindowLongA(h, GWL_EXSTYLE);
    if (ex & (WS_EX_TOPMOST | WS_EX_TOOLWINDOW)) return TRUE;
    if (g_dwm_get && SUCCEEDED(g_dwm_get(h, 14 /* DWMWA_CLOAKED */, &cloaked, sizeof cloaked)) &&
        cloaked)
        return TRUE;
    *(DWORD *)lp = pid;
    return FALSE;
}

static DWORD fwd_way(void)
{
    DWORD pid = 0;
    EnumWindows(fwd_find_way, (LPARAM)&pid);
    return pid;
}

/* The window the click opened, once it is up (NULL: none yet). */
static HWND fwd_opened(void)
{
    HWND h = NULL;
    EnumWindows(fwd_find_new, (LPARAM)&h);
    return h;
}

/* w is box or a window box owns (a message box over it, say). */
static int owned_by(HWND w, HWND box)
{
    int n;
    for (n = 0; w && n < 16; n++, w = GetWindow(w, GW_OWNER))
        if (w == box) return 1;
    return 0;
}

typedef BOOL (WINAPI *QueryFullProcessImageNameA_t)(HANDLE, DWORD, LPSTR, PDWORD);

/* The window is Start's (or Search's) own: a CoreWindow of the shell's
 * experience hosts (Windows 10 and 11). */
static int is_start_window(HWND w)
{
    static const char *const hosts[] = { "startmenuexperiencehost.exe", "searchhost.exe",
                                         "searchapp.exe", "searchui.exe",
                                         "shellexperiencehost.exe" };
    static QueryFullProcessImageNameA_t qn;
    char cls[64], exe[MAX_PATH], *base;
    DWORD pid = 0, n = sizeof exe;
    HANDLE p;
    unsigned i;
    int r = 0;
    if (!w || !GetClassNameA(w, cls, sizeof cls) || strcmp(cls, "Windows.UI.Core.CoreWindow"))
        return 0;
    if (!qn) qn = (QueryFullProcessImageNameA_t)(tb_anyfn)
        GetProcAddress(GetModuleHandleA("kernel32.dll"), "QueryFullProcessImageNameA");
    GetWindowThreadProcessId(w, &pid);
    if (!qn || !pid) return 0;
    p = OpenProcess(0x1000 /* PROCESS_QUERY_LIMITED_INFORMATION */, FALSE, pid);
    if (!p) return 0;
    if (qn(p, 0, exe, &n)) {
        base = strrchr(exe, '\\');
        base = base ? base + 1 : exe;
        for (i = 0; i < sizeof hosts / sizeof hosts[0]; i++)
            if (!lstrcmpiA(base, hosts[i])) r = 1;
    }
    CloseHandle(p);
    return r;
}

#ifdef TB_DIAG
/* "hwnd class exe [start] [ours]" for the log */
static const char *tb_desc(HWND w, char *buf, int n)
{
    char cls[48] = "", exe[MAX_PATH] = "?", *base = exe;
    DWORD pid = 0, len = sizeof exe;
    HANDLE p;
    if (!w) { lstrcpynA(buf, "(none)", n); return buf; }
    GetClassNameA(w, cls, sizeof cls);
    GetWindowThreadProcessId(w, &pid);
    p = OpenProcess(0x1000 /* PROCESS_QUERY_LIMITED_INFORMATION */, FALSE, pid);
    if (p) {
        QueryFullProcessImageNameA_t qn = (QueryFullProcessImageNameA_t)(tb_anyfn)
            GetProcAddress(GetModuleHandleA("kernel32.dll"), "QueryFullProcessImageNameA");
        if (qn && qn(p, 0, exe, &len)) { base = strrchr(exe, '\\'); base = base ? base + 1 : exe; }
        CloseHandle(p);
    }
    _snprintf(buf, (size_t)(n - 1), "%p %s %s%s%s%s", (void *)w, cls, base,
              is_start_window(w) ? " [start]" : "",
              pid == GetCurrentProcessId() ? " [ours]" : "",
              IsIconic(w) ? " [iconic]" : "");
    buf[n - 1] = 0;
    return buf;
}

/* Sandbox FD (2026-11-26, owner: Exit Setup "stayed behind the wizard
 * page" after the jump list's Close window, though the log had it on top):
 * every visible top-level window from the top down to setup's main window,
 * with its topmost / cloaked state, so the log shows the real order.
 * Scratch, TB_DIAG only. */
static void tb_zdump(const char *why)
{
    static DwmGetWindowAttribute_t dga;
    static int tried;
    HWND w;
    int k = 0;
    if (!tried) {
        HMODULE d = LoadLibraryA("dwmapi.dll");
        tried = 1;
        if (d) dga = (DwmGetWindowAttribute_t)(tb_anyfn)GetProcAddress(d, "DwmGetWindowAttribute");
    }
    TB_LOG("ZDUMP %s (fg %p):", why, (void *)GetForegroundWindow());
    for (w = GetTopWindow(NULL); w && k < 40; w = GetWindow(w, GW_HWNDNEXT)) {
        char d1[200], t[64] = "";
        DWORD cl = 0;
        RECT r;
        if (!IsWindowVisible(w)) continue;
        if (dga) dga(w, 14 /* DWMWA_CLOAKED */, &cl, sizeof cl);
        GetWindowRect(w, &r);
        GetWindowTextA(w, t, sizeof t);
        TB_LOG("  z%02d %s \"%s\" %s%s owner %p rect %ld,%ld-%ld,%ld", k, tb_desc(w, d1, sizeof d1), t,
               (GetWindowLongA(w, GWL_EXSTYLE) & WS_EX_TOPMOST) ? "TOPMOST " : "",
               cl ? "CLOAKED " : "", (void *)GetWindow(w, GW_OWNER),
               r.left, r.top, r.right, r.bottom);
        k++;
        if (w == g_main) break;
    }
}

static DWORD WINAPI tb_zdump_later(LPVOID p)
{
    (void)p;
    Sleep(300);  tb_zdump("+300 ms");
    Sleep(700);  tb_zdump("+1 s");
    Sleep(1500); tb_zdump("+2.5 s");
    return 0;
}
#define TB_ZDUMP(why) tb_zdump(why)
#define TB_ZDUMP_LATER() do { HANDLE zt = CreateThread(NULL, 0, tb_zdump_later, NULL, 0, NULL); \
                              if (zt) CloseHandle(zt); } while (0)
#else
#define TB_ZDUMP(why) ((void)0)
#define TB_ZDUMP_LATER() ((void)0)
#endif

static void press_key(WORD vk)
{
    INPUT in[2];
    memset(in, 0, sizeof in);
    in[0].type = in[1].type = INPUT_KEYBOARD;
    in[0].ki.wVk = in[1].ki.wVk = vk;
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, in, sizeof in[0]);
}

static void press_escape(void) { press_key(VK_ESCAPE); }

/* What to bring forward: our frontmost enabled window (the box the click
 * opened once it is up, else the page), else the main window. */
static HWND front_target(HWND h)
{
    zlist z;
    int i;
    HWND t;
    z_list(&z, 0);
    for (i = 0; i < z.n; i++)
        if (IsWindowEnabled(z.w[i])) return z.w[i];
    t = GetLastActivePopup(h);
    return t && IsWindowVisible(t) && IsWindowEnabled(t) ? t : h;
}

/* Setup's whole group under an unowned box (owner's RC5 Sandbox, T1: with
 * Notepad in the way, the thumbnail's Cancel brought Exit Setup up over
 * Notepad, but the background and page stayed under it).  The engine's
 * Exit Setup has no owner (its own taskbar button), so making it the
 * foreground raises it alone; the About box is owned by the background and
 * takes the group with it.  So once an unowned box holds the front, the
 * main window and every window whose owner chain reaches it are stacked
 * right under the box, in their own order: setup comes up whole, the box
 * on top.  Done while setup is the foreground process (z-order only). */
#define TB_FWD_GROUP 64
typedef struct { HWND box, w[TB_FWD_GROUP]; int n; } fwd_grp;

/* The taskbar back under a monitor-sized background (owner's RC6 Sandbox:
 * from Notepad, the thumbnail's Cancel brought setup up whole under Exit
 * Setup, but on a captioned (windowed) background the taskbar stayed over
 * it until Resume).  Windows drops the taskbar behind a window covering
 * the monitor only while that window's group has the front; Exit Setup is
 * small and unowned, and the taskbar Notepad brought up stays.  Host probe
 * (scratch trayprobe.c, engine style 0x86CB0000 and a plain popup, real
 * Notepad): the background or page given the front while it was still
 * under Notepad did not drop it; once the group is over Notepad (as
 * fwd_group_under leaves it), the background given the front for an
 * instant, then the box again, drops it and it stays down, even with the
 * background and page disabled and no wait between (4 / 4 each).  Done
 * only while the taskbar is in front of a background that covers its
 * monitor, so nothing else changes. */
/* The taskbar in front of bg, a shown background that covers its monitor. */
static int tray_over_full(HWND bg)
{
    HWND tray = FindWindowA("Shell_TrayWnd", NULL), a;
    MONITORINFO mi;
    RECT wr;
    HMONITOR mon;
    int over = 0;
    if (!tray || !bg || !IsWindowVisible(bg) || IsIconic(bg)) return 0;
    for (a = GetWindow(bg, GW_HWNDPREV); a; a = GetWindow(a, GW_HWNDPREV))
        if (a == tray) { over = 1; break; }
    if (!over) return 0;
    mon = MonitorFromWindow(bg, MONITOR_DEFAULTTONEAREST);
    memset(&mi, 0, sizeof mi);
    mi.cbSize = sizeof mi;
    return mon && GetMonitorInfoA(mon, &mi) && GetWindowRect(bg, &wr) &&
           wr.left <= mi.rcMonitor.left && wr.top <= mi.rcMonitor.top &&
           wr.right >= mi.rcMonitor.right && wr.bottom >= mi.rcMonitor.bottom;
}

/* RC26 (owner's RC25 report, 2026-11-20: "If you click the Cancel button
 * from the thumbnail buttons, the cancel dialog briefly flickers"): the
 * two steps above made the background the foreground for an instant,
 * which raised it over the unowned Exit Setup (gone behind it for a
 * moment) and turned Exit Setup's caption gray twice (harness `tbar` I3:
 * RC25 deactivated 2, under the background 1).  The taskbar is now put
 * behind the background by z-order alone, with no activation: RC18's
 * rc_drop_tray (removed with the right-click in RC22), field-tested in
 * the owner's RC18 Sandbox (the taskbar went at once and stayed down
 * while setup kept the front).  The drop also takes the taskbar out of the
 * topmost band, and the shell does not always undo that: tray_back below
 * (RC41) does.  Asked of the shell's thread, not
 * waited on (SWP_ASYNCWINDOWPOS).  The taskbar on bg's monitor
 * (Shell_TrayWnd or a Shell_SecondaryTrayWnd); nothing when bg does not
 * cover that monitor or the taskbar is already behind it. */
static HWND volatile g_tray_down;   /* the taskbar tray_drop_z last took out of topmost */

static int tray_drop_z(HWND bg)
{
    HWND tray = NULL, t, a;
    HMONITOR mon;
    MONITORINFO mi;
    RECT wr;
    if (!bg || !IsWindowVisible(bg) || IsIconic(bg)) return 0;
    mon = MonitorFromWindow(bg, MONITOR_DEFAULTTONEAREST);
    memset(&mi, 0, sizeof mi);
    mi.cbSize = sizeof mi;
    if (!mon || !GetMonitorInfoA(mon, &mi) || !GetWindowRect(bg, &wr) ||
        wr.left > mi.rcMonitor.left || wr.top > mi.rcMonitor.top ||
        wr.right < mi.rcMonitor.right || wr.bottom < mi.rcMonitor.bottom)
        return 0;
    t = FindWindowA("Shell_TrayWnd", NULL);
    if (t && MonitorFromWindow(t, MONITOR_DEFAULTTONULL) == mon) tray = t;
    for (t = NULL; !tray && (t = FindWindowExA(NULL, t, "Shell_SecondaryTrayWnd", NULL)) != NULL; )
        if (MonitorFromWindow(t, MONITOR_DEFAULTTONULL) == mon) tray = t;
    if (!tray) return 0;
    for (a = GetWindow(bg, GW_HWNDPREV); a && a != tray; a = GetWindow(a, GW_HWNDPREV)) ;
    if (!a) return 0;                                      /* already behind it */
    SetWindowPos(tray, bg, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE |
                 SWP_NOOWNERZORDER | SWP_ASYNCWINDOWPOS);
    TB_LOG("tray_drop_z: taskbar %p put after %p", (void *)tray, (void *)bg);
    g_tray_down = tray;
    return 1;
}

/* RC41 (owner, RC40 Sandbox 1, line R1: "Taskbar does not reappear when
 * switching back from ownerless box to other window (i.e. Notepad)").
 * Placing the taskbar after a non-topmost window (tray_drop_z) also takes
 * it out of the topmost band.  The comment above trusted the shell to put
 * it back when another program is chosen; it does that only for a drop it
 * made itself, when it saw a full-screen window in front.  With the box
 * (RC17) or Exit Setup (RC26) in front instead, the shell never saw one,
 * so the taskbar stayed under every window (harness `boxup` C2: HEAD
 * FAIL).  Now the taskbar is made topmost again as soon as a window of
 * another process takes the front (EVENT_SYSTEM_FOREGROUND on the watcher
 * thread, which pumps messages) and when this process exits (atexit:
 * setup quitting from the box).  Not for the taskbar itself or its
 * thumbnail popup (explorer.exe windows that can hold the front for a
 * moment during a thumbnail click) and not while one of setup's windows
 * is in front: setup's own front keeps the drop. */
static void tray_back(void)
{
    HWND t = g_tray_down;
    if (!t) return;
    g_tray_down = NULL;
    TB_LOG("tray_back: taskbar %p topmost again (fg %p %s)", (void *)t, (void *)GetForegroundWindow(),
           tb_cls(GetForegroundWindow()));
    if (IsWindow(t) && !(GetWindowLongA(t, GWL_EXSTYLE) & WS_EX_TOPMOST))
        SetWindowPos(t, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE |
                     SWP_NOOWNERZORDER | SWP_ASYNCWINDOWPOS);
    g_probe.tray_backs++;
}

/* The desktop window: Progman, or a WorkerW (Show Desktop's). */
static int is_desktop(HWND h)
{
    char c[32];
    if (!h || !GetClassNameA(h, c, sizeof c)) return 0;
    return !lstrcmpA(c, "Progman") || !lstrcmpA(c, "WorkerW");
}

static int is_tray(HWND h)
{
    char cls[32];
    if (!h || !GetClassNameA(h, cls, sizeof cls)) return 0;
    return !lstrcmpA(cls, "Shell_TrayWnd") || !lstrcmpA(cls, "Shell_SecondaryTrayWnd") ||
           !lstrcmpA(cls, "TaskListThumbnailWnd");          /* a thumbnail being clicked */
}

/* RC52g (owner's Vista diagnostic log, 2026-11-24: with Exit Setup up,
 * Win+D then Win+D left the taskbar over the background): with no
 * compositor, Vista's Show Desktop minimizes nothing; it puts the desktop
 * (WorkerW) over every window, and the second Win+D puts it back but hands
 * the front to the taskbar (its Start button), not to the program that had
 * it.  Setup is then on top with the taskbar over it and nothing of setup's
 * active.  So: when the front went from setup to the desktop and then to
 * the taskbar (not to the Start menu), and 200 ms later the taskbar still
 * has it and setup's window is the top one on the screen, setup takes the
 * front back (its unowned box when the background is disabled) and the
 * taskbar goes behind the full-screen background.  A click on setup's own
 * taskbar button disarms it (setup takes the front itself). */
static int g_sd_ours_last, g_sd_armed;
static UINT_PTR g_sd_timer;
static BOOL CALLBACK bd_find(HWND w, LPARAM lp);

static BOOL CALLBACK sd_top(HWND w, LPARAM lp)
{
    RECT r;
    if (!IsWindowVisible(w) || (GetWindowLongA(w, GWL_EXSTYLE) & WS_EX_TOPMOST) ||
        !GetWindowRect(w, &r) || r.right <= r.left || r.bottom <= r.top)
        return TRUE;
    *(HWND *)lp = w;                                    /* the top one on the screen */
    return FALSE;
}

static void CALLBACK sd_back_tick(HWND w0, UINT m0, UINT_PTR id, DWORD t0)
{
    HWND fg = GetForegroundWindow(), tray = FindWindowA("Shell_TrayWnd", NULL), top = NULL, target;
    DWORD pid = 0;
    (void)w0; (void)m0; (void)t0;
    KillTimer(NULL, id);
    g_sd_timer = 0;
    if (!g_sd_armed) return;
    g_sd_armed = 0;
    if (!fg || !tray || GetWindowThreadProcessId(fg, NULL) != GetWindowThreadProcessId(tray, NULL))
        return;
    if (!g_main || !IsWindow(g_main) || !IsWindowVisible(g_main) || IsIconic(g_main)) return;
    EnumWindows(sd_top, (LPARAM)&top);
    if (!top) return;
    GetWindowThreadProcessId(top, &pid);
    if (pid != GetCurrentProcessId()) return;
    target = top;
    if (!IsWindowEnabled(g_main)) {
        HWND io[2];
        io[0] = g_main;
        io[1] = NULL;
        EnumWindows(bd_find, (LPARAM)io);
        if (io[1]) target = io[1];
    }
    if (!IsWindowEnabled(target)) return;
    TB_LOG("sd back: taskbar had the front after Show Desktop; front to %p", (void *)target);
    (void)tbar_force_front(target);
    if (tray_over_full(g_main) && tray_drop_z(g_main)) g_probe.rest_trays++;
    g_probe.sd_backs++;
}

static void sd_on_fg(HWND h)
{
    char c[32];
    DWORD pid = 0;
    HWND tray;
    if (!g_main || !h || !GetClassNameA(h, c, sizeof c)) return;
    GetWindowThreadProcessId(h, &pid);
    tray = FindWindowA("Shell_TrayWnd", NULL);
    if (!lstrcmpA(c, "WorkerW") || !lstrcmpA(c, "Progman")) {
        g_sd_armed = g_sd_ours_last;                    /* Show Desktop (either way) */
    } else if (pid == GetCurrentProcessId()) {
        g_sd_ours_last = 1;
        g_sd_armed = 0;
    } else if (tray && lstrcmpA(c, "DV2ControlHost") &&
               GetWindowThreadProcessId(h, NULL) == GetWindowThreadProcessId(tray, NULL)) {
        if (g_sd_armed && !g_sd_timer) g_sd_timer = SetTimer(NULL, 0, 200, sd_back_tick);
    } else {
        g_sd_ours_last = 0;                             /* another program, or the Start menu */
        g_sd_armed = 0;
    }
}

static void CALLBACK tray_on_fg(HWINEVENTHOOK hk, DWORD ev, HWND h, LONG obj, LONG child,
                                DWORD thread, DWORD time)
{
    HWND fg;
    DWORD pid = 0;
    (void)hk; (void)ev; (void)obj; (void)child; (void)thread; (void)time;
#ifdef TB_DIAG
    TB_LOG("EVENT foreground %p (%s), now %p (%s), tray_down %p", (void *)h, tb_cls(h),
           (void *)GetForegroundWindow(), tb_cls(GetForegroundWindow()), (void *)g_tray_down);
    tb_dl_event(h);
#endif
    sd_on_fg(h);
    if (!g_tray_down) return;
    fg = GetForegroundWindow();                /* now, not as of the event (delivered late) */
    if (!fg) fg = h;
    if (!fg || is_tray(fg)) return;
    GetWindowThreadProcessId(fg, &pid);
    if (pid && pid != GetCurrentProcessId()) tray_back();
}

static void tray_exit(void) { tray_back(); }

static void fwd_drop_tray(HWND box)
{
    (void)box;
    if (!g_fwd_win || !tray_drop_z(g_fwd_win)) return;
    g_probe.fwd_trays++;
}

static BOOL CALLBACK fwd_find_group(HWND h, LPARAM lp)
{
    fwd_grp *g = (fwd_grp *)lp;
    HWND o = h;
    int n;
    if (h == g->box || g->n >= TB_FWD_GROUP) return TRUE;
    for (n = 0; o && n < 16; n++, o = GetWindow(o, GW_OWNER))
        if (o == g_fwd_win) {
            if (!(GetWindowLongA(h, GWL_EXSTYLE) & WS_EX_TOPMOST)) g->w[g->n++] = h;
            break;
        }
    return TRUE;
}

static void fwd_group_under(HWND box)
{
    fwd_grp g;
    HWND after = box;
    int i;
    if (!box || GetWindow(box, GW_OWNER) || owned_by(box, g_fwd_win)) return;
    g.box = box;
    g.n = 0;
    EnumWindows(fwd_find_group, (LPARAM)&g);        /* z-order, front first */
    for (i = 0; i < g.n; i++) {
        if (SetWindowPos(g.w[i], after, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER))
            after = g.w[i];
    }
    if (!g.n) return;
    g_probe.fwd_groups++;
}

/* The box's own control focused (owner's RC7 Sandbox, T2: from a minimized
 * setup, the thumbnail's About brought the About box up in front, but its
 * OK button was not focused).  When the box holds the front with nothing
 * in it focused, focus goes where a dialog puts it when it opens: its
 * default button, else its first tab stop (WM_NEXTDLGCTL, so the default
 * button's border follows).  Only on the box's own thread, which is the
 * follow-up's (the engine's modal loop runs this timer). */
static void fwd_focus(HWND box)
{
    HWND f = GetFocus(), c = NULL;
    DWORD id;
    if (!box || GetForegroundWindow() != box || !is_dialog(box) ||
        GetWindowThreadProcessId(box, NULL) != GetCurrentThreadId())
        return;
    if (f && IsChild(box, f)) return;
    id = (DWORD)SendMessageA(box, DM_GETDEFID, 0, 0);
    if (HIWORD(id) == DC_HASDEFID) c = GetDlgItem(box, LOWORD(id));
    if (!c || !IsWindowVisible(c) || !IsWindowEnabled(c)) c = GetNextDlgTabItem(box, NULL, FALSE);
    if (!c || !IsChild(box, c)) return;
    SendMessageA(box, WM_NEXTDLGCTL, (WPARAM)c, TRUE);
    g_probe.fwd_focus++;
}

static void fwd_end_why(const char *why)
{
    if (g_fwd_win) {
        KillTimer(g_fwd_win, TB_FWD_TIMER);
        g_probe.fwd_done++;
        TB_LOG("fwd end: %s, %lu ms after the click, %d Escape(s)", why,
               (unsigned long)(GetTickCount() - g_fwd_start), g_fwd_escaped);
    }
    (void)why;
    g_fwd_win = NULL;
}
#define fwd_end() fwd_end_why("done")

/* One step of the follow-up (WM_TIMER on the main window's thread). */
static void fwd_tick(void)
{
    HWND fg = GetForegroundWindow(), box;
    DWORD pid = 0, now = GetTickCount();
#ifdef TB_DIAG
    static HWND last_fg, last_box;
    char d1[200], d2[200];
#endif
    if (!g_fwd_win || !IsWindow(g_fwd_win)) { fwd_end_why("main window gone"); return; }
    if (now - g_fwd_start >= (g_fwd_escaped ? TB_FWD_MS_START : TB_FWD_MS)) { fwd_end_why("TIME UP"); return; }
    box = fwd_opened();
    if (fg) GetWindowThreadProcessId(fg, &pid);
#ifdef TB_DIAG
    if (fg != last_fg || box != last_box) {
        TB_LOG("fwd tick +%lu: front %s; box %s", (unsigned long)(now - g_fwd_start),
               tb_desc(fg, d1, sizeof d1), tb_desc(box, d2, sizeof d2));
        last_fg = fg;
        last_box = box;
    }
#endif
    if (fg && pid == GetCurrentProcessId()) {
        if (!box) return;                       /* setup in front; the box not up yet */
        if (!owned_by(fg, box)) {               /* another window of setup over it */
            g_fwd_ours = 0;
            SetForegroundWindow(box);
            if (GetForegroundWindow() == box) g_probe.fwd_raises++;
            TB_LOG("fwd: box raised over setup's other window: %s",
                   GetForegroundWindow() == box ? "ok" : "REFUSED");
            return;
        }
        if (!g_fwd_ours) {
            g_fwd_ours = now ? now : 1;
            fwd_group_under(box);               /* an unowned box: setup whole under it */
            /* the taskbar under a monitor-sized background, the box's
             * control focused: for any box (owner's RC7 Sandbox, T2: the
             * About box from a minimized setup had neither; Exit Setup
             * had both through fwd_group_under) */
            fwd_drop_tray(box);
            fwd_focus(box);
            TB_LOG("fwd: box in front; taskbar drops %d, focus sets %d",
                   g_probe.fwd_trays, g_probe.fwd_focus);
            TB_ZDUMP("box in front");
            TB_ZDUMP_LATER();
        } else if (now - g_fwd_ours >= TB_FWD_HOLD_MS) fwd_end();
        return;
    }
    g_fwd_ours = 0;
    if (is_start_window(fg)) {
        /* RC49: again while Start stays (a cold Start may miss the first) */
        if (g_fwd_escaped < TB_FWD_ESC_MAX && GetForegroundWindow() == fg &&
            (!g_fwd_escaped || now - g_fwd_esc_at >= TB_FWD_ESC_GAP)) {
            g_fwd_escaped++;
            g_fwd_esc_at = now ? now : 1;
            g_probe.fwd_escapes++;
            /* RC52z16 (owner, Sandbox FD log 2026-11-26: after the jump
             * list's Close window a cold Start ignored four Escapes 300 ms
             * apart, so Exit Setup came only at the 1.5 s limit, behind
             * Start, and in front when the user clicked): the Windows key,
             * which closes an open Start as the user's own press does (host
             * probe: the front back at once).  First the second press; the
             * owner's FD recording on that build: the first Escape was still
             * ignored and Start went ~0.5 s after the Windows key, ~0.9 s
             * after the click, so the Windows key is now the FIRST press
             * (Escapes after it, once each gap, as before).  Only while
             * Start is still the foreground window, checked just above, so
             * it never opens one; never twice (a second would reopen it). */
            if (g_fwd_escaped == 1 && is_start_window(GetForegroundWindow())) {
                press_key(VK_LWIN);
                TB_LOG("fwd: Windows key %d for Start", g_fwd_escaped);
            } else {
                press_escape();
                TB_LOG("fwd: Escape %d for Start", g_fwd_escaped);
            }
        }
        return;
    }
    if (fg && !g_fwd_escaped && pid != g_fwd_from_pid && pid != g_fwd_shell_pid &&
        pid != g_fwd_way_pid)
        { fwd_end_why("another program's own choice"); return; }
    if (take_front(box ? box : front_target(g_fwd_win))) {
        g_probe.fwd_retakes++;
        TB_LOG("fwd: front taken back");
    } else TB_LOG("fwd: take_front REFUSED");
}

static void fwd_begin(HWND h, HWND fg_at_click)
{
    HWND tray = FindWindowA("Shell_TrayWnd", NULL);
    if (g_fwd_win) KillTimer(g_fwd_win, TB_FWD_TIMER);
    g_fwd_win = h;
    g_fwd_start = GetTickCount();
    g_fwd_ours = 0;
    g_fwd_escaped = 0;
    g_fwd_esc_at = 0;
    g_fwd_from_pid = 0;
    g_fwd_shell_pid = 0;
    if (fg_at_click) GetWindowThreadProcessId(fg_at_click, &g_fwd_from_pid);
    if (tray) GetWindowThreadProcessId(tray, &g_fwd_shell_pid);
    if (!g_dwm_get) {
        HMODULE dwm = GetModuleHandleA("dwmapi.dll");   /* loaded by hook_main when present */
        if (dwm) g_dwm_get = (DwmGetWindowAttribute_t)(tb_anyfn)
            GetProcAddress(dwm, "DwmGetWindowAttribute");
    }
    g_fwd_way_pid = fwd_way();
    g_probe.fwd_way = g_fwd_way_pid != 0;
    g_fwd_nknown = 0;
    EnumWindows(fwd_note, 0);
    if (!SetTimer(h, TB_FWD_TIMER, TB_FWD_TICK, NULL)) g_fwd_win = NULL;
}

static int g_own_restore;               /* come_forward's restore: it takes the front itself */
static int g_jl_repost;                 /* main_proc: the next SC_CLOSE is the jump list's, reposted */

static void come_forward(HWND h)
{
    HWND fg, t;
    DWORD pid = 0;
    if (IsIconic(h)) {
        g_own_restore = 1;                  /* RC40: rest_front does not wait */
        SendMessageA(h, WM_SYSCOMMAND, SC_RESTORE, 0);
        g_own_restore = 0;
    }
    t = GetLastActivePopup(h);
    if (!t || !IsWindowVisible(t) || !IsWindowEnabled(t)) t = h;
    fg = GetForegroundWindow();
    if (fg) GetWindowThreadProcessId(fg, &pid);
#ifdef TB_DIAG
    {
        char d1[200], d2[200];
        TB_LOG("come_forward: front at the click %s; target %s",
               tb_desc(fg, d1, sizeof d1), tb_desc(t, d2, sizeof d2));
    }
#endif
    fwd_begin(h, fg);
    if (fg && pid == GetCurrentProcessId()) {                  /* ours already */
        g_probe.forwards++;
        return;
    }
    if (SetForegroundWindow(t) && GetForegroundWindow() == t) {
        g_probe.forwards++;
        g_probe.forward_plain++;
        TB_LOG("come_forward: front taken plainly");
        return;
    }
    if (take_front(t)) { g_probe.forwards++; TB_LOG("come_forward: front taken (attached)"); }
    else TB_LOG("come_forward: front REFUSED (the follow-up goes on)");
}

/* RC49 (owner's host recording, 2026-11-21 11:44, Rugrats, thumbnail About
 * and Cancel clicked with Start open): the box opened while Start still
 * held the front, so Windows refused it the activation -- its caption gray
 * for 70 ms (About) / 170 ms (Exit Setup), setup's taskbar button lit with
 * Windows' "needs attention" color, Exit Setup gone for one frame as the
 * follow-up took the front -- and only then did the follow-up's Escape close
 * Start.  So the click's command (About's WM_SYSCOMMAND, Cancel's click or
 * SC_CLOSE) is now held until setup has the front: posted at once when
 * come_forward got it (the usual case), else on a 15 ms timer that runs the
 * follow-up's step (Start closed by Escape, the front taken back) and posts
 * as soon as one of setup's windows is the foreground, at the latest after
 * TB_DEFER_MS (then as before).  The box then opens already in front:
 * active at once, nothing refused, nothing flashed. */
#define TB_DEFER_TIMER 0x1E56
#define TB_DEFER_TICK  15
#define TB_DEFER_MS    1500             /* RC49 H6: was 600 (a cold Start) */

static struct { HWND to; UINT m; WPARAM w; LPARAM l; DWORD start; int on; HWND timer_on; } g_defer;

static int front_is_ours(void)
{
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (!fg || is_start_window(fg)) return 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId();
}

static void defer_flush(int ours)
{
    if (!g_defer.on) return;
    g_defer.on = 0;
    if (g_defer.timer_on) KillTimer(g_defer.timer_on, TB_DEFER_TIMER);
    g_defer.timer_on = NULL;
    PostMessageA(g_defer.to, g_defer.m, g_defer.w, g_defer.l);
    if (ours) g_probe.defer_front++;
    else g_probe.defer_late++;
    TB_LOG("defer: command posted %s, %lu ms after the click", ours ? "with setup in front"
           : "AT THE LIMIT (setup not in front)", (unsigned long)(GetTickCount() - g_defer.start));
}

static void defer_post(HWND h, HWND to, UINT m, WPARAM w, LPARAM l)
{
    defer_flush(front_is_ours());                    /* an earlier one first, as it was */
    if (front_is_ours() || !SetTimer(h, TB_DEFER_TIMER, TB_DEFER_TICK, NULL)) {
        PostMessageA(to, m, w, l);
        TB_LOG("defer: command posted at once (%s)", front_is_ours() ? "setup in front" : "no timer");
        return;
    }
    TB_LOG("defer: command held until setup has the front");
    g_defer.to = to;
    g_defer.m = m;
    g_defer.w = w;
    g_defer.l = l;
    g_defer.start = GetTickCount();
    g_defer.timer_on = h;
    g_defer.on = 1;
    g_probe.deferred++;
}

static void defer_tick(void)
{
    if (!g_defer.on) {
        if (g_defer.timer_on) KillTimer(g_defer.timer_on, TB_DEFER_TIMER);
        g_defer.timer_on = NULL;
        return;
    }
    if (g_fwd_win) fwd_tick();                       /* Escape for Start, the front taken back */
    if (front_is_ours()) defer_flush(1);
    else if (GetTickCount() - g_defer.start >= TB_DEFER_MS) defer_flush(0);
}

/* RC49 (same recording; owner: "filter non question / warning /
 * information / severe dialogs out of the flashing orange so it doesn't
 * false alarm the user"): Windows lights a window's taskbar button when it
 * is shown while another program holds the front.  For setup that is the
 * right call only for a message box asking or warning something; Exit
 * Setup, About, a wizard page or the background coming up behind another
 * program lit it as well.  So after any other top-level window of setup's
 * is shown with another program in front, the flash is stopped
 * (FlashWindowEx FLASHW_STOP) on it and on its root owner (the background:
 * an owned window's button is its owner's).  An alert is a message box
 * whose icon control (id 20, SS_ICON) is there: MB_ICONQUESTION /
 * EXCLAMATION / ASTERISK / HAND; those keep Windows' flash, as do the
 * taskbar progress colors (yellow / red) while one is up. */
#define TB_ATTN_MAX 8
static HWND     g_attn[TB_ATTN_MAX];
static int      g_attn_n;
static volatile LONG g_attn_lock;               /* the engine may show windows on two threads */

static int is_alert_box(HWND h)
{
    char cls[16];
    HWND ic;
    if (!GetClassNameA(h, cls, sizeof cls) || strcmp(cls, "#32770")) return 0;
    ic = GetDlgItem(h, 20);
    if (!ic || !GetClassNameA(ic, cls, sizeof cls) || lstrcmpiA(cls, "Static")) return 0;
    return (GetWindowLongA(ic, GWL_STYLE) & 0x1F) == SS_ICON;
}

static void attn_stop(HWND h)
{
    FLASHWINFO fi;
    memset(&fi, 0, sizeof fi);
    fi.cbSize = sizeof fi;
    fi.hwnd = h;
    fi.dwFlags = FLASHW_STOP;
    FlashWindowEx(&fi);
}

static void CALLBACK attn_tick(HWND w0, UINT m0, UINT_PTR id, DWORD t0)
{
    HWND list[TB_ATTN_MAX];
    int i, n;
    (void)w0; (void)m0; (void)t0;
    KillTimer(NULL, id);
    while (InterlockedExchange(&g_attn_lock, 1)) Sleep(0);
    n = g_attn_n;
    memcpy(list, g_attn, sizeof list);
    g_attn_n = 0;
    InterlockedExchange(&g_attn_lock, 0);
#ifdef TB_DIAG
    {
        char d1[200], d2[200];
        TB_LOG("attn: %d shown; front %s; first %s", n, tb_desc(GetForegroundWindow(), d1, sizeof d1),
               n ? tb_desc(list[0], d2, sizeof d2) : "-");
    }
#endif
    if (front_is_ours()) return;                     /* in front: nothing was refused */
    for (i = 0; i < n; i++) {
        HWND h = list[i], root;
        if (!IsWindow(h) || !IsWindowVisible(h)) continue;
        TB_LOG("attn: flash stopped on %p%s", (void *)h, is_alert_box(h) ? " (no: alert box)" : "");
        if (is_alert_box(h)) { g_probe.attn_kept++; continue; }
        attn_stop(h);
        root = GetAncestor(h, GA_ROOTOWNER);
        if (root && root != h) attn_stop(root);
        g_probe.attn_stops++;
    }
}

/* RC52i (owner, Windows 7, 2026-11-24: "the right click jumplist for
 * UNINST.EXE has the option to pin to taskbar, which it shouldn't have").
 * A window's System.AppUserModel.PreventPinning (Windows 7 and later) takes
 * "Pin to taskbar" off its button's jump list: set on every top-level
 * window of the uninstaller and of setup as it is shown (setup's own
 * engine, a temporary _INS0432._MP, is no program to pin either).  A
 * boolean through the window's property store: no strings, so no wide
 * call.  Nothing on XP / Vista (no SHGetPropertyStoreForWindow). */
typedef struct { GUID fmtid; DWORD pid; } tb_propkey;
typedef struct { WORD vt, r1, r2, r3; union { short b; LONGLONG pad; } u; } tb_propvar;
typedef struct tb_pstore tb_pstore;
typedef struct {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(tb_pstore *, REFIID, void **);
    ULONG   (STDMETHODCALLTYPE *AddRef)(tb_pstore *);
    ULONG   (STDMETHODCALLTYPE *Release)(tb_pstore *);
    HRESULT (STDMETHODCALLTYPE *GetCount)(tb_pstore *, DWORD *);
    HRESULT (STDMETHODCALLTYPE *GetAt)(tb_pstore *, DWORD, tb_propkey *);
    HRESULT (STDMETHODCALLTYPE *GetValue)(tb_pstore *, const tb_propkey *, tb_propvar *);
    HRESULT (STDMETHODCALLTYPE *SetValue)(tb_pstore *, const tb_propkey *, const tb_propvar *);
    HRESULT (STDMETHODCALLTYPE *Commit)(tb_pstore *);
} tb_pstore_vt;
struct tb_pstore { const tb_pstore_vt *lpVtbl; };
typedef HRESULT (WINAPI *SHGetPropertyStoreForWindow_t)(HWND, REFIID, void **);

/* Owner 2026-11-27 (one shared look DLL): a host exe exporting
 * IS3LookOnly (the setup picker) gets the Windows 95 look and none of
 * UNINST.EXE's own behavior; set once from x86redir.c's init. */
static volatile LONG g_look_only;

void tbar_look_only(void)
{
    InterlockedExchange(&g_look_only, 1);
}

void tbar_no_pin(HWND h)
{
    static const GUID iid_store =               /* IID_IPropertyStore */
        { 0x886d8eeb, 0x8cf2, 0x4446, { 0x8d, 0x02, 0xcd, 0xba, 0x1d, 0xbd, 0xcf, 0x99 } };
    static const tb_propkey prevent =           /* PKEY_AppUserModel_PreventPinning */
        { { 0x9f4c2855, 0x9f79, 0x4b39, { 0xa8, 0xd0, 0xe1, 0xd4, 0x2d, 0xe1, 0xd5, 0xf3 } }, 9 };
    typedef HRESULT (WINAPI *CoInitializeEx_t2)(LPVOID, DWORD);
    typedef void (WINAPI *CoUninitialize_t)(void);
    static SHGetPropertyStoreForWindow_t get;
    static CoInitializeEx_t2 coinit;
    static CoUninitialize_t couninit;
    static int looked;
    tb_pstore *ps = NULL;
    tb_propvar v;
    HRESULT co;
    if (g_look_only) return;
    if (!h || (GetWindowLongA(h, GWL_STYLE) & WS_CHILD) || GetPropA(h, "IS3NoPin")) return;
    if (!looked) {
        HMODULE sh = GetModuleHandleA("shell32.dll"), ole;
        if (!sh) sh = LoadLibraryA("shell32.dll");
        if (sh) get = (SHGetPropertyStoreForWindow_t)(tb_anyfn)GetProcAddress(sh, "SHGetPropertyStoreForWindow");
        ole = get ? LoadLibraryA("ole32.dll") : NULL;
        if (ole) {
            coinit = (CoInitializeEx_t2)(tb_anyfn)GetProcAddress(ole, "CoInitializeEx");
            couninit = (CoUninitialize_t)(tb_anyfn)GetProcAddress(ole, "CoUninitialize");
        }
        if (!coinit || !couninit) get = NULL;
        looked = 1;
    }
    if (!get) return;
    /* The property store wants COM on this thread (without it the value
     * is not kept: host check 2026-11-24); for this call only, balanced.
     * RPC_E_CHANGED_MODE: the thread has COM already (multithreaded). */
    co = coinit(NULL, 2 /* COINIT_APARTMENTTHREADED */);
    if (SUCCEEDED(get(h, &iid_store, (void **)&ps)) && ps) {
        memset(&v, 0, sizeof v);
        v.vt = 11;                              /* VT_BOOL */
        v.u.b = -1;                             /* VARIANT_TRUE */
        if (SUCCEEDED(ps->lpVtbl->SetValue(ps, &prevent, &v)) && SUCCEEDED(ps->lpVtbl->Commit(ps))) {
            SetPropA(h, "IS3NoPin", (HANDLE)1);
            g_probe.no_pin++;
        }
        ps->lpVtbl->Release(ps);
    }
    if (SUCCEEDED(co)) couninit();
}

/* Takeover (owner, 2026-11-28, takeover trace in the Sandbox: Win+D while
 * DIALOG 7500 was up; "make sure the background window takes absolute
 * focus").  The trace (fgtrace.c log): the desktop (Progman) took the
 * front during DIALOG 7500; the engine's background then showed UNDER the
 * desktop (its SW_SHOW took no front: its thread's active window was
 * already the background, activated while hidden), and the first page,
 * though made the foreground, stayed under the desktop with it until the
 * taskbar brought setup up.  On Windows 95 the engine's newly shown
 * background was simply the top window.  So the engine's main window
 * (the one with the taskbar button), at its first show only, takes the
 * front as the launcher's DIALOG 7500 does at its own (statusdlg.c,
 * RC53): tbar_force_front when another program has it, then raised over
 * any other program's window above it, and the taskbar put behind it
 * when it covers its monitor (tray_drop_z, as after a restore).  Checked
 * every TK_TICK ms for TK_MS (the shell may raise the desktop again as it
 * leaves Show Desktop); once setup has held the front and the top for
 * TK_HOLD ms, done.  Later shows (a restore, Resume) are left alone. */
#define TK_TICK 50
#define TK_MS   1500
#define TK_HOLD 200
static HWND  g_tk_main;
static int   g_tk_done;
static DWORD g_tk_start, g_tk_ok_at;
static int   g_tk_forced;

static int tk_is_main(HWND h)
{
    char cls[64];
    if (!h || GetWindow(h, GW_OWNER) || (GetWindowLongA(h, GWL_STYLE) & WS_CHILD)) return 0;
    if (!GetClassNameA(h, cls, sizeof cls)) return 0;
    return !lstrcmpiA(cls, g_class) || !lstrcmpiA(cls, "InstallShield_Win");
}

/* 1: a visible window of another program lies above h (z-order, the
 * topmost band left out: the taskbar is tray_drop_z's). */
static int tk_covered(HWND h)
{
    HWND a;
    DWORD me = GetCurrentProcessId(), pid;
    RECT hr, ar, x;
    if (!GetWindowRect(h, &hr)) return 0;
    for (a = GetWindow(h, GW_HWNDPREV); a; a = GetWindow(a, GW_HWNDPREV)) {
        if (!IsWindowVisible(a) || (GetWindowLongA(a, GWL_EXSTYLE) & WS_EX_TOPMOST)) continue;
        pid = 0;
        GetWindowThreadProcessId(a, &pid);
        if (pid == me) continue;
        if (GetWindowRect(a, &ar) && IntersectRect(&x, &hr, &ar)) return 1;
    }
    return 0;
}

static void CALLBACK tk_tick(HWND w0, UINT m0, UINT_PTR id, DWORD t0)
{
    HWND h = g_tk_main;
    DWORD now = GetTickCount();
    int ours, covered;
    (void)w0; (void)m0; (void)t0;
    if (!h || !IsWindow(h) || now - g_tk_start >= TK_MS) {
        KillTimer(NULL, id);
        TB_LOG("takeover: done (time up or gone); front ours %d", front_is_ours());
        return;
    }
    if (!IsWindowVisible(h)) return;                  /* not on the screen yet */
    if (!front_is_ours() && g_tk_forced < 3) {
        g_tk_forced++;
        (void)tbar_force_front(h);
        TB_LOG("takeover: front taken for %p -> fg %p (%s)", (void *)h, (void *)GetForegroundWindow(),
               tb_cls(GetForegroundWindow()));
    }
    ours = front_is_ours();
    covered = tk_covered(h);
    if (ours && covered) {
        SetWindowPos(h, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        covered = tk_covered(h);
        TB_LOG("takeover: raised %p, still covered %d", (void *)h, covered);
    }
    if (ours && tray_over_full(h)) (void)tray_drop_z(h);
    if (ours && !covered) {
        if (!g_tk_ok_at) g_tk_ok_at = now ? now : 1;
        else if (now - g_tk_ok_at >= TK_HOLD) {
            KillTimer(NULL, id);
            g_probe.takeovers++;
            TB_LOG("takeover: held %lu ms, done", (unsigned long)(now - g_tk_start));
        }
    } else {
        g_tk_ok_at = 0;
    }
}

void tbar_showing(HWND h)
{
    DWORD pid = 0;
    int i;
    if (g_look_only || !h || (GetWindowLongA(h, GWL_STYLE) & WS_CHILD)) return;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId()) return;
    int first = 0;
    while (InterlockedExchange(&g_attn_lock, 1)) Sleep(0);
    for (i = 0; i < g_attn_n && g_attn[i] != h; i++) ;
    if (i == g_attn_n && g_attn_n < TB_ATTN_MAX) {
        g_attn[g_attn_n++] = h;
        first = (g_attn_n == 1);
    }
    InterlockedExchange(&g_attn_lock, 0);
    if (first) SetTimer(NULL, 0, 0, attn_tick);      /* this thread's: after the show */
    if (!g_tk_done && tk_is_main(h)) {               /* the engine's background, first show */
        g_tk_done = 1;
        g_tk_main = h;
        g_tk_start = GetTickCount();
        g_tk_ok_at = 0;
        g_tk_forced = 0;
        SetTimer(NULL, 0, TK_TICK, tk_tick);         /* this thread's: after the show */
        TB_LOG("takeover: first show of %p (%s)", (void *)h, tb_cls(h));
    }
}

/* The taskbar back under the background after a restore (owner, 2026-11-19:
 * setup's taskbar button clicked to restore a minimized setup, the taskbar
 * stayed over the background until the page was clicked).  Windows drops
 * the taskbar behind a monitor-sized window when that window becomes the
 * active one, but restore_whole keeps the background cloaked through the
 * restore, activation included, so the shell can judge it while it is not
 * on the screen and leave the taskbar up; activating the page made it
 * judge again.  Host probe (scratch trayrest.c, a real click on the
 * taskbar button): with restore_whole the taskbar stayed over it on 1 of 2
 * restores, without it 0 of 2.  Owner, RC9: it went, but later than it
 * should: the first look came after a 150 ms timer, while without the
 * cloak the shell drops the taskbar 4-6 ms after the restore (probe, 4
 * runs); with the cloak it needed the redo on every one of 6.  So the
 * first look is made at once, as the windows are uncloaked, then every
 * 30 ms for 600 ms if that first look found nothing to do.  Each time, while
 * the taskbar is in front of a background covering its monitor and setup
 * has the front, the activation is done again: another visible window of
 * setup's, then the one that had it, the same two steps as
 * fwd_drop_tray's (field-tested there, RC7 / RC8).  The window left active
 * is the one Windows chose: nothing else changes. */
#define TB_REST_TIMER 0x1E54
#define TB_REST_TICK  30
#define TB_REST_TRIES 20
static int g_rest_tries;

typedef struct { HWND bg, not_this, found; } rest_find;

static BOOL CALLBACK rest_other(HWND h, LPARAM lp)
{
    rest_find *f = (rest_find *)lp;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || h == f->not_this || !IsWindowVisible(h) ||
        !IsWindowEnabled(h) || IsIconic(h))
        return TRUE;
    if (h != f->bg && GetAncestor(h, GA_ROOTOWNER) != f->bg) return TRUE;
    f->found = h;                               /* z-order: the front one first */
    return FALSE;
}

static BOOL CALLBACK bf_find(HWND w, LPARAM lp);

static void rest_tray_tick(HWND h)
{
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    rest_find f;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    /* RC53 (owner, Vista x64, RC52e: with Exit Setup up the taskbar stayed
     * after Win+D brought setup back; without it, it went): Show Desktop
     * gives the desktop the front for a moment first, and the look stopped
     * at its first tick when setup did not have the front -- before the box
     * took it, and before tray_back (RC41: the desktop counts as another
     * program) put the taskbar on top again.  It now looks for all
     * TB_REST_TRIES ticks, acting only while setup has the front; only a
     * minimized main window ends it early. */
    if (++g_rest_tries >= TB_REST_TRIES || IsIconic(h))
        KillTimer(h, TB_REST_TIMER);
    TB_LOG("rest_tray_tick %d: fg %p (%s) ours %d over_full %d iconic %d", g_rest_tries,
           (void *)fg, tb_cls(fg), pid == GetCurrentProcessId(), tray_over_full(h), IsIconic(h) ? 1 : 0);
    /* RC52z16 (owner, Sandbox FD3, 2026-11-26: after Win+M then Win+Shift+M
     * "taskbar stays when restoring"; the RC52z15 DIAG log: both restores
     * plain, the desktop (Progman) the foreground through all 20 ticks).
     * Windows 11's "undo minimize all" restores the windows and leaves the
     * desktop active, so setup never had the front and the shell never
     * dropped the taskbar.  RC39's rule (owner: the dialog "pre-focused and
     * blue" on every restore): when setup had the front as the desktop took
     * it (g_sd_armed, sd_on_fg) and the desktop still has it, setup's front
     * dialog (bf_find: the unowned box, else the page) takes the front and
     * the taskbar goes behind the background. */
    if (fg && pid != GetCurrentProcessId() && g_sd_armed && !IsIconic(h) && is_desktop(fg)) {
        HWND io[2];
        io[0] = h;
        io[1] = NULL;
        EnumWindows(bf_find, (LPARAM)io);
        if (io[1]) {
            /* stays armed (and the timer looking) until the front is
             * taken: the desktop keeps it through later Win+M rounds,
             * so nothing would arm it again */
            int got = tbar_force_front(io[1]);
            TB_LOG("rest_tray_tick: desktop kept the front after the restore; front to %p: %s",
                   (void *)io[1], got ? "taken" : "refused");
            if (!got) return;
            /* Owner's recheck (Sandbox, 2026-11-26: "no window is focused";
             * DIAG log: the page held the foreground but got no
             * WM_NCACTIVATE / WM_ACTIVATE): under Windows' default
             * foreground lock the plain take is refused and the front comes
             * through attached input (take_front), which delivers no
             * activation, so the caption stayed gray.  Setup now has the
             * front, so the activation is done again inside setup: the
             * background, then the page (owned through it: the background
             * stays under it).  An unowned box (Exit Setup) is not owned by
             * the background, which would rise over it (RC26's flicker): its
             * caption is drawn active instead. */
            if (GetAncestor(io[1], GA_ROOTOWNER) == h) {
                SetForegroundWindow(h);
                SetForegroundWindow(io[1]);
            } else {
                SendMessageA(io[1], WM_NCACTIVATE, TRUE, 0);
            }
            TB_LOG("rest_tray_tick: activation redone, front %p", (void *)GetForegroundWindow());
            g_sd_armed = 0;
            KillTimer(h, TB_REST_TIMER);
            if (tray_over_full(h) && tray_drop_z(h)) g_probe.rest_trays++;
            g_probe.rest_desk++;
            return;
        }
    }
    if (!fg || pid != GetCurrentProcessId() || !tray_over_full(h)) return;
    /* RC53 (owner, Vista x64: "the taskbar also fails to disappear when
     * Win+D'ing back the Setup window", Exit Setup up): with an unowned box
     * in front there is no window of the background's to pass the front
     * through, and passing it would blink the box's caption (RC26).  So the
     * taskbar goes behind the background by z-order (tray_drop_z, no
     * activation), and the timer keeps looking until TB_REST_TRIES: the
     * shell may raise it again after its own look at the activation (Vista
     * does; Windows 11 does not), and each look drops it again. */
    if (fg != h && GetAncestor(fg, GA_ROOTOWNER) != h) {
        if (tray_drop_z(h)) g_probe.rest_trays++;
        return;
    }
    f.bg = h;
    f.not_this = fg;
    f.found = NULL;
    EnumWindows(rest_other, (LPARAM)&f);
    if (!f.found) return;
    KillTimer(h, TB_REST_TIMER);
    SetForegroundWindow(f.found);
    SetForegroundWindow(fg);
    g_probe.rest_trays++;
}

/* ---- a message box brought up alone ------------------------------------
 * Owner, 2026-11-19: clicking a message box's thumbnail must always bring
 * setup's background up with it, restored if minimized.  The engine's
 * boxes have no owner (faithful: Windows 95 kept a 4.0 program's NULL
 * owner, FINDINGS "MessageBox"), so they have a taskbar thumbnail of their
 * own, and activating one (its thumbnail, its button, Alt+Tab) brings only
 * the box: the background stays minimized or under other programs.  A
 * deviation by request: whenever such a box becomes active (w95box.c
 * mb_proc's WM_ACTIVATE, every box drawn the Windows 95 way), the main
 * window (the engine's background, UNINST.EXE's dialog) is restored
 * without activation if minimized (the engine's: whole, through the Win+D
 * cloak) and put directly under the box; over a monitor-sized background
 * the taskbar is then dropped behind it by fwd_drop_tray's two steps
 * (background, then the box again).  Done on a 0 ms thread timer, once
 * the activation is over.  Boxes with an owner are left to Windows. */
static HWND     g_ba_box;
static UINT_PTR g_ba_timer;
static int      g_ba_busy;
#define TB_BA_LATER_MS 150

/* Over a monitor-sized background the taskbar dropped behind it, the box
 * keeping the front: by z-order alone since RC26 (tray_drop_z; the two
 * activations raised the background over the box for a moment, the same
 * flicker as Exit Setup's). */
static void ba_tray(HWND box, HWND mainw)
{
    if (GetForegroundWindow() != box || !tray_drop_z(mainw)) return;
    g_probe.ba_trays++;
}

static void CALLBACK ba_tray_tick(HWND w0, UINT m0, UINT_PTR id, DWORD t0)
{
    HWND mainw = g_main ? g_main : g_un_dlg;
    (void)w0; (void)m0; (void)t0;
    KillTimer(NULL, id);
    if (g_ba_box && IsWindow(g_ba_box) && mainw && IsWindow(mainw)) ba_tray(g_ba_box, mainw);
}

static void CALLBACK ba_tick(HWND w0, UINT m0, UINT_PTR id, DWORD t0)
{
    HWND box = g_ba_box, mainw = g_main ? g_main : g_un_dlg;
    UINT f = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
    int same;
    (void)w0; (void)m0; (void)t0;
    KillTimer(NULL, id);
    if (g_ba_timer == id) g_ba_timer = 0;
#ifdef TB_DIAG
    {
        char d1[200], d2[200];
        TB_LOG("box hand-over: box %s, front %s", tb_desc(box, d1, sizeof d1),
               tb_desc(GetForegroundWindow(), d2, sizeof d2));
    }
#endif
    if (!box || !IsWindow(box) || GetForegroundWindow() != box || !mainw || !IsWindow(mainw) ||
        mainw == box || (!IsWindowVisible(mainw) && !IsIconic(mainw)))
        return;
    g_ba_busy = 1;
    /* the main window on another thread: asked, not waited for (a send to a
     * busy thread could hang the box; harness `boxup` A) */
    same = GetWindowThreadProcessId(mainw, NULL) == GetCurrentThreadId();
    if (!same) f |= SWP_ASYNCWINDOWPOS;
    if (IsIconic(mainw)) {
        if (same) ShowWindow(mainw, SW_SHOWNOACTIVATE);
        else ShowWindowAsync(mainw, SW_SHOWNOACTIVATE);
    }
    SetWindowPos(mainw, box, 0, 0, 0, 0, f);              /* directly under the box */
    if (same) ba_tray(box, mainw);
    else SetTimer(NULL, 0, TB_BA_LATER_MS, ba_tray_tick); /* once the other thread has it */
    g_probe.ba_ups++;
    g_ba_busy = 0;
}

static void box_active(HWND box)
{
    DWORD pid = 0;
    if (g_ba_busy || !box || GetWindow(box, GW_OWNER)) return;
    GetWindowThreadProcessId(box, &pid);
    if (pid != GetCurrentProcessId()) return;
    g_ba_box = box;
    if (g_ba_timer) KillTimer(NULL, g_ba_timer);
    g_ba_timer = SetTimer(NULL, 0, 0, ba_tick);
}

/* ... and the other way (owner, RC22 Sandbox, 2026-11-20): with such a box
 * up the engine has disabled its background (a click on it Dings), yet the
 * background's own taskbar button, thumbnail or Alt+Tab gives it the front
 * and leaves the box behind, to be found on the taskbar.  Windows hands a
 * disabled window's front to its owned popup only; for an unowned box
 * main_proc does the same: the main window activated while disabled ->
 * setup's front-most visible, enabled, unowned dialog-class window raised
 * and given the front (the box's activation then runs box_active above). */
static UINT_PTR g_bd_timer;
static HWND     g_bd_main;
static int      g_bd_app;       /* RC50: came from WM_ACTIVATEAPP (XP) */
/* RC51 (owner, XP x64 X3b on RC50: "briefly flickers upon refocusing"):
 * XP has already given the front to the page when WM_ACTIVATEAPP comes;
 * until bd_tick hands it to the box, the page (any setup window but the
 * box) draws a gray caption and does not rise over the box (w95box.c
 * fr_proc asks bd_hold).  At most TB_BD_HOLD_MS, so nothing is held for
 * good; bd_tick ends it and redraws what was held. */
static HWND     g_bd_hold_box;
static DWORD    g_bd_hold_at;
#define TB_BD_HOLD_MS 400
/* RC52z11 (owner, XP x64 XA4 on RC52z10: Exit Setup flashed behind on about
 * 3 of 20 taskbar clicks; DIAG log: every raise caught): XP's activation
 * raises the PAGE first, before WM_ACTIVATEAPP arms the hold above, so the
 * page rose over the box and painted there (WM_ERASEBKGND) until main_proc
 * lifted the box back, 0-16 ms later.  Now the hold is armed by the page's
 * own rise: a window of setup's whose root owner is the disabled main
 * window, under an unowned box, moved in the z-order or activated (by
 * then Windows has already made it the foreground window, so who had the
 * front is not asked).  It stays under the box (fr_proc: no z-order
 * change), and
 * main_proc puts the main window right under it (g_bd_kept), so nothing
 * of setup's goes over the box at any moment. */
static HWND     g_bd_kept;
static DWORD    g_bd_kept_at;
static BOOL CALLBACK bd_find(HWND w, LPARAM lp);
static int z_above(HWND a, HWND b);

static void main_disabled_active(HWND h, int app);

static void bd_arm_early(HWND h)
{
    HWND io[2];
    if ((g_bd_hold_box && GetTickCount() - g_bd_hold_at < TB_BD_HOLD_MS) ||  /* one running */
        !g_main || h == g_main || !IsWindow(g_main) || IsWindowEnabled(g_main) ||
        !IsWindowVisible(h) || GetAncestor(h, GA_ROOTOWNER) != g_main)
        return;
    io[0] = g_main;
    io[1] = NULL;
    EnumWindows(bd_find, (LPARAM)io);
    if (!io[1] || io[1] == h || !z_above(io[1], h)) return;
    g_bd_hold_box = io[1];
    g_bd_hold_at = GetTickCount();
    g_bd_kept = h;
    g_bd_kept_at = g_bd_hold_at;
    g_probe.bd_kept++;
    TB_LOG("bd keep: %p (%s) kept under box %p", (void *)h, tb_cls(h), (void *)io[1]);
    TB_ZDUMP("bd keep");
    /* the hand-over (bd_tick: the box given the front, the held caption
     * redrawn) now, not only when WM_ACTIVATEAPP comes: the window may be
     * activated from inside setup too (fg ours: g_bd_app's road) */
    main_disabled_active(g_main, 1);
}

static int bd_hold(HWND h)
{
    bd_arm_early(h);
    if (!g_bd_hold_box || h == g_bd_hold_box) return 0;
    if (GetTickCount() - g_bd_hold_at >= TB_BD_HOLD_MS) return 0;
    g_probe.bd_held++;
    TB_LOG("bd hold: %p (%s) held (no z-order change, gray caption)", (void *)h, tb_cls(h));
    return 1;
}

static void bd_hold_end(void)
{
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (!g_bd_hold_box) return;
    g_bd_hold_box = NULL;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    if (fg && pid == GetCurrentProcessId()) w95_nc_release(fg);   /* the box did not take it */
}

static BOOL CALLBACK bd_find(HWND w, LPARAM lp)
{
    HWND *io = (HWND *)lp;
    DWORD pid = 0;
    char cls[16];
    if (w == io[0] || !IsWindowVisible(w) || !IsWindowEnabled(w) || IsIconic(w) ||
        GetWindow(w, GW_OWNER))
        return TRUE;
    GetWindowThreadProcessId(w, &pid);
    if (pid != GetCurrentProcessId()) return TRUE;
    if (!GetClassNameA(w, cls, sizeof cls) || lstrcmpA(cls, "#32770")) return TRUE;
    io[1] = w;                                          /* EnumWindows: top first */
    return FALSE;
}

static void CALLBACK bd_tick(HWND w0, UINT m0, UINT_PTR id, DWORD t0)
{
    HWND io[2];
    UINT f = SWP_NOMOVE | SWP_NOSIZE;
    (void)w0; (void)m0; (void)t0;
    KillTimer(NULL, id);
    if (g_bd_timer == id) g_bd_timer = 0;
    io[0] = g_bd_main;
    io[1] = NULL;
    TB_LOG("bd_tick: main %p enabled %d fg %p", (void *)io[0],
           io[0] ? IsWindowEnabled(io[0]) : -1, (void *)GetForegroundWindow());
    if (!io[0] || !IsWindow(io[0]) || IsWindowEnabled(io[0])) {
        bd_hold_end();
        return;
    }
    {
        HWND fg = GetForegroundWindow();
        DWORD fpid = 0;
        if (fg) GetWindowThreadProcessId(fg, &fpid);
        /* the main window itself (Vista and later), or, after
         * WM_ACTIVATEAPP, any window of setup's (XP: the page) */
        if (fg != io[0] && !(g_bd_app && fg && fpid == GetCurrentProcessId())) {
            bd_hold_end();
            return;
        }
    }
    EnumWindows(bd_find, (LPARAM)io);
    if (!io[1] || GetForegroundWindow() == io[1]) {        /* none, or it already has it */
        bd_hold_end();
        return;
    }
    TB_LOG("bd_tick: box %p", (void *)io[1]);
    if (GetWindowThreadProcessId(io[1], NULL) != GetCurrentThreadId()) f |= SWP_ASYNCWINDOWPOS;
    SetWindowPos(io[1], HWND_TOP, 0, 0, 0, 0, f);
    SetForegroundWindow(io[1]);
    bd_hold_end();
    TB_LOG("bd_tick: after SetForegroundWindow fg %p (box %p)", (void *)GetForegroundWindow(),
           (void *)io[1]);
    g_probe.bd_boxes++;
}

/* RC48 (owner, RC47 Sandbox D2, Z7: "Make it so that clicking on the setup
 * windowed background gives focus back to the ownerless dialog if another
 * window is over setup with the background partially visible (i.e.
 * Notepad)", and the same for a right click).  A click on the disabled
 * background reaches no window: Windows answers it in DefWindowProc's
 * WM_SETCURSOR (hit test HTERROR) and brings forward only a popup the
 * window OWNS; Exit Setup and the engine's message boxes have no owner, so
 * the click only Dinged and the box stayed under Notepad.  Now a left or
 * right button-down there raises setup's front-most unowned dialog
 * (bd_find, as for an activation above) and gives it the front, silently,
 * as Windows does for an owned popup it brings forward (the button-down is
 * passed on as a mouse move: the cursor set, no beep).  A box already in
 * front is left to Windows: the click Dings as before (Z7).  The box's
 * activation brings the background up right under it (box_active).
 * PORT DEVIATION, as RC23's: Windows 95 left an unowned box where it was. */
static int click_box(HWND h)
{
    HWND io[2];
    UINT f = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
    io[0] = h;
    io[1] = NULL;
    EnumWindows(bd_find, (LPARAM)io);
    TB_LOG("click_box: main %p box %p fg %p", (void *)h, (void *)io[1], (void *)GetForegroundWindow());
    if (!io[1] || GetForegroundWindow() == io[1]) return 0;
    if (GetWindowThreadProcessId(io[1], NULL) != GetCurrentThreadId()) f |= SWP_ASYNCWINDOWPOS;
    SetWindowPos(io[1], HWND_TOP, 0, 0, 0, 0, f);
    if (!take_front(io[1])) {
        TB_LOG("click_box: take_front refused (fg %p), forcing", (void *)GetForegroundWindow());
        tbar_force_front(io[1]);
    }
    TB_LOG("click_box: fg after %p", (void *)GetForegroundWindow());
    g_probe.bc_boxes++;
    return 1;
}

static void main_disabled_active(HWND h, int app)
{
    if (g_ba_busy || IsWindowEnabled(h)) return;
    g_bd_main = h;
    g_bd_app = app;
    if (g_bd_timer) KillTimer(NULL, g_bd_timer);
    g_bd_timer = SetTimer(NULL, 0, 0, bd_tick);
}

/* ... and with the main window enabled (owner, RC23 Sandbox, 2026-11-20:
 * "for dialogs that don't trigger a ding (including the Confirm
 * Directory), if the last active window within setup is the background
 * window, switching back or restoring the window should auto-focus and put
 * the blue title bar on that").  The engine leaves its background enabled
 * under the wizard pages and their owned boxes, so a click on it makes it
 * the active window, and Windows then gives it back the front on every
 * switch (its button, its thumbnail, Alt+Tab, a restore): the page stays
 * gray behind it.  So when the main window is activated other than by a
 * click on it (WA_ACTIVE, not WA_CLICKACTIVE), setup's front-most visible,
 * enabled dialog -- the box over a disabled page (Confirm Directory), else
 * the page, else the status window -- is given the front, on a 0 ms thread
 * timer once the activation is over; while the main window is still
 * minimized or cloaked by a restore, looked at again every 30 ms (at most
 * TB_BF_TRIES times).  A click on the background still makes it the active
 * window, as before. */
static UINT_PTR g_bf_timer;
static HWND     g_bf_main;
static int      g_bf_tries;
#define TB_BF_TRIES 20
#define TB_BF_MS    30

static BOOL CALLBACK bf_find(HWND w, LPARAM lp)
{
    HWND *io = (HWND *)lp;
    DWORD pid = 0;
    if (w == io[0] || !IsWindowVisible(w) || !IsWindowEnabled(w) || IsIconic(w) || !is_dialog(w) ||
        (GetWindowLongA(w, GWL_EXSTYLE) & WS_EX_LAYERED))
        return TRUE;
    GetWindowThreadProcessId(w, &pid);
    if (pid != GetCurrentProcessId()) return TRUE;
    io[1] = w;                                          /* EnumWindows: top first */
    return FALSE;
}

static int main_clicked_or_menu(HWND h);

static void CALLBACK bf_tick(HWND w0, UINT m0, UINT_PTR id, DWORD t0)
{
    HWND io[2];
    (void)w0; (void)m0; (void)t0;
    KillTimer(NULL, id);
    if (g_bf_timer == id) g_bf_timer = 0;
    io[0] = g_bf_main;
    io[1] = NULL;
    if (!io[0] || !IsWindow(io[0]) || !IsWindowEnabled(io[0]) || GetForegroundWindow() != io[0])
        return;
    if (main_clicked_or_menu(io[0])) { g_probe.bf_skipped++; return; }   /* RC36 */
    if (IsIconic(io[0]) || g_open_on || g_rest_cloaked) {       /* the restore not done yet */
        if (++g_bf_tries < TB_BF_TRIES) g_bf_timer = SetTimer(NULL, 0, TB_BF_MS, bf_tick);
        return;
    }
    EnumWindows(bf_find, (LPARAM)io);
    if (!io[1]) return;
    SetForegroundWindow(io[1]);
    if (GetForegroundWindow() == io[1]) g_probe.bf_dialogs++;
}

/* RC36 (owner's RC35 recording, 2026-11-20): a right-click on the
 * background's title bar (its window menu, the old way to About) made it
 * active for a moment, then the page took the front back and the menu
 * was gone; a left click first kept the background active and the menu
 * worked.  Opening the window menu activates the window as WA_ACTIVE,
 * not WA_CLICKACTIVE, so RC24 took it for a switch back.  No hand-over
 * while a mouse button is down over the main window, nor while its
 * thread is in a menu. */
static int main_clicked_or_menu(HWND h)
{
    GUITHREADINFO gi;
    POINT pt;
    HWND at;
    if ((GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON) |
         GetAsyncKeyState(VK_MBUTTON)) & 0x8000) {
        if (GetCursorPos(&pt) && (at = WindowFromPoint(pt)) != NULL &&
            (at == h || GetAncestor(at, GA_ROOT) == h))
            return 1;
    }
    memset(&gi, 0, sizeof gi);
    gi.cbSize = sizeof gi;
    if (GetGUIThreadInfo(GetWindowThreadProcessId(h, NULL), &gi) &&
        (gi.flags & (GUI_INMENUMODE | GUI_POPUPMENUMODE | GUI_SYSTEMMENUMODE)))
        return 1;
    return 0;
}

/* RC37 (owner's RC36 Sandbox, 2026-11-20): after the About box (opened
 * from the background's window menu) was dismissed, the background's
 * title showed active for a moment and the page took the front.  Closing
 * an owned box activates its owner, the background, as WA_ACTIVE; that is
 * no switch back from elsewhere, so an activation that comes from another
 * window of setup's own process (the box, now closing) hands nothing
 * over: the background stays active, as when the menu was opened. */
/* RC38 (owner's RC37 recording, 2026-11-21: 9 About round trips, the page
 * still took the front each time, 3 with a frame of the background's navy
 * title first): by the time Windows activates the owner the box is gone,
 * and WM_ACTIVATE's lParam is mostly NULL then, so RC37's test missed.
 * Closing a modal box reenables its owner just before, while the box is
 * still its enabled popup (main_proc's WM_ENABLE notes the time); an
 * activation within TB_MODAL_BACK_MS of that is the return from it. */
static DWORD g_modal_back_at;
#define TB_MODAL_BACK_MS 500
#define TB_NCHELD_TIMER  0x1E57
#define TB_NCHELD_MS     200

static void main_enabled_active(HWND h, HWND from)
{
    DWORD fpid = 0;
    if (g_ba_busy || !IsWindowEnabled(h)) return;
    if ((from && IsWindow(from) && (GetWindowThreadProcessId(from, &fpid), fpid == GetCurrentProcessId())) ||
        (g_modal_back_at && GetTickCount() - g_modal_back_at < TB_MODAL_BACK_MS)) {
        g_probe.bf_skipped++;
        return;
    }
    if (main_clicked_or_menu(h)) { g_probe.bf_skipped++; return; }
    g_bf_main = h;
    g_bf_tries = 0;
    if (g_bf_timer) KillTimer(NULL, g_bf_timer);
    g_bf_timer = SetTimer(NULL, 0, 0, bf_tick);
}

/* 2026-12-03 (owner's Fontographer recording: the background's caption
 * navy for 2-7 frames each time "Available Disk Space" closed; DIAG log
 * dist\diskdiag): the engine opens that box (_isres.dll DIALOG 12023)
 * owned by the background, with the page disabled under it, not the
 * background, so RC38's WM_ENABLE never comes.  Hiding the box makes
 * Windows activate its owner, the background, from the box (WM_NCACTIVATE
 * and WM_ACTIVATE name it); the engine then enables its page and gives it
 * the front itself 30-45 ms later.  So an activation of the main window
 * coming from a window of setup's own that the main window owns (directly
 * or through others), with no mouse button down over the main window and
 * no menu on it, has its active caption held as RC39's (drawn after
 * TB_NCHELD_MS if the main window is still in front: a switch to it by
 * keys).  WM_NCACTIVATE's lParam may be NULL (XP at times): then as
 * before. */
static int nc_from_own_box(HWND h, HWND from)
{
    DWORD pid = 0;
    HWND o;
    int depth = 0;
    if (!from || from == h || !IsWindow(from)) return 0;
    GetWindowThreadProcessId(from, &pid);
    if (pid != GetCurrentProcessId()) return 0;
    for (o = GetWindow(from, GW_OWNER); o && o != h && depth < 8; o = GetWindow(o, GW_OWNER)) depth++;
    if (o != h) return 0;
    return !main_clicked_or_menu(h);
}

/* An unowned box restored before the main window (owner, RC23 Sandbox,
 * 2026-11-20: "the ownerless dialogs do have a brief flicker, when
 * restoring from desktop, especially via Win+D").  Show Desktop minimizes
 * the box (it has its own button) and the background apart, and restores
 * them one by one: the box came back alone, then the background over it,
 * not activated (disabled), so nothing raised the box again (harness
 * `peekflash` U: the box stayed covered); or the background first and the
 * box a moment later.  So setup's unowned dialogs are subclassed (tick) and
 * a box asked to open while the main window is minimized brings the main
 * window back first, without activation: its whole restore (open_begin)
 * cloaks the box too, and rest_show raises it over the main window and
 * uncloaks the lot together.  The other way round (the main window first)
 * rest_cloak / rest_show restore the box themselves. */
static int is_free_box(HWND w)
{
    DWORD pid = 0;
    if (!w || w == g_main || !IsWindowVisible(w) || !IsWindowEnabled(w) || GetWindow(w, GW_OWNER) ||
        !is_dialog(w) || (GetWindowLongA(w, GWL_EXSTYLE) & (WS_EX_LAYERED | WS_EX_TOOLWINDOW)))
        return 0;
    GetWindowThreadProcessId(w, &pid);
    return pid == GetCurrentProcessId();
}

static int g_in_restore;                /* inside restore_whole's SC_RESTORE */
static int cloak(HWND h, BOOL on);
static UINT g_lead_msg;                 /* "IS3TbBoxRestored": the box is back */
static HWND g_lead_box;                 /* cloaked at its WM_QUERYOPEN, until rest_show */
#define TB_LEAD_TIMER 0x1E56
#define TB_LEAD_MS    1000

static void lead_end(HWND h)
{
    KillTimer(h, TB_LEAD_TIMER);
    if (g_lead_box == h) g_lead_box = NULL;
    cloak(h, FALSE);
}

static LRESULT CALLBACK box_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    WNDPROC prev = sub_prev(h);
    LRESULT r;
#ifdef TB_DIAG
    if (tb_dwant(m)) tb_dmsg("BOX ", h, m, w, l);
#endif
    /* Asked to open while the main window is down: cloaked for its own
     * restore (a nested restore of the main window here cost the box its
     * activation: harness `peekflash` U, another program stayed in front),
     * then, once it is back, the main window restored without activation;
     * its whole restore (open_begin) lists the box and rest_show raises and
     * uncloaks it with the rest. */
    if (m == WM_QUERYOPEN && IsIconic(h) && g_main && g_main != h && IsWindow(g_main) &&
        IsIconic(g_main) && !g_open_on && !g_in_restore && g_lead_msg &&
        GetWindowThreadProcessId(g_main, NULL) == GetCurrentThreadId()) {
        r = prev ? CallWindowProcA(prev, h, m, w, l) : DefWindowProcA(h, m, w, l);
        if (r && cloak(h, TRUE)) {
            g_lead_box = h;
            SetTimer(h, TB_LEAD_TIMER, TB_LEAD_MS, NULL);   /* the main window never came */
            g_probe.ub_leads++;
        }
        return r;
    }
    if (m == WM_WINDOWPOSCHANGED && h == g_lead_box && l &&
        (((WINDOWPOS *)l)->flags & 0x8000 /* STATECHANGED */) && !IsIconic(h)) {
        r = prev ? CallWindowProcA(prev, h, m, w, l) : DefWindowProcA(h, m, w, l);
        PostMessageA(h, g_lead_msg, 0, 0);
        return r;
    }
    if (g_lead_msg && m == g_lead_msg) {
        if (h == g_lead_box) {
            if (g_main && IsWindow(g_main) && IsIconic(g_main)) {
                ShowWindow(g_main, SW_SHOWNOACTIVATE);  /* rest_show uncloaks h */
                if (!g_open_on && g_lead_box == h) lead_end(h);     /* no whole restore */
            } else if (!g_open_on && !g_rest_cloaked) {
                lead_end(h);                            /* the main window back already */
            }
        }
        return 0;
    }
    if (m == WM_TIMER && w == TB_LEAD_TIMER) {
        lead_end(h);
        return 0;
    }
    /* RC42 (owner, RC41 Sandbox 2, X1: "Switching to the ownerless window
     * (Exit Setup in this case) does not put the background window / full
     * screen background in front"): RC17's box_active ran only for message
     * boxes (w95box.c mb_proc); Exit Setup is an unowned dialog of its own,
     * with its own taskbar button, so its button, thumbnail or Alt+Tab
     * brought it alone.  Every unowned dialog subclassed here now brings
     * the background up under it the same way (WM_NCACTIVATE too, for one
     * already its thread's active window; a message box gets both calls,
     * the second only restarts the same 0 ms timer). */
    if ((m == WM_ACTIVATE && LOWORD(w) != WA_INACTIVE) || (m == WM_NCACTIVATE && w)) {
        r = prev ? CallWindowProcA(prev, h, m, w, l) : DefWindowProcA(h, m, w, l);
        box_active(h);                                  /* after: it is active now */
        return r;
    }
    if (m == WM_NCDESTROY && prev) {
        if (g_lead_box == h) g_lead_box = NULL;
        int i;
        if ((WNDPROC)GetWindowLongPtrA(h, GWLP_WNDPROC) == box_proc)
            SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)prev);
        for (i = 0; i < TB_MAXSUB; i++)
            if (g_sub[i].h == h) g_sub[i].h = NULL;     /* prev stays for this call */
    }
    return prev ? CallWindowProcA(prev, h, m, w, l) : DefWindowProcA(h, m, w, l);
}

static void subclass(HWND h, WNDPROC proc)
{
    WNDPROC prev;
    int i;
    if (sub_prev(h)) return;
    prev = (WNDPROC)GetWindowLongPtrA(h, GWLP_WNDPROC);
    if (!prev || prev == proc) return;
    for (i = 0; i < TB_MAXSUB; i++) {
        if (g_sub[i].h && IsWindow(g_sub[i].h)) continue;
        g_sub[i].prev = prev;
        g_sub[i].h = h;
        SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)proc);
        return;
    }
}

static BOOL CALLBACK hook_box(HWND w, LPARAM lp)
{
    (void)lp;
    if (is_free_box(w)) subclass(w, box_proc);
    return TRUE;
}

static void plain_restore_boxes(HWND h);  /* RC53, below rest_boxes */
static UINT g_plain_msg;                /* "IS3TbPlainRestore": plain_restore, posted */
static void plain_restore(HWND h);
static int g_main_was_iconic;           /* RC53: the main window iconic at its last change */
static HWND g_iconic_of;                /* ... which window that was */
static int g_test_nostate;              /* harness: no SWP_STATECHANGED, as on Vista */
static int sd_blocking(HWND h);         /* (below) the 4e block holds this window */
static int g_sd_lifted_peek(void);      /* (below) the script's own restart lifted the block */
static volatile LONG g_copy_up;         /* RC52u: the copy runs; RC52x: from its start to the engine's end */
static int g_test_no_sd_api;            /* harness: as on XP (no shutdown reason API) */

/* RC53: a is somewhere above b in the z-order */
static int z_above(HWND a, HWND b)
{
    HWND w;
    for (w = GetWindow(b, GW_HWNDPREV); w; w = GetWindow(w, GW_HWNDPREV))
        if (w == a) return 1;
    return 0;
}

static HWND g_bd_lift;                   /* RC52g: the box to put over the page after the raise */

static LRESULT CALLBACK main_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    WNDPROC prev = sub_prev(h);
    /* RC52p (owner 2026-11-24, "say yes outside copy"): the engine's main
     * window answers WM_QUERYENDSESSION with [0x496934] (v104 0x412886),
     * 1 only for the script's own restart, so the original refuses every
     * shut down at every page (FINDINGS "The engine refuses every shut
     * down except its own"); on Windows 8 and later that put a page or an
     * ownerless box on Windows' "preventing shutdown" list.  Decision 4e
     * (ii) as the owner meant it: only while files copy does setup ask to
     * wait (sd_proc, the outer subclass, answers first); otherwise yes. */
    /* RC52u: only outside the copy.  During it, where the block cannot
     * run (XP: no reason API) the engine's own "no" stands, which cancels
     * the shut down silently, as the original did; where it runs, sd_proc
     * has answered already. */
    if (m == WM_QUERYENDSESSION && h == g_main && !sd_blocking(h) &&
        (!g_copy_up || g_sd_lifted_peek())) {
        g_probe.sd_yes++;
        return TRUE;
    }
    if (g_test_nostate && l && (m == WM_WINDOWPOSCHANGING || m == WM_WINDOWPOSCHANGED))
        ((WINDOWPOS *)l)->flags &= ~0x8000u;    /* harness: Vista's restore */
#ifdef TB_DIAG
    /* XP x64 X3b (2026-11-22): what reaches a disabled main window */
    if (m == WM_ACTIVATE || m == WM_NCACTIVATE || m == WM_ACTIVATEAPP || m == WM_MOUSEACTIVATE ||
        m == WM_SYSCOMMAND || (m == WM_SETCURSOR && (short)LOWORD(l) == HTERROR))
        TB_LOG("main %p msg 0x%04X w %08lX l %08lX enabled %d main %d fg %p",
               (void *)h, m, (unsigned long)w, (unsigned long)l, IsWindowEnabled(h),
               h == g_main, (void *)GetForegroundWindow());
    if (h == g_main && tb_dwant(m)) {
        static int last_ic = -1;
        tb_dmsg("MAIN", h, m, w, l);
        if (m == WM_WINDOWPOSCHANGING && l && !(((WINDOWPOS *)l)->flags & SWP_NOSIZE) && IsIconic(h))
            tb_smp_start(h);                            /* leaving minimized */
        if (m == WM_WINDOWPOSCHANGED) {
            int ic = IsIconic(h) ? 1 : 0;
            if (ic != last_ic) {
                TB_LOG("MAIN iconic %d -> %d (plain state: iconic_of %d was %d in_restore %d open_on %d)",
                       last_ic, ic, g_iconic_of == h, g_main_was_iconic, g_in_restore, g_open_on);
                if (ic) tb_smp_start(h);
            }
            last_ic = ic;
        }
    }
    if (g_plain_msg && m == g_plain_msg) TB_LOG("MAIN plain-restore message");
#endif
    if (m == WM_WINDOWPOSCHANGED && h == g_main && g_bd_lift && prev) {
        HWND b = g_bd_lift;
        LRESULT r = CallWindowProcA(prev, h, m, w, l);
        g_bd_lift = NULL;
        if (IsWindow(b) && IsWindowVisible(b)) {
            SetWindowPos(b, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            RedrawWindow(b, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_UPDATENOW |
                                        RDW_ALLCHILDREN);
            TB_LOG("bd lift: box %p over the background's windows", (void *)b);
        }
        return r;
    }
    if (g_tbc_msg && m == g_tbc_msg) InterlockedExchange(&g_tbc_seen, 1);
    /* RC38: reenabled while a popup it owns is still up: a modal box of its
     * own (About) is closing, and the activation that follows is a return
     * from it (main_enabled_active) */
    if (m == WM_ENABLE && w && h == g_main) {
        HWND pop = GetWindow(h, GW_ENABLEDPOPUP);
        if (pop && pop != h && IsWindowVisible(pop)) {
            DWORD t = GetTickCount();
            g_modal_back_at = t ? t : 1;
        }
    }
    if (m == WM_SETCURSOR && (short)LOWORD(l) == HTERROR && h == g_main && prev &&
        (HIWORD(l) == WM_LBUTTONDOWN || HIWORD(l) == WM_RBUTTONDOWN) && !IsWindowEnabled(h) &&
        click_box(h))                            /* RC48: a click on it brings its box */
        return CallWindowProcA(prev, h, m, w, MAKELPARAM(LOWORD(l), WM_MOUSEMOVE));
    if ((m == WM_ACTIVATE && LOWORD(w) != WA_INACTIVE) || (m == WM_NCACTIVATE && w))
        main_disabled_active(h, 0);              /* a disabled main window: its box up */
    /* RC50 (owner, XP x64 round X3b, 2026-11-22; scratch TB_DIAG log):
     * XP never activates a disabled main window, neither from its taskbar
     * button nor from a click on it, and never reports the click in
     * WM_SETCURSOR: it gives the front straight to the page and sends the
     * main window only WM_ACTIVATEAPP.  So setup becoming the active
     * program while the main window is disabled does the same as above:
     * its unowned box (Exit Setup, an engine message box) is raised and
     * given the front, unless the box already has it. */
    if (m == WM_ACTIVATEAPP && w && h == g_main && !IsWindowEnabled(h) && !g_ba_busy) {
        /* RC51: XP's shape (the front already given to another window of
         * setup's, not the main window): hold that window's navy caption
         * and its rise over the box until bd_tick hands the front over */
        HWND io[2], fg = GetForegroundWindow();
        DWORD fpid = 0;
        if (fg) GetWindowThreadProcessId(fg, &fpid);
        io[0] = h;
        io[1] = NULL;
        if (fg && fg != h && fpid == GetCurrentProcessId()) {
            EnumWindows(bd_find, (LPARAM)io);
            if (io[1] && io[1] != fg) {
                g_bd_hold_box = io[1];
                g_bd_hold_at = GetTickCount();
                SetWindowPos(io[1], HWND_TOP, 0, 0, 0, 0,     /* over the page at once */
                             SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE |
                             (GetWindowThreadProcessId(io[1], NULL) != GetCurrentThreadId()
                              ? SWP_ASYNCWINDOWPOS : 0));
                TB_LOG("bd hold: box %p, front %p", (void *)io[1], (void *)fg);
            }
        }
        main_disabled_active(h, 1);
    }
    if (m == WM_ACTIVATE && LOWORD(w) == WA_ACTIVE)
        main_enabled_active(h, (HWND)l);         /* not a click on it: its dialog to the front */
    if (m == WM_TIMER && w == TB_FWD_TIMER) {
        fwd_tick();
        return 0;
    }
    if (m == WM_TIMER && w == TB_DEFER_TIMER) {
        defer_tick();
        return 0;
    }
    if (m == WM_TIMER && w == TB_REST_TIMER) {
        rest_tray_tick(h);
        return 0;
    }
    if (m == WM_TIMER && w == 0x1E55 /* TB_OPEN_TIMER */) {
        open_end(h);                    /* a restore that never came */
        return 0;
    }
    /* RC39 (owner's RC38 recording, 2026-11-21: About dismissed by Space /
     * Enter still flickered between active captions): closing the main
     * window's own modal box activates the main window for a moment before
     * the engine gives its page the front again, and that moment painted
     * the background's caption navy.  Within TB_MODAL_BACK_MS of the box's
     * close (g_modal_back_at) the active caption is not drawn; if the main
     * window still has the front 200 ms later it is drawn then. */
    if (m == WM_NCACTIVATE && w && h == g_main && prev &&
        ((g_modal_back_at && GetTickCount() - g_modal_back_at < TB_MODAL_BACK_MS) ||
         nc_from_own_box(h, (HWND)l))) {
        g_probe.nc_held++;
        SetTimer(h, TB_NCHELD_TIMER, TB_NCHELD_MS, NULL);
        return TRUE;
    }
    if (m == WM_TIMER && w == TB_NCHELD_TIMER) {
        KillTimer(h, TB_NCHELD_TIMER);
        if (prev && GetForegroundWindow() == h) CallWindowProcA(prev, h, WM_NCACTIVATE, TRUE, 0);
        return 0;
    }
    /* The jump list's "Close window" (owner, host, 2026-11-21: Exit Setup
     * came up but the taskbar stayed over the full-screen background).  To
     * reach the jump list over a monitor-sized background the user opens
     * Start; the shell then sends the main window SC_CLOSE (scratch
     * jlprobe.c: InSendMessageEx ISMEX_NOTIFY un-elevated; elevated, as
     * setup runs, it arrives not sent in: harness jlclose run elevated)
     * while its Start / Search window keeps the front, so the box the
     * engine opens is never activated and box_active never runs.  The
     * same road as the thumbnail's Cancel: an SC_CLOSE while setup is not
     * in front comes from outside (the jump list, the thumbnail's own X)
     * and is held until setup has the front (come_forward + defer_post:
     * Start closed by Escape, the front taken back), then posted again;
     * the box opens active and box_active drops the taskbar.  Our own
     * posts pass: the repost (g_jl_repost) and the thumbnail Cancel's
     * (g_hold_both held). */
    if (m == WM_SYSCOMMAND && (w & 0xFFF0) == SC_CLOSE && h == g_main) {
        g_probe.jl_pass = g_jl_repost ? 3 : front_is_ours() ? 1 : held(&g_hold_both) ? 2 : 0;
#ifdef TB_DIAG
        {
            char d1[200];
            TB_LOG("SC_CLOSE at the main window: front %s, reason %d (0 held, 1 ours, 2 hold, 3 repost), insend %lx",
                   tb_desc(GetForegroundWindow(), d1, sizeof d1), g_probe.jl_pass,
                   (unsigned long)InSendMessageEx(NULL));
        }
#endif
        if (g_jl_repost) {
            g_jl_repost = 0;
        } else if (!front_is_ours() && !held(&g_hold_both)) {
            hold(&g_hold_both);
            come_forward(h);
            g_jl_repost = 1;
            defer_post(h, h, WM_SYSCOMMAND, SC_CLOSE, 0);
            g_probe.jl_closes++;
            return 0;
        }
    }
    if (m == WM_COMMAND && HIWORD(w) == TB_THBN_CLICKED) {
        /* About grays both at once too, as Cancel does (owner, 2026-11-17:
         * "the same delay fix" for the About button and its box): Cancel
         * followed only at the watcher's next pass after the box was up. */
        if (LOWORD(w) == TB_BUTTON_ID && g_about_id && !held(&g_hold_both) &&
            !held(&g_hold_about) && !about_blocked()) {
            come_forward(h);
            g_about_posted = 1;                 /* main_proc: already followed up */
            defer_post(h, h, WM_SYSCOMMAND, g_about_id, 0);    /* RC49: once in front */
            hold(&g_hold_both);
            return 0;
        }
        if (LOWORD(w) == TB_CANCEL_ID && !held(&g_hold_both)) {
            HWND b = NULL, d = cancel_target(NULL, 0, &b);
            if (d) {
                hold(&g_hold_both);
                come_forward(h);
                /* RC49: posted once setup has the front (defer_post) */
                if (b)                                      /* the dialog's Cancel */
                    defer_post(h, d, WM_COMMAND,
                               MAKEWPARAM((UINT)GetDlgCtrlID(b), BN_CLICKED), (LPARAM)b);
                else                                        /* the background's X */
                    defer_post(h, d, WM_SYSCOMMAND, SC_CLOSE, 0);
                g_probe.cancels++;
                g_probe.cancel_close = b ? 0 : 1;
            }
            return 0;
        }
    }
    if (m == TB_WM_DWMSENDICONICTHUMBNAIL && dwm_thumb) {
        HBITMAP b;
        g_probe.asked++;
        if (HIWORD(l) && LOWORD(l) && HIWORD(l) <= 1024 && LOWORD(l) <= 1024) {
            /* DWM's size, for push_thumb */
            InterlockedExchange(&g_cap_w, HIWORD(l));
            InterlockedExchange(&g_cap_h, LOWORD(l));
        }
        /* SECURITY (review 2026-11-27): this message is let through UIPI,
         * so any unelevated program can send it; its size is capped (DWM
         * asks for a few hundred pixels) so a forged 65535 x 65535 cannot
         * make the engine build gigabyte bitmaps on its own thread. */
        if (HIWORD(l) > 1024 || LOWORD(l) > 1024) return 0;
        b = thumb_bitmap(HIWORD(l), LOWORD(l), 1);
        if (b) { dwm_thumb(h, b, 0); DeleteObject(b); }
        return 0;
    }
    if (m == TB_WM_DWMSENDICONICLIVEPREVIEWBITMAP && dwm_peek) {
        HBITMAP b = IsIconic(h) ? peek_minimized() : peek_bitmap();
        if (b) { dwm_peek(h, b, NULL, 0); DeleteObject(b); }
        return 0;
    }
    /* About from the window menu, the background's own or the one Shift+
     * right-click on the taskbar button opens (owner, 2026-11-19): its OK
     * focused, as the thumbnail's About gives it.  The box opens with
     * nothing focused when chosen from a menu; the thumbnail's follow-up
     * (come_forward, then fwd_focus once the box holds the front) does the
     * same here, and both buttons gray at once as for a thumbnail click.
     * The thumbnail's own post comes through here too: no second
     * follow-up for it. */
    if (m == WM_SYSCOMMAND && (w & 0xFFFF) == TB_ABOUT_ID && h == g_main) {
        if (g_about_posted) {
            g_about_posted = 0;
        } else if (!about_blocked()) {
            come_forward(h);
            hold(&g_hold_both);
            g_probe.menu_abouts++;
        }
    }
    /* About to be minimized (the caption button, the window menu and the
     * taskbar button all send SC_MINIMIZE): everything is still shown, so
     * its picture now, for the peek while it is down. */
    if (m == WM_SYSCOMMAND && (w & 0xFFF0) == SC_MINIMIZE && h == g_main && !IsIconic(h)) {
        compose_at(0);
    }
    /* Back from minimized: shown only once repainted (restore_whole). */
    if (m == WM_SYSCOMMAND && (w & 0xFFF0) == SC_RESTORE && h == g_main && IsIconic(h) && prev)
        return restore_whole(prev, h, m, w, l);
    /* ... the same when restored without SC_RESTORE (Show Desktop, Win+D:
     * WM_QUERYOPEN, then the restore; open_begin / open_end) */
    if (m == WM_QUERYOPEN && h == g_main && IsIconic(h) && prev) {
        LRESULT r = CallWindowProcA(prev, h, m, w, l);
        if (r) open_begin(h);
        return r;
    }
    if (g_open_msg && m == g_open_msg && h == g_main) {
        open_end(h);
        return 0;
    }
    /* RC53 (owner's Vista x64 recordings 20261124-0602 frame 531 and
     * -0630 frames 478 / 658): back from minimized, the background showed
     * for one to four frames with no Exit Setup over it.  rest_boxes brings
     * setup's unowned boxes back with it, but only inside the cloaked
     * restore, and cloaking needs Windows 8 and a compositor; elsewhere the
     * boxes came back on their own, a beat later.  So when the cloaked
     * roads did not take this restore, its boxes come back over it right
     * away.  The restore is told by the main window's state at the last
     * completed change (iconic then, not now), not by SWP_STATECHANGED
     * (0x8000): RC52d keyed it to that flag, which Vista does not send (its
     * fix never ran there); and at WM_WINDOWPOSCHANGING the window no
     * longer reads iconic.  Same window only. */
    if (m == WM_WINDOWPOSCHANGED && h == g_main && l) {
        int now = IsIconic(h) ? 1 : 0;
        int plain = g_iconic_of == h && g_main_was_iconic && !now &&
                    !g_in_restore && !g_open_on && IsWindowVisible(h) && prev;
        g_iconic_of = h;
        g_main_was_iconic = now;
        if (plain) {
            /* RC53 (owner's Vista recording 20261124-0705, frames 197-203 /
             * 641, RC52e): the boxes came back at once but the background
             * painted only when the engine got round to its WM_PAINT, so the
             * dialogs stood on the wallpaper for up to 7 frames.  Windows
             * invalidates the window after this call has returned (a paint
             * here, or after the window's own handling, was undone), so the
             * rest is posted: a posted message runs before the WM_PAINT, and
             * there the background paints first, then the boxes come back
             * over it, in one turn of the engine's loop. */
            LRESULT r = CallWindowProcA(prev, h, m, w, l);
            if (!g_plain_msg || !PostMessageA(h, g_plain_msg, 0, 0)) plain_restore(h);
            if ((((WINDOWPOS *)l)->flags & 0x8000) && g_open_msg) PostMessageA(h, g_open_msg, 0, 0);
            return r;
        }
    }
    if (g_plain_msg && m == g_plain_msg && h == g_main) {
        if (IsWindowVisible(h) && !IsIconic(h)) plain_restore(h);
        return 0;
    }
    if (m == WM_WINDOWPOSCHANGED && h == g_main && l &&
        (((WINDOWPOS *)l)->flags & 0x8000 /* STATECHANGED */) && !IsIconic(h) && prev) {
        LRESULT r = CallWindowProcA(prev, h, m, w, l);
        /* the owned windows are shown again after this: open_end later */
        if (g_open_msg) PostMessageA(h, g_open_msg, 0, 0);
        return r;
    }
    /* Minimized some other way (Show Desktop, ShowWindow): the style says
     * iconic and the window is still on screen, but Windows has hidden the
     * windows it owns already (the page: owner's Sandbox 2026-11-17, Show
     * Desktop made the bare background the thumbnail).  The watcher keeps
     * a picture under a second old, so this one is only taken when there
     * is none at all. */
    if (m == WM_WINDOWPOSCHANGING && l && (((WINDOWPOS *)l)->flags & 0x8000 /* STATECHANGED */) &&
        IsIconic(h) && h == g_main && !g_full_cache)
        compose_at(1);
    /* RC53 (owner, Vista x64 RTM on RC52, 2026-11-23: with Exit Setup up,
     * a click on the background's taskbar button made Exit Setup "vanish
     * behind the background for a moment and come back", every time).
     * The shell raises the disabled background to the top; an unowned box
     * is not kept above it, and bd_tick only raises the box again a moment
     * later.  Under a compositor that gap is not seen; with none (Vista /
     * 7 without Aero, XP) it is drawn.  So the raise itself goes under the
     * box: the box to the top first (no activation; bd_tick still gives it
     * the front), the background right under it.  Only a move that would
     * put the background above its box: Windows hands the background the
     * window it is to go under, not HWND_TOP (seen in the harness), so the
     * test is the z-order, and the box takes that place instead.
     * box_active's own "under the box" placement is left alone; only while
     * disabled with such a box up, not while minimized (the restore roads
     * above own that). */
    if (m == WM_WINDOWPOSCHANGING && l && h == g_main && !g_ba_busy &&
        !IsWindowEnabled(h) && !IsIconic(h)) {
        WINDOWPOS *wp = (WINDOWPOS *)l;
        HWND after = wp->hwndInsertAfter;
        if (!(wp->flags & SWP_NOZORDER) && after != HWND_BOTTOM && after != HWND_NOTOPMOST &&
            after != HWND_TOPMOST) {
            HWND io[2];
            io[0] = h;
            io[1] = NULL;
            EnumWindows(bd_find, (LPARAM)io);
            /* RC52g (owner's Vista diagnostic log, 2026-11-24: no "bd under"
             * at a taskbar-button click): an activation raises the background
             * with the windows it owns, and Windows hands it the owned window
             * it is to go under (the hidden ISINSTALLSCLASS) at the place
             * that window is GOING to, the top -- not where it is now, below
             * the box; the z-order test missed it.  A window of the
             * background's own is that raise too: the box goes to the top. */
            int own = after && after != HWND_TOP && IsWindow(after) &&
                      GetAncestor(after, GA_ROOTOWNER) == h;
            /* RC52z11: the page was kept under the box in this raise
             * (bd_arm_early): the main window goes right under the page,
             * not under the box (it would cover the page) */
            HWND kept = g_bd_kept;
            if (kept && (GetTickCount() - g_bd_kept_at >= TB_BD_HOLD_MS || !IsWindow(kept) ||
                         !IsWindowVisible(kept)))
                kept = g_bd_kept = NULL;
            /* every raise of the main window while it lasts (XP sends a
             * second one after the hand-over), as long as the page is still
             * under the box */
            if (kept && io[1] && z_above(io[1], kept) &&
                (after == HWND_TOP || own || z_above(after, kept))) {
                wp->hwndInsertAfter = kept;
                g_probe.bd_under++;
                TB_LOG("bd under: main %p raised under kept %p (box %p)", (void *)h, (void *)kept,
                       (void *)io[1]);
                io[1] = NULL;                       /* the box stays where it is: on top */
            }
            /* RC52i (owner's Windows 7 diagnostic log, 2026-11-24: after the
             * thumbnail's Cancel the page was hidden behind the background,
             * only Exit Setup up): a move under the background's own window
             * WITHOUT the windows it owns (SWP_NOOWNERZORDER, flags 0x0213)
             * is no activation raise; the page stays where it is, so the
             * background going right under the box would cover it.  Such a
             * move is left alone (the box is already over it). */
            if (own && (wp->flags & SWP_NOOWNERZORDER)) io[1] = NULL;
            if (io[1] && after != io[1] && (after == HWND_TOP || own || z_above(after, io[1]))) {
                int same = GetWindowThreadProcessId(io[1], NULL) == GetCurrentThreadId();
                SetWindowPos(io[1], own ? HWND_TOP : after, 0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE |
                             (same ? 0 : SWP_ASYNCWINDOWPOS));
                wp->hwndInsertAfter = io[1];
                /* the background's owned windows (the page) still go to the
                 * top in the same move, over the box: once the move is done
                 * the box goes over them and paints at once (main_proc's
                 * WM_WINDOWPOSCHANGED, g_bd_lift) */
                if (own && same) g_bd_lift = io[1];
                g_probe.bd_under++;
                TB_LOG("bd under: main %p raised under box %p (own %d)", (void *)h, (void *)io[1], own);
            }
        }
    }
    if (m == WM_NCDESTROY && prev) {
        int i;
        if ((WNDPROC)GetWindowLongPtrA(h, GWLP_WNDPROC) == main_proc)
            SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)prev);
        for (i = 0; i < TB_MAXSUB; i++)
            if (g_sub[i].h == h) g_sub[i].h = NULL;     /* prev stays for this call */
        if (g_main == h) g_main = NULL;
    }
    return prev ? CallWindowProcA(prev, h, m, w, l) : DefWindowProcA(h, m, w, l);
}

/* The window's taskbar entry asks us for its thumbnail and peek picture
 * (Windows 7 on); the click messages from Explorer are let through to the
 * elevated engine. */
/* Back from minimized in one piece (owner's Sandbox 2026-11-18: after
 * Alt+Tab the background sometimes showed for a moment without its
 * pictures; the diagnostic log put every such switch on an SC_RESTORE).
 * A restored window comes back on the screen with a blank surface and
 * stays so until its repaint lands -- the engine's background, then the
 * page it owns (harness: ~30 black samples per restore with is3x86.dll,
 * `re/peekflash_test.c` case D).  So the main window and every window
 * of ours it owns, directly or through another (collect_owned), are
 * cloaked (DWMWA_CLOAK, Windows 8 on) for the restore, this thread's
 * repainted at once, then uncloaked together: the screen goes
 * from the old picture straight to the whole new one, as Windows 95
 * drew a restored window before showing it.  The Windows 95 restore
 * animation (w95box.c an_fly, inside the restore) is its own window and
 * still plays.  Without the compositor, or before Windows 8, nothing
 * changes. */
static DwmSetWindowAttribute_t g_dwm_attr;
#define TB_DWMWA_CLOAK 13
#define TB_MAXOWNED 32
#define TB_MAXBOX   8
typedef struct {
    HWND owner; HWND w[TB_MAXOWNED]; int n;
    HWND box[TB_MAXBOX]; int nbox;      /* unowned boxes, front first (is_free_box) */
} tb_owned;

static BOOL CALLBACK collect_box(HWND h, LPARAM lp)
{
    tb_owned *o = (tb_owned *)lp;
    if (o->nbox < TB_MAXBOX && h != o->owner && is_free_box(h)) o->box[o->nbox++] = h;
    return TRUE;
}

/* Every top-level window of this process that the main window owns,
 * directly or through another (from about 3.00.10x the engine's
 * ISINSTALLSCLASS is a hidden window owned by the background; owner's
 * Sandbox 2026-11-18: the blink stayed on some restores with only the
 * directly owned windows cloaked). */
static BOOL CALLBACK collect_owned(HWND h, LPARAM lp)
{
    tb_owned *o = (tb_owned *)lp;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (o->n < TB_MAXOWNED && pid == GetCurrentProcessId() && h != o->owner &&
        GetAncestor(h, GA_ROOTOWNER) == o->owner)
        o->w[o->n++] = h;
    return TRUE;
}

static int g_test_nocloak;              /* harness: no cloak, as on Vista / 7 / XP */
void tbar_test_no_cloak(int on) { g_test_nocloak = on; }
void tbar_test_no_statechanged(int on) { g_test_nostate = on; }

static int cloak(HWND h, BOOL on)
{
    if (g_test_nocloak) return 0;
    return g_dwm_attr && SUCCEEDED(g_dwm_attr(h, TB_DWMWA_CLOAK, &on, sizeof on));
}

/* Cloak the main window and every window of ours it owns: 0 without the
 * compositor (or before Windows 8), when nothing is done. */
static int rest_cloak(HWND h, tb_owned *o)
{
    BOOL comp = FALSE;
    int i;
    o->owner = h;
    o->n = 0;
    o->nbox = 0;
    if (!dwm_comp || FAILED(dwm_comp(&comp)) || !comp || !cloak(h, TRUE)) return 0;
    InterlockedExchange(&g_rest_cloaked, 1);        /* no picture meanwhile */
    EnumWindows(collect_owned, (LPARAM)o);
    for (i = 0; i < o->n; i++) cloak(o->w[i], TRUE);
    /* unowned boxes: a minimized one comes back with the main window
     * (cloaked now, restored in rest_show); one already on the screen
     * stays as it is and only goes over the main window there */
    EnumWindows(collect_box, (LPARAM)o);
    for (i = 0; i < o->nbox; i++)
        if (IsIconic(o->box[i])) cloak(o->box[i], TRUE);
    return 1;
}

/* Owned windows and boxes are repainted whole before they are uncloaked,
 * background erased (RC26, owner's Sandbox 2026-11-20 screenshot: after
 * Show Desktop the page's text and controls were drawn over another
 * program's pixels, Explorer's file list, where its gray face belongs).
 * RDW_UPDATENOW alone only flushed what was already pending, and the
 * surface a window gets back from minimized can come with no erase
 * pending; invalidated and erased here, while still cloaked, nothing of
 * it shows.  The main window keeps RDW_UPDATENOW (its picture is the
 * engine's, painted on its own invalidation; no report of it). */
#define TB_REST_REDRAW (RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_UPDATENOW | RDW_ALLCHILDREN)

/* The unowned boxes back over the main window, back one first so they keep
 * their order: restored if still minimized, without activation. */
static void rest_boxes(tb_owned *o)
{
    int i;
    for (i = o->nbox - 1; i >= 0; i--) {
        HWND b = o->box[i];
        int same;
        UINT f = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
        if (!IsWindow(b)) continue;
        same = GetWindowThreadProcessId(b, NULL) == GetCurrentThreadId();
        if (!same) f |= SWP_ASYNCWINDOWPOS;
        if (IsIconic(b)) {
            if (same) ShowWindow(b, SW_SHOWNOACTIVATE);
            else ShowWindowAsync(b, SW_SHOWNOACTIVATE);
        }
        SetWindowPos(b, HWND_TOP, 0, 0, 0, 0, f);
        if (same) RedrawWindow(b, NULL, NULL, TB_REST_REDRAW);
        g_probe.ub_restores++;
    }
}

/* RC53: the restore with no cloak (see main_proc): every unowned box of
 * setup's back over the main window now, front order kept. */
static void plain_restore_boxes(HWND h)
{
    tb_owned o;
    o.owner = h;
    o.n = 0;
    o.nbox = 0;
    EnumWindows(collect_box, (LPARAM)&o);
    if (!o.nbox) return;
    rest_boxes(&o);
    g_probe.ub_plain++;
    TB_LOG("plain restore: %d box(es) back over main %p", o.nbox, (void *)h);
}

/* RC53: a restore with no cloak, once Windows has finished it: the main
 * window painted first, its unowned boxes back over it, then the taskbar
 * look (owner, Vista x64: "the taskbar also fails to disappear when
 * Win+D'ing back the Setup window"): at once, then every TB_REST_TICK while
 * setup takes the front, since the shell may raise it again. */
static void plain_restore(HWND h)
{
    TB_LOG("plain_restore: painting main %p", (void *)h);
    RedrawWindow(h, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW | RDW_ALLCHILDREN);
    TB_LOG("plain_restore: painted");
    g_probe.ub_painted++;
    plain_restore_boxes(h);
    g_rest_tries = 0;
    rest_tray_tick(h);
    SetTimer(h, TB_REST_TIMER, TB_REST_TICK, NULL);
}

/* Restored: this thread's windows repainted, all uncloaked together, then
 * the taskbar looked at (rest_tray_tick). */
/* RC39 (owner, RC38 Sandbox, 2026-11-21: "we want the main dialog(s) to
 * always be auto-focused upon restoring ... pre-focused and blue" when the
 * restore shows them): setup's front-most enabled dialog (bf_find: a box
 * over the page, else the page, else the copy window) is given the front
 * while the restore still has everything cloaked, so its caption is
 * painted navy before the first frame; bf_tick, which used to do it after
 * the uncloak, then finds nothing to do.  Only while setup has the front
 * (the restore was the user's). */
/* RC40 (owner, RC39 Sandbox: "sometimes when restoring via a click on the
 * setup icon there is a brief split second moment where the main dialog is
 * gray before turning blue"): on a taskbar click the shell's activation can
 * come after the restore itself, so rest_front found another program in
 * front, did nothing, and the page was shown gray until RC24's hand-over.
 * Asking for the front without it would flash the taskbar button (RC16),
 * so the restore waits, still cloaked, up to TB_REST_FRONT_MS for the
 * activation, dispatching only sent messages (the activation's own), then
 * gives the page the front. */
#define TB_REST_FRONT_MS 150

static int fg_is_ours(void)
{
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (!fg) return 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId();
}

static void rest_front(HWND h)
{
    HWND io[2], fg;
    if (!fg_is_ours()) {
        DWORD t0 = GetTickCount();
        if (g_own_restore) return;          /* come_forward takes the front after it */
        MSG msg;
        g_probe.rest_waits++;
        while (!fg_is_ours() && GetTickCount() - t0 < TB_REST_FRONT_MS) {
            MsgWaitForMultipleObjects(0, NULL, FALSE, 10, QS_SENDMESSAGE);
            PeekMessageA(&msg, NULL, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
        }
        if (!fg_is_ours()) return;
    }
    fg = GetForegroundWindow();
    io[0] = h;
    io[1] = NULL;
    EnumWindows(bf_find, (LPARAM)io);
    if (!io[1] || io[1] == fg) return;
    SetForegroundWindow(io[1]);
    if (GetForegroundWindow() == io[1]) g_probe.rest_fronts++;
}

static void rest_show(HWND h, tb_owned *o)
{
    int i;
    if (!IsIconic(h)) {
        /* this thread's windows painted now; another thread's are not
         * waited on (a send to a busy thread could hang the restore) */
        RedrawWindow(h, NULL, NULL, RDW_UPDATENOW | RDW_ALLCHILDREN);
        for (i = 0; i < o->n; i++)
            if (IsWindow(o->w[i]) && IsWindowVisible(o->w[i]) &&
                GetWindowThreadProcessId(o->w[i], NULL) == GetCurrentThreadId())
                RedrawWindow(o->w[i], NULL, NULL, TB_REST_REDRAW);
        rest_boxes(o);
        rest_front(h);                          /* RC39: the dialog active before it shows */
        GdiFlush();
    }
    /* With unowned boxes there are separate windows to uncloak (harness
     * `peekflash` U: 1 restore in 3 showed the box a frame before the
     * main window): started right after a composition, so all of them
     * land in the same frame. */
    if (o->nbox) {
        typedef HRESULT (WINAPI *DwmFlush_t)(void);
        static DwmFlush_t flush;
        static int looked;
        if (!looked) {
            HMODULE dwm = GetModuleHandleA("dwmapi.dll");
            looked = 1;
            if (dwm) flush = (DwmFlush_t)(tb_anyfn)GetProcAddress(dwm, "DwmFlush");
        }
        if (flush && w95_frame_wait(50)) Sleep(1);      /* bounded (RC29) */
    }
    for (i = 0; i < o->n; i++)
        if (IsWindow(o->w[i])) cloak(o->w[i], FALSE);
    cloak(h, FALSE);
    for (i = 0; i < o->nbox; i++) {
        if (o->box[i] == g_lead_box) {                  /* its own restore led: done */
            KillTimer(g_lead_box, TB_LEAD_TIMER);
            g_lead_box = NULL;
        }
        if (IsWindow(o->box[i])) cloak(o->box[i], FALSE);
    }
    InterlockedExchange(&g_settle_start, (LONG)GetTickCount());
    InterlockedExchange(&g_settle_on, 1);
    InterlockedExchange(&g_rest_cloaked, 0);
    g_probe.restores++;
    if (!IsIconic(h)) {                     /* the taskbar judged while cloaked */
        int before = g_probe.rest_trays;
        g_rest_tries = 0;
        rest_tray_tick(h);                  /* at once: the shell drops it in ~5 ms */
        if (g_probe.rest_trays == before)   /* not judged yet: look again shortly */
            SetTimer(h, TB_REST_TIMER, TB_REST_TICK, NULL);
    }
}

static LRESULT restore_whole(WNDPROC prev, HWND h, UINT m, WPARAM w, LPARAM l)
{
    tb_owned o;
    LRESULT r;
    if (g_open_on || !rest_cloak(h, &o)) return CallWindowProcA(prev, h, m, w, l);
    g_in_restore = 1;
    r = CallWindowProcA(prev, h, m, w, l);
    g_in_restore = 0;
    rest_show(h, &o);
    return r;
}

/* Restored without SC_RESTORE (owner's Sandbox 2026-11-19: after Win+D the
 * black split second still came now and then, never after the caption's
 * _ and the taskbar button).  Scratch probe (windlog.c, real Win+D on the
 * host): Show Desktop sends no WM_SYSCOMMAND; the background gets
 * WM_QUERYOPEN while iconic, then the restore (WM_WINDOWPOSCHANGING /
 * CHANGED with STATECHANGED, WM_SIZE), then the page is shown again, and
 * the paints come last.  So the windows are cloaked at WM_QUERYOPEN
 * (when the engine allows the restore), and once the restore is done and
 * the owned windows shown (a message posted from WM_WINDOWPOSCHANGED) they
 * are repainted and uncloaked, as restore_whole does; the taskbar is
 * looked at the same way.  A restore that never comes uncloaks after a
 * second (TB_OPEN_TIMER). */
#define TB_OPEN_TIMER 0x1E55
#define TB_OPEN_MS    1000
static tb_owned g_open_o;

static int open_begin(HWND h)
{
    if (g_in_restore || g_open_on || !rest_cloak(h, &g_open_o)) return 0;
    g_open_on = 1;
    SetTimer(h, TB_OPEN_TIMER, TB_OPEN_MS, NULL);
    g_probe.opens++;
    return 1;
}

static void open_end(HWND h)
{
    if (!g_open_on) return;
    g_open_on = 0;
    KillTimer(h, TB_OPEN_TIMER);
    rest_show(h, &g_open_o);
}

static void hook_main(HWND h)
{
    HMODULE u32 = GetModuleHandleA("user32.dll");
    ChangeWindowMessageFilterEx_t allow = u32 ? (ChangeWindowMessageFilterEx_t)(tb_anyfn)
        GetProcAddress(u32, "ChangeWindowMessageFilterEx") : NULL;
    static HMODULE dwm;
    static DwmSetWindowAttribute_t attr;
    BOOL on = TRUE;

    if (!g_tbc_msg) g_tbc_msg = RegisterWindowMessageA("TaskbarButtonCreated");
    if (!g_open_msg) g_open_msg = RegisterWindowMessageA("IS3TbRestoreShown");
    if (!g_lead_msg) g_lead_msg = RegisterWindowMessageA("IS3TbBoxRestored");
    if (!g_plain_msg) g_plain_msg = RegisterWindowMessageA("IS3TbPlainRestore");
    if (!sub_prev(h)) {
        WNDPROC prev = (WNDPROC)GetWindowLongPtrA(h, GWLP_WNDPROC);
        int i;
        for (i = 0; i < TB_MAXSUB && prev && prev != main_proc; i++) {
            if (g_sub[i].h && IsWindow(g_sub[i].h)) continue;
            g_sub[i].prev = prev;
            g_sub[i].h = h;
            SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)main_proc);
            break;
        }
    }
    /* The engine runs elevated: without these, UIPI drops the taskbar's
     * requests for the thumbnail and peek pictures as well as the clicks,
     * and Windows shows its own preview (owner, Sandbox, 2026-11-17: no
     * buttons, no composed thumbnail; the harness ran unelevated). */
    if (allow) {
        allow(h, WM_COMMAND, 1 /* MSGFLT_ALLOW */, NULL);
        allow(h, TB_WM_DWMSENDICONICTHUMBNAIL, 1, NULL);
        allow(h, TB_WM_DWMSENDICONICLIVEPREVIEWBITMAP, 1, NULL);
        if (g_tbc_msg) allow(h, g_tbc_msg, 1, NULL);
    }
    if (!dwm && (dwm = sys_lib("dwmapi.dll")) != NULL) {
        attr = (DwmSetWindowAttribute_t)(tb_anyfn)GetProcAddress(dwm, "DwmSetWindowAttribute");
        dwm_thumb = (DwmSetIconicThumbnail_t)(tb_anyfn)GetProcAddress(dwm, "DwmSetIconicThumbnail");
        dwm_peek = (DwmSetIconicLivePreviewBitmap_t)(tb_anyfn)
            GetProcAddress(dwm, "DwmSetIconicLivePreviewBitmap");
        dwm_inval = (DwmInvalidateIconicBitmaps_t)(tb_anyfn)
            GetProcAddress(dwm, "DwmInvalidateIconicBitmaps");
        dwm_comp = (DwmIsCompositionEnabled_t)(tb_anyfn)
            GetProcAddress(dwm, "DwmIsCompositionEnabled");
    }
    if (attr) g_dwm_attr = attr;                      /* restore_whole's cloak */
    if (attr && dwm_thumb && dwm_inval &&
        SUCCEEDED(attr(h, 7 /* DWMWA_FORCE_ICONIC_REPRESENTATION */, &on, sizeof on)) &&
        SUCCEEDED(attr(h, 10 /* DWMWA_HAS_ICONIC_BITMAP */, &on, sizeof on)))
        g_probe.iconic = 1;
}

/* The About item in the window menu: its id (0: none) and text. */
static UINT about_item(HWND h, char *text, int cap)
{
    HMENU sm = GetSystemMenu(h, FALSE);
    int n;
    if (!sm) return 0;
    n = GetMenuStringA(sm, TB_ABOUT_ID, text, cap, MF_BYCOMMAND);
    return n > 0 ? TB_ABOUT_ID : 0;
}

static HICON our_icon(int id, LPCSTR fallback)
{
    HICON i = NULL;
    if (g_icon_mod && FindResourceA(g_icon_mod, MAKEINTRESOURCEA(id), (LPCSTR)RT_GROUP_ICON))
        i = (HICON)LoadImageA(g_icon_mod, MAKEINTRESOURCEA(id), IMAGE_ICON,
                              GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                              LR_SHARED);
    return i ? i : LoadIconA(NULL, fallback);
}

static void tip_of(const char *text, WCHAR *out)
{
    char tip[128];
    int i, j;
    for (i = j = 0; text[i] && j < (int)sizeof tip - 1; i++) {   /* "&About ..." -> "About" */
        if (text[i] == '&') continue;
        if (text[i] == '\t') break;
        tip[j++] = text[i];
    }
    while (j > 0 && (tip[j - 1] == '.' || tip[j - 1] == ' ')) j--;
    tip[j] = '\0';
    if (!MultiByteToWideChar(CP_ACP, 0, tip, -1, out, 260)) out[0] = 0;
}

/* Both buttons at once (a thumbnail toolbar takes its buttons once):
 * About (hidden when the window menu has no About item) and Cancel
 * (grayed until there is something to cancel).  Only once the taskbar
 * button exists: ThumbBarAddButtons answers S_OK before that too and the
 * buttons are lost (measured 2026-11-17, Windows 11: S_OK 47 ms after
 * ShowWindow, TaskbarButtonCreated at 63 ms; the Sandbox run showed no
 * buttons).  So they go on at TaskbarButtonCreated (also after an
 * Explorer restart), or a second after the window was found, for a
 * message that came before main_proc was in place. */
static void add_buttons(tb_list *t, HWND h)
{
    char text[128];
    tb_thumbbutton b[2];
    UINT id;

    if (g_button_tries > 40) return;
    g_button_tries++;
    id = about_item(h, text, sizeof text);
    memset(b, 0, sizeof b);
    b[0].dwMask = TB_THB_ICON | TB_THB_TOOLTIP | TB_THB_FLAGS;
    b[0].iId = TB_BUTTON_ID;
    b[0].hIcon = our_icon(W95_ICO_INFORMATION, (LPCSTR)IDI_INFORMATION);
    if (id) tip_of(text, b[0].szTip);
    b[0].dwFlags = TB_THBF_DISMISSONCLICK |
                   (!id ? TB_THBF_HIDDEN : about_blocked() ? TB_THBF_DISABLED : 0);
    b[1].dwMask = TB_THB_ICON | TB_THB_TOOLTIP | TB_THB_FLAGS;
    b[1].iId = TB_CANCEL_ID;
    b[1].hIcon = our_icon(W95_ICO_CANCEL, (LPCSTR)IDI_HAND);
    tip_of("Cancel", b[1].szTip);
    b[1].dwFlags = TB_THBF_DISMISSONCLICK | TB_THBF_DISABLED;
    g_probe.about_flags = b[0].dwFlags;
    g_probe.cancel_flags = b[1].dwFlags;
    if (FAILED(t->v->ThumbBarAddButtons(t, h, 2, b))) return;     /* tried again later */
    g_about_id = id;
    g_buttons = 1;
    g_cancel_on = 0;
    g_about_on = id && !(b[0].dwFlags & TB_THBF_DISABLED);
    g_probe.button = id ? 1 : 0;
    g_probe.about_on = g_about_on;
}

/* About: grayed while its box is up (a second click would only bring the
 * same modal box forward, and the button looked live under it). */
static void update_about(tb_list *t, HWND h)
{
    char text[128];
    tb_thumbbutton b;
    int on;
    if (!g_buttons || !g_about_id) return;
    on = !held(&g_hold_both) && !held(&g_hold_about) && !about_blocked();
    g_probe.about_on = on;
    if (on == g_about_on) return;
    memset(&b, 0, sizeof b);
    b.dwMask = TB_THB_ICON | TB_THB_TOOLTIP | TB_THB_FLAGS;
    b.iId = TB_BUTTON_ID;
    b.hIcon = our_icon(W95_ICO_INFORMATION, (LPCSTR)IDI_INFORMATION);
    if (about_item(h, text, sizeof text)) tip_of(text, b.szTip);
    b.dwFlags = TB_THBF_DISMISSONCLICK | (on ? 0 : TB_THBF_DISABLED);
    g_probe.about_flags = b.dwFlags;
    if (SUCCEEDED(t->v->ThumbBarUpdateButtons(t, h, 1, &b))) g_about_on = on;
}

static void update_cancel(tb_list *t, HWND h)
{
    char text[64];
    tb_thumbbutton b;
    int on = !held(&g_hold_both) && cancel_target(text, sizeof text, NULL) != NULL;
    g_probe.cancel_on = on;
    if (!g_buttons || on == g_cancel_on) return;
    memset(&b, 0, sizeof b);
    b.dwMask = TB_THB_ICON | TB_THB_FLAGS | (on ? TB_THB_TOOLTIP : 0);
    b.iId = TB_CANCEL_ID;
    b.hIcon = our_icon(W95_ICO_CANCEL, (LPCSTR)IDI_HAND);
    if (on) tip_of(text, b.szTip);
    b.dwFlags = TB_THBF_DISMISSONCLICK | (on ? 0 : TB_THBF_DISABLED);
    g_probe.cancel_flags = b.dwFlags;
    if (SUCCEEDED(t->v->ThumbBarUpdateButtons(t, h, 1, &b))) g_cancel_on = on;
}

/* The thumbnail handed to DWM before anyone asks (owner's Sandbox
 * 2026-11-17: Alt+Tab's tile still blank with the quick answer).  Host
 * probe (scratch atprobe.c, 2026-11-17): Windows 11's Alt+Tab asks once
 * as it opens and keeps a blank tile when the answer comes 60 ms or more
 * after the request (15 ms shown; the window's own thread answers, so a
 * slow capture in the Sandbox or an engine thread busy copying loses the
 * race); a bitmap already set is shown at once, and then neither Alt+Tab
 * nor the taskbar asks at all.  A later set replaces it, from any thread.
 * DWM refuses (E_INVALIDARG) a bitmap wider or taller than its thumbnail
 * size, the same for the taskbar and Alt+Tab (200 x 81 at 100 % here),
 * each side on its own: learned from DWM's own requests (main_proc), or
 * found by trying one-pixel strips before the first (a side over 1024,
 * no real limit, is not used: nothing is pushed then). */

static int cap_ok(HWND h, int w, int hh)
{
    HDC sdc = GetDC(NULL);
    HBITMAP b = dib(sdc, w, hh, NULL);
    HRESULT hr = E_FAIL;
    ReleaseDC(NULL, sdc);
    if (b) {
        hr = dwm_thumb(h, b, 0);
        DeleteObject(b);
    }
    return SUCCEEDED(hr);
}

static int cap_side(HWND h, int width)
{
    int lo = 0, hi = 4096;                              /* lo fits, hi does not */
    if (!cap_ok(h, 1, 1)) return 0;
    lo = 1;
    while (hi - lo > 1) {
        int mid = lo + (hi - lo) / 2;
        if (width ? cap_ok(h, mid, 1) : cap_ok(h, 1, mid)) lo = mid;
        else hi = mid;
    }
    return lo;
}

static int push_thumb(HWND h)
{
    HBITMAP b;
    HRESULT hr;
    BOOL on = FALSE;
    int w, hh;
    if (!dwm_thumb || !IsWindowVisible(h) || !dwm_comp || FAILED(dwm_comp(&on)) || !on)
        return 0;
    if (!g_cap_w || !g_cap_h) {
        int cw = cap_side(h, 1), ch = cw ? cap_side(h, 0) : 0;
        if (!cw || !ch || cw > 1024 || ch > 1024) return 0;
        if (!g_cap_w || !g_cap_h) {                      /* a request may have come meanwhile */
            InterlockedExchange(&g_cap_w, cw);
            InterlockedExchange(&g_cap_h, ch);
        }
    }
    w = (int)g_cap_w;
    hh = (int)g_cap_h;
    g_probe.cap_w = w;
    g_probe.cap_h = hh;
    b = thumb_bitmap(w, hh, 1);
    if (!b) return 0;
    hr = dwm_thumb(h, b, 0);
    DeleteObject(b);
    if (FAILED(hr)) {                                   /* its size changed (DPI): find it anew */
        InterlockedExchange(&g_cap_w, 0);
        InterlockedExchange(&g_cap_h, 0);
        return 0;
    }
    g_probe.pushes++;
    return 1;
}

/* A fresh thumbnail when what is in front changed, the gauge moved, or
 * every second while setup runs, handed to DWM before it asks
 * (push_thumb); the peek is asked for again while it is up. */
static void thumb_refresh(HWND h, int value)
{
    unsigned sig = (unsigned)(ULONG_PTR)foremost_shown() * 31u + (unsigned)value;
    /* While the peek is up (asked for in the last 1.5 s) the pictures are
     * asked for again every tick (250 ms), so it follows setup nearly
     * live (owner, Sandbox 2026-11-17: "redraw in real time"). */
    int peeking = g_peek_tick && GetTickCount() - g_peek_tick < 1500;
    if (!dwm_inval || !g_probe.iconic) return;
    if (peeking || sig != g_thumb_sig || ++g_thumb_ticks >= 4) {
        /* What is in front changed: the composition renewed before DWM
         * asks, as the answer must not compose (thumb_bitmap_nl). */
        if (sig != g_thumb_sig && IsWindowVisible(h) && !IsIconic(h)) {
            BOOL on = FALSE;
            if (dwm_comp && SUCCEEDED(dwm_comp(&on)) && on && compose_at(0)) {
                g_probe.kept++;
                g_keep_ticks = 0;
            }
        }
        g_thumb_sig = sig;
        g_thumb_ticks = 0;
        /* The peek is only renewed by asking again; the thumbnail is handed
         * over at once after it (host probe 2026-11-17: invalidate, then
         * set, is shown).  Otherwise no asking at all: see push_thumb. */
        if (peeking) {
            dwm_inval(h);
            g_probe.invals++;
        }
        if (!push_thumb(h) && !peeking) {
            dwm_inval(h);
            g_probe.invals++;
        }
    }
}

static void show(tb_list *t, HWND h, int state, int value)
{
    if (state == g_last_state && (state == TBPF_NOPROGRESS || value == g_last_value)) return;
    if (state != TBPF_NOPROGRESS) t->v->SetProgressValue(t, h, (ULONGLONG)value, 100);
    t->v->SetProgressState(t, h, state);
    g_last_state = state;
    g_last_value = value;
    g_probe.state = state;
    g_probe.value = value;
    g_probe.sets++;
}

/* ---- the shutdown block while files are copied or removed -------------
 * Owner 2026-11-21, decision 4e (ii): while setup copies files (its gauge
 * is up) or the uninstaller removes them (its bar is shown), a restart or
 * shut down is asked to wait, with a reason Windows prints on its "these
 * apps are preventing restart" page under the window's title; "Restart
 * anyway" still restarts.  Otherwise the engine / UNINST.EXE answers as
 * before (the original's TRUE).  Probe (FINDINGS "a restart's ... page and
 * a shutdown reason"): Windows closes at once a program that answers TRUE,
 * before the page and whatever a later one answers, so a reason is seen
 * only with FALSE.  Not knowing whether Windows ends a program at its
 * first TRUE window, every top-level window of this process answers FALSE
 * while the block is on, each with the reason.  ShutdownBlockReasonCreate
 * (user32, Vista on) takes only a wide string -- the project's fourth
 * wide-string exception -- and must be called on the window's own thread,
 * so the watcher posts TB_SD_MSG and sd_proc does it there.  Not on XP
 * (no reason API, and a FALSE there just cancels the restart unseen).
 * The script's own restart (ExitWindowsEx, x86redir.c) lifts the block for
 * good first (tbar_sd_lift), so setup never blocks itself. */
typedef BOOL (WINAPI *SBRCreate_t)(HWND, LPCWSTR);
typedef BOOL (WINAPI *SBRDestroy_t)(HWND);
#define TB_SD_MSG  (WM_APP + 0x1E6)     /* to a window: wParam 1 block, 0 not; lParam 1 = UNINST.EXE */
#define TB_SD_PAUSE (WM_APP + 0x1E7)    /* RC52v: hold the copy until Windows reports the user's choice */
#define SD_PAUSE_MAX (30u * 60u * 1000u) /* ... at most this long (a page Windows never closed) */
#define TB_SD_ON   "IS3TbSdOn"           /* window property: blocking now */
#define TB_SD_MAX  32
static SBRCreate_t   g_sd_create;
static SBRDestroy_t  g_sd_destroy;
static int           g_sd_looked;
static volatile LONG g_sd_lifted;        /* setup's own restart asked: never block again */
static int           g_sd_on = -1;       /* the watcher's last decision */
static int           g_sd_uninst;        /* ... for the uninstaller (RC52q) */
static HWND          g_sd_wins[TB_SD_MAX];   /* the windows sd_proc is on */
static WNDPROC       g_sd_prev[TB_SD_MAX];   /* ... and the procedures it replaced */
static int           g_sd_n;
/* RC52z7: a shut down waiting on our "not now" (Windows' page up): set at
 * each "not now", cleared by Windows' WM_ENDSESSION (the user's choice) */
static volatile LONG g_sd_waiting;
static HWND          g_un_holder;            /* RC52z5: the uninstaller's holder window (below) */

/* RC52z9 (owner's Vista DIAG log, 2026-11-25: Cancel on Windows' page,
 * then setup "Not Responding" for good).  Vista sends no WM_ENDSESSION
 * FALSE to the program that said "not now" (8.1 does), so neither the
 * copy's hold (sd_pause) nor g_sd_waiting heard of the Cancel.  Vista's
 * page is a window of class BlockedShutdownResolver on the user's desktop
 * (the log: it took the front right after our "not now"): once seen while
 * a shut down waits on us and then gone for SD_PAGE_GRACE (room for a
 * "Shut down now" whose WM_ENDSESSION TRUE comes after the page closes),
 * the wait counts as cancelled.  Polled on the watcher thread (each tick,
 * both setup and the uninstaller); FindWindowA sends nothing. */
#define SD_PAGE_CLASS "BlockedShutdownResolver"
#define SD_PAGE_GRACE 1500u
static volatile LONG g_sd_page_cancel;       /* set here, taken by sd_pause */
static int           g_sd_page_seen;
static DWORD         g_sd_page_gone_at;      /* 0: not gone (yet) */

static void sd_page_watch(void)
{
    if (!g_sd_waiting) { g_sd_page_seen = 0; g_sd_page_gone_at = 0; return; }
    if (FindWindowA(SD_PAGE_CLASS, NULL)) {
        g_sd_page_seen = 1;
        g_sd_page_gone_at = 0;
        return;
    }
    if (!g_sd_page_seen) return;
    if (!g_sd_page_gone_at) { g_sd_page_gone_at = GetTickCount() | 1; return; }
    if (GetTickCount() - g_sd_page_gone_at < SD_PAGE_GRACE) return;
    TB_LOG("SD  Windows' page gone without WM_ENDSESSION: taken as Cancel");
    g_probe.sd_page_cancels++;
    g_sd_page_seen = 0;
    g_sd_page_gone_at = 0;
    InterlockedExchange(&g_sd_waiting, 0);
    InterlockedExchange(&g_sd_page_cancel, 1);
}

static const WCHAR g_sd_setup_text[] =
    /* RC52y (owner): the block runs to the engine's end now, after the copy
     * too, so not "Setup is copying files." (the owner's first draft).
     * 11b (owner, 2026-11-26): the final words, install and uninstall. */
    L"Installation in progress...";
static const WCHAR g_sd_uninst_text[] =
    L"Uninstallation in progress...";

static int sd_api(void)
{
    if (g_test_no_sd_api) return 0;
    if (!g_sd_looked) {
        HMODULE u = GetModuleHandleA("user32.dll");
        g_sd_create = u ? (SBRCreate_t)(tb_anyfn)GetProcAddress(u, "ShutdownBlockReasonCreate") : NULL;
        g_sd_destroy = u ? (SBRDestroy_t)(tb_anyfn)GetProcAddress(u, "ShutdownBlockReasonDestroy") : NULL;
        g_sd_looked = 1;
    }
    return g_sd_create && g_sd_destroy;
}

/* RC52l (owner's 8.1 x64 DIAG log, 2026-11-24: a shut down during the
 * copy went through at once, from the Start screen too): Windows asked
 * the process first through Windows' own input-method window (class
 * "MSCTFIME UI", one per GUI thread, like "IME"), which answered TRUE,
 * and 8.1 ended setup there, before asking any window that would have
 * said "not now".  So these windows answer FALSE too while the block is
 * on, without a reason of their own (Windows prints the program's
 * visible windows' reasons). */
static int sd_ime(HWND h)
{
    char cls[32];
    return GetClassNameA(h, cls, sizeof cls) && (!lstrcmpA(cls, "IME") || !lstrcmpA(cls, "MSCTFIME UI"));
}

/* RC52o (owner's 8.1 run on RC52n, 2026-11-24: the page listed setup three
 * times, "Installing ...", the script path and "DlgcacWinName", each with
 * the sentence): Windows lists every window that carries a reason, hidden
 * ones too, and none of those without (the input-method windows above,
 * also answering FALSE, were not listed).  So the reason goes on one
 * window only, the engine's background (the uninstaller's dialog); every
 * other window of the process says "not now" silently. */
#define SD_LP_UNINST 1                  /* TB_SD_MSG lParam: the uninstaller's sentence */
#define SD_LP_SILENT 2                  /* ... no reason on this window */
#define SD_PROP_REASON ((HANDLE)1)      /* TB_SD_ON values */
#define SD_PROP_SILENT ((HANDLE)2)

/* on the window's own thread; lp: SD_LP_* */
static void sd_apply(HWND h, int on, int lp)
{
    int uninst = (lp & SD_LP_UNINST) != 0;
    if (on && !g_sd_lifted && sd_api()) {
        /* RC52z3: the reason follows the watcher's choice (sd_front: the
         * window Windows will ask): a silent window chosen takes it, the
         * window that had it goes silent (each on its own thread) */
        if (GetPropA(h, TB_SD_ON) == SD_PROP_SILENT && !(lp & SD_LP_SILENT) && !sd_ime(h)) {
            if (g_sd_create(h, uninst ? g_sd_uninst_text : g_sd_setup_text)) {
                SetPropA(h, TB_SD_ON, SD_PROP_REASON);
                g_probe.sd_moves++;
                TB_LOG("SD  reason now on %p (%s)", (void *)h, tb_cls(h));
            } else {
                TB_LOG("SD  reason on %p (%s) refused (error %lu)", (void *)h, tb_cls(h),
                       (unsigned long)GetLastError());
            }
            return;
        }
        if (GetPropA(h, TB_SD_ON) == SD_PROP_REASON && (lp & SD_LP_SILENT)) {
            if (g_sd_destroy) g_sd_destroy(h);
            SetPropA(h, TB_SD_ON, SD_PROP_SILENT);
            TB_LOG("SD  reason off %p (%s), silent", (void *)h, tb_cls(h));
            return;
        }
        if (!GetPropA(h, TB_SD_ON) && ((lp & SD_LP_SILENT) || sd_ime(h))) {
            SetPropA(h, TB_SD_ON, SD_PROP_SILENT);      /* "not now", no reason */
            g_probe.sd_imes++;
            TB_LOG("SD  silent on %p (%s)", (void *)h, tb_cls(h));
        } else if (!GetPropA(h, TB_SD_ON)) {
            BOOL ok = g_sd_create(h, uninst ? g_sd_uninst_text : g_sd_setup_text);
            TB_LOG("SD  reason on %p (%s): %d (error %lu)", (void *)h, tb_cls(h), ok ? 1 : 0,
                   ok ? 0UL : (unsigned long)GetLastError());
            if (ok) {
                SetPropA(h, TB_SD_ON, SD_PROP_REASON);
                g_probe.sd_ons++;
            }
        }
    } else if (GetPropA(h, TB_SD_ON)) {
        HANDLE was = RemovePropA(h, TB_SD_ON);
        TB_LOG("SD  off %p (%s)", (void *)h, tb_cls(h));
        if (was != SD_PROP_REASON) return;              /* no reason was set */
        if (g_sd_destroy) g_sd_destroy(h);
        g_probe.sd_offs++;
    }
}

static int sd_blocking(HWND h)
{
    return GetPropA(h, TB_SD_ON) && !g_sd_lifted;
}

/* the script's own restart lifted everything (main_proc, defined above) */
static int g_sd_lifted_peek(void)
{
    return g_sd_lifted != 0;
}

static int sd_slot(HWND h)
{
    int i;
    for (i = 0; i < g_sd_n; i++) if (g_sd_wins[i] == h) return i;
    return -1;
}

/* RC52v (owner 2026-11-24: "pause the copy when the shutdown list
 * appears"; the copy had run on to its end, and setup into its after-copy
 * steps, while Windows' page waited, so "Shut down anyway" then cut those
 * steps with no clean-up).  Setup's "not now" (sd_proc) posts TB_SD_PAUSE;
 * when the engine's loop next takes its messages, the copy is held here,
 * before its next file or step, until Windows sends WM_ENDSESSION with the
 * user's choice (FALSE: Cancel, the copy goes on; TRUE: shut down, the copy
 * still marked as running, so the clean-up runs, x86redir.c).  Only sent
 * messages are handled meanwhile: Windows' own and WM_ENDSESSION reach
 * their windows, while nothing posted (the engine's script steps, timers,
 * input) is taken.  Setup's copy only, not the uninstaller's removal.
 * RC52z10 (owner's Vista SD1b: "(Not Responding)" before the copy went on;
 * SD7: "Shut down now" left the partly installed folder): the peek was
 * limited to sent messages (PM_QS_SENDMESSAGE), and such a peek does not
 * count as reading the queue, so after 5 s Windows took setup for hung
 * (host probe: IsHungAppWindow 1 at 6 s) and ends a hung program at "Shut
 * down now" without WM_ENDSESSION, so no clean-up.  A plain PM_NOREMOVE
 * peek counts (0 throughout), still handles sent messages, and removes
 * nothing: the posted ones keep waiting (sdblock P7). */
static volatile LONG g_sd_pause_armed;  /* a pause posted, not yet held */
static volatile LONG g_sd_end;          /* 0 none yet, 1 WM_ENDSESSION FALSE, 2 TRUE */
static volatile LONG g_sd_pausing;      /* the hold is on: Windows asking again arms no second one */

static void sd_pause(HWND h)
{
    DWORD t0 = GetTickCount();
    MSG msg;
    (void)h;
    if (!InterlockedExchange(&g_sd_pause_armed, 0)) return;
    InterlockedExchange(&g_sd_pausing, 1);
    g_probe.sd_pauses++;
    TB_LOG("SD  copy paused for Windows' page");
    InterlockedExchange(&g_sd_page_cancel, 0);
    while (!g_sd_end && !g_sd_lifted && !g_sd_page_cancel && GetTickCount() - t0 < SD_PAUSE_MAX) {
        MsgWaitForMultipleObjects(0, NULL, FALSE, 100, QS_SENDMESSAGE);
        PeekMessageA(&msg, NULL, 0, 0, PM_NOREMOVE);
    }
    TB_LOG("SD  copy resumed (end %ld, page gone %ld, %lu ms)", (long)g_sd_end, (long)g_sd_page_cancel,
           (unsigned long)(GetTickCount() - t0));
    InterlockedExchange(&g_sd_end, 0);
    InterlockedExchange(&g_sd_page_cancel, 0);
    InterlockedExchange(&g_sd_pausing, 0);
}

static LRESULT CALLBACK sd_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    int s = sd_slot(h);
    WNDPROC prev = s >= 0 ? g_sd_prev[s] : NULL;
    if (m == TB_SD_MSG) {
        sd_apply(h, (int)w, (int)l);
        return 0;
    }
    if (m == WM_QUERYENDSESSION || m == WM_ENDSESSION)
        TB_LOG("SD  sd_proc %p (%s) 0x%04X w %08lX l %08lX prop %d lifted %ld", (void *)h, tb_cls(h), m,
               (unsigned long)w, (unsigned long)l, GetPropA(h, TB_SD_ON) ? 1 : 0, (long)g_sd_lifted);
    if (m == TB_SD_PAUSE) {
        sd_pause(h);
        return 0;
    }
    if (m == WM_ENDSESSION) InterlockedExchange(&g_sd_waiting, 0);    /* RC52z7 */
    if (m == WM_ENDSESSION && GetPropA(h, TB_SD_ON)) {
        InterlockedExchange(&g_sd_end, w ? 2 : 1);  /* RC52v: the user's choice */
        /* RC52z4 (owner's 8.1 U1 / SD3: after Cancel the uninstaller was
         * gone): the program never saw the question (answered here), so it
         * does not see Cancel's WM_ENDSESSION FALSE either: a program that
         * quits on any WM_ENDSESSION stays.  TRUE still goes through. */
        if (!w && !g_sd_lifted) return 0;
    }
    if (m == WM_QUERYENDSESSION && GetPropA(h, TB_SD_ON) && !g_sd_lifted) {
        g_probe.sd_blocks++;
        /* RC52v: the copy waits for the user's choice (setup, not the
         * uninstaller); one pause per question */
        if (!g_sd_uninst && !g_sd_pausing && !InterlockedExchange(&g_sd_pause_armed, 1)) {
            InterlockedExchange(&g_sd_end, 0);
            PostMessageA(h, TB_SD_PAUSE, 0, 0);
        }
        InterlockedExchange(&g_sd_waiting, 1);      /* RC52z7 */
        return FALSE;                               /* "not now": Windows lists us with the reason */
    }
    /* RC52m (owner's 8.1 DIAG log on RC52l, 2026-11-24: the block on in
     * all five windows, yet setup ended): Windows asks a window with
     * WM_CLIENTSHUTDOWN (0x003B), and only DefWindowProc turns that into
     * the WM_QUERYENDSESSION above (to the window itself; 3, "do not shut
     * down", when it says FALSE: host probe).  The engine's main window
     * got 0x003B and never the question: its own procedure does not hand
     * the message on.  While blocking, DefWindowProc gets it here. */
    if (m == 0x003B /* WM_CLIENTSHUTDOWN */ && GetPropA(h, TB_SD_ON) && !g_sd_lifted) {
        LRESULT r = DefWindowProcA(h, m, w, l);
        TB_LOG("SD  client shutdown %p (%s) w %08lX -> %ld", (void *)h, tb_cls(h), (unsigned long)w, (long)r);
        g_probe.sd_clients++;
        return r;
    }
    if (m == WM_NCDESTROY) {
        sd_apply(h, 0, 0);
        if (prev && (WNDPROC)GetWindowLongPtrA(h, GWLP_WNDPROC) == sd_proc)
            SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)prev);
        if (s >= 0) g_sd_wins[s] = NULL;               /* prev stays for this call */
    }
    return prev ? CallWindowProcA(prev, h, m, w, l) : DefWindowProcA(h, m, w, l);
}

static void sd_hook(HWND h)
{
    WNDPROC prev;
    int i;
    if (sd_slot(h) >= 0) return;                    /* already ours */
    prev = (WNDPROC)GetWindowLongPtrA(h, GWLP_WNDPROC);
    if (!prev || prev == sd_proc) return;
    for (i = 0; i < g_sd_n && g_sd_wins[i] && IsWindow(g_sd_wins[i]); i++) ;
    if (i == TB_SD_MAX) return;
    g_sd_prev[i] = prev;                            /* before the window can call sd_proc */
    g_sd_wins[i] = h;
    if (i == g_sd_n) g_sd_n++;
    SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)sd_proc);
}

typedef struct { int on, uninst; HWND main; } sd_ctx;

static BOOL CALLBACK sd_each(HWND h, LPARAM lp)
{
    sd_ctx *c = (sd_ctx *)lp;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || (GetWindowLongA(h, GWL_STYLE) & WS_CHILD) || h == g_un_holder)
        return TRUE;                                /* RC52z5: the holder answers for itself */
    /* Windows' own input-method windows too (RC52l, sd_ime) */
    if (c->on) sd_hook(h);
    if (sd_slot(h) >= 0) {
        /* RC52z4 (owner's 8.1 SD11 on RC52z3: the box with the sentence,
         * the background listed bare beside it): Windows lists every
         * visible unowned window of a program that holds a shut down, and
         * hidden ones only with a reason (RC52n).  So every visible unowned
         * window of the main window's thread carries the sentence; owned
         * and hidden windows say "not now" silently. */
        int reason = h == c->main ||
                     (c->main && IsWindowVisible(h) && !GetWindow(h, GW_OWNER) && !sd_ime(h) &&
                      GetWindowThreadProcessId(h, NULL) == GetWindowThreadProcessId(c->main, NULL));
        if (c->on != g_sd_on)
            TB_LOG("SD  post %d to %p (%s) proc %s", c->on, (void *)h, tb_cls(h),
                   (WNDPROC)GetWindowLongPtrA(h, GWLP_WNDPROC) == sd_proc ? "ours" : "OTHER");
        PostMessageA(h, TB_SD_MSG, (WPARAM)c->on,
                     (LPARAM)((c->uninst ? SD_LP_UNINST : 0) | (reason ? 0 : SD_LP_SILENT)));
    }
    return TRUE;
}

/* The watcher's decision, each tick: every top-level window of this
 * process blocks while on (windows that came up since are hooked too);
 * only main carries the sentence (RC52o). */
static void sd_update(int on, int uninst, HWND main)
{
    sd_ctx c;
    if (g_sd_lifted || !sd_api()) on = 0;
    if (on != g_sd_on)
        TB_LOG("SD  update %d -> %d (uninst %d, lifted %ld, api %d)", g_sd_on, on, uninst, (long)g_sd_lifted,
               sd_api());
    if (!on && g_sd_on != 1) { g_sd_on = 0; return; }
    c.on = on;
    c.uninst = uninst;
    c.main = main;
    EnumWindows(sd_each, (LPARAM)&c);
    g_sd_on = on;
    g_sd_uninst = uninst;
    g_probe.sd_state = on;
}

/* RC52q: setup's copy is blocking a shut down right now (not the
 * uninstaller's removal, not after the script's own restart). */
int tbar_sd_copying(void)
{
    return g_sd_on == 1 && !g_sd_uninst && !g_sd_lifted;
}

/* RC52x: the script's own restart is under way (nothing is cut off) */
int tbar_sd_lifted(void)
{
    return g_sd_lifted != 0;
}

/* x86redir.c's ExitWindowsEx hook (the script's own restart): no block
 * from here on, on this thread's windows at once, the others posted. */
void tbar_sd_lift(void)
{
    int i;
    InterlockedExchange(&g_sd_lifted, 1);
    for (i = 0; i < g_sd_n; i++) {
        HWND h = g_sd_wins[i];
        if (!h || !IsWindow(h) || !GetPropA(h, TB_SD_ON)) continue;
        if (GetWindowThreadProcessId(h, NULL) == GetCurrentThreadId()) sd_apply(h, 0, 0);
        else PostMessageA(h, TB_SD_MSG, 0, 0);
    }
    g_probe.sd_lifts++;
}

/* RC52z3 (owner's 8.1 DIAG log on RC52z2, SD11: Windows sent
 * WM_CLIENTSHUTDOWN to Rugrats' box, an unowned dialog over the
 * background, and listed it bare; RC52z's move at that moment did not
 * show): Windows asks the thread's top unowned window, so the reason goes
 * there before Windows asks: the top-most visible unowned window of the
 * engine's thread (the background, or an unowned box over it such as
 * Exit Setup or the script's own message boxes). */
typedef struct { HWND w; DWORD tid; } front_ctx;

static BOOL CALLBACK sd_front_each(HWND h, LPARAM lp)
{
    front_ctx *c = (front_ctx *)lp;
    if (GetWindowThreadProcessId(h, NULL) != c->tid || !IsWindowVisible(h) ||
        (GetWindowLongA(h, GWL_STYLE) & WS_CHILD) || GetWindow(h, GW_OWNER) || sd_ime(h))
        return TRUE;
    c->w = h;
    return FALSE;
}

static HWND sd_front(HWND main)
{
    front_ctx c;
    if (!main) return NULL;
    c.w = NULL;
    c.tid = GetWindowThreadProcessId(main, NULL);
    EnumWindows(sd_front_each, (LPARAM)&c);         /* top of the z-order first */
    return c.w ? c.w : main;
}

static void tick(void)
{
    find_ctx c;
    tb_list *t;
    HWND gauge = NULL;
    int state, value = 0;
    LONG box = g_box;

    sd_page_watch();                    /* RC52z9 */
    c.pid = GetCurrentProcessId();
    c.found = NULL;
    EnumWindows(find_main, (LPARAM)&c);
    if (c.found != g_main) {
        TB_LOG("tick: main window %p -> %p (taskbar object %s)", (void *)g_main, (void *)c.found,
               g_tb ? "yes" : "no");
        g_main = c.found;
        g_last_state = g_last_value = -1;
        g_button_tries = 0;
        g_probe.button = 0;
        g_probe.iconic = 0;
        g_about_id = 0;
        g_about_posted = 0;
        g_buttons = 0;
        g_cancel_on = -1;
        g_about_on = -1;
        g_main_ticks = 0;
        g_main_setup = NULL;
        InterlockedExchange(&g_tbc_seen, 0);
        /* the thumbnail cache is only replaced by compose(), on the
         * window's own thread, never freed here: DWM may be asking. */
    }
    g_probe.main = g_main;
    if (!g_main) { sd_update(0, 0, NULL); return; }
    /* COM and the taskbar object only once the engine's main window is
     * up: before that (and in a process that never shows one) the
     * watcher does nothing but look.  A drop-down list in a harness that
     * plays the engine lost its selection color now and then while the
     * object was made at once (re/txtcol_test.c, 2 runs in 8). */
    /* RC49 (XP x64 field run, 2026-11-21): no ITaskbarList3 (XP, Vista)
     * no longer stops the watcher, only its taskbar calls; the subclass,
     * box bring-ups and the shutdown block below are not taskbar extras. */
    t = taskbar();
    if (g_main_setup != g_main) {          /* filters and DWM attributes, each time
                                             * it is found (hidden and shown too) */
        hook_main(g_main);
        g_main_setup = g_main;
    }
    EnumWindows(hook_box, 0);              /* unowned boxes: restored with the main window */
    if (g_main_ticks < 100) g_main_ticks++;
    if (InterlockedExchange(&g_tbc_seen, 0)) {         /* a new taskbar button */
        g_buttons = 0;
        g_button_tries = 0;
        g_cancel_on = -1;
        g_about_on = -1;
        g_main_ticks = 100;
        g_probe.tbc++;
    }
    if (t && !g_buttons && g_main_ticks >= 4) add_buttons(t, g_main);    /* 4 ticks: 1 s */
    holds_settle();
    if (t) {
        update_about(t, g_main);
        update_cancel(t, g_main);
    }

    EnumWindows(find_gauge_top, (LPARAM)&gauge);
    if (gauge) {
        DWORD_PTR r = 0;
        prompt_ctx pc;
        /* The percentage is window word 8: 0x491 stores it there and 0x492
         * only returns it (v104 0x492415 / 0x4923FA, v116 the same), so it
         * is read straight from the window.  A message would wait for the
         * engine's thread, which decompresses and copies without looking
         * at its messages: the 100 ms wait ran out and the bar stayed at
         * 0 %, which shows nothing (owner, Sandbox, Rugrats, 2026-11-17). */
        if (GetClassLongA(gauge, GCL_CBWNDEXTRA) >= 12) {
            SetLastError(0);
            value = (int)GetWindowLongA(gauge, 8);
            if (!value && GetLastError()) value = g_last_value > 0 ? g_last_value : 0;
        } else if (SendMessageTimeoutA(gauge, TB_GAUGE_GET, 0, 0, SMTO_ABORTIFHUNG, 100, &r))
            value = (int)r;
        else
            value = g_last_value > 0 ? g_last_value : 0;
        if (value < 0) value = 0;
        if (value > 100) value = 100;
        pc.gauge_root = GetAncestor(gauge, GA_ROOT);
        pc.found = 0;
        if (box != TBPF_ERROR) EnumWindows(find_prompt, (LPARAM)&pc);
        /* RC52w (owner): yellow too while the copy is held for Windows'
         * shut-down page (sd_pause), as under Exit Setup */
        state = box == TBPF_ERROR ? TBPF_ERROR
              : (box == TBPF_PAUSED || pc.found || g_sd_pausing) ? TBPF_PAUSED : TBPF_NORMAL;
    } else {
        state = TBPF_NOPROGRESS;                 /* colors only while copying */
    }
    if (t) show(t, g_main, state, value);
    /* RC52x (owner's 8.1 SD5 on RC52w: Rugrats' engine, at its "Setup
     * Complete!" box after the copy, said yes and was ended; its last steps,
     * finish page and uninstall log were never done, and its uninstall then
     * found a corrupted log): once the copy has begun, the install is not
     * finished until the engine itself ends, so the block (and the hold,
     * and the clean-up after "Shut down anyway") stays from the copy's
     * first gauge to the engine's end; before the copy, yes. */
    if (gauge) InterlockedExchange(&g_copy_up, 1);
    sd_update(g_copy_up != 0, 0, sd_front(g_main));          /* 4e (ii): restarts wait while setup installs */
    thumb_refresh(g_main, value);
    /* A picture under a second old while setup is on screen, for whatever
     * minimizes it without SC_MINIMIZE.  Surfaces only (no message to the
     * window), so only under the compositor, which is also the only place
     * the taskbar asks for it. */
    if (g_probe.iconic && ++g_keep_ticks >= 4 && IsWindowVisible(g_main) && !IsIconic(g_main)) {
        BOOL on = FALSE;
        g_keep_ticks = 0;
        if (dwm_comp && SUCCEEDED(dwm_comp(&on)) && on && compose_at(0)) g_probe.kept++;
    }
}

/* ---- UNINST.EXE ------------------------------------------------------- */

static BOOL CALLBACK find_un_dlg(HWND h, LPARAM lp)
{
    DWORD pid = 0;
    char cls[16];
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h)) return TRUE;
    if (!GetClassNameA(h, cls, sizeof cls) || lstrcmpA(cls, "#32770") || !GetDlgItem(h, 711))
        return TRUE;
    *(HWND *)lp = h;
    return FALSE;
}

static int read_int(const BYTE *base, int off, LONG *v)
{
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), base + off, v, sizeof *v, &got) &&
           got == sizeof *v;
}

/* RC43 (owner, RC42 Sandbox: "keep the progress bar present on the
 * taskbar icon until the ding plays and displays the uninstall completed
 * message"): the bar went off as soon as the last step was counted, while
 * UNINST.EXE still had work to do before its closing ding and text.  Once
 * shown for a dialog it now stays -- full at done == total, else its last
 * value -- until the closing text: the end flag (+0x38, set with it,
 * 0x404097) or the dialog's OK enabled (id 1, disabled in dialog 1001
 * until the end). */
static int g_un_shown;

/* RC44 (owner, RC43 Sandbox 2R: "see if it's possible to auto-bring
 * UNINST.EXE to the front for defined yellow states"): a prompt that turns
 * the uninstaller's bar yellow ("Remove Shared File?", or a question /
 * warning / information box) waits for an answer the user may not see
 * behind another program.  On Windows 95 a program's new dialog came up
 * in front (no foreground lock).  So when such a prompt is new and
 * another program is in front, the uninstaller is restored if minimized
 * and the prompt given the front (take_front: plainly, else with this
 * thread's input attached for that moment to the front window's thread).
 * Once per prompt; setup's own engine unchanged.  Then (owner, same day:
 * "do the same to bring UNINST.EXE forward on error or completion"): an
 * error box (red) at any time, and the dialog itself once when its closing
 * text comes after a removal (the end flag or OK enabled), the same way. */
/* RC46 (owner, RC45 Sandbox: the button only flashed): tbar_force_front
 * instead of take_front, and tried again on each pass for up to
 * UN_LIFT_MS until the window is in front, not once. */
/* RC47 (owner, RC46 Sandbox B1 Z4: "Apply the same come to front rule when
 * the dialog first appears after the splash screen (which is anyways always
 * on top)"): the progress dialog (1001, control 711) is brought forward the
 * same way once when it first shows, if another program is in front.  The
 * splash (DeIsAbtClsName, HWND_TOPMOST, FINDINGS "UNINST.EXE's splash")
 * no longer counts as the uninstaller being in front: it can hold the
 * foreground while it is up and leaves it to whatever is next when it goes,
 * so with it in front the dialog is lifted all the same. */
#define UN_LIFT_MS 3000
static HWND  g_un_lifted;
static int   g_un_lift_done;
static DWORD g_un_lift_at;
static int   g_un_first;                /* RC47: the dialog's first showing still to lift */

static int un_is_splash(HWND h)
{
    char cls[32];
    return h && GetClassNameA(h, cls, sizeof cls) && !lstrcmpA(cls, "DeIsAbtClsName");
}

/* 1: done (in front now, or the uninstaller already was). */
static int un_lift(HWND dlg, HWND w)
{
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    if (fg && pid == GetCurrentProcessId() && !un_is_splash(fg))
        return 1;                                       /* the uninstaller is in front */
    if (IsIconic(dlg)) ShowWindow(dlg, SW_RESTORE);
    if (!tbar_force_front(w)) return 0;
    g_probe.un_lifts++;
    return 1;
}

/* Each window brought forward once: a prompt, an error box, or the
 * dialog at its closing text (owner, 2026-11-20: "do the same to bring
 * UNINST.EXE forward on error or completion").  Once it has been in
 * front, a program the user picks after keeps the front. */
static void un_lift_once(HWND dlg, HWND w)
{
    if (!w) { g_un_lifted = NULL; return; }
    if (w != g_un_lifted) {
        g_un_lifted = w;
        g_un_lift_done = 0;
        g_un_lift_at = GetTickCount();
    }
    if (g_un_lift_done || GetTickCount() - g_un_lift_at > UN_LIFT_MS) return;
    g_un_lift_done = un_lift(dlg, w);
}

/* RC49 (owner, Sandbox G 2026-11-21: "a brief split second delay when I was
 * uninstalling where after hitting yes then quickly switching to notepad
 * before the main uninstall window was brought forward"): the watcher ran
 * once every 250 ms, so a window that needs lifting waited up to a quarter
 * second to be seen, and each refused try another 250 ms.  Now any window
 * of the uninstaller being shown wakes the watcher at once (un_on_show, a
 * WinEvent hook on this process only), and while a lift is still pending
 * the watcher runs every UN_LIFT_TICK. */
#define UN_LIFT_TICK 50
static volatile LONG g_un_wake;

static void CALLBACK un_on_show(HWINEVENTHOOK hk, DWORD ev, HWND h, LONG obj, LONG child,
                                DWORD tid, DWORD when)
{
    (void)hk; (void)ev; (void)tid; (void)when;
    if (obj == OBJID_WINDOW && child == CHILDID_SELF && h &&
        GetAncestor(h, GA_PARENT) == GetDesktopWindow())
        g_un_wake = 1;
}

/* 1 while a window still waits to be brought forward (a first showing not
 * yet lifted, or a prompt / error box / closing text within UN_LIFT_MS). */
static int un_lift_pending(void)
{
    if (!g_un_lifted || g_un_lift_done) return 0;       /* un_lift_once sets g_un_lifted */
    return GetTickCount() - g_un_lift_at <= UN_LIFT_MS;
}

/* RC47: with nothing else to bring forward, the dialog's first showing
 * is; that ends once it is done or its UN_LIFT_MS is over. */
static void un_lift_tick(HWND dlg, HWND lift)
{
    int first = !lift && g_un_first;
    if (first) lift = dlg;
    un_lift_once(dlg, lift);
    if (first && (g_un_lift_done || GetTickCount() - g_un_lift_at > UN_LIFT_MS)) {
        g_un_first = 0;
        if (g_un_lift_done) g_probe.un_firsts++;
    }
}

/* RC52z2 (owner, RC52z on 8.1: SD4 "Full shut down on completion"; "have
 * the uninstaller start the block the moment the splash screen appears"):
 * the uninstaller blocks a shut down from its splash (DeIsAbtClsName,
 * shown after the "Are you sure" question, FINDINGS "UNINST.EXE's
 * splash") for as long as it has a window up: through the removal, its
 * closing text and Ding, until the user's OK closes it.  The reason sits
 * on the progress dialog, else the splash, else another visible window
 * of ours. */
static int g_un_began;
/* RC52z6 (owner, RC52z5 on 8.1: "release the lock upon the ding and let
 * the shutdown proceed on its own during uninstall"): from the closing
 * text (its Ding; the end flag or OK enabled) the uninstaller holds
 * nothing: everything is removed, so a waiting shut down goes on and
 * closes the last box.  RC52z2 held it to the OK. */
static int g_un_finished;
/* RC52z7 (owner, RC52z6 on 8.1 SD4: the page stayed up after the Ding;
 * Windows waits for a listed program to close, and the page covers the
 * screen, so the user cannot press OK): when the closing text comes while
 * a shut down waits on us, the uninstaller's OK is pressed for the user
 * once the Ding has played (UN_AUTO_OK_MS), so it closes and the shut
 * down the user chose goes on.  Not after Cancel (WM_ENDSESSION FALSE
 * clears the wait), and only once. */
#define UN_AUTO_OK_MS 1500
static DWORD g_un_finished_at;
static int   g_un_auto_ok;

/* RC52z5 (owner's 8.1 U1 DIAG log on RC52z4, 2026-11-25: a shut down
 * while the splash was up, Cancel, and the uninstaller was gone; the
 * splash never took the block): after the splash UNINST.EXE works on its
 * one thread without taking messages until its dialog comes (FINDINGS
 * "UNINST.EXE's splash"), so no window of that thread can answer Windows.
 * A hidden window on this watcher thread, which always takes its messages,
 * answers for the process: "not now" while the uninstaller blocks, with
 * the sentence while its own dialog is not up (Windows lists a hidden
 * window that has a reason, RC52n), titled like that dialog.  Kept at the
 * top of the z-order while it blocks.  Whether Windows still ends a
 * program whose other thread does not answer is the VM's to show. */
static HMODULE g_un_exe;
/* g_un_holder: declared with the shut-down globals above */
static volatile LONG g_un_hold;         /* answering "not now" */
static int     g_un_hold_reason;        /* the sentence on it */

static LRESULT CALLBACK un_holder_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_QUERYENDSESSION) {
        TB_LOG("SD  holder asked: %s", g_un_hold ? "not now" : "yes");
        if (g_un_hold && !g_sd_lifted) {
            /* RC52z7; not on XP (RC52z13): XP cancels the shut down at
             * once, with no page and no WM_ENDSESSION to clear this, and a
             * stale wait would press the OK after the Ding */
            if (sd_api()) InterlockedExchange(&g_sd_waiting, 1);
            return FALSE;
        }
        return TRUE;
    }
    if (m == WM_ENDSESSION) {
        TB_LOG("SD  holder end session %lu", (unsigned long)w);
        InterlockedExchange(&g_sd_waiting, 0);      /* RC52z7 */
        return 0;
    }
    if (m == 0x003B) TB_LOG("SD  holder client shutdown w %08lX", (unsigned long)w);
    return DefWindowProcA(h, m, w, l);
}

/* dialog 1001's caption (the progress dialog's title), else "" */
static void un_dialog_caption(char *out, int cap)
{
    HRSRC r;
    HGLOBAL g;
    const WORD *p;
    DWORD size;
    int i;
    out[0] = 0;
    if (!g_un_exe || !(r = FindResourceA(g_un_exe, MAKEINTRESOURCEA(1001), (LPCSTR)RT_DIALOG)) ||
        !(g = LoadResource(g_un_exe, r)) || !(p = (const WORD *)LockResource(g)))
        return;
    size = SizeofResource(g_un_exe, r) / 2;
    if (size < 16) return;
    if (p[0] == 1 && p[1] == 0xFFFF) p += 13;       /* DLGTEMPLATEEX header */
    else p += 9;                                    /* DLGTEMPLATE header */
    for (i = 0; i < 2; i++) {                       /* menu, class */
        if (*p == 0) p++;
        else if (*p == 0xFFFF) p += 2;
        else { while (*p) p++; p++; }
    }
    WideCharToMultiByte(CP_ACP, 0, (LPCWSTR)p, -1, out, cap, NULL, NULL);
    out[cap - 1] = 0;
}

static void un_holder_make(void)
{
    WNDCLASSA wc;
    char title[128];
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = un_holder_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "IS3UnShutdownHolder";
    /* RC52z6 (owner, RC52z5 U1: the holder's entry on Windows' page had
     * the blank program icon beside the dialog's): UNINST.EXE's own icon
     * 1000, as its windows' class (FINDINGS "UNINST.EXE's splash") */
    wc.hIcon = g_un_exe ? LoadIconA(g_un_exe, MAKEINTRESOURCEA(1000)) : NULL;
    RegisterClassA(&wc);
    un_dialog_caption(title, sizeof title);
    if (!title[0]) lstrcpyA(title, "Uninstall");
    g_un_holder = CreateWindowExA(WS_EX_TOOLWINDOW, wc.lpszClassName, title, WS_POPUP, 0, 0, 0, 0, NULL, NULL,
                                  wc.hInstance, NULL);
    if (g_un_holder && wc.hIcon) {
        SendMessageA(g_un_holder, WM_SETICON, ICON_BIG, (LPARAM)wc.hIcon);
        SendMessageA(g_un_holder, WM_SETICON, ICON_SMALL, (LPARAM)wc.hIcon);
    }
    TB_LOG("SD  holder %p \"%s\" icon %p", (void *)g_un_holder, title, (void *)wc.hIcon);
}

/* on this watcher thread: on = blocking, reason = the sentence on it */
static void un_holder_set(int on, int reason)
{
    if (!g_un_holder) return;
    /* RC52z13 (owner, XP SP0 round 2026-11-25: a shut down during the
     * removal went ahead; "Yes, both XPs"): the holder says "not now" on
     * XP too, silently (no reason API there; XP cancels the shut down at
     * once, as it does for the engine's own refusal during the copy) */
    on = on && !g_sd_lifted;
    reason = on && reason && sd_api();
    if (on != (int)g_un_hold) TB_LOG("SD  holder %s", on ? "on" : "off");
    InterlockedExchange(&g_un_hold, on);
    if (reason != g_un_hold_reason) {
        if (reason) {
            if (g_sd_create(g_un_holder, g_sd_uninst_text)) g_un_hold_reason = 1;
            TB_LOG("SD  holder reason %d (error %lu)", g_un_hold_reason, (unsigned long)GetLastError());
        } else {
            g_sd_destroy(g_un_holder);
            g_un_hold_reason = 0;
            TB_LOG("SD  holder reason off");
        }
    }
    g_probe.un_hold = on + reason;
    if (on) SetWindowPos(g_un_holder, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

typedef struct { HWND splash, any; } un_win_ctx;

static BOOL CALLBACK find_un_win(HWND h, LPARAM lp)
{
    un_win_ctx *c = (un_win_ctx *)lp;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || (GetWindowLongA(h, GWL_STYLE) & WS_CHILD) ||
        sd_ime(h))
        return TRUE;
    if (un_is_splash(h)) c->splash = h;
    else if (!c->any && !GetWindow(h, GW_OWNER)) c->any = h;
    return TRUE;
}

static void tick_uninst(void)
{
    HWND dlg = NULL, ok;
    BYTE *p = NULL;
    SIZE_T got = 0;
    LONG done = 0, total = 0, flag = 0;
    tb_list *t;
    int state, value, read;
    prompt_ctx pc;
    LONG box = g_box;
    HWND lift = NULL;
    un_win_ctx uw;

    sd_page_watch();                    /* RC52z9 */
    EnumWindows(find_un_dlg, (LPARAM)&dlg);
    if (dlg != g_un_dlg) {
        g_un_dlg = dlg;
        g_last_state = g_last_value = -1;
        g_un_shown = 0;
        g_un_first = dlg != NULL;                       /* RC47 */
    }
    g_probe.main = dlg;
    uw.splash = uw.any = NULL;
    EnumWindows(find_un_win, (LPARAM)&uw);
    if (uw.splash || dlg) g_un_began = 1;               /* RC52z2: from the splash on */
    g_probe.un_began = g_un_began;
    if (!dlg) {
        HWND m = uw.splash ? uw.splash : uw.any;
        /* RC52z5: the holder carries the sentence; the busy thread's
         * windows say "not now" silently, if they can answer at all */
        sd_update(g_un_began && !g_un_finished && m, 1, NULL);
        un_holder_set(g_un_began && !g_un_finished && m, 1);
        return;
    }
    un_holder_set(g_un_began && !g_un_finished, 0);    /* RC52z5: the dialog carries the sentence */
    t = taskbar();                                      /* RC49: NULL on XP / Vista, lift kept */
    read = ReadProcessMemory(GetCurrentProcess(), g_un_global, &p, sizeof p, &got) &&
           got == sizeof p && p && read_int(p, g_un_done, &done) &&
           read_int(p, g_un_total, &total) && read_int(p, g_un_flag, &flag);
    ok = GetDlgItem(dlg, IDOK);
    pc.gauge_root = dlg;
    pc.found = 0;
    pc.w = NULL;
    EnumWindows(find_prompt, (LPARAM)&pc);              /* the error box too (RC44) */
    if (read && !flag && total > 0 && done > 0 && done < total) {
        value = (int)((done * 100) / total);
        g_un_shown = 1;
    } else if (g_un_shown && !(read && flag) && ok && !IsWindowEnabled(ok)) {
        value = read && total > 0 && done >= total ? 100
              : g_last_value > 0 ? g_last_value : 0;
        g_probe.un_held++;
        /* RC52m let a shut down through once the bar was full; RC52z
         * (owner, RC52y on 8.1 SD4: Windows ended the uninstaller before
         * its completion box and Ding: "Block until completion") held it
         * to the closing text, RC52z2 until the dialog closes. */
    } else {
        if ((read && flag) || (ok && IsWindowEnabled(ok))) {
            if (g_un_shown) {                           /* RC44: the closing text, once */
                HWND f = GetLastActivePopup(dlg);
                lift = f && IsWindowVisible(f) && IsWindowEnabled(f) ? f : dlg;
                g_probe.un_ends++;
            }
            g_un_shown = 0;
            if (!g_un_finished) g_un_finished_at = GetTickCount();
            g_un_finished = 1;                          /* RC52z6: the Ding: nothing held from here */
            un_holder_set(0, 0);
            /* RC52z7: a shut down waiting on us: OK pressed after the Ding */
            if (g_sd_waiting && !g_un_auto_ok && ok && IsWindowEnabled(ok) &&
                GetTickCount() - g_un_finished_at >= UN_AUTO_OK_MS) {
                g_un_auto_ok = 1;
                g_probe.un_auto_ok++;
                TB_LOG("SD  shut down waiting: the uninstaller's OK pressed");
                PostMessageA(ok, BM_CLICK, 0, 0);
            }
        }
        if (t) show(t, dlg, TBPF_NOPROGRESS, 0);
        sd_update(g_un_began && !g_un_finished, 1, dlg);   /* RC52z6: to the closing text */
        if (!lift && box == TBPF_ERROR && pc.w) lift = pc.w;   /* RC44: an error box */
        un_lift_tick(dlg, lift);
        return;
    }
    state = box == TBPF_ERROR ? TBPF_ERROR
          : (box == TBPF_PAUSED || pc.found) ? TBPF_PAUSED : TBPF_NORMAL;
    if (t) show(t, dlg, state, value);
    g_un_finished = 0;                                  /* files being removed (a new run) */
    g_un_auto_ok = 0;
    sd_update(1, 1, dlg);                               /* 4e (ii): while files are removed */
    if (state != TBPF_NORMAL && pc.w) lift = pc.w;      /* RC44: yellow or red, in front */
    un_lift_tick(dlg, lift);
}

/* Byte search with 0xFFFF as a wildcard. */
static BYTE *seek(BYTE *p, BYTE *end, const unsigned short *pat, size_t n)
{
    size_t i;
    for (; p + n <= end; p++) {
        for (i = 0; i < n; i++)
            if (pat[i] != 0xFFFF && p[i] != (BYTE)pat[i]) break;
        if (i == n) return p;
    }
    return NULL;
}

int tbar_uninst_layout(BYTE *code, BYTE *end)
{
    static const unsigned short glob[] = { 0x68, 0xC7, 0x02, 0x00, 0x00, 0xFF, 0x35 };
    static const unsigned short fill[] = { 0x8B, 0x40, 0xFFFF, 0x8B, 0x4D, 0x08, 0x0F, 0xAF,
        0x41, 0xFFFF, 0x8B, 0x4D, 0x08, 0x99, 0xF7, 0x79, 0xFFFF };
    static const unsigned short flag[] = { 0x68, 0xC7, 0x02, 0x00, 0x00, 0xFF, 0x75, 0x08,
        0xE8, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0x83, 0xC4, 0x0C, 0x8B, 0x45, 0x08, 0xC7, 0x40,
        0xFFFF, 0x01, 0x00, 0x00, 0x00 };
    BYTE *a = seek(code, end, glob, sizeof glob / sizeof glob[0]);
    BYTE *b = seek(code, end, fill, sizeof fill / sizeof fill[0]);
    BYTE *c = seek(code, end, flag, sizeof flag / sizeof flag[0]);
    if (!a || !b || !c) return 0;
    memcpy(&g_un_global, a + 7, sizeof g_un_global);
    g_un_done = b[2];
    g_un_total = b[16];
    g_un_flag = c[21];
    g_probe.un_global = (void *)g_un_global;
    g_probe.un_done = g_un_done;
    g_probe.un_total = g_un_total;
    g_probe.un_flag = g_un_flag;
    return 1;
}

/* A click woke the watcher (hold): only the two buttons, now. */
static void buttons_now(void)
{
    if (!g_main || !g_buttons || !g_tb) return;
    holds_settle();
    update_about(g_tb, g_main);
    update_cancel(g_tb, g_main);
}

static DWORD WINAPI tb_thread(LPVOID uninst)
{
    DWORD next = GetTickCount() + 250;
    /* RC41: a dropped taskbar back on top once another program has the
     * front (tray_back); out of context, so delivered to this loop */
    SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, NULL, tray_on_fg,
                    0, 0, WINEVENT_OUTOFCONTEXT);
    if (uninst) un_holder_make();               /* RC52z5 */
    if (uninst)                                 /* RC49: a window shown wakes the watcher */
        SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, NULL, un_on_show,
                        GetCurrentProcessId(), 0, WINEVENT_OUTOFCONTEXT);
    for (;;) {
        MSG m;
        DWORD now = GetTickCount();
        DWORD wait = (LONG)(next - now) > 0 ? next - now : 0;
        DWORD r = MsgWaitForMultipleObjects(0, NULL, FALSE, wait, QS_ALLINPUT);
        if (r == WAIT_OBJECT_0) {
            int woke = 0;
            while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) {
                if (!m.hwnd && m.message == WM_NULL) woke = 1;
                DispatchMessageA(&m);
            }
            if (woke && !uninst) buttons_now();
            if (uninst && InterlockedExchange(&g_un_wake, 0))
                next = GetTickCount();                  /* RC49: at once */
            if ((LONG)(GetTickCount() - next) < 0) continue;    /* the pass keeps its time */
        }
        next = GetTickCount() + 250;
        if (uninst) tick_uninst(); else tick();
        if (uninst && un_lift_pending())
            next = GetTickCount() + UN_LIFT_TICK;       /* RC49: retried quickly */
        /* RC49: no ITaskbarList3 (XP, Vista) no longer ends the loop: the
         * lifts, box bring-ups and shutdown block go on without it. */
    }
    return 0;                                   /* not reached: the process's lifetime */
}

void tbar_init_uninst(HMODULE exe)
{
    BYTE *base = (BYTE *)exe;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    IMAGE_NT_HEADERS *nt;
    IMAGE_SECTION_HEADER *sec;
    HANDLE th;
    int i, ok = 0;

    if (!exe || dos->e_magic != IMAGE_DOS_SIGNATURE) return;
    nt = (IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return;
    sec = IMAGE_FIRST_SECTION(nt);
    for (i = 0; i < nt->FileHeader.NumberOfSections && !ok; i++, sec++)
        if (sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)
            ok = tbar_uninst_layout(base + sec->VirtualAddress,
                                    base + sec->VirtualAddress + sec->Misc.VirtualSize);
    if (!ok || InterlockedExchange(&g_started, 1)) return;
    g_un_exe = exe;                             /* RC52z5: dialog 1001's caption for the holder */
    /* RC52z (owner's 8.1 run on RC52y, SD3: a shut down during the removal,
     * Cancel, and the uninstaller was gone, Programs and Features saying
     * "It may have already been uninstalled"): Programs and Features starts
     * the elevated UNINST.EXE through its windowless uninstall launcher,
     * which holds it in a job; Windows ends windowless programs as it comes
     * to them, the launcher before UNINST.EXE (the same order problem as
     * the launcher's engine, RC52n).  The top of the programs' range
     * (0x3FF) has Windows ask UNINST.EXE first, so its "not now" stops the
     * shut down before the launcher is reached. */
    SetProcessShutdownParameters(0x3FF, 0);
    w95_on_box_active(box_active);
    atexit(tray_exit);                          /* RC41: never leave the taskbar dropped */
    th = CreateThread(NULL, 0, tb_thread, (LPVOID)1, 0, &g_tb_tid);
    if (th) CloseHandle(th);
}

void tbar_direct(HWND h, int pct)
{
    tb_list *t;
    if (!h) return;
    t = taskbar();
    if (!t) return;
    if (pct < 0) {
        show(t, h, TBPF_NOPROGRESS, 0);
        if (g_direct == h) g_direct = NULL;
    } else {
        g_direct = h;
        g_direct_pct = pct > 100 ? 100 : pct;
        show(t, h, g_box ? (int)g_box : TBPF_NORMAL, g_direct_pct);
    }
}

void tbar_init(HMODULE icon_mod)
{
    HANDLE th;
    if (InterlockedExchange(&g_started, 1)) return;
    g_icon_mod = icon_mod;
    w95_on_box_active(box_active);
    w95_on_nc_hold(bd_hold);                    /* RC51: XP's hand-over without a flicker */
    atexit(tray_exit);                          /* RC41: never leave the taskbar dropped */
    th = CreateThread(NULL, 0, tb_thread, NULL, 0, &g_tb_tid);
    if (th) CloseHandle(th);
}

/* ---- harness ---------------------------------------------------------- */

void tbar_test_tick_uninst(void) { tick_uninst(); }
void tbar_test_un_reset(void) { g_un_began = 0; g_un_finished = 0; g_un_auto_ok = 0; g_sd_waiting = 0; }
void tbar_test_sd_waiting(int on) { g_sd_waiting = on; }
int tbar_test_sd_waiting_get(void) { return (int)g_sd_waiting; }
HWND tbar_test_un_holder(void) { if (!g_un_holder) un_holder_make(); return g_un_holder; }
/* RC49: play XP / Vista (no ITaskbarList3) before the first pass. */
void tbar_test_no_taskbar(void) { g_tb_tried = 1; g_tb = NULL; }
/* RC49: the main window's procedure is ours (subclassed by the watcher). */
int tbar_test_main_hooked(HWND h) { return sub_prev(h) != NULL; }
/* RC49: the UNINST.EXE watcher thread itself (case UW), after
 * tbar_uninst_layout has found the structure. */
void tbar_test_start_uninst(void)
{
    HANDLE th;
    if (InterlockedExchange(&g_started, 1)) return;
    th = CreateThread(NULL, 0, tb_thread, (LPVOID)1, 0, &g_tb_tid);
    if (th) CloseHandle(th);
}

/* The peek as DWM would get it: its size and one pixel (x, y). */
int tbar_test_peek(int *w, int *h, int x, int y, COLORREF *c)
{
    BITMAP bm;
    HDC dc;
    HBITMAP b = g_main && IsIconic(g_main) ? peek_minimized() : peek_bitmap(), ob;
    if (!b) return 0;
    GetObjectA(b, sizeof bm, &bm);
    if (w) *w = bm.bmWidth;
    if (h) *h = bm.bmHeight;
    dc = CreateCompatibleDC(NULL);
    ob = (HBITMAP)SelectObject(dc, b);
    if (c) *c = GetPixel(dc, x, y);
    SelectObject(dc, ob);
    DeleteDC(dc);
    DeleteObject(b);
    return 1;
}

int tbar_test_thumb(int max_w, int max_h, int crop, int *w, int *h)
{
    BITMAP bm;
    HBITMAP b = thumb_bitmap(max_w, max_h, crop);
    if (!b) return 0;
    GetObjectA(b, sizeof bm, &bm);
    if (w) *w = bm.bmWidth;
    if (h) *h = bm.bmHeight;
    DeleteObject(b);
    return 1;
}

const tbar_probe *tbar_test_probe(void) { return &g_probe; }

void tbar_test_cache_hold(int on)
{
    if (on) cache_lock();
    else cache_unlock();
}

void tbar_test_class(const char *cls)
{
    if (cls && strlen(cls) < sizeof g_class) lstrcpyA(g_class, cls);
}

void tbar_test_tick(void) { tick(); }
void tbar_test_sd_update(int on, int uninst) { sd_update(on, uninst, g_main); }
void tbar_test_no_sd_api(int on) { g_test_no_sd_api = on; g_sd_looked = 0; }
void tbar_test_copy_reset(void) { InterlockedExchange(&g_copy_up, 0); }
void tbar_test_unhold(void)
{
    InterlockedExchange(&g_hold_both, 0);
    InterlockedExchange(&g_hold_about, 0);
}
