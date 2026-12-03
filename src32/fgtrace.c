/* Scratch diagnostic, TB_DIAG builds only (make win DIAG=-DTB_DIAG), never
 * a release: who has the front while the engine takes over from the
 * launcher (owner, 2026-11-27 note, started 2026-11-28: "see whether
 * setup's background can take the front the moment the engine takes over";
 * trace first, under the Sandbox's foreground lock -- the host's is 0).
 *
 * From the engine's start for FT_RUN_MS, on a thread of the launcher's own
 * (out-of-context WinEvents need a message loop of their own; the
 * launcher's main thread may sit in a wait), every foreground change in
 * the session and every create / show / hide / destroy / minimize of a
 * top-level window of the launcher or the engine goes to
 * Desktop\is3diag.log (tb_log), with the first visible windows of the
 * z-order after each foreground change and each show.  statusdlg.c and
 * main.c add the LOGOCLOSE and AllowSetForegroundWindow moments. */
#ifdef TB_DIAG
#include "fgtrace.h"
#include "tbar.h"
#include <windows.h>
#include <string.h>
#include <stdio.h>

/* 2026-12-02 (owner, Let's Start Learning's Program Requirements box under the
 * page): ten minutes, the owner of each window, and a z-order sampler. */
#define FT_RUN_MS (10UL * 60 * 1000)
#define FT_ZTICK  50
#define FT_ZTOP   7

static DWORD g_ft_launcher, g_ft_engine, g_ft_t0;
static volatile LONG g_ft_on;

typedef BOOL (WINAPI *QFPIN_t)(HANDLE, DWORD, LPSTR, PDWORD);

static const char *ft_who(HWND h, char *buf, int n)
{
    DWORD pid = 0;
    HANDLE p;
    static QFPIN_t q;
    static int looked;
    char path[MAX_PATH];
    DWORD len = MAX_PATH;
    if (!h) { lstrcpynA(buf, "-", n); return buf; }
    GetWindowThreadProcessId(h, &pid);
    if (pid == g_ft_launcher) { lstrcpynA(buf, "LAUNCHER", n); return buf; }
    if (pid == g_ft_engine)   { lstrcpynA(buf, "ENGINE", n); return buf; }
    if (!looked) {
        q = (QFPIN_t)(void (*)(void))GetProcAddress(GetModuleHandleA("kernel32.dll"),
                                                   "QueryFullProcessImageNameA");
        looked = 1;
    }
    wsprintfA(buf, "pid %lu", (unsigned long)pid);
    p = q ? OpenProcess(0x1000 /* PROCESS_QUERY_LIMITED_INFORMATION */, FALSE, pid) : NULL;
    if (p) {
        if (q(p, 0, path, &len)) {
            const char *b = strrchr(path, '\\');
            wsprintfA(buf, "%.40s", b ? b + 1 : path);
        }
        CloseHandle(p);
    }
    return buf;
}

static void ft_desc(HWND h, char *out, int n)
{
    char cls[48], title[48], who[48];
    LONG st, ex;
    cls[0] = title[0] = 0;
    if (h) {
        GetClassNameA(h, cls, sizeof cls);
        GetWindowTextA(h, title, sizeof title);
    }
    st = h ? GetWindowLongA(h, GWL_STYLE) : 0;
    ex = h ? GetWindowLongA(h, GWL_EXSTYLE) : 0;
    if (n < 1) return;
    out[0] = 0;
    _snprintf(out, (size_t)n - 1, "%p %s '%s' \"%s\"%s%s%s%s", (void *)h, ft_who(h, who, sizeof who), cls, title,
              h && IsWindowVisible(h) ? " vis" : "", h && IsIconic(h) ? " iconic" : "",
              (ex & WS_EX_TOPMOST) ? " topmost" : "",
              h && GetWindow(h, GW_OWNER) ? " owned" : "");
    if (h && GetWindow(h, GW_OWNER)) {
        HWND o = GetWindow(h, GW_OWNER);
        char oc[40];
        size_t l = strlen(out);
        oc[0] = 0;
        GetClassNameA(o, oc, sizeof oc);
        if (l < (size_t)n - 1)
            _snprintf(out + l, (size_t)n - 1 - l, " by %p '%s'%s%s", (void *)o, oc,
                      IsWindowVisible(o) ? " vis" : "", IsWindowEnabled(o) ? "" : " disabled");
    }
    out[n - 1] = 0;
    (void)st;
}

typedef struct { char line[900]; int n; } ft_z;

static BOOL CALLBACK ft_z_each(HWND h, LPARAM lp)
{
    ft_z *z = (ft_z *)lp;
    char cls[40], who[48], one[120];
    RECT r;
    if (!IsWindowVisible(h)) return TRUE;
    if (!GetWindowRect(h, &r) || r.right - r.left <= 0 || r.bottom - r.top <= 0) return TRUE;
    cls[0] = 0;
    GetClassNameA(h, cls, sizeof cls);
    wsprintfA(one, " | %s/%s%s", ft_who(h, who, sizeof who), cls,
              (GetWindowLongA(h, GWL_EXSTYLE) & WS_EX_TOPMOST) ? "*" : "");
    if (lstrlenA(z->line) + lstrlenA(one) < (int)sizeof z->line - 1) lstrcatA(z->line, one);
    return ++z->n < FT_ZTOP;
}

static void ft_zlog(const char *why)
{
    ft_z z;
    z.line[0] = 0;
    z.n = 0;
    EnumWindows(ft_z_each, (LPARAM)&z);
    tb_log("FT z after %s:%s", why, z.line);
}

static void CALLBACK ft_event(HWINEVENTHOOK hk, DWORD ev, HWND h, LONG obj, LONG child,
                              DWORD tid, DWORD at)
{
    char d[300];
    DWORD pid = 0;
    const char *name;
    (void)hk; (void)tid; (void)at;
    if (obj != OBJID_WINDOW || child != CHILDID_SELF || !h) return;
    if (ev == EVENT_SYSTEM_FOREGROUND) {
        ft_desc(h, d, sizeof d);
        tb_log("FT +%lu FOREGROUND %s", (unsigned long)(GetTickCount() - g_ft_t0), d);
        ft_zlog("foreground");
        return;
    }
    GetWindowThreadProcessId(h, &pid);
    if (ev != EVENT_OBJECT_DESTROY) {
        if (pid != g_ft_launcher && pid != g_ft_engine) return;
        if (GetWindowLongA(h, GWL_STYLE) & WS_CHILD) return;
    } else if (pid && pid != g_ft_launcher && pid != g_ft_engine) {
        return;                         /* a destroyed window may answer nothing */
    }
    switch (ev) {
    case EVENT_OBJECT_CREATE:       name = "CREATE"; break;
    case EVENT_OBJECT_DESTROY:      name = "DESTROY"; break;
    case EVENT_OBJECT_SHOW:         name = "SHOW"; break;
    case EVENT_OBJECT_HIDE:         name = "HIDE"; break;
    case EVENT_SYSTEM_MINIMIZESTART: name = "MINIMIZE"; break;
    case EVENT_SYSTEM_MINIMIZEEND:  name = "RESTORE"; break;
    default: return;
    }
    if (ev == EVENT_OBJECT_DESTROY && !pid) {
        tb_log("FT +%lu DESTROY %p", (unsigned long)(GetTickCount() - g_ft_t0), (void *)h);
        return;
    }
    ft_desc(h, d, sizeof d);
    {
        HWND fg = GetForegroundWindow();
        char f[300];
        ft_desc(fg, f, sizeof f);
        tb_log("FT +%lu %s %s  (fg %s)", (unsigned long)(GetTickCount() - g_ft_t0), name, d, f);
    }
    if (ev == EVENT_OBJECT_SHOW) ft_zlog("show");
}

/* The z-order of the first FT_ZTOP visible windows, logged when it changes
 * (a raise without a foreground change: what the WinEvents do not show). */
static char g_ft_zprev[900];

static BOOL CALLBACK ft_zs_each(HWND h, LPARAM lp)
{
    ft_z *z = (ft_z *)lp;
    char cls[40], who[48], title[24], one[140];
    RECT r;
    if (!IsWindowVisible(h)) return TRUE;
    if (!GetWindowRect(h, &r) || r.right - r.left <= 0 || r.bottom - r.top <= 0) return TRUE;
    cls[0] = title[0] = 0;
    GetClassNameA(h, cls, sizeof cls);
    GetWindowTextA(h, title, sizeof title);
    wsprintfA(one, " | %p %s/%s \"%s\"%s", (void *)h, ft_who(h, who, sizeof who), cls, title,
              IsWindowEnabled(h) ? "" : " disabled");
    if (lstrlenA(z->line) + lstrlenA(one) < (int)sizeof z->line - 1) lstrcatA(z->line, one);
    return ++z->n < FT_ZTOP;
}

static void ft_zsample(void)
{
    ft_z z;
    z.line[0] = 0;
    z.n = 0;
    EnumWindows(ft_zs_each, (LPARAM)&z);
    if (!strcmp(z.line, g_ft_zprev)) return;
    lstrcpynA(g_ft_zprev, z.line, sizeof g_ft_zprev);
    tb_log("FT +%lu Z%s", (unsigned long)(GetTickCount() - g_ft_t0), z.line);
}

static DWORD WINAPI ft_thread(LPVOID p)
{
    HWINEVENTHOOK a, b, c;
    MSG m;
    UINT_PTR t, zt;
    (void)p;
    a = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, NULL, ft_event, 0, 0,
                        WINEVENT_OUTOFCONTEXT);
    b = SetWinEventHook(EVENT_OBJECT_CREATE, EVENT_OBJECT_HIDE, NULL, ft_event, 0, 0,
                        WINEVENT_OUTOFCONTEXT);
    c = SetWinEventHook(EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND, NULL, ft_event, 0, 0,
                        WINEVENT_OUTOFCONTEXT);
    tb_log("FT hooks %s %s %s", a ? "fg" : "-", b ? "obj" : "-", c ? "min" : "-");
    t = SetTimer(NULL, 0, FT_RUN_MS, NULL);
    zt = SetTimer(NULL, 0, FT_ZTICK, NULL);
    while (GetMessageA(&m, NULL, 0, 0) > 0) {
        if (m.message == WM_TIMER && m.hwnd == NULL && m.wParam == t) break;
        if (m.message == WM_TIMER && m.hwnd == NULL && m.wParam == zt) { ft_zsample(); continue; }
        DispatchMessageA(&m);
    }
    if (zt) KillTimer(NULL, zt);
    if (a) UnhookWinEvent(a);
    if (b) UnhookWinEvent(b);
    if (c) UnhookWinEvent(c);
    tb_log("FT end");
    return 0;
}

void is3_fgtrace_start(DWORD engine_pid)
{
    HANDLE th;
    DWORD lock = 0, flash = 0;
    char d[300];
    if (g_ft_on) {                      /* started at DIALOG 7500: now the engine */
        g_ft_engine = engine_pid;
        tb_log("FT +%lu engine %lu created", (unsigned long)(GetTickCount() - g_ft_t0),
               (unsigned long)engine_pid);
        return;
    }
    InterlockedExchange(&g_ft_on, 1);
    g_ft_launcher = GetCurrentProcessId();
    g_ft_engine = engine_pid;
    g_ft_t0 = GetTickCount();
    SystemParametersInfoA(0x2000 /* SPI_GETFOREGROUNDLOCKTIMEOUT */, 0, &lock, 0);
    SystemParametersInfoA(0x2004 /* SPI_GETFOREGROUNDFLASHCOUNT */, 0, &flash, 0);
    ft_desc(GetForegroundWindow(), d, sizeof d);
    tb_log("FT start: launcher %lu engine %lu, foreground lock %lu ms, flash count %lu, fg %s",
           (unsigned long)g_ft_launcher, (unsigned long)engine_pid, (unsigned long)lock,
           (unsigned long)flash, d);
    ft_zlog("start");
    th = CreateThread(NULL, 0, ft_thread, NULL, 0, NULL);
    if (th) CloseHandle(th);
}

void is3_fgtrace_note(const char *what)
{
    char d[300];
    if (!g_ft_on) return;
    ft_desc(GetForegroundWindow(), d, sizeof d);
    tb_log("FT +%lu NOTE %s  (fg %s)", (unsigned long)(GetTickCount() - g_ft_t0), what, d);
}
#else
typedef int fgtrace_empty;              /* ISO C: no empty translation unit */
#endif
