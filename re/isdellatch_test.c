/* Harness for the deleter's latch with private folders (2026-11-26, owner's
 * Sandbox C3: _is38B722EFB kept Abrams' engine, no agent, no list).
 *
 * A setup started while another's deleter still runs adds [file1] to the
 * live agent's _delis43.ini.  The latch (isdelagent.c sub_4B8) makes
 * [file1..19] act on [file0]'s main; with the original's one shared
 * %TEMP%\_INS0432._MP that was [file1]'s own file, with the port's private
 * folders it is not, and [file1]'s engine stayed when the agent quit.
 *
 * isdelagent.c is compiled in with GetWindowsDirectoryA pointed at a
 * scratch folder, so nothing touches the real %WINDIR%.
 * Build (from re/; AGENT=../src32/isdelagent.c, or HEAD's copy):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -D_WIN32_WINNT=0x0600
 *     -I../src32 -DAGENT_C="\"../src32/isdelagent.c\"" -o isdellatch.exe
 *     isdellatch_test.c ../src32/privtree.c ../src32/is3util.c ../src32/ansipath.c
 * usage: isdellatch <scratch dir> */
#include <windows.h>
#include <stdio.h>
#include <string.h>

static char g_fakewin[MAX_PATH];  /* base[200] keeps every sprintf below in MAX_PATH */

static UINT WINAPI test_windir(LPSTR out, UINT n)
{
    UINT k = (UINT)strlen(g_fakewin);
    if (k + 1 > n) return k + 1;
    memcpy(out, g_fakewin, k + 1);
    return k;
}
#define GetWindowsDirectoryA test_windir

#ifndef AGENT_C
#define AGENT_C "../src32/isdelagent.c"
#endif
#include AGENT_C

static int runs, fails;

static void check(const char *what, int ok)
{
    runs++;
    if (!ok) fails++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

static void put(const char *p)
{
    HANDLE h = CreateFileA(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    DWORD w;
    if (h != INVALID_HANDLE_VALUE) { WriteFile(h, "x", 1, &w, NULL); CloseHandle(h); }
}

static HANDLE hold(const char *p)       /* as a running image: no write share */
{
    return CreateFileA(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
}

static void entry(int i, const char *main_, const char *alt)
{
    char sec[16];
    sprintf(sec, "file%d", i);
    WritePrivateProfileStringA(sec, "main", main_, g_ini);
    WritePrivateProfileStringA(sec, "exeostype", "2", g_ini);
    if (alt) WritePrivateProfileStringA(sec, "alt0", alt, g_ini);
}

static void reset(void)
{
    g_latch = 0;
    g_main[0] = '\0';
    DeleteFileA(g_ini);
}

int main(int argc, char **argv)
{
    char base[200], da[240], db[240];
    char ea[300], aa[300], eb[320], ab[300];
    char x[300], y[220];
    HANDLE h;
    int all;

    if (argc < 2) { puts("usage: isdellatch <scratch dir>"); return 2; }
    lstrcpynA(base, argv[1], sizeof base);
    CreateDirectoryA(base, NULL);
    sprintf(g_fakewin, "%s\\win", base);
    CreateDirectoryA(g_fakewin, NULL);
    if (!windir_path(g_ini, sizeof g_ini, DELIS_INI)) return 2;

    sprintf(da, "%s\\_is3AAAAAAAA", base);
    sprintf(db, "%s\\_is3BBBBBBBB", base);
    CreateDirectoryA(da, NULL);
    CreateDirectoryA(db, NULL);
    sprintf(ea, "%s\\_ins0432._mp", da); sprintf(aa, "%s\\_inz0432._mp", da);
    sprintf(eb, "%s\\_ins0432._mp", db); sprintf(ab, "%s\\_inz0432._mp", db);
    put(ea); put(aa); put(eb); put(ab);

    /* A: the first setup (agent started), B: the second (agent alive). */
    reset();
    entry(0, ea, aa);
    entry(1, eb, ab);

    {
        HANDLE h2 = hold(eb);
        h = hold(ea);
        sweep(&all);
        check("L1 both engines running: agent keeps waiting",
              all == 0 && exists(ea) && exists(eb) && exists(ab));
        CloseHandle(h);

        sweep(&all);
        check("L2 first engine gone: its folder removed", !exists(ea) && !exists(aa) && !exists(da));
        check("L3 second engine running: agent keeps waiting (HEAD: quits)", all == 0);
        check("L4 second engine, its alt and folder still there (HEAD: alt deleted)",
              exists(eb) && exists(ab) && exists(db));
        CloseHandle(h2);
    }

    sweep(&all);
    check("L5 second engine gone: agent done", all == 1);
    check("L6 second engine deleted (HEAD: left for good)", !exists(eb));
    check("L7 second alt and folder deleted", !exists(ab) && !exists(db));

    /* The original's own case: fixed names outside a private folder keep
     * the latch exactly (the later entry's main is never touched). */
    reset();
    sprintf(x, "%s\\x._mp", base); sprintf(y, "%s\\y._mp", base);
    put(x); put(y);
    entry(0, x, NULL);
    entry(1, y, NULL);
    sweep(&all);
    check("Q1 no private folder: latch quirk kept ([file1] main stays)",
          all == 1 && !exists(x) && exists(y));
    DeleteFileA(y);

    /* A single run: unchanged. */
    reset();
    CreateDirectoryA(da, NULL);
    put(ea); put(aa);
    entry(0, ea, aa);
    sweep(&all);
    check("S1 one entry: engine, alt and folder deleted",
          all == 1 && !exists(ea) && !exists(aa) && !exists(da));

    /* 2026-11-30: the launcher's pin (or a working folder) still holds the
     * folder when the engine goes; then a file the agent does not know. */
    reset();
    CreateDirectoryA(da, NULL);
    put(ea); put(aa);
    entry(0, ea, aa);
    h = CreateFileA(da, FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES | READ_CONTROL | SYNCHRONIZE,
                    FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                    FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    sweep(&all);
    check("H1 folder held: files gone, agent keeps waiting (CHK39: done)",
          h != INVALID_HANDLE_VALUE && all == 0 && !exists(ea) && exists(da));
    CloseHandle(h);
    sweep(&all);
    check("H2 let go: folder removed, agent done (CHK39: left for good)", all == 1 && !exists(da));

    reset();
    CreateDirectoryA(da, NULL);
    put(ea); put(aa);
    sprintf(x, "%s\\other.txt", da);
    put(x);
    entry(0, ea, NULL);
    sweep(&all);
    check("H3 a file not on the list: kept, agent done", all == 1 && exists(aa) && exists(x));
    DeleteFileA(aa); DeleteFileA(x); RemoveDirectoryA(da);

    /* An engine that was cut off leaves its support folder (owner's XP x64,
     * 2026-11-30: four old folders with an _ISTMP0.DIR). */
    reset();
    CreateDirectoryA(da, NULL);
    put(ea); put(aa);
    sprintf(x, "%s\\_ISTMP0.DIR", da);
    CreateDirectoryA(x, NULL);
    sprintf(eb, "%s\\sysinf.dll", x);
    put(eb);
    entry(0, ea, aa);
    h = hold(eb);
    sweep(&all);
    check("T1 a file in its support folder in use: agent keeps waiting", all == 0 && exists(eb) && exists(da));
    CloseHandle(h);
    sweep(&all);
    check("T2 then the support folder and the folder go (CHK40: left for good)", all == 1 && !exists(da));

    reset();
    RemoveDirectoryA(g_fakewin);
    RemoveDirectoryA(base);
    printf("%s %d/%d\n", fails ? "FAILED" : "PASSED", runs - fails, runs);
    return fails ? 1 : 0;
}
