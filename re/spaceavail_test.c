/* Harness: the component dialog's "Space Available" text on today's drives
 * (x86redir.c find_space / hook_wsprintfA, owner 2026-11-16).
 * This exe plays the engine image (is3x86.dll patches its IAT at load).
 *   meter_asm   the free-space meter routine in miniature (as dmeter_test.c),
 *               so the DLL finds W1 (find_meter);
 *   upd_asm     the space updater (v104 0x44DC93) with its byte sequence:
 *               push 0 / push [ebp+0Ch] / call W1 / mov [ebp-214h],eax /
 *               push 1 / push 1 / lea eax,[ebp-210h] / push eax /
 *               push [ebp-214h] / call fmt;
 *   fmt         the engine's size formatter (v104 0x40E998), K units, no
 *               tenths: wsprintfA(buf, "%ld%s", v / 1024, " K").
 * Checks: under the updater the text is the volume's real free K (when 4 GB
 * or more are free); fmt called from elsewhere and other wsprintfA calls
 * keep the stock text; the path's root is used (a folder that does not
 * exist yet still reads its drive).
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -O0 -o spaceavail.exe spaceavail_test.c
 *        add -DV077 -o spaceavail077.exe for the 3.00.077 / 3.00.078 shape:
 *        W1 takes one argument, so the updater has no "push 0".
 * usage: spaceavail <is3x86.dll | none> [root, default C:\] */
#include <windows.h>
#include <stdio.h>

static int fails;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

const char *g_root = "C:\\";
DWORD g_free, g_total;
float hundred = 100.0f;
char g_text[300];

static DWORD sat(DWORD spc, DWORD bps, DWORD n)
{
    unsigned long long v = (unsigned long long)spc * bps * n;
    return v > 0xFFFFFFFFull ? 0xFFFFFFFFu : (DWORD)v;
}

#ifdef V077
#define W1SYM "_w1@4"
#define W1PUSH0 ""
#define W1ARGS const char *dir
#define W1CALL(d) w1(d)
#else
#define W1SYM "_w1@8"
#define W1PUSH0 "pushl $0\n\t"
#define W1ARGS const char *dir, int z
#define W1CALL(d) w1(d, 0)
#endif

__attribute__((noinline, optimize("no-omit-frame-pointer")))
DWORD __stdcall w1(W1ARGS)
{
    DWORD spc = 0, bps = 0, fr = 0, tot = 0;
    (void)dir;
#ifndef V077
    (void)z;
#endif
    if (!GetDiskFreeSpaceA(g_root, &spc, &bps, &fr, &tot)) return 0;
    return sat(spc, bps, fr);
}

__attribute__((noinline, optimize("no-omit-frame-pointer")))
DWORD __stdcall w2(const char *dir, int z)
{
    DWORD spc = 0, bps = 0, fr = 0, tot = 0;
    (void)dir; (void)z;
    if (!GetDiskFreeSpaceA(g_root, &spc, &bps, &fr, &tot)) return 0;
    return sat(spc, bps, tot);
}

__attribute__((noinline, optimize("no-omit-frame-pointer")))
int __stdcall fmt(DWORD v, char *buf, int a, int b)
{
    DWORD unit = 1024;
    (void)a; (void)b;
    wsprintfA(buf, "%ld%s", v / unit, " K");
    return 1;
}

__attribute__((noinline))
void __stdcall keep(const char *s) { lstrcpynA(g_text, s, sizeof g_text); }

void meter_asm(void);
__asm__(
    ".text\n"
    ".globl _meter_asm\n"
    "_meter_asm:\n\t"
    "pushl %ebp\n\t"
    "movl %esp, %ebp\n\t"
    "subl $0x130, %esp\n\t"
    W1PUSH0
    "leal -0x110(%ebp), %eax\n\t"
    "pushl %eax\n\t"
    "call " W1SYM "\n\t"
    "movl %eax, -0x114(%ebp)\n\t"
    "pushl $0\n\t"
    "leal -0x110(%ebp), %eax\n\t"
    "pushl %eax\n\t"
    "call _w2@8\n\t"
    "movl %eax, -0x11c(%ebp)\n\t"
    "cmpl $0, -0x11c(%ebp)\n\t"
    "movl -0x114(%ebp), %eax\n\t"
    "movl %eax, _g_free\n\t"
    "movl -0x11c(%ebp), %eax\n\t"
    "movl %eax, _g_total\n\t"
    "jmp 1f\n\t"
    "fmuls _hundred\n"
    "1:\n\t"
    "leave\n\t"
    "ret\n");

/* void upd_asm(HWND h, const char *path)  (cdecl, as the engine's) */
void upd_asm(HWND h, const char *path);
__asm__(
    ".text\n"
    ".globl _upd_asm\n"
    "_upd_asm:\n\t"
    "pushl %ebp\n\t"
    "movl %esp, %ebp\n\t"
    "subl $0x214, %esp\n\t"
    W1PUSH0                                  /* 6A 00 (not in v077) */
    "pushl 0xc(%ebp)\n\t"                    /* FF 75 0C */
    "call " W1SYM "\n\t"                     /* E8 rel32 */
    "movl %eax, -0x214(%ebp)\n\t"            /* 89 85 EC FD FF FF */
    "pushl $1\n\t"                           /* 6A 01 */
    "pushl $1\n\t"                           /* 6A 01 */
    "leal -0x210(%ebp), %eax\n\t"            /* 8D 85 F0 FD FF FF */
    "pushl %eax\n\t"                         /* 50 */
    "pushl -0x214(%ebp)\n\t"                 /* FF B5 EC FD FF FF */
    "call _fmt@16\n\t"                       /* E8 rel32 */
    "leal -0x210(%ebp), %eax\n\t"
    "pushl %eax\n\t"
    "call _keep@4\n\t"
    "leave\n\t"
    "ret\n");

int main(int argc, char **argv)
{
    ULARGE_INTEGER avail, tot, all;
    char want[64], stock[64], other[64], path[MAX_PATH];
    int dll;
    if (argc < 2) { printf("usage: spaceavail <is3x86.dll | none> [root]\n"); return 2; }
    if (argc > 2) g_root = argv[2];
    dll = lstrcmpiA(argv[1], "none") != 0;
    if (dll && !LoadLibraryA(argv[1])) {
        printf("load failed %lu\n", GetLastError());
        return 2;
    }
    if (!GetDiskFreeSpaceExA(g_root, &avail, &tot, &all)) {
        printf("GetDiskFreeSpaceExA(%s) failed %lu\n", g_root, GetLastError());
        return 2;
    }
    meter_asm();
    {
        unsigned long long k = avail.QuadPart / 1024;
        if (k > 0xFFFFFFFFull) k = 0xFFFFFFFFull;
        sprintf(want, "%lu K", (unsigned long)k);
    }
    sprintf(stock, "%ld K", (long)(W1CALL(g_root) / 1024));

    /* a destination folder that does not exist yet, on that drive */
    sprintf(path, "%.2s\\No Such Folder 7f3a\\Deeper", g_root);
    upd_asm(NULL, path);
    printf("     %s: %.1f GB free; real \"%s\", stock \"%s\", updater \"%s\"\n",
           g_root, (double)avail.QuadPart / 1073741824.0, want, stock, g_text);
    if (avail.QuadPart < 0x100000000ull)
        printf("     (under 4 GB free: the stock text is already right)\n");
    if (dll)
        check(!lstrcmpA(g_text, want), "updater: the volume's real free space (from the path's root)");
    else
        check(!lstrcmpA(g_text, stock), "stock updater: the saturated text");

    fmt(0xFFFFFFFFu, other, 1, 1);
    check(!lstrcmpA(other, "4194303 K"), "fmt called outside the updater keeps the stock text");
    wsprintfA(other, "%ld-%s-%d", 4194303L, "x", 7);
    check(!lstrcmpA(other, "4194303-x-7"), "other wsprintfA calls are untouched");
    printf("%s (%d failure%s)\n", fails ? "FAILED" : "PASSED", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
