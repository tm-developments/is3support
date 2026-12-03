/* Harness for src32/appsinfo.c (2026-11-15): Apps details for IS3
 * installs.  Plays the engine's RegCreateKeyExA / Wgrp95AddItemEx / exit
 * against a scratch layout under HKCU\Software\IS3AppsTest and scratch
 * files; the real Uninstall / App Paths keys are never touched.
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -D_WIN32_WINNT=0x0600
 *     -I../src32 -o appsinfo.exe appsinfo_test.c ../src32/appsinfo.c -lversion
 * usage: appsinfo <scratch dir> <exe with a version resource> */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "appsinfo.h"

#define BASE   "Software\\IS3AppsTest"
#define SOFT   BASE "\\Soft\\"
#define UNIN   BASE "\\Uninstall\\"
#define APPP   BASE "\\App Paths\\"

static int runs, fails;
static char T[MAX_PATH], INST[MAX_PATH], GAME[MAX_PATH], SRC[MAX_PATH];

static void check(const char *what, int ok)
{
    runs++;
    if (!ok) fails++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

static void mkfile(const char *p, DWORD size)
{
    static char buf[4096];
    HANDLE h = CreateFileA(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    DWORD w;
    if (h == INVALID_HANDLE_VALUE) { printf("cannot create %s\n", p); return; }
    while (size) {
        DWORD n = size > sizeof buf ? (DWORD)sizeof buf : size;
        WriteFile(h, buf, n, &w, NULL);
        size -= n;
    }
    CloseHandle(h);
}

/* A minimal real icon file: ICO header, one 1x1 entry (appsinfo.c only
 * reads the header). */
static void mkico(const char *p)
{
    static const unsigned char ico[] = { 0, 0, 1, 0, 1, 0, 1, 1, 0, 0, 1, 0, 32, 0,
                                         0, 0, 0, 0, 22, 0, 0, 0 };
    FILE *f = fopen(p, "wb");
    if (f) { fwrite(ico, 1, sizeof ico, f); fclose(f); }
}

static HKEY mkkey(const char *sub)
{
    HKEY k = NULL;
    if (RegCreateKeyExA(HKEY_CURRENT_USER, sub, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &k, NULL))
        printf("cannot create HKCU\\%s\n", sub);
    else
        appsinfo_note_key(HKEY_CURRENT_USER, sub);   /* what the hook does */
    return k;
}

static void setsz(HKEY k, const char *n, const char *v)
{
    RegSetValueExA(k, n, 0, REG_SZ, (const BYTE *)v, (DWORD)strlen(v) + 1);
}

static int getsz(const char *sub, const char *n, char *out, DWORD len)
{
    HKEY k;
    DWORD t = 0;
    int ok = 0;
    out[0] = 0;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, sub, 0, KEY_QUERY_VALUE, &k)) return 0;
    if (!RegQueryValueExA(k, n, NULL, &t, (BYTE *)out, &len) && t == REG_SZ) ok = 1;
    else out[0] = 0;
    RegCloseKey(k);
    return ok;
}

static int getdw(const char *sub, const char *n, DWORD *v)
{
    HKEY k;
    DWORD t = 0, len = sizeof *v;
    int ok = 0;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, sub, 0, KEY_QUERY_VALUE, &k)) return 0;
    if (!RegQueryValueExA(k, n, NULL, &t, (BYTE *)v, &len) && t == REG_DWORD) ok = 1;
    RegCloseKey(k);
    return ok;
}

static int has_value(const char *sub, const char *n)
{
    HKEY k;
    int r;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, sub, 0, KEY_QUERY_VALUE, &k)) return 0;
    r = RegQueryValueExA(k, n, NULL, NULL, NULL, NULL) == ERROR_SUCCESS;
    RegCloseKey(k);
    return r;
}

static void wipe(void)
{
    RegDeleteTreeA(HKEY_CURRENT_USER, BASE);
    RegDeleteKeyA(HKEY_CURRENT_USER, BASE);
}

/* The test's own read of the exe's version strings. */
static void exe_strings(const char *exe, char *company, char *version)
{
    DWORD h = 0, sz = GetFileVersionInfoSizeA(exe, &h);
    void *d;
    WORD *tr;
    UINT n;
    char q[96];
    char *v;
    company[0] = version[0] = 0;
    if (!sz || !(d = malloc(sz))) return;
    if (GetFileVersionInfoA(exe, 0, sz, d) &&
        VerQueryValueA(d, "\\VarFileInfo\\Translation", (void **)&tr, &n) && n >= 4) {
        sprintf(q, "\\StringFileInfo\\%04x%04x\\CompanyName", tr[0], tr[1]);
        if (VerQueryValueA(d, q, (void **)&v, &n) && n) lstrcpynA(company, v, MAX_PATH);
        sprintf(q, "\\StringFileInfo\\%04x%04x\\ProductVersion", tr[0], tr[1]);
        if (VerQueryValueA(d, q, (void **)&v, &n) && n) lstrcpynA(version, v, MAX_PATH);
    }
    free(d);
}

static DWORD tree_kb(const char *dir)
{
    /* independent count: the files this harness made */
    WIN32_FIND_DATAA fd;
    char p[MAX_PATH];
    unsigned long long b = 0;
    HANDLE h;
    sprintf(p, "%s\\*", dir);
    h = FindFirstFileA(p, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            char s[MAX_PATH];
            sprintf(s, "%s\\%s", dir, fd.cFileName);
            {                                           /* one level: data\ */
                WIN32_FIND_DATAA f2;
                char p2[MAX_PATH];
                HANDLE h2;
                sprintf(p2, "%s\\*", s);
                h2 = FindFirstFileA(p2, &f2);
                if (h2 != INVALID_HANDLE_VALUE) {
                    do if (!(f2.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) b += f2.nFileSizeLow;
                    while (FindNextFileA(h2, &f2));
                    FindClose(h2);
                }
            }
        } else b += fd.nFileSizeLow;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return (DWORD)((b + 1023) / 1024);
}

int main(int argc, char **argv)
{
    char buf[MAX_PATH], v[MAX_PATH], us[1024], co[MAX_PATH], ver[MAX_PATH], wd[MAX_PATH];
    DWORD kb = 0;
    HKEY k;

    if (argc < 3) { printf("usage: appsinfo <scratch dir> <versioned exe>\n"); return 2; }
    GetFullPathNameA(argv[1], MAX_PATH, T, NULL);
    GetFullPathNameA(argv[2], MAX_PATH, SRC, NULL);
    sprintf(INST, "%s\\inst", T);
    sprintf(GAME, "%s\\GAME.EXE", INST);
    CreateDirectoryA(T, NULL);
    CreateDirectoryA(INST, NULL);
    sprintf(buf, "%s\\data", INST);
    CreateDirectoryA(buf, NULL);
    if (!CopyFileA(SRC, GAME, FALSE)) { printf("cannot copy %s\n", SRC); return 2; }
    sprintf(buf, "%s\\data\\a.bin", INST);  mkfile(buf, 5000);
    sprintf(buf, "%s\\DeIsL1.isu", INST);   mkfile(buf, 1234);
    exe_strings(GAME, co, ver);
    printf("exe: company \"%s\", version \"%s\"\n", co, ver);
    GetWindowsDirectoryA(wd, sizeof wd);

    appsinfo_init();
    appsinfo_set_layout(HKEY_CURRENT_USER, SOFT, UNIN, APPP);

    /* ---- parsing */
    check("exe_of quoted + args",
          appsinfo_exe_of("\"C:\\A B\\Game.exe\" -x", buf, sizeof buf) && !strcmp(buf, "C:\\A B\\Game.exe"));
    check("exe_of unquoted with spaces + args",
          appsinfo_exe_of("C:\\Program Files\\Maxis\\FTILT.EXE /f", buf, sizeof buf) &&
          !strcmp(buf, "C:\\Program Files\\Maxis\\FTILT.EXE"));
    check("exe_of plain", appsinfo_exe_of("C:\\G\\g.exe", buf, sizeof buf) && !strcmp(buf, "C:\\G\\g.exe"));
    check("exe_of not a program", !appsinfo_exe_of("C:\\G\\README.TXT", buf, sizeof buf));
    check("log_dir quoted",
          appsinfo_log_dir("C:\\Windows\\uninst.exe -f\"C:\\Program Files (x86)\\Maxis\\FullTilt\\DeIsL1.isu\"", buf, sizeof buf) &&
          !strcmp(buf, "C:\\Program Files (x86)\\Maxis\\FullTilt"));
    check("log_dir unquoted",
          appsinfo_log_dir("C:\\Windows\\uninst.exe -fC:\\FOG41\\DeIsL1.isu", buf, sizeof buf) && !strcmp(buf, "C:\\FOG41"));
    check("log_dir: an .ins script is no log",
          !appsinfo_log_dir("C:\\Ports\\RB\\setup.exe -funiRBM.ins", buf, sizeof buf));
    check("log_dir at a drive root gives the root",
          appsinfo_log_dir("u.exe -fC:\\DeIsL1.isu", buf, sizeof buf) && !strcmp(buf, "C:\\"));
    check("dir_ok: drive root refused", !appsinfo_dir_ok("C:\\"));
    check("dir_ok: Windows folder refused", !appsinfo_dir_ok(wd));
    sprintf(buf, "%s\\System32", wd);
    check("dir_ok: below Windows refused", !appsinfo_dir_ok(buf));
    if (GetEnvironmentVariableA("ProgramFiles", buf, sizeof buf))
        check("dir_ok: Program Files root refused", !appsinfo_dir_ok(buf));
    if (GetEnvironmentVariableA("USERPROFILE", buf, sizeof buf))
        check("dir_ok: profile root refused", !appsinfo_dir_ok(buf));
    check("dir_ok: install folder taken", appsinfo_dir_ok(INST));
    check("dir_kb counts the tree", appsinfo_dir_kb(INST) == tree_kb(INST) && tree_kb(INST) > 0);

    /* ---- A: InstallationInfo key, App Paths, Uninstall (Full Tilt shape) */
    wipe();
    appsinfo_reset();
    k = mkkey(SOFT "Maxis\\Full Tilt\\1.0");               if (k) RegCloseKey(k);
    k = mkkey(SOFT "Other Co\\Later\\9.9");                if (k) RegCloseKey(k);
    k = mkkey(APPP "GAME.EXE");
    if (k) { setsz(k, NULL, GAME); setsz(k, "Path", INST); RegCloseKey(k); }
    k = mkkey(UNIN "FullTiltv1");
    sprintf(us, "C:\\Windows\\uninst.exe -f\"%s\\DeIsL1.isu\"", INST);
    if (k) { setsz(k, "UninstallString", us); setsz(k, "DisplayName", "Full Tilt! Pinball"); RegCloseKey(k); }
    appsinfo_finish();
    check("A Publisher = InstallationInfo company",
          getsz(UNIN "FullTiltv1", "Publisher", v, sizeof v) && !strcmp(v, "Maxis"));
    check("A DisplayVersion = InstallationInfo version",
          getsz(UNIN "FullTiltv1", "DisplayVersion", v, sizeof v) && !strcmp(v, "1.0"));
    check("A DisplayIcon = App Paths program",
          getsz(UNIN "FullTiltv1", "DisplayIcon", v, sizeof v) && !lstrcmpiA(v, GAME));
    check("A EstimatedSize = the log folder's KB",
          getdw(UNIN "FullTiltv1", "EstimatedSize", &kb) && kb == tree_kb(INST));
    check("A DisplayName untouched",
          getsz(UNIN "FullTiltv1", "DisplayName", v, sizeof v) && !strcmp(v, "Full Tilt! Pinball"));
    /* RC26 (owner 2026-11-20): remove only, "Uninstall" not "Uninstall/Change" */
    check("A NoModify = 1", getdw(UNIN "FullTiltv1", "NoModify", &kb) && kb == 1);
    check("A NoRepair = 1", getdw(UNIN "FullTiltv1", "NoRepair", &kb) && kb == 1);
    /* a second finish is a no-op */
    k = mkkey(UNIN "FullTiltv1");
    if (k) { RegDeleteValueA(k, "Publisher"); RegCloseKey(k); }
    appsinfo_finish();
    check("A finish runs once", !has_value(UNIN "FullTiltv1", "Publisher"));

    /* ---- X (RC52q, owner's 8.1 SD7): Windows ended the engine during its
     * copy ("Shut down anyway"): the log is left invalid and the entry
     * stayed after the uninstaller's error.  An entry naming a -f .isu
     * log is removed; one without such a log (cd32.exe) is kept. */
    wipe();
    appsinfo_reset();
    k = mkkey(UNIN "CutOff");
    sprintf(us, "C:\\Windows\\uninst.exe -f\"%s\\DeIsL1.isu\"", INST);
    if (k) { setsz(k, "UninstallString", us); setsz(k, "DisplayName", "Cut Off"); RegCloseKey(k); }
    k = mkkey(UNIN "NoLog");
    if (k) { setsz(k, "UninstallString", "C:\\Windows\\cd32.exe 4.5 (en)"); RegCloseKey(k); }
    appsinfo_set_aborted();
    appsinfo_finish();
    check("X ended during the copy: the -f .isu entry removed",
          !getsz(UNIN "CutOff", "UninstallString", v, sizeof v) && appsinfo_removed() == 1);
    sprintf(buf, "%s\\DeIsL1.isu", INST);
    check("X ... and its log deleted (RC52r: as Exit Setup does)",
          GetFileAttributesA(buf) == INVALID_FILE_ATTRIBUTES && appsinfo_logs_removed(0) == 1);
    mkfile(buf, 1234);                                  /* back for the cases below */
    check("X ... an entry without an .isu log kept (filled as usual)",
          getsz(UNIN "NoLog", "UninstallString", v, sizeof v) && getdw(UNIN "NoLog", "NoModify", &kb));
    /* the same entry with no abort: kept (A's road) */
    wipe();
    appsinfo_reset();
    k = mkkey(UNIN "CutOff");
    if (k) { setsz(k, "UninstallString", us); RegCloseKey(k); }
    appsinfo_finish();
    check("X no abort: the entry kept",
          getsz(UNIN "CutOff", "UninstallString", v, sizeof v) && appsinfo_removed() == 0);

    /* ---- B: values the script wrote stay */
    wipe();
    appsinfo_reset();
    k = mkkey(SOFT "Maxis\\Full Tilt\\1.0");               if (k) RegCloseKey(k);
    k = mkkey(UNIN "Own");
    if (k) {
        DWORD six = 6;
        setsz(k, "UninstallString", us);
        setsz(k, "Publisher", "Script Co");
        setsz(k, "DisplayVersion", "7");
        DWORD zero = 0;
        RegSetValueExA(k, "EstimatedSize", 0, REG_DWORD, (const BYTE *)&six, sizeof six);
        RegSetValueExA(k, "NoModify", 0, REG_DWORD, (const BYTE *)&zero, sizeof zero);
        RegCloseKey(k);
    }
    appsinfo_finish();
    check("B script NoModify (0) kept", getdw(UNIN "Own", "NoModify", &kb) && kb == 0);
    check("B NoRepair added beside it", getdw(UNIN "Own", "NoRepair", &kb) && kb == 1);
    check("B script Publisher kept", getsz(UNIN "Own", "Publisher", v, sizeof v) && !strcmp(v, "Script Co"));
    check("B script DisplayVersion kept", getsz(UNIN "Own", "DisplayVersion", v, sizeof v) && !strcmp(v, "7"));
    check("B script EstimatedSize kept", getdw(UNIN "Own", "EstimatedSize", &kb) && kb == 6);
    check("B no DisplayIcon without a program", !has_value(UNIN "Own", "DisplayIcon"));

    /* ---- C: no script key, no App Paths: the first package shortcut */
    wipe();
    appsinfo_reset();
    k = mkkey(SOFT "Classes\\CLSID\\{x}");                 if (k) RegCloseKey(k);   /* shared tree */
    k = mkkey(SOFT "A\\B\\C\\D");                          if (k) RegCloseKey(k);   /* 4 levels */
    sprintf(buf, "%s\\notepad.exe", wd);
    appsinfo_note_shortcut(buf, NULL, 0, NULL);                                                    /* in Windows */
    sprintf(buf, "\"%s\\UNINST.EXE\" -f\"x.isu\"", INST);
    appsinfo_note_shortcut(buf, NULL, 0, NULL);                                                    /* an uninstaller */
    sprintf(buf, "\"%s\" -play", GAME);
    appsinfo_note_shortcut(buf, NULL, 0, NULL);
    k = mkkey(UNIN "NoInfo");
    if (k) { setsz(k, "UninstallString", us); RegCloseKey(k); }
    appsinfo_finish();
    check("C Publisher = program CompanyName",
          co[0] ? getsz(UNIN "NoInfo", "Publisher", v, sizeof v) && !strcmp(v, co)
                : !has_value(UNIN "NoInfo", "Publisher"));
    check("C DisplayVersion = program version",
          getsz(UNIN "NoInfo", "DisplayVersion", v, sizeof v) && v[0] && strchr(v, ',') == NULL);
    printf("     (DisplayVersion \"%s\")\n", v);
    check("C DisplayIcon = first package shortcut (Windows and uninstaller skipped)",
          getsz(UNIN "NoInfo", "DisplayIcon", v, sizeof v) && !lstrcmpiA(v, GAME));

    /* ---- C2: the main program's shortcut has an icon file of its own */
    {
        char ico[MAX_PATH], want[MAX_PATH + 8];
        wipe();
        appsinfo_reset();
        sprintf(ico, "%s\\GAME.ICO", INST);
        mkico(ico);
        sprintf(buf, "\"%s\" -play", GAME);
        appsinfo_note_shortcut(buf, ico, 0, NULL);
        k = mkkey(UNIN "IconOwn");
        if (k) { setsz(k, "UninstallString", us); RegCloseKey(k); }
        appsinfo_finish();
        check("C2 DisplayIcon = the shortcut's own .ico",
              getsz(UNIN "IconOwn", "DisplayIcon", v, sizeof v) && !lstrcmpiA(v, ico));
        wipe();
        appsinfo_reset();
        appsinfo_note_shortcut(buf, ico, 2, NULL);
        k = mkkey(UNIN "IconOwn");
        if (k) { setsz(k, "UninstallString", us); RegCloseKey(k); }
        appsinfo_finish();
        sprintf(want, "%s,2", ico);
        check("C2 DisplayIcon = .ico,index for a non-zero index",
              getsz(UNIN "IconOwn", "DisplayIcon", v, sizeof v) && !lstrcmpiA(v, want));
        DeleteFileA(ico);
        wipe();
        appsinfo_reset();
        appsinfo_note_shortcut(buf, ico, 0, NULL);                 /* the icon file is gone */
        k = mkkey(UNIN "IconOwn");
        if (k) { setsz(k, "UninstallString", us); RegCloseKey(k); }
        appsinfo_finish();
        check("C2 missing icon file: DisplayIcon = the program",
              getsz(UNIN "IconOwn", "DisplayIcon", v, sizeof v) && !lstrcmpiA(v, GAME));
    }

    /* ---- C3: only the main program's own shortcut gives the icon
     * (AT&T WorldNet, owner field round 3, 2026-11-16: "Netscape
     * Communicator" = plain netscape.exe with the EXE's icon, then "Guest"
     * = netscape.exe -guest with roam_gst.ico, which used to win). */
    {
        char ico[MAX_PATH], want[MAX_PATH + 8];
        sprintf(ico, "%s\\GUEST.ICO", INST);
        mkico(ico);
        wipe();
        appsinfo_reset();
        sprintf(buf, "%s", GAME);
        appsinfo_note_shortcut(buf, GAME, 0, NULL);               /* main: the EXE's icon */
        sprintf(buf, "%s -browser", GAME);
        appsinfo_note_shortcut(buf, GAME, 0, NULL);
        sprintf(buf, "%s -guest", GAME);
        appsinfo_note_shortcut(buf, ico, 0, NULL);                /* another mode, own .ico */
        k = mkkey(UNIN "IconMain");
        if (k) { setsz(k, "UninstallString", us); RegCloseKey(k); }
        appsinfo_finish();
        check("C3 WorldNet shape: DisplayIcon = the program, not -guest's .ico",
              getsz(UNIN "IconMain", "DisplayIcon", v, sizeof v) && !lstrcmpiA(v, GAME));
        printf("     (DisplayIcon \"%s\")\n", v);
        wipe();
        appsinfo_reset();
        sprintf(buf, "\"%s\" -guest", GAME);
        appsinfo_note_shortcut(buf, ico, 0, NULL);                /* first, with arguments */
        sprintf(buf, "\"%s\"", GAME);
        appsinfo_note_shortcut(buf, ico, 3, NULL);                /* later, plain: the main one */
        k = mkkey(UNIN "IconMain");
        if (k) { setsz(k, "UninstallString", us); RegCloseKey(k); }
        appsinfo_finish();
        sprintf(want, "%s,3", ico);
        check("C3 the plain shortcut wins over an earlier one with arguments",
              getsz(UNIN "IconMain", "DisplayIcon", v, sizeof v) && !lstrcmpiA(v, want));
        DeleteFileA(ico);
    }

    /* ---- C4: the product's own shortcut, and icon files that are not
     * icons (Reading Blaster 9-12, owner field round 2026-11-17: "Reading
     * Blaster Ages 9-12" = welcome.exe with rbm.ico; App Paths names
     * rbm.exe, whose only shortcut, "Parent Tips", passes parent.bap with
     * GUIDE.ICO, a renamed Windows program). */
    {
        char rbm[MAX_PATH], guide[MAX_PATH], welcome[MAX_PATH];
        FILE *f;
        sprintf(rbm, "%s\\rbm.ico", INST);
        sprintf(guide, "%s\\guide.ico", INST);
        sprintf(welcome, "%s\\welcome.exe", INST);
        mkico(rbm);
        if ((f = fopen(guide, "wb")) != NULL) { fputs("MZP\220\002", f); fclose(f); }
        mkfile(welcome, 64);
        wipe();
        appsinfo_reset();
        k = mkkey(APPP "rbm.exe");
        if (k) { setsz(k, NULL, GAME); RegCloseKey(k); }
        sprintf(buf, "%s", welcome);
        appsinfo_note_shortcut(buf, rbm, 0, "Reading Blaster Ages 9-12");
        sprintf(buf, "%s parent.bap", GAME);
        appsinfo_note_shortcut(buf, guide, 0, "Parent Tips");
        k = mkkey(UNIN "RB");
        if (k) { setsz(k, "UninstallString", us); setsz(k, "DisplayName", "Reading Blaster Ages 9-12"); RegCloseKey(k); }
        appsinfo_finish();
        check("C4 RB shape: DisplayIcon = the product shortcut's rbm.ico",
              getsz(UNIN "RB", "DisplayIcon", v, sizeof v) && !lstrcmpiA(v, rbm));
        printf("     (DisplayIcon \"%s\")\n", v);

        wipe();                                   /* no product-named shortcut */
        appsinfo_reset();
        k = mkkey(APPP "rbm.exe");
        if (k) { setsz(k, NULL, GAME); RegCloseKey(k); }
        sprintf(buf, "%s parent.bap", GAME);
        appsinfo_note_shortcut(buf, guide, 0, "Parent Tips");
        k = mkkey(UNIN "RB");
        if (k) { setsz(k, "UninstallString", us); setsz(k, "DisplayName", "Reading Blaster Ages 9-12"); RegCloseKey(k); }
        appsinfo_finish();
        check("C4 a renamed program as .ico is not taken: DisplayIcon = the program",
              getsz(UNIN "RB", "DisplayIcon", v, sizeof v) && !lstrcmpiA(v, GAME));

        wipe();                                   /* product shortcut, bad icon */
        appsinfo_reset();
        k = mkkey(APPP "rbm.exe");
        if (k) { setsz(k, NULL, GAME); RegCloseKey(k); }
        sprintf(buf, "%s", welcome);
        appsinfo_note_shortcut(buf, guide, 0, "Reading Blaster Ages 9-12");
        sprintf(buf, "%s", GAME);
        appsinfo_note_shortcut(buf, rbm, 0, "Play");
        k = mkkey(UNIN "RB");
        if (k) { setsz(k, "UninstallString", us); setsz(k, "DisplayName", "reading blaster ages 9-12"); RegCloseKey(k); }
        appsinfo_finish();
        check("C4 product shortcut without a real icon: main's own shortcut's icon",
              getsz(UNIN "RB", "DisplayIcon", v, sizeof v) && !lstrcmpiA(v, rbm));

        wipe();                                   /* WorldNet shape, named */
        appsinfo_reset();
        sprintf(buf, "%s", GAME);
        appsinfo_note_shortcut(buf, GAME, 0, "Netscape Communicator");
        sprintf(buf, "%s -guest", GAME);
        appsinfo_note_shortcut(buf, rbm, 0, "Guest");
        k = mkkey(UNIN "RB");
        if (k) { setsz(k, "UninstallString", us); setsz(k, "DisplayName", "Netscape Communicator"); RegCloseKey(k); }
        appsinfo_finish();
        check("C4 product shortcut using the program's own icon: DisplayIcon = the program",
              getsz(UNIN "RB", "DisplayIcon", v, sizeof v) && !lstrcmpiA(v, GAME));

        /* Owner 2026-11-17: the defined main EXE first, then the app icon. */
        {
            char other[MAX_PATH];
            sprintf(other, "%s\\other.ico", INST);
            mkico(other);
            wipe();                               /* main's .ico beats the product's */
            appsinfo_reset();
            k = mkkey(APPP "rbm.exe");
            if (k) { setsz(k, NULL, GAME); RegCloseKey(k); }
            sprintf(buf, "%s", welcome);
            appsinfo_note_shortcut(buf, rbm, 0, "Reading Blaster Ages 9-12");
            sprintf(buf, "%s", GAME);
            appsinfo_note_shortcut(buf, other, 0, "Play");
            k = mkkey(UNIN "RB");
            if (k) { setsz(k, "UninstallString", us); setsz(k, "DisplayName", "Reading Blaster Ages 9-12"); RegCloseKey(k); }
            appsinfo_finish();
            check("C5 main's own shortcut icon comes before the product shortcut's",
                  getsz(UNIN "RB", "DisplayIcon", v, sizeof v) && !lstrcmpiA(v, other));

            wipe();                               /* main's shortcut uses the EXE's icon */
            appsinfo_reset();
            k = mkkey(APPP "rbm.exe");
            if (k) { setsz(k, NULL, GAME); RegCloseKey(k); }
            sprintf(buf, "%s", welcome);
            appsinfo_note_shortcut(buf, rbm, 0, "Reading Blaster Ages 9-12");
            sprintf(buf, "%s", GAME);
            appsinfo_note_shortcut(buf, NULL, 0, "Play");
            k = mkkey(UNIN "RB");
            if (k) { setsz(k, "UninstallString", us); setsz(k, "DisplayName", "Reading Blaster Ages 9-12"); RegCloseKey(k); }
            appsinfo_finish();
            check("C5 main's shortcut with the program's icon: DisplayIcon = the program",
                  getsz(UNIN "RB", "DisplayIcon", v, sizeof v) && !lstrcmpiA(v, GAME));

            wipe();                               /* no shortcut to main: the app icon */
            appsinfo_reset();
            k = mkkey(APPP "rbm.exe");
            if (k) { setsz(k, NULL, GAME); RegCloseKey(k); }
            sprintf(buf, "%s", welcome);
            appsinfo_note_shortcut(buf, rbm, 0, "Reading Blaster Ages 9-12");
            k = mkkey(UNIN "RB");
            if (k) { setsz(k, "UninstallString", us); setsz(k, "DisplayName", "Reading Blaster Ages 9-12"); RegCloseKey(k); }
            appsinfo_finish();
            check("C5 no shortcut to main: the product shortcut's icon",
                  getsz(UNIN "RB", "DisplayIcon", v, sizeof v) && !lstrcmpiA(v, rbm));
            DeleteFileA(other);
        }

        /* C6 (owner 2026-11-17): a different icon configured in the
         * shortcut -- inside another program, or another icon of main
         * itself -- is used; one that does not exist is not.  GAME is a
         * copy of the version-resource exe (setup32.exe: six icon groups,
         * the first id 7001). */
        {
            char oexe[MAX_PATH], want[MAX_PATH + 16];
            int c;
            static const struct { int other, index, good; const char *what; } cs[] = {
                { 1,   0,    1, "C6 icon in another program: DisplayIcon = that program" },
                { 0,   1,    1, "C6 main's second icon: DisplayIcon = main,1" },
                { 0,   -7001,1, "C6 main's icon by resource id: DisplayIcon = main,-7001" },
                { 0,   99,   0, "C6 icon index past the end: not taken (main itself)" },
                { 1,   -1,   0, "C6 resource id that does not exist: not taken (main itself)" },
            };
            sprintf(oexe, "%s\\other.exe", INST);
            CopyFileA(GAME, oexe, FALSE);
            for (c = 0; c < (int)(sizeof cs / sizeof cs[0]); c++) {
                const char *ic = cs[c].other ? oexe : GAME;
                wipe();
                appsinfo_reset();
                k = mkkey(APPP "rbm.exe");
                if (k) { setsz(k, NULL, GAME); RegCloseKey(k); }
                sprintf(buf, "%s", GAME);
                appsinfo_note_shortcut(buf, ic, cs[c].index, "Play");
                k = mkkey(UNIN "RB");
                if (k) { setsz(k, "UninstallString", us); setsz(k, "DisplayName", "Something Else"); RegCloseKey(k); }
                appsinfo_finish();
                if (!cs[c].good) lstrcpyA(want, GAME);
                else if (cs[c].index) sprintf(want, "%s,%d", ic, cs[c].index);
                else lstrcpyA(want, ic);
                check(cs[c].what, getsz(UNIN "RB", "DisplayIcon", v, sizeof v) && !lstrcmpiA(v, want));
            }
            DeleteFileA(oexe);
        }
        DeleteFileA(rbm);
        DeleteFileA(guide);
        DeleteFileA(welcome);
    }

    /* ---- D: the Uninstall key is gone at exit (abort / uninstall run) */
    wipe();
    appsinfo_reset();
    k = mkkey(SOFT "Maxis\\Full Tilt\\1.0");               if (k) RegCloseKey(k);
    k = mkkey(UNIN "Gone");
    if (k) { setsz(k, "UninstallString", us); RegCloseKey(k); }
    RegDeleteKeyA(HKEY_CURRENT_USER, UNIN "Gone");
    appsinfo_finish();
    check("D removed key not recreated", RegOpenKeyExA(HKEY_CURRENT_USER, UNIN "Gone", 0, KEY_READ, &k) != 0);

    /* ---- E: log at a drive root: size from App Paths Path; .ins uninstall */
    wipe();
    appsinfo_reset();
    k = mkkey(APPP "GAME.EXE");
    if (k) { setsz(k, "Path", INST); RegCloseKey(k); }               /* no default value */
    k = mkkey(UNIN "Root");
    if (k) { setsz(k, "UninstallString", "C:\\Windows\\uninst.exe -fC:\\DeIsL1.isu"); RegCloseKey(k); }
    k = mkkey(UNIN "RB9_12");
    if (k) { setsz(k, "UninstallString", "C:\\Ports\\RB\\setup.exe -funiRBM.ins"); RegCloseKey(k); }
    appsinfo_finish();
    check("E icon from App Paths Path + key name",
          getsz(UNIN "Root", "DisplayIcon", v, sizeof v) && !lstrcmpiA(v, GAME));
    check("E size from App Paths Path when the log is at a root",
          getdw(UNIN "Root", "EstimatedSize", &kb) && kb == tree_kb(INST));
    check("E .ins uninstall entry filled too (second key)",
          getdw(UNIN "RB9_12", "EstimatedSize", &kb) && kb == tree_kb(INST));
    check("E no UninstallString key left alone",
          (k = mkkey(UNIN "Bare")) != NULL && (RegCloseKey(k), 1));
    appsinfo_reset();
    k = mkkey(UNIN "Bare"); if (k) RegCloseKey(k);
    appsinfo_finish();
    check("E key without UninstallString untouched", !has_value(UNIN "Bare", "EstimatedSize") &&
          !has_value(UNIN "Bare", "Publisher"));

    wipe();
    printf("%d/%d passed\n", runs - fails, runs);
    return fails != 0;
}
