/* Live harness for is3x86.dll's Apps details (2026-11-15).  The child
 * plays the engine: it loads is3x86.dll (which patches this image's
 * imports), creates its keys through its own ADVAPI32 RegCreateKeyExA
 * import and ends with its own KERNEL32 ExitProcess import, like
 * DeinstallStart and the engine's exit.  The parent checks what the hook
 * wrote.  Uses HKCU's real Uninstall / App Paths layout (HKCU is the
 * engine's non-admin root) with keys named IS3AppsLiveTest*, deleted at
 * the end; the InstallationInfo key is HKLM-only, so Publisher comes
 * from the program's version resource here (appsinfo_test covers HKLM's
 * role through its layout switch).
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -D_WIN32_WINNT=0x0600
 *     -o appslive.exe appslive_test.c
 * usage: appslive <is3x86.dll> <scratch dir> <exe with a version resource> [walk]
 * "walk": the child creates each key a level at a time, each under the
 * handle of the one before (3.00.077's 0x4494F4: strtok on "\"), as
 * Full Tilt's engine does (field round 2, 2026-11-15: no details). */
#include <windows.h>
#include <stdio.h>
#include <string.h>

#define UNIN "Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\IS3AppsLiveTest"
#define APPP "Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\IS3AppsLiveTest.exe"

static int runs, fails;
static void check(const char *what, int ok)
{
    runs++;
    if (!ok) fails++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

static void setsz(HKEY k, const char *n, const char *v)
{
    RegSetValueExA(k, n, 0, REG_SZ, (const BYTE *)v, (DWORD)strlen(v) + 1);
}

static int g_walk;

/* RegCreateKeyExA(root, path) the 3.00.077 way: one level per call. */
static LONG create(HKEY root, const char *path, HKEY *out)
{
    char buf[512], *tok;
    HKEY cur = root, next;
    LONG r = ERROR_SUCCESS;
    if (!g_walk)
        return RegCreateKeyExA(root, path, 0, NULL, 0, KEY_ALL_ACCESS, NULL, out, NULL);
    lstrcpynA(buf, path, sizeof buf);
    for (tok = strtok(buf, "\\"); tok; tok = strtok(NULL, "\\")) {
        r = RegCreateKeyExA(cur, tok, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &next, NULL);
        if (cur != root) RegCloseKey(cur);
        if (r) return r;
        cur = next;
    }
    *out = cur;
    return r;
}

static int child(const char *dll, const char *inst)
{
    char game[MAX_PATH], us[1024];
    HKEY k;
    if (!LoadLibraryA(dll)) return 3;
    snprintf(game, sizeof game, "%s\\GAME.EXE", inst);
    if (!create(HKEY_CURRENT_USER, APPP, &k)) {
        setsz(k, NULL, game);
        setsz(k, "Path", inst);
        RegCloseKey(k);
    }
    if (!create(HKEY_CURRENT_USER, UNIN, &k)) {
        snprintf(us, sizeof us, "C:\\Windows\\uninst.exe -f\"%s\\DeIsL1.isu\"", inst);
        setsz(k, "UninstallString", us);
        setsz(k, "DisplayName", "IS3 Apps live test");
        RegCloseKey(k);
    }
    ExitProcess(0);
}

static int getsz(const char *n, char *out, DWORD len)
{
    HKEY k;
    DWORD t = 0;
    int ok = 0;
    out[0] = 0;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, UNIN, 0, KEY_QUERY_VALUE, &k)) return 0;
    ok = !RegQueryValueExA(k, n, NULL, &t, (BYTE *)out, &len) && t == REG_SZ;
    RegCloseKey(k);
    return ok;
}

int main(int argc, char **argv)
{
    char T[MAX_PATH], inst[MAX_PATH], game[MAX_PATH], p[MAX_PATH], cmd[3 * MAX_PATH + 64], v[MAX_PATH];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD code = 99, kb = 0, len = sizeof kb, t = 0;
    HKEY k;

    if (argc >= 4 && !strcmp(argv[1], "-child")) {
        g_walk = argc == 5 && !strcmp(argv[4], "walk");
        return child(argv[2], argv[3]);
    }
    if (argc < 4) { printf("usage: appslive <is3x86.dll> <scratch dir> <versioned exe>\n"); return 2; }
    GetFullPathNameA(argv[2], MAX_PATH, T, NULL);
    snprintf(inst, sizeof inst, "%s\\inst", T);
    snprintf(game, sizeof game, "%s\\GAME.EXE", inst);
    CreateDirectoryA(T, NULL);
    CreateDirectoryA(inst, NULL);
    if (!CopyFileA(argv[3], game, FALSE)) { printf("cannot copy %s\n", argv[3]); return 2; }
    snprintf(p, sizeof p, "%s\\DeIsL1.isu", inst);
    {
        HANDLE h = CreateFileA(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        static char z[3000];
        DWORD w;
        if (h != INVALID_HANDLE_VALUE) { WriteFile(h, z, sizeof z, &w, NULL); CloseHandle(h); }
    }
    RegDeleteTreeA(HKEY_CURRENT_USER, UNIN);   RegDeleteKeyA(HKEY_CURRENT_USER, UNIN);
    RegDeleteTreeA(HKEY_CURRENT_USER, APPP);   RegDeleteKeyA(HKEY_CURRENT_USER, APPP);

    GetModuleFileNameA(NULL, p, sizeof p);
    snprintf(cmd, sizeof cmd, "\"%s\" -child \"%s\" \"%s\"%s", p, argv[1], inst,
             argc == 5 && !strcmp(argv[4], "walk") ? " walk" : "");
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        printf("cannot start child %lu\n", GetLastError());
        return 2;
    }
    WaitForSingleObject(pi.hProcess, 30000);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    check("child ran and exited through ExitProcess", code == 0);

    check("Publisher written (program CompanyName)", getsz("Publisher", v, sizeof v) && v[0]);
    printf("     Publisher \"%s\"\n", v);
    check("DisplayVersion written", getsz("DisplayVersion", v, sizeof v) && v[0]);
    printf("     DisplayVersion \"%s\"\n", v);
    check("DisplayIcon = the App Paths program", getsz("DisplayIcon", v, sizeof v) && !lstrcmpiA(v, game));
    if (!RegOpenKeyExA(HKEY_CURRENT_USER, UNIN, 0, KEY_QUERY_VALUE, &k)) {
        RegQueryValueExA(k, "EstimatedSize", NULL, &t, (BYTE *)&kb, &len);
        RegCloseKey(k);
    }
    {
        WIN32_FILE_ATTRIBUTE_DATA a, b;
        char isu[MAX_PATH];
        DWORD want = 0;
        snprintf(isu, sizeof isu, "%s\\DeIsL1.isu", inst);
        if (GetFileAttributesExA(game, GetFileExInfoStandard, &a) &&
            GetFileAttributesExA(isu, GetFileExInfoStandard, &b))
            want = (a.nFileSizeLow + b.nFileSizeLow + 1023) / 1024;
        check("EstimatedSize = KB of the log folder", t == REG_DWORD && kb == want && want);
        printf("     EstimatedSize %lu (want %lu)\n", (unsigned long)kb, (unsigned long)want);
    }
    getsz("DisplayName", v, sizeof v);
    check("DisplayName untouched", !strcmp(v, "IS3 Apps live test"));
    {   /* RC26 (owner 2026-11-20): remove only, "Uninstall" not "Uninstall/Change" */
        DWORD nm = 0, nr = 0, tm = 0, tr = 0, l1 = sizeof nm, l2 = sizeof nr;
        if (!RegOpenKeyExA(HKEY_CURRENT_USER, UNIN, 0, KEY_QUERY_VALUE, &k)) {
            RegQueryValueExA(k, "NoModify", NULL, &tm, (BYTE *)&nm, &l1);
            RegQueryValueExA(k, "NoRepair", NULL, &tr, (BYTE *)&nr, &l2);
            RegCloseKey(k);
        }
        check("NoModify and NoRepair = 1 (RC26)", tm == REG_DWORD && nm == 1 &&
                                                  tr == REG_DWORD && nr == 1);
    }

    RegDeleteTreeA(HKEY_CURRENT_USER, UNIN);   RegDeleteKeyA(HKEY_CURRENT_USER, UNIN);
    RegDeleteTreeA(HKEY_CURRENT_USER, APPP);   RegDeleteKeyA(HKEY_CURRENT_USER, APPP);
    check("test keys removed",
          RegOpenKeyExA(HKEY_CURRENT_USER, UNIN, 0, KEY_READ, &k) != 0 &&
          RegOpenKeyExA(HKEY_CURRENT_USER, APPP, 0, KEY_READ, &k) != 0);
    printf("%d/%d passed\n", runs - fails, runs);
    return fails != 0;
}
