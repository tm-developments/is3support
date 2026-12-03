/* enginejob.c -- force-closing the launcher during warm-up ends the engine.
 *
 * PORT DEVIATION (owner field report 2026-11-14): ending the launcher
 * (Task Manager's End task, or killing the process) after or while it
 * loads left the engine warming up, and the wizard still came up; with
 * the original launcher and with InstallShield5 a forced close took the
 * engine down too.  How the original achieved that is not traced (its
 * engine was started by WinExec under NTVDM); the port uses a job object:
 *
 *  - The engine is created suspended and put in a job with
 *    JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE.  Only the launcher holds the job
 *    handle, so when the launcher process ends for any reason, Windows
 *    closes the handle and ends the engine.  SILENT_BREAKAWAY_OK keeps
 *    every process the engine starts out of the job (a game's own
 *    setup, DirectX, lzwserv): only the engine itself is in it.
 *  - Kept armed for the whole setup since 2026-11-15 (owner: "no easier
 *    way to force-stop the setup"): the launcher no longer quits at the
 *    handoff but waits, windowless, for the engine to exit (main.c), and
 *    is disarmed only then, so ending setup32.exe at any point ends the
 *    setup.  (Until then it was disarmed at the handoff and the launcher
 *    quit, as the original does.)
 *  - With UAC the launcher runs twice: the unelevated copy waits for the
 *    elevated one (main.c elevate_self).  Ending the waiting copy would
 *    not touch the job, so the elevated copy watches it and ends the
 *    engine itself if it disappears before the handoff.  Recognized as
 *    our parent with our own image path, started before us.
 *  - Windows 7 and older, where the launcher is already in a job (e.g.
 *    the Program Compatibility Assistant's): the engine breaks away from
 *    it at creation (RC52z8); where that job refuses, it is a silent
 *    no-op, as before.
 * Jobs and their kill-on-close limit exist from Windows 2000; the
 * parent watch needs Vista's QueryFullProcessImageNameA (no UAC before). */
#include "enginejob.h"
#include "tbar.h"
#include "osver.h"
#include <tlhelp32.h>
#include <string.h>

#ifndef TB_DIAG
#define JOB_LOG(...) ((void)0)
#else
#define JOB_LOG(...) tb_log(__VA_ARGS__)
#endif

#ifndef JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE
#define JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE 0x00002000
#endif
#ifndef JOB_OBJECT_LIMIT_BREAKAWAY_OK
#define JOB_OBJECT_LIMIT_BREAKAWAY_OK 0x00000800
#endif
#ifndef JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK
#define JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK 0x00001000
#endif
#define IS3_PROCESS_QUERY_LIMITED 0x1000      /* Vista on */

typedef BOOL (WINAPI *qfpin_t)(HANDLE, DWORD, LPSTR, PDWORD);
typedef BOOL (WINAPI *ipij_t)(HANDLE, HANDLE, PBOOL);

static HANDLE g_job;
static HANDLE g_engine;                 /* duplicate, for the disarm fallback */
static HANDLE g_watch_stop;
static HANDLE g_watch_thread;

static int set_limits(DWORD flags)
{
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li;
    memset(&li, 0, sizeof li);
    li.BasicLimitInformation.LimitFlags = flags;
    return SetInformationJobObject(g_job, JobObjectExtendedLimitInformation, &li, sizeof li) != 0;
}

static int ft_less(const FILETIME *a, const FILETIME *b)
{
    return a->dwHighDateTime < b->dwHighDateTime ||
           (a->dwHighDateTime == b->dwHighDateTime && a->dwLowDateTime < b->dwLowDateTime);
}

/* The waiting unelevated copy of this launcher, or NULL. */
static HANDLE open_launcher_parent(void)
{
    qfpin_t qfpin = (qfpin_t)(void (*)(void))GetProcAddress(GetModuleHandleA("kernel32.dll"),
                                                            "QueryFullProcessImageNameA");
    DWORD me = GetCurrentProcessId(), ppid = 0, n;
    HANDLE snap, parent;
    PROCESSENTRY32 pe;
    char mine[MAX_PATH], theirs[MAX_PATH];
    FILETIME pc, pe1, pk, pu, sc, se, sk, su;

    if (!qfpin) return NULL;
    snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return NULL;
    memset(&pe, 0, sizeof pe);
    pe.dwSize = sizeof pe;
    if (Process32First(snap, &pe)) {
        do {
            if (pe.th32ProcessID == me) { ppid = pe.th32ParentProcessID; break; }
        } while (Process32Next(snap, &pe));
    }
    CloseHandle(snap);
    if (!ppid) return NULL;
    parent = OpenProcess(SYNCHRONIZE | IS3_PROCESS_QUERY_LIMITED, FALSE, ppid);
    if (!parent) return NULL;
    n = sizeof theirs;
    if (!GetModuleFileNameA(NULL, mine, sizeof mine) || !qfpin(parent, 0, theirs, &n) ||
        lstrcmpiA(mine, theirs) ||
        !GetProcessTimes(parent, &pc, &pe1, &pk, &pu) ||
        !GetProcessTimes(GetCurrentProcess(), &sc, &se, &sk, &su) || !ft_less(&pc, &sc)) {
        CloseHandle(parent);                   /* not our relaunch (or a reused id) */
        return NULL;
    }
    return parent;
}

static DWORD WINAPI watch_parent(LPVOID p)
{
    HANDLE h[2];
    h[0] = g_watch_stop;
    h[1] = (HANDLE)p;
    if (WaitForMultipleObjects(2, h, FALSE, INFINITE) == WAIT_OBJECT_0 + 1 && g_job) {
        JOB_LOG("JOB waiting copy gone: engine ended");
        TerminateJobObject(g_job, 1);          /* the waiting copy was ended */
    }
    CloseHandle((HANDLE)p);
    return 0;
}

/* RC52z8 (owner, Vista x64: ending both setup32.exe copies from Task
 * Manager left the engine running).  Before Windows 8 a process is in one
 * job at most, and a child starts in its parent's: when the launcher is
 * already in a job (the Program Compatibility Assistant's, or one of
 * whatever started it), the engine inherits it and AssignProcessToJobObject
 * fails, so no kill-on-close job and no parent watch.  There the engine is
 * created with CREATE_BREAKAWAY_FROM_JOB (allowed by such jobs; main.c
 * retries without when one refuses).  Windows 8 and later nest jobs:
 * nothing changes there. */
static int launcher_in_job(void)
{
    ipij_t ipij = (ipij_t)(void (*)(void))GetProcAddress(GetModuleHandleA("kernel32.dll"),
                                                         "IsProcessInJob");
    BOOL in = FALSE;
    return ipij && ipij(GetCurrentProcess(), NULL, &in) && in;
}

DWORD is3_job_create_flags(void)
{
    DWORD maj = 0, min = 0;
    int in = launcher_in_job();
    /* the kernel's own version (osver.h), not GetVersionExA's: a
     * compatibility mode made Windows 10 look like 95 here */
    if (!is3_real_version(&maj, &min, NULL)) return 0;
    JOB_LOG("JOB launcher in a job: %d (Windows %lu.%lu)", in,
            (unsigned long)maj, (unsigned long)min);
    if (!in) return 0;
    if (maj > 6 || (maj == 6 && min >= 2)) return 0;
    return CREATE_BREAKAWAY_FROM_JOB;
}

void is3_job_arm(HANDLE engine)
{
    HANDLE parent;
    if (g_job || !engine) return;
    g_job = CreateJobObjectA(NULL, NULL);
    if (!g_job) { JOB_LOG("JOB CreateJobObject failed: %lu", GetLastError()); return; }
    if (!set_limits(JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_BREAKAWAY_OK |
                    JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK) ||
        !AssignProcessToJobObject(g_job, engine)) {
        JOB_LOG("JOB engine not armed: error %lu", GetLastError());
        CloseHandle(g_job);
        g_job = NULL;
        return;
    }
    JOB_LOG("JOB engine armed (kill-on-close)");
    if (!DuplicateHandle(GetCurrentProcess(), engine, GetCurrentProcess(), &g_engine,
                         PROCESS_DUP_HANDLE, FALSE, 0))
        g_engine = NULL;
    parent = open_launcher_parent();
    if (parent) {
        g_watch_stop = CreateEventA(NULL, TRUE, FALSE, NULL);
        g_watch_thread = g_watch_stop ? CreateThread(NULL, 0, watch_parent, parent, 0, NULL) : NULL;
        if (!g_watch_thread) CloseHandle(parent);
    }
    JOB_LOG("JOB parent watch: %d", g_watch_thread ? 1 : 0);
}

/* RC52m (owner's 8.1 DIAG runs, 2026-11-24: a shut down during the copy,
 * from the Start screen and from `shutdown -s` alike, ended the engine
 * without a single end-session message, although its windows held the
 * block, tbar.c).  The launcher waits windowless beside the engine with
 * this job armed, and a program with no windows is simply ended at a shut
 * down; every program starts at the same shutdown level (0x280), so the
 * launcher could be ended first and its job took the engine down before
 * Windows asked it.  Windows goes from high levels to low: the launcher
 * (both copies with UAC: ending the waiting one ends the engine too, via
 * watch_parent) takes the applications' "last" range, 0x100, so the
 * engine is asked first and its "not now" stops the shut down before the
 * launcher is reached.  Documented since NT; harmless where the block is
 * off (the engine says yes and ends, then the launcher). */
void is3_job_shutdown_last(void)
{
    SetProcessShutdownParameters(0x100, 0);
}

void is3_job_disarm(void)
{
    if (g_watch_thread) {
        SetEvent(g_watch_stop);
        WaitForSingleObject(g_watch_thread, 5000);
        CloseHandle(g_watch_thread);
        g_watch_thread = NULL;
    }
    if (g_watch_stop) { CloseHandle(g_watch_stop); g_watch_stop = NULL; }
    if (!g_job) return;
    /* Kill-on-close off first: closing the handle then ends nothing.  If
     * that fails, a copy of the job handle goes to the engine itself, so
     * the job (and kill-on-close) stays open as long as the engine runs. */
    if (!set_limits(JOB_OBJECT_LIMIT_BREAKAWAY_OK | JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK)) {
        HANDLE dup = NULL;
        /* Both failing (not seen): the engine would end with the
         * launcher, so the handle is kept and never closed by us. */
        if (!g_engine || !DuplicateHandle(GetCurrentProcess(), g_job, g_engine, &dup, 0,
                                          FALSE, DUPLICATE_SAME_ACCESS))
            g_job = NULL;
    }
    if (g_job) { CloseHandle(g_job); g_job = NULL; }
    if (g_engine) { CloseHandle(g_engine); g_engine = NULL; }
}
