/* Harness: the delete guard (security review 2026-11-27; x86redir.c
 * sd_begin, reached through uf_DeleteFileA / uf_RemoveDirectoryA in the
 * uninstaller's look DLL and rd_* in is3x86.dll).  The elevated engine and
 * UNINST.EXE delete by path; a folder on the way swapped for a junction by
 * an unelevated program must not lead the delete elsewhere.
 * This program plays UNINST.EXE: it loads the look DLL by its path (no
 * IS3LookOnly export, so the DLL patches this exe's imports as it does
 * UNINST.EXE's), then deletes through its own DeleteFileA /
 * RemoveDirectoryA imports:
 *   D1 a plain file and an empty folder are deleted as before
 *   D2 a file reached through a junction (a user-made one, above it) is
 *      refused: the target file stays, the call fails ERROR_ACCESS_DENIED
 *   D3 an empty folder reached the same way stays
 *   D4 a path through Windows' own junction (C:\Documents and Settings,
 *      SYSTEM-owned) is still deleted
 *   D5 deleting a junction itself removes only the link
 * 2026-11-27: with the look DLL 7/7; unguarded ("-") 3 FAIL (D2 x2, D3).
 * Build (from re/, w64devkit first on PATH):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o sdguard.exe sdguard_test.c
 * usage: sdguard <IS3.UninstLook\version.dll> <empty scratch folder in the project>
 *        (without the DLL path argument "-": the same cases unguarded, to
 *        show which fail without the guard) */
#include <windows.h>
#include <stdio.h>
#include <string.h>

static int fails, runs;
static char base[MAX_PATH];

static void check(int ok, const char *what)
{
    runs++;
    if (!ok) fails++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

static int exists(const char *p) { return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES; }

static void mkfile(const char *p)
{
    HANDLE h = CreateFileA(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    DWORD w;
    if (h != INVALID_HANDLE_VALUE) { WriteFile(h, "x", 1, &w, NULL); CloseHandle(h); }
}

static int junction(const char *link, const char *target)
{
    char cmd[3 * MAX_PATH + 64], sys[MAX_PATH], exe[MAX_PATH + 16];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD rc = 1;
    GetSystemDirectoryA(sys, MAX_PATH);
    lstrcpyA(exe, sys);
    lstrcatA(exe, "\\cmd.exe");
    wsprintfA(cmd, "\"%s\" /c mklink /J \"%s\" \"%s\" >nul", exe, link, target);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(exe, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi))
        return 0;
    WaitForSingleObject(pi.hProcess, 10000);
    GetExitCodeProcess(pi.hProcess, &rc);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return rc == 0 && exists(link);
}

static void at(char *out, const char *leaf)
{
    lstrcpyA(out, base);
    lstrcatA(out, "\\");
    lstrcatA(out, leaf);
}

int main(int argc, char **argv)
{
    char a[MAX_PATH], b[MAX_PATH], j[MAX_PATH], v[MAX_PATH], p[MAX_PATH];
    char prof[MAX_PATH], user[128], dsp[MAX_PATH];
    DWORD n;
    BOOL r;
    int guarded;

    if (argc < 3) { printf("usage: sdguard <look DLL | -> <scratch folder>\n"); return 2; }
    if (!GetFullPathNameA(argv[2], sizeof base, base, NULL)) return 2;
    CreateDirectoryA(base, NULL);
    guarded = strcmp(argv[1], "-") != 0;
    if (guarded && !LoadLibraryA(argv[1])) { printf("cannot load %s\n", argv[1]); return 2; }
    printf("-- %s\n", guarded ? "with the look DLL" : "unguarded");

    /* D1 */
    at(a, "d1.txt"); mkfile(a);
    at(b, "d1dir"); CreateDirectoryA(b, NULL);
    check(DeleteFileA(a) && !exists(a), "D1 a plain file is deleted");
    check(RemoveDirectoryA(b) && !exists(b), "D1 an empty folder is removed");

    /* D2 / D3: base\victim holds GAME.DLL and an empty Group; base\inst is
     * a junction to it (as a swapped install folder would be) */
    at(v, "victim"); CreateDirectoryA(v, NULL);
    lstrcpyA(p, v); lstrcatA(p, "\\GAME.DLL"); mkfile(p);
    lstrcpyA(p, v); lstrcatA(p, "\\Group"); CreateDirectoryA(p, NULL);
    at(j, "inst");
    if (!junction(j, v)) { check(0, "D2 setup (mklink /J)"); return 1; }
    lstrcpyA(p, j); lstrcatA(p, "\\GAME.DLL");
    SetLastError(0);
    r = DeleteFileA(p);
    n = GetLastError();
    lstrcpyA(a, v); lstrcatA(a, "\\GAME.DLL");
    check(exists(a), "D2 a file through a user-made junction: the target stays");
    check(!r && n == ERROR_ACCESS_DENIED, "D2 the call fails with ERROR_ACCESS_DENIED");
    lstrcpyA(p, j); lstrcatA(p, "\\Group");
    RemoveDirectoryA(p);
    lstrcpyA(a, v); lstrcatA(a, "\\Group");
    check(exists(a), "D3 an empty folder through the junction stays");

    /* D5: the junction itself */
    check(RemoveDirectoryA(j) && !exists(j) && exists(v), "D5 deleting a junction removes only the link");

    /* D4: through C:\Documents and Settings (Windows' own, SYSTEM-owned) */
    n = GetEnvironmentVariableA("USERPROFILE", prof, sizeof prof);
    lstrcpyA(user, prof + (n ? (strrchr(prof, '\\') - prof) + 1 : 0));
    wsprintfA(dsp, "C:\\Documents and Settings\\%s", user);
    if (n && exists(dsp)) {
        char real[MAX_PATH];
        wsprintfA(real, "%s\\sdguard_d4.tmp", prof);
        mkfile(real);
        wsprintfA(p, "%s\\sdguard_d4.tmp", dsp);
        check(DeleteFileA(p) && !exists(real), "D4 a path through Windows' own junction is deleted");
        DeleteFileA(real);
    } else {
        printf("skip D4 (no C:\\Documents and Settings)\n");
    }

    printf("%d run, %d FAIL\n", runs, fails);
    return fails ? 1 : 0;
}
