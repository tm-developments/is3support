/* Harness: the private extraction folder's pin (tempdir.c
 * is3_pin_private_dir; 2026-11-27 night, owner: extraction back to %TEMP%,
 * pinned).  Unelevated, on the host; junctions by mklink /J.
 *   P1 the pinned folder cannot be renamed (an unelevated program's swap)
 *   P2 nor can the folder above it (%TEMP% in the real run)
 *   P3 once the pin is closed both rename again (the control: P1 / P2 are
 *      the pin's doing)
 *   P4 a junction in the folder's place is refused (no pin)
 *   P5 with admin_owner set, a folder this (unelevated) user owns is
 *      refused: a folder swapped in before the pin is not taken
 *   P6 without admin_owner the same folder is pinned (XP / UAC off)
 *   P7 a file in the folder's place is refused
 *   P8 the weak pin SEC1's sd_begin used (FILE_READ_ATTRIBUTES only) does
 *      NOT stop a rename: why x86redir.c now asks FILE_LIST_DIRECTORY
 * Build (from re/, w64devkit first on PATH):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I../src32 -o pindir.exe
 *     pindir_test.c ../src32/tempdir.c ../src32/is3util.c
 * usage: pindir <empty scratch folder inside the project> */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "tempdir.h"

static int fails, runs;

static void check(int ok, const char *what)
{
    runs++;
    if (!ok) fails++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

static void join(char *d, const char *a, const char *b)
{
    lstrcpyA(d, a);
    lstrcatA(d, "\\");
    lstrcatA(d, b);
}

static int junction(const char *link, const char *target)
{
    char cmd[3 * MAX_PATH + 64], exe[MAX_PATH + 16];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD rc = 1;
    GetSystemDirectoryA(exe, MAX_PATH);
    lstrcatA(exe, "\\cmd.exe");
    wsprintfA(cmd, "\"%s\" /c mklink /J \"%s\" \"%s\" >nul", exe, link, target);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(exe, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi))
        return 0;
    WaitForSingleObject(pi.hProcess, 10000);
    GetExitCodeProcess(pi.hProcess, &rc);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return rc == 0;
}

int main(int argc, char **argv)
{
    char base[MAX_PATH], up[MAX_PATH], dir[MAX_PATH], up2[MAX_PATH], dir2[MAX_PATH];
    char tgt[MAX_PATH], jn[MAX_PATH], fil[MAX_PATH];
    HANDLE h;

    if (argc < 2) { printf("usage: pindir <empty scratch folder>\n"); return 2; }
    if (!GetFullPathNameA(argv[1], sizeof base, base, NULL)) return 2;
    CreateDirectoryA(base, NULL);

    join(up, base, "up");          /* plays %TEMP% */
    join(dir, up, "_is3TEST0001"); /* plays the private folder */
    join(up2, base, "up-renamed");
    join(dir2, up, "_is3TEST0001-renamed");
    CreateDirectoryA(up, NULL);
    CreateDirectoryA(dir, NULL);

    h = is3_pin_private_dir(dir, 0);
    check(h != INVALID_HANDLE_VALUE, "P6 a folder of this user is pinned without admin_owner");
    check(!MoveFileA(dir, dir2), "P1 the pinned folder cannot be renamed");
    check(!MoveFileA(up, up2), "P2 the folder above it cannot be renamed");
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    {
        int a = MoveFileA(dir, dir2), b;
        if (a) MoveFileA(dir2, dir);
        b = MoveFileA(up, up2);
        if (b) MoveFileA(up2, up);
        check(a && b, "P3 after the pin is closed both rename again");
    }

    h = is3_pin_private_dir(dir, 1);
    check(h == INVALID_HANDLE_VALUE, "P5 admin_owner: a folder this unelevated user owns is refused");
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);

    join(tgt, base, "victim");
    join(jn, up, "_is3TEST0002");
    CreateDirectoryA(tgt, NULL);
    if (junction(jn, tgt)) {
        h = is3_pin_private_dir(jn, 0);
        check(h == INVALID_HANDLE_VALUE, "P4 a junction in the folder's place is refused");
        if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
        RemoveDirectoryA(jn);
    } else {
        check(0, "P4 (mklink /J failed)");
    }

    join(fil, up, "_is3TEST0003");
    {
        HANDLE f = CreateFileA(fil, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    }
    h = is3_pin_private_dir(fil, 0);
    check(h == INVALID_HANDLE_VALUE, "P7 a file in the folder's place is refused");
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    DeleteFileA(fil);

    h = CreateFileA(dir, FILE_READ_ATTRIBUTES | SYNCHRONIZE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                    NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    {
        int moved = MoveFileA(dir, dir2);
        check(h != INVALID_HANDLE_VALUE && moved,
              "P8 a FILE_READ_ATTRIBUTES-only handle does not stop a rename (SEC1's weak pin)");
        if (moved) MoveFileA(dir2, dir);
    }
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);

    RemoveDirectoryA(dir);
    RemoveDirectoryA(up);
    RemoveDirectoryA(tgt);
    RemoveDirectoryA(base);
    printf("%d run, %d FAIL\n", runs, fails);
    return fails ? 1 : 0;
}
