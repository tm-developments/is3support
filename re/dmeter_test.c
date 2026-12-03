/* Harness: the disk meters' free-space ratio (x86redir.c, owner 2026-11-15).
 * This exe plays the engine image (is3x86.dll patches its IAT at load).
 * meter_asm is the engine's free-space meter routine (v104 0x414BB3) in
 * miniature, with its byte sequence: call W1 / mov [ebp-114h],eax /
 * push 0 / lea eax,[ebp-110h] / push eax / call W2 / mov [ebp-11Ch],eax /
 * cmp [ebp-11Ch],0 ... fmul [100.0f].  w1 / w2 are the engine's wrappers
 * (v104 0x4692DD / 0x46946B): GetDiskFreeSpaceA through the IAT from a
 * standard frame, sectors * bytes * clusters saturated at 0xFFFFFFFF.
 * Checks: under the meter the ratio free / total is the volume's real
 * one (GetDiskFreeSpaceExA); w1 called from anywhere else keeps the stock
 * saturated answer.
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -O0 -o dmeter.exe dmeter_test.c
 * usage: dmeter <is3x86.dll | none> [root, default C:\] */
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

static DWORD sat(DWORD spc, DWORD bps, DWORD n)
{
    unsigned long long v = (unsigned long long)spc * bps * n;
    return v > 0xFFFFFFFFull ? 0xFFFFFFFFu : (DWORD)v;
}

__attribute__((noinline, optimize("no-omit-frame-pointer")))
DWORD __stdcall w1(const char *dir, int z)
{
    DWORD spc = 0, bps = 0, fr = 0, tot = 0;
    (void)dir; (void)z;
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

void meter_asm(void);
__asm__(
    ".text\n"
    ".globl _meter_asm\n"
    "_meter_asm:\n\t"
    "pushl %ebp\n\t"
    "movl %esp, %ebp\n\t"
    "subl $0x130, %esp\n\t"
    "pushl $0\n\t"
    "leal -0x110(%ebp), %eax\n\t"
    "pushl %eax\n\t"
    "call _w1@8\n\t"
    "movl %eax, -0x114(%ebp)\n\t"            /* 89 85 EC FE FF FF */
    "pushl $0\n\t"                           /* 6A 00 */
    "leal -0x110(%ebp), %eax\n\t"            /* 8D 85 F0 FE FF FF */
    "pushl %eax\n\t"                         /* 50 */
    "call _w2@8\n\t"                         /* E8 rel32 */
    "movl %eax, -0x11c(%ebp)\n\t"            /* 89 85 E4 FE FF FF */
    "cmpl $0, -0x11c(%ebp)\n\t"              /* 83 BD E4 FE FF FF 00 */
    "movl -0x114(%ebp), %eax\n\t"
    "movl %eax, _g_free\n\t"
    "movl -0x11c(%ebp), %eax\n\t"
    "movl %eax, _g_total\n\t"
    "jmp 1f\n\t"
    "fmuls _hundred\n"                       /* D8 0D <&100.0f> */
    "1:\n\t"
    "leave\n\t"
    "ret\n");

int main(int argc, char **argv)
{
    ULARGE_INTEGER avail, tot, all;
    double want, got, stock;
    DWORD direct;
    if (argc < 2) { printf("usage: dmeter <is3x86.dll | none> [root]\n"); return 2; }
    if (argc > 2) g_root = argv[2];
    if (lstrcmpiA(argv[1], "none") && !LoadLibraryA(argv[1])) {
        printf("load failed %lu\n", GetLastError());
        return 2;
    }
    if (!GetDiskFreeSpaceExA(g_root, &avail, &tot, &all) || !tot.QuadPart) {
        printf("GetDiskFreeSpaceExA(%s) failed %lu\n", g_root, GetLastError());
        return 2;
    }
    meter_asm();
    want  = (double)avail.QuadPart * 100.0 / (double)tot.QuadPart;
    got   = g_total ? (double)g_free * 100.0 / (double)g_total : -1.0;
    direct = w1(g_root, 0);
    stock = (double)(avail.QuadPart > 0xFFFFFFFFull ? 0xFFFFFFFFull : avail.QuadPart);
    printf("     %s: %.1f GB free of %.1f GB = %.3f %%; meter saw %lu / %lu = %.3f %%; "
           "direct W1 %lu\n", g_root, (double)avail.QuadPart / 1073741824.0,
           (double)tot.QuadPart / 1073741824.0, want, (unsigned long)g_free,
           (unsigned long)g_total, got, (unsigned long)direct);
    check(got >= want - 0.001 && got <= want + 0.001,
          "the meter's free / total is the volume's real ratio");
    check((want < 5.0) == (got < 5.0), "the \"Low\" sign test (pct < 5) agrees with the real ratio");
    check((double)direct == stock, "W1 called outside the meter keeps the stock (saturated) answer");
    printf("%s (%d failure%s)\n", fails ? "FAILED" : "PASSED", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
