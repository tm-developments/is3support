/* Harness for src32/pkghold.c (owner 2026-11-22: third-party SFX stubs).
 * This exe plays both sides: the launcher holding (is3_pkg_hold) and,
 * started as "child <ms> [<spawn ms>]", the programs setup leaves running
 * from the package folder.  The package folder is a fresh one under
 * %TEMP% with spaces in its name, as a self-extractor makes.
 *  A  a program from the folder: held until it ends
 *  B  it starts a second one and ends: held until the second ends
 *  C  one already running before the engine started: not held
 *  D  a program from another folder: not held
 *  E  the folder given in its 8.3 form: still matched
 *  F  another copy of the launcher (same program file): held
 *  G  _isdel.exe beside the launcher: never held
 *  H  afterwards the self-extractor deletes the folder: nothing in use
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -Wno-format-truncation -I../src32 -o pkghold.exe
 *     pkghold_test.c ../src32/pkghold.c ../src32/ansipath.c
 * usage: pkghold */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "pkghold.h"

static int runs, fails;
static void check(const char *what, int ok)
{
    runs++;
    if (!ok) fails++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

static char g_self[MAX_PATH];

static HANDLE start(const char *exe, const char *args)
{
    char cl[MAX_PATH * 2];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    snprintf(cl, sizeof cl, "\"%s\" %s", exe, args);
    if (!CreateProcessA(exe, cl, NULL, NULL, FALSE, 0, NULL, "C:\\", &si, &pi)) return NULL;
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

static int child(int argc, char **argv)
{
    DWORD ms = (DWORD)atoi(argv[2]);
    if (argc > 3) {
        HANDLE h;
        char a[32];
        snprintf(a, sizeof a, "child %s", argv[3]);
        h = start(g_self, a);
        if (h) CloseHandle(h);
    }
    Sleep(ms);
    return 0;
}

static void now(FILETIME *f)
{
    SYSTEMTIME st;
    GetSystemTime(&st);
    SystemTimeToFileTime(&st, f);
}

/* hold on dirs[0..n); returns ms held */
static DWORD held(const char *const *dirs, int n, const FILETIME *since)
{
    DWORD t = GetTickCount();
    is3_pkg_hold(dirs, n, since, NULL);
    return GetTickCount() - t;
}

int main(int argc, char **argv)
{
    char tmp[MAX_PATH], pkg[MAX_PATH - 40], other[MAX_PATH], exe[MAX_PATH], exe2[MAX_PATH];
    char shortpkg[MAX_PATH], agent[MAX_PATH], *slash, what[400];
    const char *dirs[1];
    FILETIME since;
    HANDLE h, h2;
    DWORD ms;

    GetModuleFileNameA(NULL, g_self, sizeof g_self);
    if (argc > 2 && !strcmp(argv[1], "child")) return child(argc, argv);

    GetTempPathA(sizeof tmp, tmp);
    snprintf(pkg, sizeof pkg, "%sis3 pkghold %lu", tmp, (unsigned long)GetTickCount());
    snprintf(other, sizeof other, "%s.other", pkg);
    CreateDirectoryA(pkg, NULL);
    CreateDirectoryA(other, NULL);
    snprintf(exe, sizeof exe, "%s\\GAME.EXE", pkg);
    snprintf(exe2, sizeof exe2, "%s\\notours.exe", other);
    CopyFileA(g_self, exe, FALSE);
    CopyFileA(g_self, exe2, FALSE);
    /* the children run this copy from the folder, so their own spawns
     * (B) come from the folder too */
    lstrcpyA(g_self, exe);
    dirs[0] = pkg;

    /* A */
    now(&since);
    h = start(exe, "child 1500");
    ms = held(dirs, 1, &since);
    snprintf(what, sizeof what, "A held while the program ran (%lu ms)", (unsigned long)ms);
    check(what, h && ms >= 1300);
    if (h) CloseHandle(h);

    /* B */
    now(&since);
    h = start(exe, "child 200 2500");
    ms = held(dirs, 1, &since);
    snprintf(what, sizeof what, "B held for the program it started (%lu ms)", (unsigned long)ms);
    check(what, h && ms >= 2300);
    if (h) CloseHandle(h);

    /* C */
    h = start(exe, "child 3000");
    Sleep(300);
    now(&since);
    ms = held(dirs, 1, &since);
    snprintf(what, sizeof what, "C one running before: not held (%lu ms)", (unsigned long)ms);
    check(what, h && ms < 500);
    if (h) { WaitForSingleObject(h, 5000); CloseHandle(h); }

    /* D */
    now(&since);
    h = start(exe2, "child 2000");
    ms = held(dirs, 1, &since);
    snprintf(what, sizeof what, "D another folder's program: not held (%lu ms)", (unsigned long)ms);
    check(what, h && ms < 500);
    if (h) { WaitForSingleObject(h, 5000); CloseHandle(h); }

    /* E */
    if (GetShortPathNameA(pkg, shortpkg, sizeof shortpkg) && lstrcmpiA(shortpkg, pkg)) {
        const char *sd[1];
        sd[0] = shortpkg;
        now(&since);
        h = start(exe, "child 1200");
        ms = held(sd, 1, &since);
        snprintf(what, sizeof what, "E the folder in 8.3 form (%s): held (%lu ms)", shortpkg,
                 (unsigned long)ms);
        check(what, h && ms >= 1000);
        if (h) CloseHandle(h);
    } else {
        printf("skip E (no 8.3 name on this volume)\n");
    }

    /* F: this harness's own program file, from re\ (not in the folder) */
    {
        char me[MAX_PATH];
        GetModuleFileNameA(NULL, me, sizeof me);
        now(&since);
        h = start(me, "child 1200");
        ms = held(dirs, 1, &since);
        snprintf(what, sizeof what, "F another copy of the launcher: held (%lu ms)", (unsigned long)ms);
        check(what, h && ms >= 1000);
        if (h) CloseHandle(h);

        /* G */
        lstrcpyA(agent, me);
        slash = strrchr(agent, '\\');
        if (slash) {
            lstrcpyA(slash + 1, "_isdel.exe");
            if (GetFileAttributesA(agent) == INVALID_FILE_ATTRIBUTES && CopyFileA(me, agent, TRUE)) {
                now(&since);
                h2 = start(agent, "child 2000");
                ms = held(dirs, 1, &since);
                snprintf(what, sizeof what, "G the deleter beside the launcher: not held (%lu ms)",
                         (unsigned long)ms);
                check(what, h2 && ms < 500);
                if (h2) { WaitForSingleObject(h2, 5000); CloseHandle(h2); }
                DeleteFileA(agent);
            } else {
                printf("skip G (an _isdel.exe is already there)\n");
            }
        }
    }

    /* H */
    {
        BOOL a = DeleteFileA(exe), b = RemoveDirectoryA(pkg);
        check("H the self-extractor deletes the folder afterwards", a && b);
    }
    DeleteFileA(exe2);
    RemoveDirectoryA(other);

    printf("%d checks, %d FAIL\n", runs, fails);
    if (!fails) printf("PASSED\n");
    return fails ? 1 : 0;
}
