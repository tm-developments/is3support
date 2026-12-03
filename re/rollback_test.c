/* Harness: what a setup run created is undone if Windows ends it during
 * its copy (RC52s, src32/rollback.c; owner's 8.1 SD7 2026-11-24: after
 * "Shut down anyway" the partly copied files stayed and the next setup took
 * Rugrats for installed, while Exit Setup removes them and their folder).
 *  R1  noted files and folders are removed, newest first (files before the
 *      folders that hold them)
 *  R2  a file that existed before its creating call is never noted, never
 *      removed
 *  R3  a noted folder holding something not noted (a file put there by
 *      someone else) is left, with that file
 *  R4  a file noted twice, or one already gone (moved / deleted by the
 *      engine), does no harm
 *  R5  runs once: a second call removes nothing
 *  R7  (RC52t, owner's 8.1 SD7 on RC52s: the install folders stayed,
 *      empty) the folder this process works in (the engine's current
 *      folder is the install folder) is removed too.  RC52s: FAIL.
 *  R6  the engine's own calls through is3x86.dll are not part of this
 *      harness (x86redir.c rd_*; field-only)
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I../src32 -o rollback.exe
 *     rollback_test.c ../src32/rollback.c
 * usage: rollback <scratch dir> */
#include <windows.h>
#include <stdio.h>
#include "rollback.h"

static int fails, runs;
static void check(int ok, const char *what)
{
    runs++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static void mk(const char *p)
{
    HANDLE h = CreateFileA(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    DWORD n;
    if (h != INVALID_HANDLE_VALUE) { WriteFile(h, "x", 1, &n, NULL); CloseHandle(h); }
}

static int there(const char *p)
{
    return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES;
}

int main(int argc, char **argv)
{
    char T[MAX_PATH], app[MAX_PATH], data[MAX_PATH], other[MAX_PATH], b[MAX_PATH];
    char f1[MAX_PATH], f2[MAX_PATH], f3[MAX_PATH], old[MAX_PATH], stray[MAX_PATH], keep[MAX_PATH];
    int n, later = -1;
    if (argc < 2) { printf("usage: rollback <scratch dir>\n"); return 2; }
    GetFullPathNameA(argv[1], MAX_PATH, T, NULL);
    CreateDirectoryA(T, NULL);
    sprintf(app, "%s\\Rugrats", T);
    sprintf(data, "%s\\Rugrats\\DATA", T);
    sprintf(other, "%s\\Shared", T);
    sprintf(f1, "%s\\GAME.EXE", app);
    sprintf(f2, "%s\\LEVEL1.DAT", data);
    sprintf(f3, "%s\\DeIsL1.isu", app);
    sprintf(old, "%s\\OLD.DLL", other);
    sprintf(stray, "%s\\NOTES.TXT", other);
    sprintf(keep, "%s\\KEEP.INI", T);

    /* existing before the run: the scratch root, Shared with OLD.DLL, KEEP.INI */
    CreateDirectoryA(other, NULL);
    mk(old);
    mk(keep);

    /* the run: folders, then files, as the engine makes them */
    CreateDirectoryA(app, NULL);   rb_note_dir(app);
    CreateDirectoryA(data, NULL);  rb_note_dir(data);
    mk(f3);  rb_note_file(f3, 0);
    mk(f1);  rb_note_file(f1, 0);
    mk(f2);  rb_note_file(f2, 0);
    rb_note_file(f2, 0);                                /* R4 twice */
    rb_note_file(old, 1);                               /* R2 existed: an overwrite */
    rb_note_file(keep, 1);
    sprintf(b, "%s\\GONE.TMP", app);
    mk(b);   rb_note_file(b, 0);  DeleteFileA(b);       /* R4 already gone */
    rb_note_dir(other);                                 /* R3: noted, but ... */
    mk(stray);                                          /* ... someone else's file in it */

    SetCurrentDirectoryA(data);                         /* R7: the engine works in it */
    sprintf(b, "noted: %d (app, DATA, 3 files, GONE.TMP, Shared = 7)", rb_count());
    check(rb_count() == 7, b);
    n = rb_rollback(&later);
    sprintf(b, "R1 removed at once: %d, later %d", n, later);
    check(n == 5 && later == 0, b);
    check(!there(f1) && !there(f2) && !there(f3), "R1 the run's files gone");
    check(!there(data) && !there(app), "R1 / R7 the run's folders gone (files first), the current one too");
    check(there(old) && there(keep), "R2 files that existed before kept");
    check(there(other) && there(stray), "R3 a folder holding a file not noted kept, with it");
    check(rb_rollback(&later) == 0, "R5 a second rollback removes nothing");

    DeleteFileA(stray); DeleteFileA(old); RemoveDirectoryA(other); DeleteFileA(keep);
    printf(fails ? "FAILED (%d of %d checks failed)\n" : "PASSED (%d of %d checks failed)\n", fails, runs);
    return fails ? 1 : 0;
}
