/* Harness: the Windows folder's listings without today's component
 * stores (x86redir.c pr_FindFirstFileA / pr_FindNextFileA, owner field
 * round 2026-11-15: Barbie Print'n Play's FindAllFiles(WINDIR,
 * "Print'~1.lnk") "hangs at 100 %").  This exe plays the engine image
 * (is3x86.dll patches its IAT at load) and walks the Windows folder the
 * way a recursive script search does (FindFirstFileA "<dir>\*.*",
 * recursing into directories).
 *   1  the listing of <WINDIR>\*.* has no WinSxS / servicing / assembly /
 *      Installer entry, and still has System32, Fonts, INF
 *   2  a direct listing inside one (<WINDIR>\WinSxS\*.*) still works
 *   3  <WINDIR>\WinSxS asked for by name still answers (FindFirstFileA
 *      with no wildcard, and GetFileAttributesA)
 *   4  a listing of another folder (<WINDIR>\System32\*.*) is untouched:
 *      same count with and without the DLL
 *   5  the whole recursive search, with timing (stock vs DLL printed)
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o prune.exe prune_test.c
 *      (a name with no wildcard is a lookup, never pruned)
 * usage: prune <is3x86.dll | none> */
#include <windows.h>
#include <stdio.h>
#include <string.h>

static int fails;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static unsigned long g_files, g_dirs;
static void walk(const char *d)
{
    char p[1024];
    WIN32_FIND_DATAA f;
    HANDLE h;
    snprintf(p, sizeof p, "%s\\*.*", d);
    if ((h = FindFirstFileA(p, &f)) == INVALID_HANDLE_VALUE) return;
    do {
        if (!strcmp(f.cFileName, ".") || !strcmp(f.cFileName, "..")) continue;
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            g_dirs++;
            if (strlen(d) + strlen(f.cFileName) + 3 < sizeof p) {
                snprintf(p, sizeof p, "%s\\%s", d, f.cFileName);
                walk(p);
            }
        } else {
            g_files++;
        }
    } while (FindNextFileA(h, &f));
    FindClose(h);
}

/* Does the listing of dir\*.* hold an entry called name? Count in *n. */
static int lists(const char *dir, const char *name, unsigned long *n)
{
    char p[MAX_PATH];
    WIN32_FIND_DATAA f;
    HANDLE h;
    int seen = 0;
    if (n) *n = 0;
    snprintf(p, sizeof p, "%s\\*.*", dir);
    if ((h = FindFirstFileA(p, &f)) == INVALID_HANDLE_VALUE) return 0;
    do {
        if (n) (*n)++;
        if (name && !lstrcmpiA(f.cFileName, name)) seen = 1;
    } while (FindNextFileA(h, &f));
    FindClose(h);
    return seen;
}

int main(int argc, char **argv)
{
    char win[MAX_PATH], p[MAX_PATH + 16], what[300];
    unsigned long n, n2;
    WIN32_FIND_DATAA f;
    HANDLE h;
    DWORD t;
    int dll;

    if (argc != 2) { printf("usage: prune <is3x86.dll | none>\n"); return 2; }
    GetWindowsDirectoryA(win, sizeof win);
    snprintf(p, sizeof p, "%s\\System32", win);
    lists(p, NULL, &n2);                                     /* before the DLL */
    dll = lstrcmpiA(argv[1], "none") != 0;
    if (dll && !LoadLibraryA(argv[1])) { printf("load failed %lu\n", GetLastError()); return 2; }

    if (dll) {
        check(!lists(win, "WinSxS", NULL) && !lists(win, "servicing", NULL) &&
              !lists(win, "assembly", NULL) && !lists(win, "Installer", NULL),
              "1 <WINDIR>\\*.* lists no WinSxS / servicing / assembly / Installer");
        check(lists(win, "System32", NULL) && lists(win, "Fonts", NULL) && lists(win, "INF", NULL),
              "1 ... and still lists System32, Fonts, INF");
        snprintf(p, sizeof p, "%s\\WinSxS", win);
        lists(p, NULL, &n);
        check(n > 2, "2 <WINDIR>\\WinSxS\\*.* still lists its contents");
        snprintf(p, sizeof p, "%s\\WinSxS", win);
        h = FindFirstFileA(p, &f);
        check(h != INVALID_HANDLE_VALUE && GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES,
              "3 <WINDIR>\\WinSxS by name still answers");
        if (h != INVALID_HANDLE_VALUE) FindClose(h);
        snprintf(p, sizeof p, "%s\\System32", win);
        lists(p, NULL, &n);
        snprintf(what, sizeof what, "4 <WINDIR>\\System32\\*.* untouched (%lu entries, %lu before)", n, n2);
        check(n == n2, what);
    }
    t = GetTickCount();
    walk(win);
    printf("     5 recursive search of %s (%s): %lu files, %lu folders, %lu ms\n",
           win, dll ? "with the DLL" : "stock", g_files, g_dirs, GetTickCount() - t);
    printf("%s: %d failure(s)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
