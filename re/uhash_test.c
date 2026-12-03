/* Harness: the launcher's check of the uninstaller set before the elevated
 * engine copies it into %WINDIR% (security, owner 2026-11-27: "Yes, add
 * it"; src32/x86inject.c is3_x86_uninst).  The check reads the files
 * beside the running exe, so each scenario is a folder holding a copy of
 * this program and a copy of the shipped set; the copy runs there as a
 * child and reports.
 *   H1 the shipped set: accepted, IS3_X86_UNINST names UNINST.EXE
 *   H2 while it is held: UNINST.EXE cannot be opened for writing, renamed
 *      or deleted, version.dll cannot be replaced, the IS3.UninstLook
 *      folder cannot be renamed
 *   H3 version.dll with one byte changed: refused, variable cleared
 *   H4 UNINST.EXE.manifest missing: refused
 *   H5 IS3.UninstLook a junction to a folder holding the right files:
 *      refused (a path that could be retargeted)
 *   H6 every handle released after a refusal (the files can be changed)
 * Build (from src32/, after `make win` made uninsthash.h):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I. -o ../re/uhash.exe
 *     ../re/uhash_test.c x86inject.c is3util.c ansipath.c sha256.c -lversion
 * usage: uhash <src32 folder> <empty scratch folder in the project> */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "x86inject.h"

static int fails, runs;

static void check(int ok, const char *what)
{
    runs++;
    if (!ok) fails++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

static int exists(const char *p) { return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES; }

static void cp(const char *from, const char *dir, const char *leaf)
{
    char d[MAX_PATH];
    wsprintfA(d, "%s\\%s", dir, leaf);
    CopyFileA(from, d, FALSE);
}

/* the child: run the check here and report */
static int child(const char *mode)
{
    char path[MAX_PATH], env[MAX_PATH], self[MAX_PATH], p[MAX_PATH], q[MAX_PATH];
    int r = is3_x86_uninst(path, sizeof path);
    DWORD n = GetEnvironmentVariableA("IS3_X86_UNINST", env, sizeof env);
    HANDLE h;
    char *s;
    GetModuleFileNameA(NULL, self, sizeof self);
    s = strrchr(self, '\\');
    *s = '\0';
    if (!strcmp(mode, "good")) {
        wsprintfA(p, "%s\\UNINST.EXE", self);
        check(r == 1 && n && !lstrcmpiA(env, p), "H1 the shipped set is accepted");
        h = CreateFileA(p, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                        NULL, OPEN_EXISTING, 0, NULL);
        check(h == INVALID_HANDLE_VALUE, "H2 UNINST.EXE cannot be opened for writing");
        if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
        wsprintfA(q, "%s\\UNINST.OLD", self);
        check(!MoveFileA(p, q), "H2 UNINST.EXE cannot be renamed");
        check(!DeleteFileA(p), "H2 UNINST.EXE cannot be deleted");
        wsprintfA(p, "%s\\IS3.UninstLook\\version.dll", self);
        wsprintfA(q, "%s\\UNINST.EXE", self);
        check(!CopyFileA(q, p, FALSE), "H2 version.dll cannot be replaced");
        wsprintfA(p, "%s\\IS3.UninstLook", self);
        wsprintfA(q, "%s\\IS3.Moved", self);
        check(!MoveFileA(p, q), "H2 the IS3.UninstLook folder cannot be renamed");
        /* what the engine does with them meanwhile (x86redir.c: version
         * compare, CopyFile of the exe, the manifest and the look files) */
        wsprintfA(p, "%s\\UNINST.EXE", self);
        wsprintfA(q, "%s\\copy_uninst.exe", self);
        check(GetFileVersionInfoSizeA(p, &n) != 0, "H7 the held UNINST.EXE's version is still read");
        check(CopyFileA(p, q, FALSE) != 0, "H7 the held UNINST.EXE still copies");
        wsprintfA(p, "%s\\IS3.UninstLook\\version.dll", self);
        wsprintfA(q, "%s\\copy_version.dll", self);
        check(CopyFileA(p, q, FALSE) != 0, "H7 the held version.dll still copies");
        wsprintfA(p, "%s\\UNINST.EXE.manifest", self);
        wsprintfA(q, "%s\\copy.manifest", self);
        check(CopyFileA(p, q, FALSE) != 0, "H7 the held manifest still copies");
    } else {
        check(r == 0 && n == 0, mode);
        wsprintfA(p, "%s\\UNINST.EXE", self);
        h = CreateFileA(p, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
        check(h != INVALID_HANDLE_VALUE, "H6 released after the refusal (UNINST.EXE writable)");
        if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    }
    return fails ? 1 : 0;
}

static int run_in(const char *dir, const char *mode)
{
    char exe[MAX_PATH], self[MAX_PATH], cmd[2 * MAX_PATH];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD rc = 1;
    GetModuleFileNameA(NULL, self, sizeof self);
    wsprintfA(exe, "%s\\uhash.exe", dir);
    CopyFileA(self, exe, FALSE);
    wsprintfA(cmd, "\"%s\" -child \"%s\"", exe, mode);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(exe, cmd, NULL, NULL, TRUE, 0, NULL, dir, &si, &pi)) return 0;
    WaitForSingleObject(pi.hProcess, 30000);
    GetExitCodeProcess(pi.hProcess, &rc);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return rc == 0;
}

/* a folder with the shipped set */
static void make_set(const char *src, const char *dir, const char *uninstx)
{
    char s[MAX_PATH], d[MAX_PATH];
    CreateDirectoryA(dir, NULL);
    cp(uninstx, dir, "UNINST.EXE");
    wsprintfA(s, "%s\\UNINST.EXE.manifest", src);
    cp(s, dir, "UNINST.EXE.manifest");
    wsprintfA(d, "%s\\IS3.UninstLook", dir);
    CreateDirectoryA(d, NULL);
    wsprintfA(s, "%s\\IS3.UninstLook\\version.dll", src);
    cp(s, d, "version.dll");
    wsprintfA(s, "%s\\IS3.UninstLook\\IS3.UninstLook.manifest", src);
    cp(s, d, "IS3.UninstLook.manifest");
}

static int junction(const char *link, const char *target)
{
    char cmd[3 * MAX_PATH], sys[MAX_PATH], exe[MAX_PATH];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD rc = 1;
    GetSystemDirectoryA(sys, sizeof sys);
    wsprintfA(exe, "%s\\cmd.exe", sys);
    wsprintfA(cmd, "\"%s\" /c mklink /J \"%s\" \"%s\" >nul", exe, link, target);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(exe, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) return 0;
    WaitForSingleObject(pi.hProcess, 10000);
    GetExitCodeProcess(pi.hProcess, &rc);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return rc == 0 && exists(link);
}

int main(int argc, char **argv)
{
    char src[MAX_PATH], base[MAX_PATH], dir[MAX_PATH], p[MAX_PATH], uninstx[MAX_PATH];
    HANDLE h;
    DWORD w;
    unsigned char b;

    if (argc == 3 && !strcmp(argv[1], "-child")) return child(argv[2]);
    if (argc < 3) { printf("usage: uhash <src32 folder> <scratch folder>\n"); return 2; }
    GetFullPathNameA(argv[1], sizeof src, src, NULL);
    GetFullPathNameA(argv[2], sizeof base, base, NULL);
    CreateDirectoryA(base, NULL);
    wsprintfA(uninstx, "%s\\..\\UNINST.EXE", src);       /* UNINSTX, as `make` hashed it */

    wsprintfA(dir, "%s\\good", base);
    make_set(src, dir, uninstx);
    check(run_in(dir, "good"), "H1 / H2 (child)");

    wsprintfA(dir, "%s\\tampered", base);
    make_set(src, dir, uninstx);
    wsprintfA(p, "%s\\IS3.UninstLook\\version.dll", dir);
    h = CreateFileA(p, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    SetFilePointer(h, 0x200, NULL, FILE_BEGIN);
    ReadFile(h, &b, 1, &w, NULL);
    b ^= 0x5A;
    SetFilePointer(h, 0x200, NULL, FILE_BEGIN);
    WriteFile(h, &b, 1, &w, NULL);
    CloseHandle(h);
    check(run_in(dir, "H3 version.dll one byte changed: refused, variable cleared"), "H3 (child)");

    wsprintfA(dir, "%s\\nomanifest", base);
    make_set(src, dir, uninstx);
    wsprintfA(p, "%s\\UNINST.EXE.manifest", dir);
    DeleteFileA(p);
    check(run_in(dir, "H4 UNINST.EXE.manifest missing: refused"), "H4 (child)");

    wsprintfA(dir, "%s\\junction", base);
    make_set(src, dir, uninstx);
    wsprintfA(p, "%s\\IS3.UninstLook", dir);
    {
        char real[MAX_PATH];
        wsprintfA(real, "%s\\real_look", base);
        CreateDirectoryA(real, NULL);
        wsprintfA(uninstx, "%s\\version.dll", p);
        { char d2[MAX_PATH]; wsprintfA(d2, "%s\\version.dll", real); CopyFileA(uninstx, d2, FALSE); }
        wsprintfA(uninstx, "%s\\IS3.UninstLook.manifest", p);
        { char d2[MAX_PATH]; wsprintfA(d2, "%s\\IS3.UninstLook.manifest", real); CopyFileA(uninstx, d2, FALSE); }
        wsprintfA(uninstx, "%s\\version.dll", p); DeleteFileA(uninstx);
        wsprintfA(uninstx, "%s\\IS3.UninstLook.manifest", p); DeleteFileA(uninstx);
        RemoveDirectoryA(p);
        if (!junction(p, real)) check(0, "H5 setup (mklink /J)");
        else check(run_in(dir, "H5 IS3.UninstLook a junction: refused"), "H5 (child)");
    }

    printf("%d run, %d FAIL\n", runs, fails);
    return fails ? 1 : 0;
}
