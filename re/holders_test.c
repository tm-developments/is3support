/* Harness for holders.c's exclusion (2026-11-14): the engine always
 * holds its own executable, so the wedge report must leave the engine's
 * own process out (owner field report: the box named only
 * "InstallShield Engine EXE").  This process opens a file and asks who
 * holds it, without and with its own pid excluded.
 * Build: i686-w64-mingw32-gcc -std=c99 -I../src32 -o holders_test.exe holders_test.c ../src32/holders.c
 * usage: holders_test <scratch folder> */
#include <windows.h>
#include <stdio.h>
#include "holders.h"

int main(int argc, char **argv)
{
    char path[MAX_PATH], out[1024];
    HANDLE h;
    int all, others, fails = 0;
    if (argc < 2) return 2;
    snprintf(path, sizeof path, "%s/holders_test.bin", argv[1]);
    h = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) { printf("cannot create %s\n", path); return 2; }
    out[0] = '\0';
    all = is3_describe_holders(path, 0, out, sizeof out);
    printf("%s this process found as a holder without exclusion (%d)\n", all >= 1 ? "ok  " : "FAIL", all);
    if (all < 1) fails++;
    out[0] = '\0';
    others = is3_describe_holders(path, GetCurrentProcessId(), out, sizeof out);
    printf("%s own pid excluded: no holder left (%d) [%s]\n", others == 0 ? "ok  " : "FAIL", others, out);
    if (others != 0) fails++;
    CloseHandle(h);
    DeleteFileA(path);
    printf("%s\n", fails ? "FAILED" : "PASSED");
    return fails != 0;
}
