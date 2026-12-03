/* Harness for src32/enginejob.c (2026-11-14): a force-closed launcher
 * ends the engine during warm-up, and only then.
 *
 * This exe plays every part, chosen by argv[1]:
 *   (none)                      the harness
 *   waiter <dir>                the unelevated copy elevate_self leaves waiting
 *   launcher <dir> <disarm>     arms the job on a suspended "engine", resumes it,
 *                               disarms if <disarm> is 1, then sleeps
 *   engine <dir>                starts a "child" (a process of its own), sleeps
 *   child                       sleeps
 * Pids are passed through <dir>\engine.pid / child.pid.
 * Build (from src32/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I. -o ../re/job_test.exe
 *     ../re/job_test.c enginejob.c
 * usage: job_test <scratch dir>   (prints ok/FAIL lines) */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "enginejob.h"

static int fails;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static char g_self[MAX_PATH];

static HANDLE spawn(const char *args, DWORD flags, HANDLE *thread)
{
    char cmd[1024];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    _snprintf(cmd, sizeof cmd, "\"%s\" %s", g_self, args);
    cmd[sizeof cmd - 1] = 0;
    if (!CreateProcessA(g_self, cmd, NULL, NULL, FALSE, flags, NULL, NULL, &si, &pi)) return NULL;
    if (thread) *thread = pi.hThread; else CloseHandle(pi.hThread);
    return pi.hProcess;
}

static void put_pid(const char *dir, const char *name, DWORD pid)
{
    char p[MAX_PATH];
    FILE *f;
    _snprintf(p, sizeof p, "%s\\%s", dir, name);
    p[sizeof p - 1] = 0;
    if ((f = fopen(p, "w"))) { fprintf(f, "%lu\n", (unsigned long)pid); fclose(f); }
}

static DWORD get_pid(const char *dir, const char *name, DWORD wait_ms)
{
    char p[MAX_PATH];
    DWORD t0 = GetTickCount();
    unsigned long v = 0;
    _snprintf(p, sizeof p, "%s\\%s", dir, name);
    p[sizeof p - 1] = 0;
    do {
        FILE *f = fopen(p, "r");
        if (f) { int ok = fscanf(f, "%lu", &v) == 1; fclose(f); if (ok && v) return (DWORD)v; }
        Sleep(50);
    } while (GetTickCount() - t0 < wait_ms);
    return 0;
}

static void clear(const char *dir)
{
    char p[MAX_PATH];
    _snprintf(p, sizeof p, "%s\\engine.pid", dir); p[sizeof p - 1] = 0; DeleteFileA(p);
    _snprintf(p, sizeof p, "%s\\child.pid", dir);  p[sizeof p - 1] = 0; DeleteFileA(p);
}

/* 1 if the process ends within ms. */
static int ends(DWORD pid, DWORD ms)
{
    HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pid);
    int r;
    if (!h) return 1;
    r = WaitForSingleObject(h, ms) == WAIT_OBJECT_0;
    CloseHandle(h);
    return r;
}

static void kill_pid(DWORD pid)
{
    HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
    if (h) { TerminateProcess(h, 9); CloseHandle(h); }
}

static int role_launcher(const char *dir, int disarm)
{
    HANDLE th, eng;
    char a[MAX_PATH + 16];
    _snprintf(a, sizeof a, "engine \"%s\"", dir);
    a[sizeof a - 1] = 0;
    eng = spawn(a, CREATE_SUSPENDED, &th);
    if (!eng) return 2;
    is3_job_arm(eng);
    ResumeThread(th);
    CloseHandle(th);
    if (disarm) is3_job_disarm();
    put_pid(dir, "engine.pid", GetProcessId(eng));
    Sleep(disarm == 2 ? 0 : 30000);        /* 2: exit at once, normally */
    return 0;
}

static int role_engine(const char *dir)
{
    HANDLE c = spawn("child", 0, NULL);
    if (c) put_pid(dir, "child.pid", GetProcessId(c));
    Sleep(60000);
    return 0;
}

int main(int argc, char **argv)
{
    const char *dir;
    char a[MAX_PATH + 32];
    HANDLE l, w;
    DWORD e, c;

    GetModuleFileNameA(NULL, g_self, sizeof g_self);
    if (argc >= 3 && !strcmp(argv[1], "launcher")) return role_launcher(argv[2], argc > 3 ? atoi(argv[3]) : 0);
    if (argc >= 3 && !strcmp(argv[1], "engine"))   return role_engine(argv[2]);
    if (argc >= 2 && !strcmp(argv[1], "child"))    { Sleep(60000); return 0; }
    if (argc >= 3 && !strcmp(argv[1], "waiter")) {
        _snprintf(a, sizeof a, "launcher \"%s\" 0", argv[2]);
        a[sizeof a - 1] = 0;
        l = spawn(a, 0, NULL);
        if (l) WaitForSingleObject(l, INFINITE);
        return 0;
    }
    if (argc != 2) { printf("usage: job_test <scratch dir>\n"); return 2; }
    dir = argv[1];

    /* 1. launcher killed before the handoff: engine ends, its child stays */
    clear(dir);
    _snprintf(a, sizeof a, "launcher \"%s\" 0", dir); a[sizeof a - 1] = 0;
    l = spawn(a, 0, NULL);
    e = get_pid(dir, "engine.pid", 5000);
    c = get_pid(dir, "child.pid", 5000);
    check(l && e && c, "launcher started an engine, the engine a child");
    TerminateProcess(l, 9);
    CloseHandle(l);
    check(e && ends(e, 3000), "launcher force-closed during warm-up: engine ended");
    check(c && !ends(c, 500), "engine's own child not in the job: still running");
    kill_pid(c);

    /* 2. disarmed (handed off): engine outlives a killed launcher */
    clear(dir);
    _snprintf(a, sizeof a, "launcher \"%s\" 1", dir); a[sizeof a - 1] = 0;
    l = spawn(a, 0, NULL);
    e = get_pid(dir, "engine.pid", 5000);
    c = get_pid(dir, "child.pid", 5000);
    TerminateProcess(l, 9);
    CloseHandle(l);
    check(e && !ends(e, 1500), "after the handoff a force-closed launcher leaves the engine");
    kill_pid(e); kill_pid(c);

    /* 3. disarmed, launcher exits normally: engine keeps running */
    clear(dir);
    _snprintf(a, sizeof a, "launcher \"%s\" 2", dir); a[sizeof a - 1] = 0;
    l = spawn(a, 0, NULL);
    e = get_pid(dir, "engine.pid", 5000);
    c = get_pid(dir, "child.pid", 5000);
    check(l && WaitForSingleObject(l, 5000) == WAIT_OBJECT_0, "launcher exited normally");
    if (l) CloseHandle(l);
    check(e && !ends(e, 1500), "normal launcher exit after the handoff: engine keeps running");
    kill_pid(e); kill_pid(c);

    /* 4. the waiting (unelevated) copy killed: the launcher ends the engine */
    clear(dir);
    _snprintf(a, sizeof a, "waiter \"%s\"", dir); a[sizeof a - 1] = 0;
    w = spawn(a, 0, NULL);
    e = get_pid(dir, "engine.pid", 5000);
    c = get_pid(dir, "child.pid", 5000);
    TerminateProcess(w, 9);
    CloseHandle(w);
    check(e && ends(e, 3000), "waiting copy force-closed during warm-up: engine ended");
    kill_pid(c);
    /* case 4's launcher (the waiter's child) sleeps on: end it by name
     * would be wrong for a real launcher; here it is this exe, so the
     * harness leaves it to time out (30 s) -- it holds nothing. */

    printf("%s (%d failure%s)\n", fails ? "FAILED" : "PASSED", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
