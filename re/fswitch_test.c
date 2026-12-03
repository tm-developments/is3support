/* Harness for the launcher's user -f handling (2026-11-12): the parser's
 * name fix-ups (sub_14F4 / sub_1542 -> is3_qualify_script), the in-place
 * rewrite (sub_15D0 / v116 sub_185E -> is3_rewrite_f_switch) and the
 * resulting engine switch string (is3_build_cmdline).
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I../src32 -o fswitch.exe
 *     fswitch_test.c ../src32/handoff.c ../src32/is3util.c ../src32/is3err.c
 *     ../src32/setupini.c ../src32/setupres.c ../src32/ne2pe.c
 * Run via PowerShell from a project folder.
 * usage: fswitch <scratch dir>   (the dir gets a file "EXIST" with no ext) */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "handoff.h"
#include "setupini.h"

static int fails, runs;

static void eq(const char *what, const char *got, const char *want)
{
    runs++;
    if (strcmp(got, want)) {
        fails++;
        printf("FAIL %s\n  got  [%s]\n  want [%s]\n", what, got, want);
    } else {
        printf("ok   %s\n", what);
    }
}

static void q(const char *dir, const char *in, const char *want)
{
    char n[MAX_PATH];
    lstrcpynA(n, in, sizeof n);
    is3_qualify_script(n, sizeof n, dir);
    eq(in, n, want);
}

static void rw(const char *in, const char *script, const char *want)
{
    char a[512];
    lstrcpynA(a, in, sizeof a);
    if (!is3_rewrite_f_switch(a, sizeof a, script)) lstrcpynA(a, "<fail>", sizeof a);
    eq(in, a, want);
}

int main(int argc, char **argv)
{
    char dir[MAX_PATH], want[MAX_PATH * 2], f[MAX_PATH + 8], cl[1024];
    HANDLE h;
    is3_setupini ini;

    if (argc < 2) { printf("usage: fswitch <scratch dir>\n"); return 2; }
    lstrcpynA(dir, argv[1], MAX_PATH - 2);
    if (dir[strlen(dir) - 1] != '\\') strcat(dir, "\\");
    sprintf(f, "%sEXIST", dir);
    h = CreateFileA(f, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) { printf("cannot create %s\n", f); return 2; }
    CloseHandle(h);

    puts("-- is3_qualify_script");
    sprintf(want, "%suniRBM.ins", dir);  q(dir, "uniRBM.ins", want);
    sprintf(want, "%suniRBM.INS", dir);  q(dir, "uniRBM", want);
    sprintf(want, "%suniRBM.INS", dir);  q(dir, "uniRBM.", want);
    sprintf(want, "%sEXIST", dir);       q(dir, "EXIST", want);  /* exists: no ext */
    q(dir, "C:\\nowhere\\x.ins", "C:\\nowhere\\x.ins");
    q(dir, "C:\\no.dir\\x", "C:\\no.dir\\x.INS");               /* dot before '\' */
    q(dir, "D:x.ins", "D:x.ins");                                 /* ':' = has dir */
    q(dir, "sub\\x.ins", "sub\\x.ins");                           /* relative kept */

    puts("-- is3_rewrite_f_switch");
    rw("-funiRBM.ins", "C:\\P\\uniRBM.ins", " -fC:\\P\\uniRBM.ins ");
    rw("-funiRBM.ins -z", "C:\\P\\uniRBM.ins", " -fC:\\P\\uniRBM.ins  -z");
    rw("-s /Fa.ins", "C:\\P\\a.ins", "-s  -fC:\\P\\a.ins ");
    rw("-f\"my x.ins\" -s", "C:\\My P\\my x.ins",
       " -f\"C:\\My P\\my x.ins\"  -s");
    rw("-f'a.ins'", "C:\\P\\a.ins", " -fC:\\P\\a.ins ");
    rw("-m1-f -fx", "C:\\P\\x.INS", "-m1 -fC:\\P\\x.INS  -fx");   /* scan not token-anchored */
    rw("-sms", "C:\\P\\x.INS", "-sms");                            /* no f: unchanged */

    puts("-- is3_build_cmdline");
    memset(&ini, 0, sizeof ini);
    {
        char a[512] = "-funiRBM.ins";
        is3_rewrite_f_switch(a, sizeof a, "C:\\P\\uniRBM.ins");
        is3_build_cmdline(cl, sizeof cl, a, "C:\\P\\SETUP.INS", &ini, 1, 1, 0, 0, 1);
        eq("user -f", cl, " -fC:\\P\\uniRBM.ins   -z1 -cx -x");
        is3_build_cmdline(cl, sizeof cl, "", "C:\\P\\SETUP.INS", &ini, 1, 1, 0, 0, 0);
        eq("no args", cl, " -fC:\\P\\SETUP.INS  -z1 -cx -x");
        is3_build_cmdline(cl, sizeof cl, "-dx-fy", "C:\\P\\SETUP.INS", &ini, 0, 1, 0, 0, 0);
        eq("no -f token", cl, "-dx-fy -fC:\\P\\SETUP.INS  -z1 -c -x");
    }

    DeleteFileA(f);
    printf("%d/%d passed\n", runs - fails, runs);
    return fails != 0;
}
