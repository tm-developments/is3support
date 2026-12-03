/* Harness: the launcher asks to end after the engine at a shut down
 * (RC52m, src32/enginejob.c is3_job_shutdown_last).  Owner's 8.1 DIAG runs
 * 2026-11-24: a shut down during the copy ended the engine without one
 * end-session message, although its windows held the block (tbar.c): the
 * windowless launcher, at the same shutdown level as the engine, was ended
 * first and its kill-on-close job took the engine with it.
 *  L1  a fresh process starts at level 0x280 (every program's default)
 *  L2  after is3_job_shutdown_last: 0x100, the applications' "last" range,
 *      below the engine's 0x280 (Windows goes from high to low)
 * The order itself is Windows' (SetProcessShutdownParameters); only a real
 * shut down shows it, in a VM.
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I../src32 -o sdlast.exe
 *     sdlast_test.c ../src32/enginejob.c
 * usage: sdlast */
#include <windows.h>
#include <stdio.h>
#include "enginejob.h"

static int fails, runs;
static void check(int ok, const char *what)
{
    runs++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

int main(void)
{
    DWORD level = 0, flags = 0;
    char what[200];
    int got = GetProcessShutdownParameters(&level, &flags);
    sprintf(what, "L1 a fresh process: level 0x%03lX (0x280 expected)", (unsigned long)level);
    check(got && level == 0x280, what);
    is3_job_shutdown_last();
    level = flags = 0;
    got = GetProcessShutdownParameters(&level, &flags);
    sprintf(what, "L2 after is3_job_shutdown_last: level 0x%03lX, flags %lu (0x100, 0 expected; the engine 0x280)",
            (unsigned long)level, (unsigned long)flags);
    check(got && level == 0x100 && flags == 0, what);
    printf(fails ? "FAILED (%d of %d checks failed)\n" : "PASSED (%d of %d checks failed)\n", fails, runs);
    return fails ? 1 : 0;
}
