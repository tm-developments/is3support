/* Harness for is3_isdel_sweep_stale (2026-11-16, owner: leftover private
 * _is3XXXXXXXX folders).  Builds a base folder of cases, runs the sweep,
 * checks what went and what stayed.
 * Build (from re/, w64devkit first on PATH):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -O2 -I../src32
 *     -o sweep.exe sweep_test.c ../src32/isdel.c ../src32/privtree.c ../src32/is3util.c
 *     ../src32/ansipath.c
 * usage: sweep <empty scratch folder inside the project>
 *        (sweep -sleep: child mode, waits 20 s; the "running exe" case)
 *        sweep -base <dir>: one real sweep of <dir> (elevated for the
 *        launcher's admin-only folders), prints the count */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "isdel.h"

static int fails, runs;
static char base[200];

static void check(int cond, const char *what)
{
    runs++;
    if (!cond) fails++;
    printf("%s %s\n", cond ? "ok  " : "FAIL", what);
}

static void path(char *out, const char *a, const char *b)
{
    if (b) snprintf(out, MAX_PATH, "%s\\%s\\%s", base, a, b);
    else   snprintf(out, MAX_PATH, "%s\\%s", base, a);
}

static int exists(const char *p)
{
    return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES;
}

static void mkfile(const char *dir, const char *name)
{
    char p[MAX_PATH];
    HANDLE h;
    path(p, dir, name);
    h = CreateFileA(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD w;
        WriteFile(h, "x", 1, &w, NULL);
        CloseHandle(h);
    }
}

static void mkdir_(const char *dir)
{
    char p[MAX_PATH];
    path(p, dir, NULL);
    CreateDirectoryA(p, NULL);
}

/* Creation and last write of a folder (or junction itself) set back. */
static void age(const char *dir, int minutes)
{
    char p[MAX_PATH];
    FILETIME ft;
    ULARGE_INTEGER u;
    HANDLE h;
    path(p, dir, NULL);
    GetSystemTimeAsFileTime(&ft);
    u.LowPart = ft.dwLowDateTime;
    u.HighPart = ft.dwHighDateTime;
    u.QuadPart -= (ULONGLONG)minutes * 60ULL * 10000000ULL;
    ft.dwLowDateTime = u.LowPart;
    ft.dwHighDateTime = u.HighPart;
    h = CreateFileA(p, FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE |
                    FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                    FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (h == INVALID_HANDLE_VALUE) { printf("     (age %s failed %lu)\n", dir, GetLastError()); return; }
    SetFileTime(h, &ft, NULL, &ft);
    CloseHandle(h);
}

static int run(const char *cmd)
{
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char c[1024];
    DWORD rc = 1;
    strcpy(c, cmd);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(NULL, c, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi))
        return -1;
    WaitForSingleObject(pi.hProcess, 10000);
    GetExitCodeProcess(pi.hProcess, &rc);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return (int)rc;
}

int main(int argc, char **argv)
{
    char p[MAX_PATH], q[MAX_PATH], self[MAX_PATH], cmd[1024];
    HANDLE held, held2;
    HMODULE dll;
    PROCESS_INFORMATION child;
    STARTUPINFOA si;
    int i, n;

    if (argc > 1 && !strcmp(argv[1], "-sleep")) { Sleep(20000); return 0; }
    if (argc > 2 && !strcmp(argv[1], "-base")) {   /* sweep a real base once */
        printf("swept %d folder(s) under %s\n", is3_isdel_sweep_stale(argv[2]), argv[2]);
        return 0;
    }
    if (argc < 2) { printf("usage: sweep <scratch folder>\n"); return 2; }
    if (!GetFullPathNameA(argv[1], sizeof base, base, NULL)) return 2;
    CreateDirectoryA(base, NULL);
    GetModuleFileNameA(NULL, self, sizeof self);

    /* A: stale, three plain files -> removed */
    mkdir_("_is3AAAAAAA1");
    mkfile("_is3AAAAAAA1", "_ins0432._mp");
    mkfile("_is3AAAAAAA1", "_IS3X86.DLL");
    mkfile("_is3AAAAAAA1", "_ins0432._mp.manifest");
    age("_is3AAAAAAA1", 60);
    /* B: stale and empty -> removed */
    mkdir_("_is3bbbbbbb2");
    age("_is3bbbbbbb2", 60);
    /* C: fresh (2 min) -> kept */
    mkdir_("_is3CCCCCCC3");
    mkfile("_is3CCCCCCC3", "_ins0432._mp");
    age("_is3CCCCCCC3", 2);
    /* C2: just under the limit (9 min) -> kept */
    mkdir_("_is3CCCCCCC4");
    mkfile("_is3CCCCCCC4", "_ins0432._mp");
    age("_is3CCCCCCC4", 9);
    /* D: stale, one file held open by us (share read) -> kept whole */
    mkdir_("_is3DDDDDDD4");
    mkfile("_is3DDDDDDD4", "_ins0432._mp");
    mkfile("_is3DDDDDDD4", "_wutl95.DLL");
    age("_is3DDDDDDD4", 60);
    path(p, "_is3DDDDDDD4", "_wutl95.DLL");
    held = CreateFileA(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    /* E: stale, a running exe inside -> kept whole */
    mkdir_("_is3EEEEEEE5");
    path(p, "_is3EEEEEEE5", "_ins0432._mp");
    CopyFileA(self, p, FALSE);
    mkfile("_is3EEEEEEE5", "_inz0432._mp");
    age("_is3EEEEEEE5", 60);
    sprintf(cmd, "\"%s\" -sleep", p);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    memset(&child, 0, sizeof child);
    CreateProcessA(p, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &child);
    /* F: stale, a DLL loaded by us -> kept whole */
    mkdir_("_is3FFFFFFF6");
    path(p, "_is3FFFFFFF6", "_IS3X86.DLL");
    GetSystemDirectoryA(q, sizeof q);
    strcat(q, "\\version.dll");
    CopyFileA(q, p, FALSE);
    mkfile("_is3FFFFFFF6", "_ins0432._mp");
    age("_is3FFFFFFF6", 60);
    dll = LoadLibraryA(p);
    /* G: stale, holds a subfolder -> kept */
    mkdir_("_is3A0A0A0A7");
    mkfile("_is3A0A0A0A7", "_ins0432._mp");
    path(p, "_is3A0A0A0A7", "sub");
    CreateDirectoryA(p, NULL);
    age("_is3A0A0A0A7", 60);
    /* H: names that are not ours -> kept */
    mkdir_("_is3ABCDEFG8");   mkfile("_is3ABCDEFG8", "x"); age("_is3ABCDEFG8", 60);
    mkdir_("_is3123456789");  mkfile("_is3123456789", "x"); age("_is3123456789", 60);
    mkdir_("_is3ABCD");       mkfile("_is3ABCD", "x");     age("_is3ABCD", 60);
    mkdir_("x_is312345678");  mkfile("x_is312345678", "x"); age("x_is312345678", 60);
    /* I: a plain FILE with our name -> kept */
    path(p, "_is312345678", NULL);
    {   HANDLE h = CreateFileA(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
    /* J: a junction with our name onto a folder of files -> nothing in
     * the target is touched, junction kept */
    mkdir_("target");
    mkfile("target", "precious.txt");
    path(p, "_is3DEADBEE0", NULL);
    path(q, "target", NULL);
    sprintf(cmd, "cmd /c mklink /J \"%s\" \"%s\" >nul", p, q);
    i = run(cmd);
    if (i != 0) printf("     (mklink /J rc %d)\n", i);
    age("_is3DEADBEE0", 60);
    /* K: 33 files -> kept (cap) */
    mkdir_("_is3ABABABA9");
    for (i = 0; i < 33; i++) { char nm[16]; sprintf(nm, "f%02d", i); mkfile("_is3ABABABA9", nm); }
    age("_is3ABABABA9", 60);

    /* L .. P: the engine's own support folders (2026-11-30, owner's XP x64:
     * four old folders with an _ISTMP0.DIR) */
    mkdir_("_is3A1A1A1A1");                              /* L: removed, read-only and nested too */
    mkdir_("_is3A1A1A1A1\\_ISTMP0.DIR");
    mkdir_("_is3A1A1A1A1\\_ISTMP0.DIR\\deep");
    mkfile("_is3A1A1A1A1", "_INS0432._MP");
    mkfile("_is3A1A1A1A1\\_ISTMP0.DIR", "sysinf.dll");
    mkfile("_is3A1A1A1A1\\_ISTMP0.DIR\\deep", "x.txt");
    path(p, "_is3A1A1A1A1\\_ISTMP0.DIR\\deep", "x.txt");
    SetFileAttributesA(p, FILE_ATTRIBUTE_READONLY);
    age("_is3A1A1A1A1", 60);
    mkdir_("_is3A2A2A2A2"); mkdir_("_is3A2A2A2A2\\_ISTMP0.DIR"); age("_is3A2A2A2A2", 60);   /* M: empty one */
    mkdir_("_is3A3A3A3A3"); mkdir_("_is3A3A3A3A3\\_ISTMP0.DIR");                           /* N: in use */
    mkfile("_is3A3A3A3A3", "_INS0432._MP");
    mkfile("_is3A3A3A3A3\\_ISTMP0.DIR", "a.dll");
    mkfile("_is3A3A3A3A3\\_ISTMP0.DIR", "b.dll");
    path(p, "_is3A3A3A3A3\\_ISTMP0.DIR", "b.dll");
    held2 = CreateFileA(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    age("_is3A3A3A3A3", 60);
    mkdir_("_is3A4A4A4A4"); mkdir_("_is3A4A4A4A4\\_ISTMP0.DIR");                           /* O: a junction in it */
    mkfile("_is3A4A4A4A4\\_ISTMP0.DIR", "a.dll");
    path(p, "_is3A4A4A4A4\\_ISTMP0.DIR", "j");
    path(q, "target", NULL);
    sprintf(cmd, "cmd /c mklink /J \"%s\" \"%s\" >nul", p, q);
    run(cmd);
    age("_is3A4A4A4A4", 60);
    path(p, "_is3A5A5A5A5", NULL); mkdir_("_is3A5A5A5A5");                                 /* P: itself a junction */
    path(p, "_is3A5A5A5A5", "_ISTMP0.DIR");
    sprintf(cmd, "cmd /c mklink /J \"%s\" \"%s\" >nul", p, q);
    run(cmd);
    age("_is3A5A5A5A5", 60);
    mkdir_("_is3A6A6A6A6"); mkdir_("_is3A6A6A6A6\\_ISTMPX.DIR"); age("_is3A6A6A6A6", 60);   /* Q: not its name */

    n = is3_isdel_sweep_stale(base);
    printf("swept %d folder(s)\n", n);
    path(p, "_is3A1A1A1A1", NULL); check(!exists(p), "L support folder, nested and read-only, removed with its folder");
    path(p, "_is3A2A2A2A2", NULL); check(!exists(p), "M empty support folder removed");
    path(p, "_is3A3A3A3A3\\_ISTMP0.DIR", "a.dll"); check(exists(p), "N a file in use: all of it kept");
    path(p, "_is3A3A3A3A3", "_INS0432._MP"); check(exists(p), "N and the folder's own files");
    path(p, "_is3A4A4A4A4\\_ISTMP0.DIR", "a.dll"); check(exists(p), "O a junction inside: all kept");
    path(p, "_is3A5A5A5A5", "_ISTMP0.DIR"); check(exists(p), "P a junction by that name kept");
    path(p, "_is3A6A6A6A6", "_ISTMPX.DIR"); check(exists(p), "Q another name kept");

    path(p, "_is3AAAAAAA1", NULL); check(!exists(p), "A stale folder with 3 files removed");
    path(p, "_is3bbbbbbb2", NULL); check(!exists(p), "B stale empty folder removed (lower-case hex)");
    path(p, "_is3CCCCCCC3", "_ins0432._mp"); check(exists(p), "C fresh (2 min) folder kept");
    path(p, "_is3CCCCCCC4", "_ins0432._mp"); check(exists(p), "C2 9-minute folder kept");
    path(p, "_is3DDDDDDD4", "_ins0432._mp"); check(exists(p), "D open file: other files kept too");
    path(p, "_is3DDDDDDD4", "_wutl95.DLL");  check(exists(p), "D open file kept");
    path(p, "_is3EEEEEEE5", "_ins0432._mp"); check(child.hProcess && exists(p), "E running exe kept");
    path(p, "_is3EEEEEEE5", "_inz0432._mp"); check(exists(p), "E sibling of running exe kept");
    path(p, "_is3FFFFFFF6", "_IS3X86.DLL");  check(dll && exists(p), "F loaded DLL kept");
    path(p, "_is3FFFFFFF6", "_ins0432._mp"); check(exists(p), "F sibling of loaded DLL kept");
    path(p, "_is3A0A0A0A7", "_ins0432._mp"); check(exists(p), "G folder with a subfolder kept");
    path(p, "_is3ABCDEFG8", "x");  check(exists(p), "H non-hex name kept");
    path(p, "_is3123456789", "x"); check(exists(p), "H 9-digit name kept");
    path(p, "_is3ABCD", "x");      check(exists(p), "H short name kept");
    path(p, "x_is312345678", "x"); check(exists(p), "H prefixed name kept");
    path(p, "_is312345678", NULL); check(exists(p), "I plain file with our name kept");
    path(p, "target", "precious.txt"); check(exists(p), "J junction target's file untouched");
    path(p, "_is3DEADBEE0", NULL); check(exists(p), "J junction kept");
    path(p, "_is3ABABABA9", "f00"); check(exists(p), "K 33-file folder kept");
    check(n == 4, "exactly four folders reported");

    /* Once nothing is busy, D / E / F go on the next sweep. */
    if (held != INVALID_HANDLE_VALUE) CloseHandle(held);
    if (held2 != INVALID_HANDLE_VALUE) CloseHandle(held2);
    age("_is3A3A3A3A3", 60);
    if (dll) FreeLibrary(dll);
    if (child.hProcess) {
        TerminateProcess(child.hProcess, 0);
        WaitForSingleObject(child.hProcess, 5000);
        CloseHandle(child.hProcess);
        CloseHandle(child.hThread);
    }
    Sleep(200);
    age("_is3DDDDDDD4", 60); age("_is3EEEEEEE5", 60); age("_is3FFFFFFF6", 60);
    n = is3_isdel_sweep_stale(base);
    path(p, "_is3DDDDDDD4", NULL); check(!exists(p), "D removed once the file is closed");
    path(p, "_is3EEEEEEE5", NULL); check(!exists(p), "E removed once the exe has ended");
    path(p, "_is3FFFFFFF6", NULL); check(!exists(p), "F removed once the DLL is unloaded");
    path(p, "_is3A3A3A3A3", NULL); check(!exists(p), "N removed once the file is closed");
    check(n == 4, "second sweep reports four");

    printf("%d/%d passed, %d failure(s)\n", runs - fails, runs, fails);
    return fails ? 1 : 0;
}
