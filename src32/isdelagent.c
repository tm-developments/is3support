/* isdelagent.c -- _ISDEL.EXE ("Deleter Process", Stirling 1990-1995) as
 * the separate process _isdel.exe (isdelmain.c).  Linked into _isdel.exe
 * only (owner 2026-11-17: setup32.exe carries no deleter); the launcher
 * side -- the _delis43.ini writer, starting this agent and the stale
 * folder sweep -- is isdel.c.
 *
 * What the original agent does (16-bit NE, seg1; addresses below):
 *
 *   WinMain 0x0010
 *     hPrevInstance != 0 -> return 0 (one deleter at a time)
 *     paths in %WINDIR%: _delis43.ini [0x1E], _iserr31.ini [0x1A],
 *     _INS33IS._MP [0x22]; OpenFile(marker, OF_DELETE) (0x00DD)
 *     RegisterWindowMessage DELDONE [0x2A], DELENABLE [0x26],
 *     DELEXISTS [0x28]
 *     class "isdelete" (CS_VREDRAW|CS_HREDRAW, icon "isdelete", arrow,
 *     brush 6); CreateWindow("isdelete", "InstallSHIELD Delete",
 *     WS_POPUP|WS_CAPTION, cx/8, cy/4, cx*3/4, cy/2) -- never shown
 *     GetMessage loop
 *     exit: OF_DELETE marker, _delis43.ini, _iserr31.ini;
 *     SendMessage(-1, DELDONE, 0, 0) (0x023F)
 *   wndproc 0x025C
 *     WM_CREATE           SetTimer(h, 1400, 3000); failure -> quit
 *     WM_QUERYENDSESSION  1
 *     WM_ENDSESSION       wParam: if _delis43.ini exists run sub_4B8 for
 *                         i < 20, then delete marker, list, _iserr31.ini
 *     WM_TIMER            sub_3DA, guarded by [0x18] against reentry
 *     DELENABLE           [0x10] = wParam; [0x14] = now + 90 s
 *     DELEXISTS           lParam 0xA4D23F78 and IsWindow(wParam) and not
 *                         quitting ([0x12]) -> SendMessage(wParam,
 *                         DELEXISTS, 0, 0x0832FBC3)
 *   sub_3DA (timer tick)
 *     SetErrorMode(0x8001); c:\stopthis.now exists -> quit (error mode
 *     left as is); SetErrorMode(0)
 *     [0x10] == 0 (held): now <= [0x14] -> return; else [0x10] = 1
 *     _delis43.ini absent -> quit, [0x12] = 1
 *     OF_CREATE marker; all = 1; for i < 20 while sub_4B8(i, &all)
 *     all -> quit, [0x12] = 1;  OF_DELETE marker
 *   sub_4B8(i, &all)
 *     section "file<i>".  ONLY IF latch [0x2C] is clear: set it, read
 *     [file<i>] main into the global ds:0x31C (sentinel
 *     NOT_POSSIBLE_VALUE -> clear the latch, return 0 = end of list) and
 *     [file<i>] exeostype into [0x2E] (default 0xEA -> 6).
 *     ds:0x31C absent -> sub_57C, return 1
 *     sub_636 says in use -> *all = 0, return 1
 *     else -> sub_57C, return 1
 *   sub_57C(section, path)   delete path if it exists; for j < 100
 *     delete [section] alt<j> if it exists, up to the first sentinel
 *   sub_636(path, type)      in-use test: absent -> 0; type 6 ->
 *     GetModuleHandle(path) != 0; else OpenFile(OF_WRITE |
 *     OF_SHARE_EXCLUSIVE) fails -> 1, otherwise close it, OF_DELETE it
 *     (the test itself deletes the file) and report 1 only if that
 *     delete failed
 *
 * Initial data: [0x10] = 1 (deleting enabled), [0x14] = 0.  A launcher
 * holds a live agent with DELENABLE(0) at startup (setup.exe 0x0886) and
 * releases it with DELENABLE(1) on exit (sub_196, 0x01D3); the hold also
 * lapses by itself after 90 s.
 *
 * The [0x2C] latch quirk is reproduced on purpose (owner decision
 * 2026-11-12): the latch is set by the first read and cleared only by
 * the sentinel, and it lives across timer ticks.  One run writes one
 * [file<i>], so normally i = 1..19 retest file0's already-deleted path
 * and delete nothing but alts.  When an earlier run left an entry
 * behind, the later entry's own main file is never deleted.
 *
 * Deviations, each deliberate:
 *  - The agent is the port's own 32-bit _isdel.exe beside setup32.exe
 *    (isdelmain.c, owner 2026-11-17), not the package's: that is 16-bit
 *    and cannot run on 64-bit Windows.  Without it no deleter runs (no
 *    "-isdel" stand-in since 2026-11-17, owner).
 *  - hPrevInstance is always NULL in Win32; the one-agent rule is kept
 *    with FindWindow on the agent's class and title.
 *  - OpenFile's modes are done with their Win32 equivalents
 *    (GetFileAttributes for OF_EXIST, CreateFile for OF_CREATE and
 *    OF_WRITE|OF_SHARE_EXCLUSIVE, DeleteFile for OF_DELETE), so paths
 *    are not cut at OpenFile's 128 characters.  Buffers are MAX_PATH,
 *    not 0x91.
 *  - DELDONE is broadcast with SendMessageTimeout(SMTO_ABORTIFHUNG): one
 *    hung top-level window must not hang the agent.
 *
 * The launcher-side writer is isdel.c (setup.exe v116 sub_225A /
 * sub_2310); see isdel.h.
 */
#include "isdel.h"
#include "isdelpriv.h"
#include "privtree.h"

#include <stdio.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* The agent                                                           */
/* ------------------------------------------------------------------ */

static char  g_ini[MAX_PATH];       /* [0x1E] */
static char  g_iserr[MAX_PATH];     /* [0x1A] */
static char  g_mark[MAX_PATH];      /* [0x22] */
static UINT  g_msg_done;            /* [0x2A] */
static UINT  g_msg_enable;          /* [0x26] */
static UINT  g_msg_exists;          /* [0x28] */
static int   g_enabled = 1;         /* [0x10], initialized to 1 */
static int   g_quitting;            /* [0x12] */
static DWORD g_hold_from;           /* [0x14] held as a deadline there */
static int   g_in_tick;             /* [0x18] */
static int   g_latch;               /* [0x2C] */
static int   g_type;                /* [0x2E] */
static char  g_main[MAX_PATH];      /* ds:0x31C */

/* sub_636: 1 if the file is in use.  Not in use -> already deleted. */
static int in_use(const char *path, int type)
{
    HANDLE h;
    int ok;

    if (!exists(path)) return 0;
    if (type == TYPE_16BIT)
        return GetModuleHandleA(path) != NULL;

    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
    h = CreateFileA(path, GENERIC_WRITE, 0, NULL, OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        SetErrorMode(0);
        return 1;
    }
    CloseHandle(h);
    ok = of_delete(path);
    SetErrorMode(0);
    return !ok;
}

/* sub_57C: the main file and [section] alt<j>, no in-use test.
 * 1: the private folder is still held open by someone (below). */
static int delete_entry(const char *section, const char *path)
{
    char key[16], val[MAX_PATH];
    int j, held = 0;

    SetErrorMode(SEM_NOOPENFILEERRORBOX);
    if (exists(path)) of_delete(path);
    for (j = 0; j < MAX_ALTS; j++) {
        sprintf(key, "alt%d", j);
        GetPrivateProfileStringA(section, key, SENTINEL, val, sizeof val,
                                 g_ini);
        if (lstrcmpiA(val, SENTINEL) == 0) break;
        if (exists(val)) of_delete(val);
    }
    {   /* port (security, 2026-11-14): the launcher extracts into a private
         * folder _is3XXXXXXXX; it goes with its last file (empty only).
         * 2026-11-30 (owner, XP SP0 C3: two left): the launcher holds the
         * folder open until it ends (tempdir.c's pin) and stays for
         * setup's programs (pkghold.c); a program may have it as its
         * working folder.  One try here, the list then done, left it
         * behind empty: the agent keeps its list while it is held. */
        char dir[MAX_PATH];
        char *leaf;
        lstrcpynA(dir, path, sizeof dir);
        leaf = strrchr(dir, '\\');
        if (leaf) {
            *leaf = '\0';
            leaf = strrchr(dir, '\\');
            if (leaf && !strncmp(leaf + 1, "_is3", 4) && !RemoveDirectoryA(dir)) {
                DWORD e = GetLastError();
                if (e == ERROR_DIR_NOT_EMPTY) {
                    /* the support folder of an engine that was cut off */
                    held = is3_istmp_clear(dir);
                    if (!held && !RemoveDirectoryA(dir))
                        held = GetLastError() == ERROR_SHARING_VIOLATION;
                } else {
                    held = e == ERROR_SHARING_VIOLATION;
                }
            }
        }
    }
    SetErrorMode(0);
    return held;
}

/* A file directly in one of the launcher's private folders
 * (...\_is3XXXXXXXX\<leaf>). */
static int in_private_dir(const char *path)
{
    const char *leaf = strrchr(path, '\\'), *p;
    if (!leaf || leaf == path) return 0;
    for (p = leaf - 1; p > path && *p != '\\'; p--)
        ;
    return *p == '\\' && leaf - p == 13 && !strncmp(p + 1, "_is3", 4);
}

/* sub_4B8.  0 = end of list. */
static int do_entry(int i, int *all)
{
    char section[16], own[MAX_PATH];
    const char *path;
    int type;

    sprintf(section, "file%d", i);
    if (!g_latch) {
        g_latch = 1;
        GetPrivateProfileStringA(section, "main", SENTINEL, g_main,
                                 sizeof g_main, g_ini);
        if (lstrcmpiA(g_main, SENTINEL) == 0) {
            g_latch = 0;
            return 0;
        }
        g_type = (int)GetPrivateProfileIntA(section, "exeostype", 0xEA,
                                            g_ini);
        if (g_type == 0xEA) g_type = TYPE_16BIT;
    }
    path = g_main;
    type = g_type;
    /* PORT DEVIATION (2026-11-26, owner's Sandbox C3: Abrams' engine left
     * in _is38B722EFB): the latch makes [file1..19] act on [file0]'s main.
     * In the original every run's main was the same %TEMP%\_INS0432._MP,
     * so that was the entry's own file anyway.  The port's private folder
     * gives each run its own path, and a setup started while another's
     * deleter still ran (its entry [file1]) kept its engine for good, the
     * agent quitting once [file0]'s was gone.  An entry whose own main is
     * a different private-folder file is tested and deleted by that file,
     * as the original's shared name had it; all else as the original. */
    GetPrivateProfileStringA(section, "main", SENTINEL, own, sizeof own,
                             g_ini);
    if (lstrcmpiA(own, SENTINEL) != 0 && lstrcmpiA(own, g_main) != 0 &&
        in_private_dir(own)) {
        path = own;
        type = (int)GetPrivateProfileIntA(section, "exeostype", 0xEA, g_ini);
        if (type == 0xEA) type = TYPE_16BIT;
    }
    if (exists(path) && in_use(path, type)) {
        *all = 0;
        return 1;
    }
    if (delete_entry(section, path)) *all = 0;
    return 1;
}

static void sweep(int *all)
{
    int i;
    *all = 1;
    for (i = 0; i < MAX_FILES; i++)
        if (!do_entry(i, all)) break;
}

/* Delete marker, list and _iserr31.ini: the exit path (0x01FD) and
 * WM_ENDSESSION (0x030F). */
static void delete_bookkeeping(void)
{
    DeleteFileA(g_mark);
    DeleteFileA(g_ini);
    DeleteFileA(g_iserr);
}

/* sub_3DA */
static void tick(void)
{
    HANDLE h;
    int all;

    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
    if (exists(KILLSWITCH)) {
        PostQuitMessage(0);
        return;
    }
    SetErrorMode(0);

    if (!g_enabled) {
        /* The original stores now + 90 s and compares unsigned; that
         * breaks when the 32-bit tick wraps (49.7 days of uptime: a
         * deadline past the wrap ends the hold at once, one just before
         * it holds for weeks).  Elapsed time is wrap-safe (fix). */
        if (GetTickCount() - g_hold_from <= HOLD_MS) return;
        g_enabled = 1;
    }
    if (!exists(g_ini)) {
        PostQuitMessage(0);
        g_quitting = 1;
        return;
    }

    h = CreateFileA(g_mark, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                    FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);

    sweep(&all);
    if (all) {
        PostQuitMessage(0);
        g_quitting = 1;
    }
    DeleteFileA(g_mark);
}

static LRESULT CALLBACK agent_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE:
        if (!SetTimer(h, TIMER_ID, TICK_MS, NULL)) PostQuitMessage(0);
        return 0;
    case WM_QUERYENDSESSION:
        return 1;
    case WM_ENDSESSION:
        if (wp) {
            int all = 1, i;
            if (exists(g_ini))
                for (i = 0; i < MAX_FILES; i++)
                    if (!do_entry(i, &all)) break;
            delete_bookkeeping();
        }
        return 0;
    case WM_TIMER:
        if (!g_in_tick) {
            g_in_tick = 1;
            tick();
            g_in_tick = 0;
        }
        return 0;
    }
    if (g_msg_enable && msg == g_msg_enable) {
        g_enabled = (int)wp;
        g_hold_from = GetTickCount();
        return 0;
    }
    if (g_msg_exists && msg == g_msg_exists) {
        if ((DWORD)lp == EXISTS_ASK) {
            if (IsWindow((HWND)wp) && !g_quitting) {
                SendMessageA((HWND)wp, g_msg_exists, 0,
                             (LPARAM)EXISTS_ACK);
            }
            return 0;
        }
    }
    return DefWindowProcA(h, msg, wp, lp);
}

int is3_isdel_agent_main(void)
{
    HINSTANCE inst = GetModuleHandleA(NULL);
    WNDCLASSA wc;
    HWND h;
    MSG m;
    int cx, cy;
    DWORD_PTR r;

    /* hPrevInstance (0x0014) */
    if (FindWindowA(AGENT_CLASS, AGENT_TITLE)) return 0;

    if (!windir_path(g_ini, sizeof g_ini, DELIS_INI) ||
        !windir_path(g_iserr, sizeof g_iserr, ISERR_INI) ||
        !windir_path(g_mark, sizeof g_mark, DELIS_MARK))
        return 0;
    DeleteFileA(g_mark);                                    /* 0x00DD */

    g_msg_done   = RegisterWindowMessageA("ISDEL_MSG_DELDONE");
    g_msg_enable = RegisterWindowMessageA("ISDEL_MSG_DELENABLE");
    g_msg_exists = RegisterWindowMessageA("ISDEL_MSG_DELEXISTS");

    memset(&wc, 0, sizeof wc);
    wc.style         = CS_VREDRAW | CS_HREDRAW;
    wc.lpfnWndProc   = agent_proc;
    wc.hInstance     = inst;
    wc.hIcon         = LoadIconA(inst, AGENT_CLASS);
    wc.hCursor       = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(ULONG_PTR)(COLOR_WINDOW + 1);
    wc.lpszClassName = AGENT_CLASS;
    if (!RegisterClassA(&wc)) return 0;


    cx = GetSystemMetrics(SM_CXSCREEN);
    cy = GetSystemMetrics(SM_CYSCREEN);
    h = CreateWindowA(AGENT_CLASS, AGENT_TITLE, WS_POPUP | WS_CAPTION,
                      cx / 8, cy / 4, cx * 3 / 4, cy / 2,
                      NULL, NULL, inst, NULL);
    if (!h) return 0;

    while (GetMessageA(&m, NULL, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }

    /* 0x01FD-0x024B */
    delete_bookkeeping();
    SendMessageTimeoutA(HWND_BROADCAST, g_msg_done, 0, 0,
                        SMTO_ABORTIFHUNG, 2000, &r);
    return 0;
}
