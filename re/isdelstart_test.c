/* Harness for the standalone deleter (owner decision 2026-11-17):
 * is3_isdel_start_agent() must start _isdel.exe from the launcher's own
 * folder, and start nothing when that file is missing or will not start
 * (owner 2026-11-17: no "-isdel" fallback any more) -- never an
 * _ISDEL.EXE from the working folder (a package's 16-bit one).  The agent quits by itself on its first tick
 * (3 s) when %WINDIR%\_delis43.ini is absent, as on a machine with no
 * install running; the harness refuses to run if that file exists.
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -D_WIN32_WINNT=0x0600
 *     -I../src32 -o isdelstart.exe isdelstart_test.c ../src32/isdel.c ../src32/privtree.c
 *     ../src32/is3util.c ../src32/ansipath.c
 * usage: isdelstart <scratch dir> <built _isdel.exe> */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "isdel.h"

static int runs, fails;

static void check(const char *what, int ok)
{
    runs++;
    if (!ok) fails++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

/* Wait for the agent's window; return its process's image path. */
static int agent_image(char *out, DWORD n, DWORD *pid)
{
    int i;
    for (i = 0; i < 100; i++) {
        HWND h = FindWindowA("isdelete", "InstallSHIELD Delete");
        if (h) {
            HANDLE p;
            GetWindowThreadProcessId(h, pid);
            p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, *pid);
            if (!p) return 0;
            if (!QueryFullProcessImageNameA(p, 0, out, &n)) n = 0;
            CloseHandle(p);
            return n != 0;
        }
        Sleep(50);
    }
    return 0;
}

static int agent_gone(DWORD pid)
{
    HANDLE p = OpenProcess(SYNCHRONIZE, FALSE, pid);
    DWORD r;
    if (!p) return 1;
    r = WaitForSingleObject(p, 10000);
    CloseHandle(p);
    return r == WAIT_OBJECT_0;
}

/* Run "<launcher> start" in dir cwd and report which image the agent is. */
static int one(const char *launcher, const char *cwd, char *img, DWORD n)
{
    char cl[MAX_PATH + 16];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD pid = 0;
    int ok;
    sprintf(cl, "\"%s\" start", launcher);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(launcher, cl, NULL, NULL, FALSE, 0, NULL, cwd, &si, &pi)) return 0;
    WaitForSingleObject(pi.hProcess, 10000);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    img[0] = '\0';
    ok = agent_image(img, n, &pid);
    printf("     agent: %s\n", ok ? img : "(none)");
    if (ok) check("     ... and it quits by itself (no _delis43.ini)", agent_gone(pid));
    return ok;
}

int main(int argc, char **argv)
{
    char self[MAX_PATH], dir[MAX_PATH], launcher[MAX_PATH], agent[MAX_PATH];
    char cwd[MAX_PATH], decoy[MAX_PATH], img[MAX_PATH], windir[MAX_PATH], p[MAX_PATH];
    FILE *f;

    if (argc == 2 && !strcmp(argv[1], "start")) return is3_isdel_start_agent() ? 0 : 1;
    if (argc != 3) {
        printf("usage: isdelstart <scratch dir> <built _isdel.exe>\n");
        return 2;
    }
    GetWindowsDirectoryA(windir, sizeof windir);
    sprintf(p, "%s\\_delis43.ini", windir);
    if (GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES) {
        printf("%s exists: an install may be running; not testing\n", p);
        return 2;
    }
    if (FindWindowA("isdelete", "InstallSHIELD Delete")) {
        printf("an agent is already running; not testing\n");
        return 2;
    }
    GetModuleFileNameA(NULL, self, sizeof self);
    lstrcpynA(dir, argv[1], sizeof dir);
    sprintf(launcher, "%s\\launcher.exe", dir);
    sprintf(agent, "%s\\_isdel.exe", dir);
    sprintf(cwd, "%s\\pkg", dir);
    sprintf(decoy, "%s\\_ISDEL.EXE", cwd);
    CreateDirectoryA(dir, NULL);
    CreateDirectoryA(cwd, NULL);
    if (!CopyFileA(self, launcher, FALSE)) { printf("cannot copy the launcher stand-in\n"); return 2; }

    /* A: _isdel.exe beside the launcher. */
    if (!CopyFileA(argv[2], agent, FALSE)) { printf("cannot copy %s\n", argv[2]); return 2; }
    check("A _isdel.exe beside the launcher is the agent",
          one(launcher, NULL, img, sizeof img) && !lstrcmpiA(img, agent));

    /* B: missing: no agent (no "-isdel" fallback). */
    DeleteFileA(agent);
    check("B missing: no agent started", !one(launcher, NULL, img, sizeof img));

    /* C: present but not a program: fallback. */
    if ((f = fopen(agent, "wb")) != NULL) { fputs("not a program", f); fclose(f); }
    check("C unstartable _isdel.exe: no agent started", !one(launcher, NULL, img, sizeof img));
    DeleteFileA(agent);

    /* D: an _ISDEL.EXE in the working folder (the package's) is never
     * used, even a startable one. */
    CopyFileA(argv[2], decoy, FALSE);
    check("D working folder's _ISDEL.EXE ignored: no agent started",
          !one(launcher, cwd, img, sizeof img));
    DeleteFileA(decoy);

    /* E: a folder named _isdel.exe beside the launcher: fallback. */
    CreateDirectoryA(agent, NULL);
    check("E a folder named _isdel.exe: no agent started", !one(launcher, NULL, img, sizeof img));
    RemoveDirectoryA(agent);

    DeleteFileA(launcher);
    RemoveDirectoryA(cwd);
    RemoveDirectoryA(dir);
    printf("%d/%d passed\n", runs - fails, runs);
    return fails ? 1 : 0;
}
