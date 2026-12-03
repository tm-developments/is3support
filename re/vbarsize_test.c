/* Harness: the disk-meters panel's size (x86redir.c, owner 2026-11-14).
 * This exe plays the engine image (is3x86.dll patches its IAT at load).
 * units() is the engine's unit routine in miniature, with its signature
 * "mov ecx,24 / cdq / idiv ecx / mov [x],eax" (v104 0x414FA5): it asks
 * GetSystemMetrics(SM_CXSCREEN) and (SM_CYSCREEN) through the IAT.
 * Checks: inside it the screen reads at most 800x600 (unit = 33 / 85 on
 * any screen at least that big, as an 800x600 screen gives with these
 * divisors); a GetSystemMetrics call anywhere else gets the real size.
 * Also the status dialog's width test (2026-11-17): stat_pick() sees at
 * most 800 px, so the 10301 family is picked; stat_far() (the compare
 * alone) sees the real width.
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -O0 -o vbarsize.exe vbarsize_test.c
 * usage: vbarsize <is3x86.dll | none> */
#include <windows.h>
#include <stdio.h>

static int fails;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

int g_unit_x, g_unit_y, g_seen_cx, g_seen_cy;

__attribute__((noinline)) static void units(void)
{
    __asm__ volatile(
        "pushl $0\n\t"
        "call *__imp__GetSystemMetrics@4\n\t"
        "movl %%eax, _g_seen_cx\n\t"
        "movl $0x18, %%ecx\n\t"          /* B9 18 00 00 00 */
        "cltd\n\t"                        /* 99 */
        "idivl %%ecx\n\t"                 /* F7 F9 */
        "movl %%eax, _g_unit_x\n\t"       /* A3 <addr> */
        "pushl $1\n\t"
        "call *__imp__GetSystemMetrics@4\n\t"
        "movl %%eax, _g_seen_cy\n\t"
        "movl $7, %%ecx\n\t"
        "cltd\n\t"
        "idivl %%ecx\n\t"
        "movl %%eax, _g_unit_y\n\t"
        ::: "eax", "ecx", "edx", "memory");
}

/* The status dialog's width test (owner 2026-11-17; v116 0x45D130):
 * "push 0 / call [GetSystemMetrics] / cmp eax,900 / jle near" with
 * "add eax,10301" after it.  stat_far() has the same compare but no add
 * within reach: it must see the real width. */
int g_stat_cx, g_stat_ofs, g_far_cx;

__attribute__((noinline)) static void stat_pick(void)
{
    __asm__ volatile(
        "movl $0, _g_stat_ofs\n\t"
        "pushl $0\n\t"
        "call *__imp__GetSystemMetrics@4\n\t"
        "movl %%eax, _g_stat_cx\n\t"
        ".byte 0x3D, 0x84, 0x03, 0x00, 0x00\n\t"
        ".byte 0x0F, 0x8E\n\t"
        ".long 10\n\t"
        "movl $10, _g_stat_ofs\n\t"
        "movl _g_stat_ofs, %%eax\n\t"
        ".byte 0x05, 0x3D, 0x28, 0x00, 0x00\n\t"
        ::: "eax", "ecx", "edx", "memory");
}

__attribute__((noinline)) static void stat_far(void)
{
    __asm__ volatile(
        ".skip 0x200, 0x90\n\t"   /* out of the meter window */
        "pushl $0\n\t"
        "call *__imp__GetSystemMetrics@4\n\t"
        "movl %%eax, _g_far_cx\n\t"
        ".byte 0x3D, 0x84, 0x03, 0x00, 0x00\n\t"
        ".byte 0x0F, 0x8E\n\t"
        ".long 0\n\t"
        ::: "eax", "ecx", "edx", "memory");
}

int main(int argc, char **argv)
{
    int cx, cy, rcx, rcy;
    if (argc != 2) { printf("usage: vbarsize <is3x86.dll | none>\n"); return 2; }
    if (lstrcmpiA(argv[1], "none") && !LoadLibraryA(argv[1])) {
        printf("load failed %lu\n", GetLastError());
        return 2;
    }
    units();
    cx = GetSystemMetrics(SM_CXSCREEN);
    cy = GetSystemMetrics(SM_CYSCREEN);
    rcx = cx < 800 ? cx : 800;
    rcy = cy < 600 ? cy : 600;
    printf("     screen %dx%d; the unit routine saw %dx%d -> panel %d px wide, unit %d px tall\n",
           cx, cy, g_seen_cx, g_seen_cy, 3 * g_unit_x, g_unit_y);
    check(g_seen_cx == rcx && g_seen_cy == rcy, "the panel's unit routine sees the screen as at most 800x600");
    check(cx == GetSystemMetrics(SM_CXSCREEN) && cx >= rcx, "other GetSystemMetrics calls get the real screen size");
    stat_pick();
    stat_far();
    printf("     status-dialog test saw %d px -> dialog %d; a lone cmp 900 saw %d px\n",
           g_stat_cx, 10301 + g_stat_ofs, g_far_cx);
    check(g_stat_cx == rcx, "the status dialog's width test sees at most 800 px");
    check(cx <= 900 || g_stat_ofs == 0, "so the small status dialog (10301) is picked");
    check(g_far_cx == cx, "the same compare with no add eax,10301 after it gets the real width");
    printf("%s (%d failure%s)\n", fails ? "FAILED" : "PASSED", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
