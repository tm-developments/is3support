/* kexport_test.c -- src32/kexport.h: export addresses read from the table
 * (2026-11-29, XP x64 CM1: a shimmed GetProcAddress gave the injection a
 * thunk only the launcher had).  Checks the table read against an
 * unshimmed GetProcAddress for plain and forwarded exports (kernel32's
 * HeapAlloc -> ntdll's RtlAllocateHeap), a missing name, and that
 * LoadLibraryA's address lies inside kernel32's own image (the address the
 * engine has too).  No layer needed (the Windows 95 mode asks for
 * elevation on Windows 11; XP judges the real case).
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -I../src32 -o kexport.exe kexport_test.c
 * usage: kexport */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "kexport.h"

static int fails, oks;
static void check(int c, const char *what)
{
    printf("%s  %s\n", c ? "ok  " : "FAIL", what);
    if (c) oks++; else fails++;
}

int main(void)
{
    HMODULE k = GetModuleHandleA("kernel32.dll"), u = LoadLibraryA("user32.dll");
    static const char *const kn[] = { "LoadLibraryA", "GetProcAddress", "CreateFileA", "HeapAlloc",
                                      "GetLastError", "ExitThread" };
    FARPROC ll;
    int i;
    char buf[96];
    for (i = 0; i < (int)(sizeof kn / sizeof kn[0]); i++) {
        wsprintfA(buf, "kernel32!%s = GetProcAddress", kn[i]);
        check(is3_export_addr(k, kn[i]) == GetProcAddress(k, kn[i]), buf);
    }
    check(is3_export_addr(u, "MessageBoxA") == GetProcAddress(u, "MessageBoxA"), "user32!MessageBoxA = GetProcAddress");
    check(is3_export_addr(k, "NoSuchExportIs3") == NULL, "missing name: NULL");
    check(is3_export_addr(NULL, "LoadLibraryA") == NULL, "no module: NULL");
    ll = is3_export_addr_n(k, "LoadLibraryA", 0);
    {
        const IMAGE_NT_HEADERS32 *nt = (const IMAGE_NT_HEADERS32 *)((const BYTE *)k + ((const IMAGE_DOS_HEADER *)k)->e_lfanew);
        ULONG_PTR a = (ULONG_PTR)ll, lo = (ULONG_PTR)k, hi = lo + nt->OptionalHeader.SizeOfImage;
        check(ll && a >= lo && a < hi, "LoadLibraryA read from the table, inside kernel32's image");
    }
    printf("%d ok, %d FAIL\n", oks, fails);
    return fails ? 1 : 0;
}
