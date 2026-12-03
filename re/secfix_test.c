/* Harness: the security review's fixes (2026-11-27) under the attacks
 * they answer.  Unelevated, on the host; junctions made with mklink /J
 * (no administrator rights needed).
 *   G  grpfix_rm_empty (grpfix.c: user Start-menu folders removed by the
 *      elevated engine):
 *      G1 an empty real folder is removed
 *      G2 a folder that is a junction is not followed: its target stays
 *      G3 a folder reached through a junction above it (a parent swapped)
 *         is refused: the real folder stays
 *      G4 a folder that is not empty stays
 *   R  rollback.c (files / folders the engine made, removed at a cut-off
 *      shut down):
 *      R1 noted file and folder are removed (by identity, through a handle)
 *      R2 the noted folder swapped for a junction to a victim folder
 *         holding a file of the same name: the victim and its file stay
 *      R3 a noted file replaced by another file of the same name (not the
 *         object that was noted): it stays
 *   L  is3lib.c: a _SETUP.LIB whose member sizes wrap 32-bit arithmetic is
 *      refused (no read past the buffer)
 *   T  tempdir.c: the base is %TEMP% (was %WINDIR%\Temp elevated until
 *      2026-11-27 night; the pin is re/pindir_test.c)
 * 2026-11-27: 11/11; the v1.0.0.0 tag's sources (the new calls shimmed to
 * what the tag did): 6 FAIL (G3 x2, R2, R3, L1, T1).
 * Build (from re/, w64devkit first on PATH):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I../src32 -o secfix.exe
 *     secfix_test.c ../src32/grpfix.c ../src32/rollback.c ../src32/is3lib.c
 *     ../src32/blast.c ../src32/tempdir.c ../src32/is3util.c
 * usage: secfix <empty scratch folder inside the project> */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "grpfix.h"
#include "rollback.h"
#include "is3lib.h"
#include "tempdir.h"

static int fails, runs;
static char base[MAX_PATH];

static void check(int ok, const char *what)
{
    runs++;
    if (!ok) fails++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

static void at(char *out, const char *a)
{
    snprintf(out, MAX_PATH, "%s\\%s", base, a);
}

static int exists(const char *p)
{
    return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES;
}

static void mkfile(const char *p)
{
    HANDLE h = CreateFileA(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    DWORD w;
    if (h != INVALID_HANDLE_VALUE) { WriteFile(h, "x", 1, &w, NULL); CloseHandle(h); }
}

/* mklink /J link target */
static int junction(const char *link, const char *target)
{
    char cmd[3 * MAX_PATH], sys[MAX_PATH], exe[MAX_PATH];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD rc = 1;
    GetSystemDirectoryA(sys, sizeof sys);
    snprintf(exe, sizeof exe, "%s\\cmd.exe", sys);
    snprintf(cmd, sizeof cmd, "\"%s\" /c mklink /J \"%s\" \"%s\" >nul", exe, link, target);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(exe, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi))
        return 0;
    WaitForSingleObject(pi.hProcess, 10000);
    GetExitCodeProcess(pi.hProcess, &rc);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return rc == 0 && exists(link);
}

static void test_grpfix(void)
{
    char a[MAX_PATH], t[MAX_PATH], j[MAX_PATH], p[MAX_PATH], f[MAX_PATH];

    at(a, "g1");
    CreateDirectoryA(a, NULL);
    check(grpfix_rm_empty(a) && !exists(a), "G1 an empty real folder is removed");

    at(t, "g2_target");
    at(j, "g2_link");
    CreateDirectoryA(t, NULL);
    if (!junction(j, t)) { check(0, "G2 setup (mklink /J)"); return; }
    grpfix_rm_empty(j);
    check(exists(t), "G2 a junction is not followed: its target stays");
    RemoveDirectoryA(j);                   /* the junction itself */

    at(t, "g3_real");
    CreateDirectoryA(t, NULL);
    snprintf(p, sizeof p, "%s\\Group", t);
    CreateDirectoryA(p, NULL);
    at(j, "g3_parent");
    if (!junction(j, t)) { check(0, "G3 setup (mklink /J)"); return; }
    snprintf(p, sizeof p, "%s\\Group", j);
    check(!grpfix_rm_empty(p), "G3 a folder reached through a junction above it is refused");
    snprintf(p, sizeof p, "%s\\Group", t);
    check(exists(p), "G3 the real folder stays");
    RemoveDirectoryA(j);

    at(a, "g4");
    CreateDirectoryA(a, NULL);
    snprintf(f, sizeof f, "%s\\keep.lnk", a);
    mkfile(f);
    check(!grpfix_rm_empty(a) && exists(f), "G4 a folder that is not empty stays");
}

static void test_rollback(void)
{
    char d[MAX_PATH], f[MAX_PATH], v[MAX_PATH], vf[MAX_PATH], old[MAX_PATH];
    HANDLE h;

    rb_reset();
    at(d, "r1");
    CreateDirectoryA(d, NULL);
    rb_note_dir(d);
    snprintf(f, sizeof f, "%s\\file.dat", d);
    h = CreateFileA(f, GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL);   /* write-only, as an engine copy */
    rb_note_file_h(f, h);
    CloseHandle(h);
    rb_rollback(NULL);
    check(!exists(f) && !exists(d), "R1 noted file and folder removed (by identity)");

    rb_reset();
    at(d, "r2");
    CreateDirectoryA(d, NULL);
    rb_note_dir(d);
    snprintf(f, sizeof f, "%s\\GAME.DLL", d);
    mkfile(f);
    rb_note_file(f, 0);
    at(v, "r2_victim");
    CreateDirectoryA(v, NULL);
    snprintf(vf, sizeof vf, "%s\\GAME.DLL", v);
    mkfile(vf);
    at(old, "r2_moved");
    if (!MoveFileA(d, old) || !junction(d, v)) { check(0, "R2 setup (rename + mklink /J)"); return; }
    rb_rollback(NULL);
    check(exists(vf), "R2 folder swapped for a junction: the victim's file stays");
    check(exists(v), "R2 the victim folder stays");
    RemoveDirectoryA(d);

    rb_reset();
    at(d, "r3");
    CreateDirectoryA(d, NULL);
    snprintf(f, sizeof f, "%s\\a.dat", d);
    mkfile(f);
    rb_note_file(f, 0);
    DeleteFileA(f);
    mkfile(f);                             /* another file at the same name */
    rb_rollback(NULL);
    check(exists(f), "R3 a file put in the noted one's place stays");
}

static void wr32(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24);
}

static void test_is3lib(void)
{
    static const unsigned char magic[8] = { 0x13, 0x5D, 0x65, 0x8C, 0x3A, 0x01, 0x02, 0x00 };
    static unsigned char d[400];
    static is3lib_archive a;
    size_t p;
    int r;

    memset(d, 0, sizeof d);
    memcpy(d, magic, 8);
    d[0x0C] = 2;                            /* two members */
    wr32(d + 0x12, sizeof d);               /* archive length */
    wr32(d + 0x29, 300);                    /* directory at 300 */
    /* member 1 at 255: csize 0xFFFFFFF0 (255 + that wraps to 239) */
    p = 300;
    wr32(d + p + 0x0E, 0xFFFFFFF0UL);
    wr32(d + p + 0x12, 0xFFFFFFF0UL);
    d[p + 0x22] = 0x29 + 2; d[p + 0x28] = 1; d[p + 0x29] = 'A';
    /* member 2 at 239: csize 61 (239 + 61 = 300, the directory) */
    p += 0x29 + 2;
    wr32(d + p + 0x0E, 61);
    wr32(d + p + 0x12, 61);
    d[p + 0x22] = 0x29 + 2; d[p + 0x28] = 1; d[p + 0x29] = 'B';
    r = is3lib_parse(d, sizeof d, &a);
    check(r != IS3LIB_OK, "L1 a _SETUP.LIB whose member sizes wrap is refused");
}

static void test_tempdir(void)
{
    /* 2026-11-27 night (owner): SEC1's %WINDIR%\Temp base is gone (Defender
     * took the elevated drop there for a trojan); the base is the
     * original's %TEMP% again, made safe by the pin (re/pindir_test.c). */
    char out[MAX_PATH], want[MAX_PATH];
    unsigned long kb = 0;
    GetEnvironmentVariableA("TEMP", want, sizeof want);
    check(is3_find_temp_dir(1024, 0, out, sizeof out, &kb) && !lstrcmpiA(out, want),
          "T1 the base is %TEMP% (the original's first choice)");
}

int main(int argc, char **argv)
{
    if (argc < 2) { printf("usage: secfix <empty scratch folder>\n"); return 2; }
    if (!GetFullPathNameA(argv[1], sizeof base, base, NULL)) return 2;
    CreateDirectoryA(base, NULL);
    test_grpfix();
    test_rollback();
    test_is3lib();
    test_tempdir();
    printf("%d run, %d FAIL\n", runs, fails);
    return fails ? 1 : 0;
}
