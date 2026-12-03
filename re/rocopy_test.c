/* Harness for RC52z12: the uninstaller look's copy over read-only files
 * (src32/ulookcopy.c is3_copy_writable, used by x86redir.c uninst_look).
 * XP SP0 field round 2026-11-25 (owner): %WINDIR%\IS3.UninstLook held
 * read-only copies, the next install's CopyFile failed (access denied),
 * and UNINST.EXE.manifest was written without the look.
 *   S  stock CopyFileA, as uninst_look used it: a read-only source makes
 *      a read-only copy, and the second copy over it fails (the bug;
 *      these two lines show it, they PASS when the bug is reproduced)
 *   1  read-only source, first copy: succeeds, copy NOT read-only
 *   2  the same again over it: succeeds
 *   3  a destination left read-only + hidden (the owner's hand copy):
 *      replaced, the new contents in place, not read-only
 *   4  a missing source: fails (uninst_look's failure path unchanged)
 * Build (from re/, w64devkit):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o rocopy.exe
 *     rocopy_test.c ../src32/ulookcopy.c
 * usage: rocopy <scratch dir> */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "../src32/ulookcopy.h"

static int runs, fails;
static void check(const char *what, int ok)
{
    runs++;
    if (!ok) fails++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

static void put(const char *p, const char *text)
{
    HANDLE h;
    DWORD w;
    SetFileAttributesA(p, FILE_ATTRIBUTE_NORMAL);
    h = CreateFileA(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    WriteFile(h, text, (DWORD)strlen(text), &w, NULL);
    CloseHandle(h);
}

static int has(const char *p, const char *text)
{
    char buf[64] = {0};
    DWORD n = 0;
    HANDLE h = CreateFileA(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    ReadFile(h, buf, sizeof buf - 1, &n, NULL);
    CloseHandle(h);
    return n == strlen(text) && !memcmp(buf, text, n);
}

static int ro(const char *p)
{
    DWORD a = GetFileAttributesA(p);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_READONLY);
}

static void wipe(const char *p)
{
    SetFileAttributesA(p, FILE_ATTRIBUTE_NORMAL);
    DeleteFileA(p);
}

int main(int argc, char **argv)
{
    char src[MAX_PATH], dst[MAX_PATH], miss[MAX_PATH];
    if (argc < 2) { printf("usage: rocopy <scratch dir>\n"); return 2; }
    CreateDirectoryA(argv[1], NULL);
    sprintf(src, "%s\\src.dll", argv[1]);
    sprintf(dst, "%s\\dst.dll", argv[1]);
    sprintf(miss, "%s\\missing.dll", argv[1]);
    wipe(dst);
    wipe(miss);
    put(src, "one");
    SetFileAttributesA(src, FILE_ATTRIBUTE_READONLY);

    /* S: the bug, with stock CopyFileA */
    check("S stock: first copy works", CopyFileA(src, dst, FALSE) != 0);
    check("S stock: the copy is read-only (attribute carried)", ro(dst));
    check("S stock: the second copy fails (access denied)",
          !CopyFileA(src, dst, FALSE) && GetLastError() == ERROR_ACCESS_DENIED);
    wipe(dst);

    check("1 read-only source: copy works", is3_copy_writable(src, dst));
    check("1 the copy is not read-only", !ro(dst));
    check("2 the same copy again works", is3_copy_writable(src, dst));

    SetFileAttributesA(src, FILE_ATTRIBUTE_NORMAL);
    put(src, "two");
    SetFileAttributesA(src, FILE_ATTRIBUTE_READONLY);
    SetFileAttributesA(dst, FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN);
    check("3 over a read-only + hidden copy: works", is3_copy_writable(src, dst));
    check("3 new contents in place", has(dst, "two"));
    check("3 not read-only", !ro(dst));

    check("4 a missing source fails", !is3_copy_writable(miss, dst));

    wipe(src);
    wipe(dst);
    printf("%s %d/%d\n", fails ? "FAILED" : "PASSED", runs - fails, runs);
    return fails ? 1 : 0;
}
