/* Harness for is3_skip_argv0 (2026-11-13): skipping the launcher's own
 * program name when an NtVdm64 mapping may hand it over unquoted with
 * spaces, followed by is3_take_pkg_switch on the rest.
 * Portable (no Windows headers).  Build (from re/):
 *   gcc -std=c99 -Wall -Wextra -I../src32 -o argv0.exe argv0_test.c
 *     ../src32/is3util.c
 * usage: argv0 */
#include <stdio.h>
#include <string.h>
#include "is3util.h"

#define FULL "C:\\Program Files (x86)\\16-Bit InstallShield3 Support\\setup32.exe"
#define SHRT "C:\\PROGRA~2\\16-BIT~1\\setup32.exe"

static int fails, runs;

static void t(const char *what, const char *cmd, const char *want)
{
    const char *self[2] = { FULL, SHRT };
    const char *got = is3_skip_argv0(cmd, self, 2);
    runs++;
    if (strcmp(got, want)) {
        fails++;
        printf("FAIL %s\n  got  [%s]\n  want [%s]\n", what, got, want);
    } else {
        printf("ok   %s\n", what);
    }
}

/* Skip, then take -is3pkg: the end-to-end result self_args produces. */
static void e2e(const char *what, const char *cmd, const char *wantdir,
                const char *wantargs)
{
    const char *self[2] = { FULL, SHRT };
    char args[512], dir[260];
    int rc;
    strcpy(args, is3_skip_argv0(cmd, self, 2));
    rc = is3_take_pkg_switch(args, dir, sizeof dir);
    runs++;
    if (rc != 1 || strcmp(dir, wantdir) || strcmp(args, wantargs)) {
        fails++;
        printf("FAIL %s\n  rc %d dir [%s] args [%s]\n", what, rc, dir, args);
    } else {
        printf("ok   %s\n", what);
    }
}

int main(void)
{
    const char *none[1] = { NULL };

    t("quoted", "\"" FULL "\" -s", "-s");
    t("quoted, no args", "\"" FULL "\"", "");
    t("unquoted full path with spaces", FULL " -is3pkg\"D:\\SETUP.EXE\"",
      "-is3pkg\"D:\\SETUP.EXE\"");
    t("unquoted, no args", FULL, "");
    t("unquoted, other case and slashes",
      "c:/program files (x86)/16-bit installshield3 support/SETUP32.EXE -s",
      "-s");
    t("unquoted without .exe",
      "C:\\Program Files (x86)\\16-Bit InstallShield3 Support\\setup32 -s",
      "-s");
    t("unquoted short path", SHRT " -s", "-s");
    t("unquoted, tab after", FULL "\t-s", "-s");
    t("plain name falls back to first blank", "setup32 -s -z", "-s -z");
    t("prefix must end at a blank", FULL "x -s", "Files (x86)\\16-Bit InstallShield3 Support\\setup32.exex -s");
    t("other path with spaces falls back", "C:\\Other Dir\\setup32.exe -s",
      "Dir\\setup32.exe -s");
    t("no self names", "a b", "b");
    {
        const char *got = is3_skip_argv0("C:\\x y -s", none, 1);
        runs++;
        if (strcmp(got, "y -s")) { fails++; printf("FAIL NULL entry [%s]\n", got); }
        else printf("ok   NULL entry\n");
    }
    t("empty", "", "");

    e2e("NtVdm64 unquoted",
        FULL " -is3pkg\"E:\\Games\\Rug Rats\\SETUP.EXE\" -s /log",
        "E:\\Games\\Rug Rats\\", "-s /log");
    e2e("NtVdm64 quoted",
        "\"" FULL "\" -is3pkg\"E:\\SETUP.EXE\"", "E:\\", "");

    printf("%d/%d passed\n", runs - fails, runs);
    return fails != 0;
}
