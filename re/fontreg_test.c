/* Harness: font registrations under WOW64 (x86redir.c fr_*).  Owner field
 * round 5, 2026-11-16: Rugrats Print Shop registers its fonts as
 * C:\Windows\system32\<x>.ttf under HKLM\SOFTWARE\Microsoft\Windows NT\
 * CurrentVersion\Fonts; the 32-bit engine's system32 is SysWOW64 on disk
 * and the key is shared, so 64-bit Windows finds none of them.
 *
 * This exe plays the engine image (is3x86.dll loaded into it patches its
 * imports, as in hkstat).  HKLM is redirected for this process to
 * HKCU\Software\IS3FrTest (RegOverridePredefKey), so nothing outside
 * HKCU is touched; the "system folder file" is kernel32.dll, which is in
 * both System32 and SysWOW64.  First the stock calls (no DLL), then the
 * same with the DLL.  Run from a project folder (it writes win.ini /
 * other.ini and a font copy in the current directory and removes them).
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o fontreg.exe fontreg_test.c -lgdi32 -ladvapi32
 * usage: fontreg <is3x86.dll>   (absolute path) */
#define _WIN32_WINNT 0x0600
#include <windows.h>
#include <stdio.h>
#include <string.h>

static int fails;
static char g_sys[MAX_PATH], g_wow[MAX_PATH], g_dir[MAX_PATH];
static const char FONTS[] = "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts";

static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static void join(char *out, const char *a, const char *b)
{
    sprintf(out, "%s\\%s", a, b);
}

/* Set value v = data under HKLM\sub (one create), read it back into out. */
static void set_get(const char *sub, const char *v, const char *data, char *out)
{
    HKEY k;
    DWORD n = MAX_PATH, t;
    out[0] = '\0';
    if (RegCreateKeyExA(HKEY_LOCAL_MACHINE, sub, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &k, NULL))
        return;
    RegSetValueExA(k, v, 0, REG_SZ, (const BYTE *)data, (DWORD)strlen(data) + 1);
    RegQueryValueExA(k, v, NULL, &t, (BYTE *)out, &n);
    RegCloseKey(k);
}

/* The same, walking the path a level at a time (3.00.077's way). */
static void set_get_walk(const char *v, const char *data, char *out)
{
    char path[sizeof FONTS], *tok;
    HKEY cur = HKEY_LOCAL_MACHINE, next;
    DWORD n = MAX_PATH, t;
    out[0] = '\0';
    lstrcpyA(path, FONTS);
    for (tok = strtok(path, "\\"); tok; tok = strtok(NULL, "\\")) {
        if (RegCreateKeyExA(cur, tok, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &next, NULL)) return;
        if (cur != HKEY_LOCAL_MACHINE) RegCloseKey(cur);
        cur = next;
    }
    RegSetValueExA(cur, v, 0, REG_SZ, (const BYTE *)data, (DWORD)strlen(data) + 1);
    RegQueryValueExA(cur, v, NULL, &t, (BYTE *)out, &n);
    RegCloseKey(cur);
}

/* RegOpenKeyA (no Ex) on the existing key. */
static void set_get_open(const char *v, const char *data, char *out)
{
    HKEY k;
    DWORD n = MAX_PATH, t;
    out[0] = '\0';
    if (RegOpenKeyA(HKEY_LOCAL_MACHINE, FONTS, &k)) return;
    RegSetValueExA(k, v, 0, REG_SZ, (const BYTE *)data, (DWORD)strlen(data) + 1);
    RegQueryValueExA(k, v, NULL, &t, (BYTE *)out, &n);
    RegCloseKey(k);
}

static void ini_get(const char *file, const char *sec, const char *data, char *out)
{
    char path[MAX_PATH];
    join(path, g_dir, file);
    DeleteFileA(path);
    out[0] = '\0';
    WritePrivateProfileStringA(sec, "T (TrueType)", data, path);
    GetPrivateProfileStringA(sec, "T (TrueType)", "", out, MAX_PATH, path);
    DeleteFileA(path);
}

static void round_(int dll)
{
    char sysk[MAX_PATH], wowk[MAX_PATH], upper[MAX_PATH], nofile[MAX_PATH], trap[MAX_PATH];
    char got[MAX_PATH], what[512];
    const char *tag = dll ? "dll  " : "stock";
    const char *want = dll ? wowk : sysk;
    size_t i;

    join(sysk, g_sys, "kernel32.dll");
    join(wowk, g_wow, "kernel32.dll");
    lstrcpyA(upper, sysk);
    for (i = 0; upper[i]; i++) if (upper[i] >= 'a' && upper[i] <= 'z') upper[i] = (char)(upper[i] - 32);
    join(nofile, g_sys, "is3_no_such_font.ttf");
    snprintf(trap, sizeof trap, "%.200sx\\kernel32.dll", g_sys);

    set_get(FONTS, "A (TrueType)", sysk, got);
    sprintf(what, "%s Fonts key, system folder file: \"%s\"", tag, got);
    check(!lstrcmpiA(got, want), what);

    set_get(FONTS, "B (TrueType)", upper, got);
    sprintf(what, "%s Fonts key, upper-case path: \"%s\"", tag, got);
    check(!lstrcmpiA(got, want), what);

    set_get_walk("C (TrueType)", sysk, got);
    sprintf(what, "%s Fonts key walked a level at a time: \"%s\"", tag, got);
    check(!lstrcmpiA(got, want), what);

    set_get_open("D (TrueType)", sysk, got);
    sprintf(what, "%s Fonts key by RegOpenKeyA: \"%s\"", tag, got);
    check(!lstrcmpiA(got, want), what);

    set_get(FONTS, "E (TrueType)", nofile, got);
    sprintf(what, "%s file not in SysWOW64: unchanged \"%s\"", tag, got);
    check(!lstrcmpA(got, nofile), what);

    set_get(FONTS, "F (TrueType)", trap, got);
    sprintf(what, "%s system32x\\ prefix: unchanged \"%s\"", tag, got);
    check(!lstrcmpA(got, trap), what);

    set_get("SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\FontsX", "G", sysk, got);
    sprintf(what, "%s FontsX key: unchanged \"%s\"", tag, got);
    check(!lstrcmpA(got, sysk), what);

    set_get("SOFTWARE\\IS3Other", "H", sysk, got);
    sprintf(what, "%s other key: unchanged \"%s\"", tag, got);
    check(!lstrcmpA(got, sysk), what);

    /* win.ini [Fonts] itself is not written: Windows maps that section to
     * the real HKLM Fonts key (IniFileMapping) even for a win.ini in
     * another folder, past RegOverridePredefKey (measured 2026-11-16: not
     * written to the file), so an elevated run would change the host. */
    ini_get("win.ini", "Other", sysk, got);
    sprintf(what, "%s win.ini [Other]: unchanged \"%s\"", tag, got);
    check(!lstrcmpA(got, sysk), what);
    ini_get("other.ini", "Fonts", sysk, got);
    sprintf(what, "%s other.ini [Fonts]: unchanged \"%s\"", tag, got);
    check(!lstrcmpA(got, sysk), what);
}

int main(int argc, char **argv)
{
    typedef UINT (WINAPI *gw_t)(LPSTR, UINT);
    typedef int (WINAPI *afr_t)(LPCSTR);
    gw_t gw = (gw_t)(void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetSystemWow64DirectoryA");
    HKEY root;
    HMODULE gdi = LoadLibraryA("gdi32.dll");   /* a static import of every engine */
    FARPROC realp = GetProcAddress(gdi, "AddFontResourceA"), p;
    char font[MAX_PATH], src[MAX_PATH], what[300];

    if (argc < 2) { printf("usage: fontreg <is3x86.dll>\n"); return 2; }
    if (!gw || !gw(g_wow, MAX_PATH) || !GetSystemDirectoryA(g_sys, MAX_PATH)) {
        printf("skip: not WOW64\n");
        return 0;
    }
    GetCurrentDirectoryA(MAX_PATH, g_dir);
    if (RegCreateKeyExA(HKEY_CURRENT_USER, "Software\\IS3FrTest", 0, NULL, 0, KEY_ALL_ACCESS,
                        NULL, &root, NULL) ||
        RegOverridePredefKey(HKEY_LOCAL_MACHINE, root)) {
        printf("FAIL: cannot redirect HKLM\n");
        return 1;
    }

    round_(0);
    if (!LoadLibraryA(argv[1])) { printf("FAIL: load %s: %lu\n", argv[1], GetLastError()); return 1; }
    round_(1);

    /* A script DLL call into gdi32 (the engine's GetProcAddress). */
    p = GetProcAddress(gdi, "AddFontResourceA");
    check(p && p != realp, "dll   GetProcAddress(gdi32, AddFontResourceA) from the engine: hook");
    p = GetProcAddress(gdi, "AddFontResource");
    check(!p, "dll   GetProcAddress(gdi32, AddFontResource): NULL as before");
    GetWindowsDirectoryA(src, MAX_PATH);
    lstrcatA(src, "\\Fonts\\marlett.ttf");
    join(font, g_dir, "is3fr_test.ttf");
    if (CopyFileA(src, font, FALSE)) {
        afr_t add = (afr_t)(void *)GetProcAddress(gdi, "AddFontResourceA");
        afr_t rem = (afr_t)(void *)GetProcAddress(gdi, "RemoveFontResourceA");
        int n = add ? add(font) : 0, r = rem ? rem(font) : 0;
        sprintf(what, "dll   AddFontResourceA / RemoveFontResourceA pass through (%d, %d)", n, r);
        check(n > 0 && r, what);
        DeleteFileA(font);
    } else {
        printf("skip AddFontResourceA pass-through (no marlett.ttf)\n");
    }

    RegOverridePredefKey(HKEY_LOCAL_MACHINE, NULL);
    RegCloseKey(root);
    RegDeleteTreeA(HKEY_CURRENT_USER, "Software\\IS3FrTest");
    printf("%d failure(s)\n", fails);
    return fails ? 1 : 0;
}
