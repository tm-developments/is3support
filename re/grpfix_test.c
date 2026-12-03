/* Harness for src32/grpfix.c (2026-11-12): the Start menu folder fix
 * for engine-run uninstall scripts (record + checked search).  Plays
 * _WUTL95.DLL against scratch "Programs" folders with real .lnk files.
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I../src32 -o grpfix.exe
 *     grpfix_test.c ../src32/grpfix.c -lole32
 * Run via PowerShell from a project folder.
 * usage: grpfix <scratch dir> */
#define COBJMACROS
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <stdio.h>
#include <string.h>
#include "grpfix.h"

static const GUID clsid_link = { 0x00021401, 0, 0, { 0xC0, 0, 0, 0, 0, 0, 0, 0x46 } };
static const GUID iid_linka  = { 0x000214EE, 0, 0, { 0xC0, 0, 0, 0, 0, 0, 0, 0x46 } };
static const GUID iid_pfile  = { 0x0000010B, 0, 0, { 0xC0, 0, 0, 0, 0, 0, 0, 0x46 } };

static char T[MAX_PATH], COMMON[MAX_PATH], USERP[MAX_PATH], INI[MAX_PATH], PKG[MAX_PATH];
static int runs, fails;

static void check(const char *what, int ok)
{
    runs++;
    if (!ok) fails++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

static void P(char *out, const char *a, const char *b) { sprintf(out, "%s\\%s", a, b); }
static int isdir(const char *p)
{
    DWORD a = GetFileAttributesA(p);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
static void mkdirs(const char *p)
{
    char b[MAX_PATH], *s;
    lstrcpynA(b, p, MAX_PATH);
    for (s = b + 3; *s; s++) if (*s == '\\') { *s = 0; CreateDirectoryA(b, NULL); *s = '\\'; }
    CreateDirectoryA(b, NULL);
}
static void touch(const char *p)
{
    HANDLE h = CreateFileA(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
}

static void mklink(const char *file, const char *target, const char *args, const char *wd)
{
    IShellLinkA *sl = NULL;
    IPersistFile *pf = NULL;
    WCHAR w[MAX_PATH];
    if (FAILED(CoCreateInstance(&clsid_link, NULL, CLSCTX_INPROC_SERVER, &iid_linka,
                                (void **)&sl))) { printf("no IShellLink\n"); return; }
    IShellLinkA_SetPath(sl, target);
    if (args) IShellLinkA_SetArguments(sl, args);
    if (wd) IShellLinkA_SetWorkingDirectory(sl, wd);
    if (SUCCEEDED(IShellLinkA_QueryInterface(sl, &iid_pfile, (void **)&pf))) {
        MultiByteToWideChar(CP_ACP, 0, file, -1, w, MAX_PATH);
        IPersistFile_Save(pf, w, TRUE);
        IPersistFile_Release(pf);
    }
    IShellLinkA_Release(sl);
}

/* What _WUTL95 would do around grpfix: create the group folder. */
static void install_group(const char *group)
{
    grpfix_create st;
    char p[MAX_PATH];
    grpfix_create_before(group, &st);
    P(p, COMMON, group[0] == '.' ? group + 2 : group);
    mkdirs(p);
    grpfix_create_after(&st);
}

/* A DeleteGroup whose real call deletes the folder if it exists. */
static void uninstall_group(const char *group)
{
    char p[MAX_PATH];
    int existed = grpfix_delete_before(group);
    P(p, COMMON, group);
    if (existed) {          /* stand-in for the real delete */
        char f[MAX_PATH]; WIN32_FIND_DATAA fd; HANDLE h; char pat[MAX_PATH];
        P(pat, p, "*");
        h = FindFirstFileA(pat, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do { if (fd.cFileName[0] != '.') { P(f, p, fd.cFileName); DeleteFileA(f); } }
            while (FindNextFileA(h, &fd));
            FindClose(h);
        }
        RemoveDirectoryA(p);
    }
    grpfix_delete_after(group, existed);
}

static int ini_has(const char *key)
{
    char v[600];
    GetPrivateProfileStringA("Groups", key, "", v, sizeof v, INI);
    return v[0] != 0;
}

int main(int argc, char **argv)
{
    char a[MAX_PATH], b[MAX_PATH], c[MAX_PATH], inst[MAX_PATH], f[MAX_PATH];
    char note[MAX_PATH], win[MAX_PATH], np[MAX_PATH], sh[MAX_PATH];

    if (argc < 2) { printf("usage: grpfix <scratch dir>\n"); return 2; }
    lstrcpynA(T, argv[1], MAX_PATH);
    CoInitialize(NULL);
    P(COMMON, T, "common\\Programs"); P(USERP, T, "user\\Programs");
    P(INI, T, "_is3grp.ini"); P(PKG, T, "pkg");
    mkdirs(COMMON); mkdirs(USERP); mkdirs(PKG);
    DeleteFileA(INI);
    GetWindowsDirectoryA(win, sizeof win);
    P(np, win, "notepad.exe");

    grpfix_init();
    grpfix_set_paths(COMMON, USERP, INI, PKG);

    puts("-- 1. record: install creates Vendor\\Game, uninstall asks for Game");
    install_group(".\\Vendor\\Game");
    P(a, COMMON, "Vendor\\Game");
    check("recorded", ini_has(a));
    P(f, a, "Play.lnk"); mklink(f, np, NULL, NULL);      /* record: no ownership test */
    uninstall_group("Game");
    check("Vendor\\Game removed", !isdir(a));
    P(b, COMMON, "Vendor");
    check("Vendor (created by the install, now empty) removed", !isdir(b));
    check("record dropped", !ini_has(a));

    puts("-- 2. record: vendor folder existed before, holds another product");
    P(b, COMMON, "Vendor2\\Other"); mkdirs(b);
    install_group(".\\Vendor2\\Game2");
    P(a, COMMON, "Vendor2\\Game2");
    uninstall_group("Game2");
    check("Vendor2\\Game2 removed", !isdir(a));
    P(b, COMMON, "Vendor2");
    check("Vendor2 kept", isdir(b));

    puts("-- 3. search: RB-like folder, no record");
    P(inst, T, "Program Files\\Davidson\\RB9_12"); mkdirs(inst);
    P(note, inst, "Readme.TXT"); touch(note);
    GetShortPathNameA(inst, sh, sizeof sh);
    grpfix_note_delete(note, 0);                          /* uninstall deletes it */
    DeleteFileA(note); RemoveDirectoryA(inst);
    P(a, COMMON, "Davidson\\Reading Blaster Ages 9-12"); mkdirs(a);
    P(f, a, "Sampler.lnk"); P(c, PKG, "Previews\\DPS2032.EXE"); mklink(f, c, NULL, NULL);
    P(f, a, "README.lnk");  P(c, inst, "README.TXT"); mklink(f, np, c, inst);
    P(f, a, "Welcome.lnk"); P(c, inst, "Welcome.exe"); mklink(f, c, NULL, sh);
    P(f, a, "desktop.ini"); touch(f);
    uninstall_group("Reading Blaster Ages 9-12");
    check("Davidson\\Reading Blaster Ages 9-12 removed", !isdir(a));
    P(b, COMMON, "Davidson");
    check("empty Davidson removed", !isdir(b));

    puts("-- 4. search refuses a foreign shortcut");
    grpfix_note_delete("C:\\Windows\\rbm.ini", 0);        /* never a root */
    P(a, COMMON, "Other\\Foo"); mkdirs(a);
    P(f, a, "Notepad.lnk"); mklink(f, np, NULL, NULL);
    uninstall_group("Foo");
    check("Other\\Foo kept", isdir(a));

    puts("-- 5. search refuses two matches");
    P(a, COMMON, "V1\\Bar"); mkdirs(a); P(f, a, "x.lnk"); P(c, PKG, "x.exe"); mklink(f, c, NULL, NULL);
    P(b, USERP, "V2\\Bar");  mkdirs(b); P(f, b, "x.lnk"); mklink(f, c, NULL, NULL);
    uninstall_group("Bar");
    check("both Bar kept", isdir(a) && isdir(b));

    puts("-- 6. search refuses a folder with a subfolder");
    P(a, COMMON, "V3\\Baz"); mkdirs(a); P(f, a, "x.lnk"); mklink(f, c, NULL, NULL);
    P(b, a, "sub"); mkdirs(b);
    uninstall_group("Baz");
    check("V3\\Baz kept", isdir(a));

    puts("-- 7. search refuses a non-shortcut file");
    P(a, COMMON, "V4\\Qux"); mkdirs(a); P(f, a, "x.lnk"); mklink(f, c, NULL, NULL);
    P(f, a, "notes.txt"); touch(f);
    uninstall_group("Qux");
    check("V4\\Qux kept", isdir(a));

    puts("-- 8. a folder that exists is the script's own business");
    P(a, COMMON, "Here"); mkdirs(a); P(f, a, "x.lnk"); mklink(f, c, NULL, NULL);
    P(b, COMMON, "V5\\Here"); mkdirs(b); P(f, b, "x.lnk"); mklink(f, c, NULL, NULL);
    uninstall_group("Here");
    check("Here deleted by the script", !isdir(a));
    check("V5\\Here untouched", isdir(b));

    puts("-- 9. user Programs base, no record");
    P(a, USERP, "V6\\Solo"); mkdirs(a); P(f, a, "x.lnk"); mklink(f, c, NULL, NULL);
    uninstall_group("Solo");
    check("user V6\\Solo removed", !isdir(a));

    printf("%d/%d passed\n", runs - fails, runs);
    CoUninitialize();
    return fails != 0;
}
