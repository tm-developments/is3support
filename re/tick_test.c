/* tick_test.c -- the engine clocks of is3x86.dll (x86redir.c
 * hook_GetTickCount / hook_timeGetTime), through the real DLL as the
 * engine gets them.
 *
 * Owner 2026-11-16: no 32-bit time that breaks.  The engines make
 * deadlines as now + delay and spin while now < deadline, which hangs
 * for 49.7 days if GetTickCount wraps during the wait.  The engine
 * image's calls get a clock that started one hour (3 600 000 ms) before
 * the engine did, at the system clock's rate.
 *
 * This EXE plays the engine: LoadLibrary(is3x86.dll) patches its own
 * import table (as for deficot0.exe), then its plain GetTickCount /
 * timeGetTime calls go through the hooks.  The system clock is read as
 * GetTickCount64's low 32 bits (Vista+), which the hook cannot reach.
 *
 * Build (from src32):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -o ../re/tick_test.exe ../re/tick_test.c -lwinmm
 * usage: tick_test <is3x86.dll>   (project folder)
 *        tick_test <IS3.UninstLookersion.dll> look
 *   The second form is UNINST.EXE's look-only build (owner 2026-11-16):
 *   the same clock, set at load; no GetProcAddress hook there, and
 *   UNINST.EXE names GetTickCount only in its import table. */
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>

#define ORIGIN 3600000u

static int g_fail, g_ok;
typedef ULONGLONG (WINAPI *gtc64_t)(void);

static void check(int c, const char *what)
{
    printf("%s  %s\n", c ? "ok  " : "FAIL", what);
    if (c) g_ok++; else g_fail++;
}

int main(int argc, char **argv)
{
    gtc64_t gtc64;
    DWORD s0, s1, t0, t1, m0, m1, before, after;
    long d;
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 2) { printf("usage: %s <is3x86.dll>\n", argv[0]); return 2; }
    gtc64 = (gtc64_t)(void (*)(void))GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetTickCount64");
    if (!gtc64) { printf("needs Vista or later (GetTickCount64)\n"); return 2; }

    before = GetTickCount();
    check(before == (DWORD)gtc64() || (DWORD)gtc64() - before < 50,
          "before the DLL: GetTickCount is the system clock");
    if (!LoadLibraryA(argv[1])) { printf("load failed %lu\n", GetLastError()); return 2; }
    after = GetTickCount();
    printf("      system %lu, engine clock %lu after load\n", (unsigned long)(DWORD)gtc64(),
           (unsigned long)after);
    check(after >= ORIGIN && after - ORIGIN < 2000,
          "after: the engine's GetTickCount starts at one hour (3600000 ms)");

    m0 = timeGetTime();
    check(m0 >= ORIGIN && m0 - ORIGIN < 2000, "timeGetTime starts at one hour too");
    d = (long)(m0 - GetTickCount());
    check(d > -50 && d < 50, "the two clocks agree (within 50 ms)");

    s0 = (DWORD)gtc64(); t0 = GetTickCount(); m0 = timeGetTime();
    Sleep(500);
    s1 = (DWORD)gtc64(); t1 = GetTickCount(); m1 = timeGetTime();
    printf("      500 ms: system +%lu, GetTickCount +%lu, timeGetTime +%lu\n",
           (unsigned long)(s1 - s0), (unsigned long)(t1 - t0), (unsigned long)(m1 - m0));
    d = (long)(t1 - t0) - (long)(s1 - s0);
    check(d > -40 && d < 40, "GetTickCount runs at the system clock's rate");
    d = (long)(m1 - m0) - (long)(s1 - s0);
    check(d > -40 && d < 40, "timeGetTime runs at the system clock's rate");

    {   /* the engine's deadline pattern: now + 300, spin until reached */
        DWORD dl = GetTickCount() + 300, w0 = (DWORD)gtc64();
        while (GetTickCount() < dl) Sleep(1);
        d = (long)((DWORD)gtc64() - w0);
        check(d >= 290 && d < 600, "a 300 ms `now + delay` wait lasts about 300 ms");
    }
    if (argc < 3 || lstrcmpiA(argv[2], "look")) {
        /* GetProcAddress from the engine image hands out the same clock */
        DWORD (WINAPI *p)(void) = (DWORD (WINAPI *)(void))(void (*)(void))
            GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetTickCount");
        DWORD a = p ? p() : 0, b = GetTickCount();
        check(p && b - a < 50, "GetProcAddress(\"GetTickCount\") gives the engine clock too");
    }
    printf("%d ok, %d FAIL\n", g_ok, g_fail);
    return g_fail != 0;
}
