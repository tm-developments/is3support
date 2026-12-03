/* Harness: the user's Start menu goes to the All Users one (w95dirs.c
 * entries 3 / 4, x86redir.c explorer_map, wutl_patch's FindFirstFileA /
 * DeleteFileA / MultiByteToWideChar, and uf_wrap in UNINST.EXE's look
 * DLL).  Owner 2026-11-24, Windows 7 Abrams: its program folder window
 * opened an empty per-user copy of the folder while the shortcuts were in
 * All Users; "fix it so it pulls from the all users program folder when
 * explorer is invoked, and make sure no user specific copies of folders
 * are present".
 *
 * This exe plays the engine image (is3x86.dll patches its imports at
 * load); a stand-in _wutl95.dll (sm_wutl.c, built into the scratch dir)
 * plays WUTL95; a copy of this exe named explorer.exe writes the command
 * line it got to <scratch>\cmd.txt.  U = the user's Start menu, A = All
 * Users', X = a Programs entry only All Users has, 8 = U's 8.3 form.
 *   A1 engine WinExec("<s>\explorer.exe U\Programs\X") -> A\Programs\X
 *   A2 engine CreateProcessA(NULL, same, 8.3 form)      -> A\Programs\X
 *   A3 engine WinExec of another program: unchanged
 *   B1 engine GetFileAttributesA(U\Programs\X): found (mapped)
 *   B2 engine CreateDirectoryA(U\Programs\IS3 smtest): no per-user folder
 *      (made in All Users when elevated, then removed; else refused)
 *   C1 WUTL95 MultiByteToWideChar(U\...\x.lnk, -1)       -> A\...\x.lnk
 *   C2 the same with a length count (no NUL), C3 with the NUL counted
 *   C4 a path elsewhere: unchanged
 *   D1 WUTL95 FindFirstFileA(U\Programs\X): found
 *   E1 WUTL95 WinExec("<s>\explorer.exe U\Programs\X") -> A\Programs\X
 * With "look" and the theme-only version.dll (uf_wrap, fallback only):
 *   F1 GetFileAttributesA(U\Programs\X): found (only All Users has it)
 *   F2 GetFileAttributesA(U\Programs\Y), Y only per-user: found as given
 *   F3 a name in neither: not found
 *   F4 FindFirstFileA(U\Programs\X\*): found
 *   B3 the engine creates a folder whose empty per-user copy exists (an
 *      earlier install's): the copy is removed; B4 one with contents is
 *      kept; B5 the user's Startup folder is never removed
 * With "none" (stock): A1, A2, B1, B2 (per-user folder made), B3, C1-C3, D1,
 * E1 FAIL.
 * Build (from re/):
 *   i686-w64-mingw32-windres uquote.rc -O coff -o uquote.res
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o stmenu.exe stmenu_test.c uquote.res
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -shared -Wl,--kill-at
 *     -o <scratch>\_wutl95.dll sm_wutl.c
 * usage: stmenu <is3x86.dll | none> <scratch dir, no blanks>
 *        stmenu look <IS3.UninstLook\version.dll>          (project folder) */
#include <windows.h>
#include <stdio.h>
#include <string.h>

static int fails;
static char g_dir[MAX_PATH], g_log[MAX_PATH * 2];
static char U[MAX_PATH], A[MAX_PATH], X[MAX_PATH], Y[MAX_PATH], U8[MAX_PATH];

typedef BOOL (WINAPI *sp_t)(HWND, LPSTR, int, BOOL);
typedef BOOL (WINAPI *cd_t)(LPCSTR, LPSECURITY_ATTRIBUTES);
typedef BOOL (WINAPI *rd_t)(LPCSTR);
typedef DWORD (WINAPI *ga_t)(LPCSTR);
typedef BOOL (WINAPI *df_t)(LPCSTR);
typedef HANDLE (WINAPI *cf_t)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static cd_t k_cd;           /* the real kernel32 functions (looked up by the stand-in) */
static rd_t k_rd;
static ga_t k_ga;
static df_t k_df;
static cf_t k_cf;

static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static int exists(const char *p) { return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES; }

/* The command line the explorer.exe copy got, after launching cmd. */
static int got(int how, const char *cmd, char *out, size_t cap)
{
    char buf[1024];
    FILE *f;
    int t;
    size_t n;
    DeleteFileA(g_log);
    lstrcpynA(buf, cmd, sizeof buf);
    if (how == 0) {
        if (WinExec(buf, SW_HIDE) < 32) return 0;
    } else {
        STARTUPINFOA si;
        PROCESS_INFORMATION pi;
        memset(&si, 0, sizeof si);
        si.cb = sizeof si;
        if (!CreateProcessA(NULL, buf, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return 0;
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    for (t = 0; t < 100; t++) {
        Sleep(50);
        f = fopen(g_log, "rb");
        if (f) {
            n = fread(out, 1, cap - 1, f);
            fclose(f);
            out[n] = '\0';
            if (n) return 1;
        }
    }
    return 0;
}

static const char *args_of(const char *c)
{
    while (*c == ' ') c++;
    if (*c == '"') { c++; while (*c && *c != '"') c++; if (*c) c++; }
    else while (*c && *c != ' ') c++;
    while (*c == ' ') c++;
    return c;
}

/* X: a Programs entry All Users has and the user's lacks; Y the reverse. */
static void pick(void)
{
    char pat[MAX_PATH * 4], other[MAX_PATH * 3];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    X[0] = Y[0] = '\0';
    sprintf(pat, "%s\\Programs\\*", A);
    if ((h = FindFirstFileA(pat, &fd)) != INVALID_HANDLE_VALUE) {
        do {
            if (fd.cFileName[0] == '.' || !lstrcmpiA(fd.cFileName, "desktop.ini")) continue;
            sprintf(other, "%s\\Programs\\%s", U, fd.cFileName);
            if (!exists(other)) { lstrcpynA(X, fd.cFileName, sizeof X); break; }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    sprintf(pat, "%s\\Programs\\*", U);
    if ((h = FindFirstFileA(pat, &fd)) != INVALID_HANDLE_VALUE) {
        do {
            if (fd.cFileName[0] == '.' || !lstrcmpiA(fd.cFileName, "desktop.ini")) continue;
            sprintf(other, "%s\\Programs\\%s", A, fd.cFileName);
            if (!exists(other)) { lstrcpynA(Y, fd.cFileName, sizeof Y); break; }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
}

static int look(const char *dll)
{
    char p[MAX_PATH * 4];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    if (!LoadLibraryA(dll)) { printf("FAIL load %s: %lu\n", dll, GetLastError()); return 2; }
    printf("look DLL %s\n", dll);
    if (!X[0]) { printf("skip F: no All-Users-only Programs entry here\n"); return 0; }
    sprintf(p, "%s\\Programs\\%s", U, X);
    check(GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES, "F1 a per-user path only All Users has: found there");
    if (Y[0]) {
        sprintf(p, "%s\\Programs\\%s", U, Y);
        check(GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES, "F2 a per-user-only entry: found as given");
    } else {
        printf("skip F2: no per-user-only Programs entry here\n");
    }
    sprintf(p, "%s\\Programs\\IS3 no such folder 7f3a", U);
    check(GetFileAttributesA(p) == INVALID_FILE_ATTRIBUTES, "F3 in neither: not found");
    sprintf(p, "%s\\Programs\\%s\\*", U, X);
    h = FindFirstFileA(p, &fd);
    check(h != INVALID_HANDLE_VALUE, "F4 FindFirstFileA under it: found");
    if (h != INVALID_HANDLE_VALUE) FindClose(h);
    printf("%s\n", fails ? "FAILED" : "PASSED");
    return fails != 0;
}

int main(int argc, char **argv)
{
    char self[MAX_PATH], ex[MAX_PATH * 2], cmd[4096], out[4096], want[4096], p[MAX_PATH * 4],
         wd[MAX_PATH];
    const char *leaf;
    sp_t sp;
    int stock;

    GetModuleFileNameA(NULL, self, sizeof self);
    leaf = strrchr(self, '\\');
    leaf = leaf ? leaf + 1 : self;
    if (!lstrcmpiA(leaf, "other.exe")) return 0;          /* A3's program */
    if (!lstrcmpiA(leaf, "explorer.exe")) {
        FILE *f;
        lstrcpynA(p, self, sizeof p);
        strcpy(strrchr(p, '\\') + 1, "cmd.txt");
        f = fopen(p, "wb");
        if (f) { fputs(GetCommandLineA(), f); fclose(f); }
        return 0;
    }
    if (argc != 3) { printf("usage: stmenu <is3x86.dll | none | look> <scratch dir | look DLL>\n"); return 2; }

    sp = (sp_t)(void (*)(void))GetProcAddress(LoadLibraryA("shell32.dll"), "SHGetSpecialFolderPathA");
    if (!sp || !sp(NULL, U, 0x0B, FALSE) || !sp(NULL, A, 0x16, FALSE)) { printf("FAIL shell folders\n"); return 2; }
    if (!GetShortPathNameA(U, U8, sizeof U8)) lstrcpyA(U8, U);
    pick();
    printf("user  %s\nall   %s\n8.3   %s\nX     %s\nY     %s\n", U, A, U8, X, Y);
    if (!lstrcmpiA(argv[1], "look")) return look(argv[2]);

    stock = !lstrcmpiA(argv[1], "none");
    GetFullPathNameA(argv[2], sizeof g_dir, g_dir, NULL);
    CreateDirectoryA(g_dir, NULL);
    sprintf(g_log, "%s\\cmd.txt", g_dir);
    sprintf(ex, "%s\\explorer.exe", g_dir);
    CopyFileA(self, ex, FALSE);
    if (!stock && !LoadLibraryA(argv[1])) { printf("FAIL load %s: %lu\n", argv[1], GetLastError()); return 2; }
    printf("%s\n", stock ? "stock (no DLL)" : argv[1]);
    {   /* The real kernel32 functions, looked up by the stand-in (this exe's
         * own GetProcAddress answers with the engine's hooks). */
        typedef FARPROC (WINAPI *proc_t)(LPCSTR);
        char dll[MAX_PATH * 2];
        HMODULE w;
        proc_t pr = NULL;
        sprintf(dll, "%s\\_wutl95.dll", g_dir);
        if (!(w = LoadLibraryA(dll)) || !(pr = (proc_t)(void (*)(void))GetProcAddress(w, "SmProc"))) {
            printf("FAIL load %s: %lu\n", dll, GetLastError());
            return 2;
        }
        k_cd = (cd_t)(void (*)(void))pr("CreateDirectoryA");
        k_rd = (rd_t)(void (*)(void))pr("RemoveDirectoryA");
        k_ga = (ga_t)(void (*)(void))pr("GetFileAttributesA");
        k_df = (df_t)(void (*)(void))pr("DeleteFileA");
        k_cf = (cf_t)(void (*)(void))pr("CreateFileA");
    }
    if (!X[0]) { printf("FAIL no All-Users-only Programs entry to test with\n"); return 2; }

    sprintf(cmd, "%s %s\\Programs\\%s", ex, U, X);
    sprintf(want, "%s\\Programs\\%s", A, X);
    check(got(0, cmd, out, sizeof out) && !strcmp(args_of(out), want), "A1 engine WinExec explorer.exe <user>: All Users");
    if (strcmp(args_of(out), want)) printf("     got  [%s]\n", args_of(out));
    sprintf(cmd, "%s %s\\Programs\\%s", ex, U8, X);
    check(got(1, cmd, out, sizeof out) && !strcmp(args_of(out), want), "A2 engine CreateProcessA, 8.3 form: All Users");
    if (strcmp(args_of(out), want)) printf("     got  [%s]\n", args_of(out));
    {
        char other[MAX_PATH * 2];
        sprintf(other, "%s\\other.exe", g_dir);
        CopyFileA(self, other, FALSE);
        /* other.exe gets no cmd.txt (not explorer.exe): only check that the
         * launch is not rewritten by looking at nothing; the rule is
         * covered by explorer_map's program test.  Kept as a smoke run. */
        sprintf(cmd, "%s %s\\Programs\\%s", other, U, X);
        check(WinExec(cmd, SW_HIDE) >= 32, "A3 another program still starts");
    }

    sprintf(p, "%s\\Programs\\%s", U, X);
    check(GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES, "B1 engine GetFileAttributesA(<user>\\Programs\\X): found");
    {
        char per[MAX_PATH * 4], all[MAX_PATH * 4];
        BOOL r;
        sprintf(per, "%s\\Programs\\IS3 smtest", U);
        sprintf(all, "%s\\Programs\\IS3 smtest", A);
        RemoveDirectoryA(per);
        r = CreateDirectoryA(per, NULL);
        /* Its existence through the real kernel32 (not the patched import). */
        {
            int per_made = k_ga(per) != INVALID_FILE_ATTRIBUTES, all_made = k_ga(all) != INVALID_FILE_ATTRIBUTES;
            check(!per_made, "B2 engine CreateDirectoryA(<user>\\Programs\\...): no per-user folder");
            printf("     CreateDirectoryA %d, All Users copy %s\n", r, all_made ? "made (removed)" : "not made (not elevated)");
            if (per_made) k_rd(per);
            if (all_made) k_rd(all);
        }
    }
    {   /* B3-B5: an earlier install's empty per-user folder goes; others stay.
         * Real kernel32 calls (k_*) set up and look; the patched imports act. */
        char left[MAX_PATH * 4], full[MAX_PATH * 4], file[MAX_PATH * 5], st[MAX_PATH * 4], all[MAX_PATH * 4];
        sprintf(left, "%s\\Programs\\IS3 smleft", U);
        sprintf(all, "%s\\Programs\\IS3 smleft", A);
        k_cd(left, NULL);
        CreateDirectoryA(left, NULL);                    /* the engine's call */
        check(k_ga(left) == INVALID_FILE_ATTRIBUTES, "B3 an empty per-user copy of the folder: removed");
        k_rd(left);
        if (k_ga(all) != INVALID_FILE_ATTRIBUTES) k_rd(all);
        sprintf(full, "%s\\Programs\\IS3 smfull", U);
        sprintf(file, "%s\\keep.txt", full);
        k_cd(full, NULL);
        {
            HANDLE fh = k_cf(file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
            if (fh != INVALID_HANDLE_VALUE) CloseHandle(fh);
            printf("     B4 set-up: file %s\n", k_ga(file) != INVALID_FILE_ATTRIBUTES ? "written" : "NOT written");
        }
        CreateDirectoryA(full, NULL);
        check(k_ga(file) != INVALID_FILE_ATTRIBUTES, "B4 a per-user folder with contents: kept");
        k_df(file);
        k_rd(full);
        sprintf(all, "%s\\Programs\\IS3 smfull", A);
        if (k_ga(all) != INVALID_FILE_ATTRIBUTES) k_rd(all);
        sprintf(st, "%s\\Programs\\Startup", U);
        if (k_ga(st) != INVALID_FILE_ATTRIBUTES) {
            CreateDirectoryA(st, NULL);
            check(k_ga(st) != INVALID_FILE_ATTRIBUTES, "B5 the user's Startup folder: never removed");
            if (k_ga(st) == INVALID_FILE_ATTRIBUTES) k_cd(st, NULL);   /* put back on a FAIL */
        } else {
            printf("skip B5: no per-user Startup folder here\n");
        }
    }

    {
        typedef INT (WINAPI *find_t)(LPCSTR);
        typedef INT (WINAPI *wide_t)(LPCSTR, INT, LPWSTR, INT);
        typedef UINT (WINAPI *exec_t)(LPCSTR);
        HMODULE w;
        char dll[MAX_PATH * 2];
        WCHAR wout[MAX_PATH * 4];
        char back[MAX_PATH * 4], src[MAX_PATH * 4], other[MAX_PATH];
        int k;
        sprintf(dll, "%s\\_wutl95.dll", g_dir);
        w = GetModuleHandleA(dll);
        if (!w) { printf("FAIL load %s: %lu\n", dll, GetLastError()); return 2; }
        sprintf(src, "%s\\Programs\\iM1A2 Abrams\\Abrams.lnk", U);
        sprintf(want, "%s\\Programs\\iM1A2 Abrams\\Abrams.lnk", A);
        k = ((wide_t)(void (*)(void))GetProcAddress(w, "SmWide"))(src, -1, wout, MAX_PATH * 2);
        WideCharToMultiByte(CP_ACP, 0, wout, -1, back, sizeof back, NULL, NULL);
        check(k > 0 && !strcmp(back, want), "C1 WUTL95 MultiByteToWideChar(-1): All Users");
        if (strcmp(back, want)) printf("     got  [%s]\n", back);
        memset(wout, 0, sizeof wout);
        k = ((wide_t)(void (*)(void))GetProcAddress(w, "SmWide"))(src, lstrlenA(src), wout, MAX_PATH * 2);
        wout[k > 0 ? k : 0] = 0;
        WideCharToMultiByte(CP_ACP, 0, wout, -1, back, sizeof back, NULL, NULL);
        check(k == lstrlenA(want) && !strcmp(back, want), "C2 ... with a length (no NUL): All Users, right count");
        memset(wout, 0, sizeof wout);
        k = ((wide_t)(void (*)(void))GetProcAddress(w, "SmWide"))(src, lstrlenA(src) + 1, wout, MAX_PATH * 2);
        WideCharToMultiByte(CP_ACP, 0, wout, -1, back, sizeof back, NULL, NULL);
        check(k == lstrlenA(want) + 1 && !strcmp(back, want), "C3 ... with the NUL counted: All Users, right count");
        GetCurrentDirectoryA(sizeof wd, wd);
        k = ((wide_t)(void (*)(void))GetProcAddress(w, "SmWide"))(wd, -1, wout, MAX_PATH * 2);
        WideCharToMultiByte(CP_ACP, 0, wout, -1, back, sizeof back, NULL, NULL);
        check(k > 0 && !strcmp(back, wd), "C4 a path elsewhere: unchanged");

        sprintf(p, "%s\\Programs\\%s", U, X);
        check(((find_t)(void (*)(void))GetProcAddress(w, "SmFind"))(p) == 1, "D1 WUTL95 FindFirstFileA(<user>\\Programs\\X): found");

        sprintf(cmd, "%s %s\\Programs\\%s", ex, U, X);
        sprintf(want, "%s\\Programs\\%s", A, X);
        DeleteFileA(g_log);
        ((exec_t)(void (*)(void))GetProcAddress(w, "SmExec"))(cmd);
        {
            FILE *f;
            int t;
            size_t n = 0;
            out[0] = '\0';
            for (t = 0; t < 100 && !n; t++) {
                Sleep(50);
                if ((f = fopen(g_log, "rb")) != NULL) { n = fread(out, 1, sizeof out - 1, f); fclose(f); out[n] = '\0'; }
            }
        }
        check(!strcmp(args_of(out), want), "E1 WUTL95 WinExec explorer.exe <user>: All Users");
        if (strcmp(args_of(out), want)) printf("     got  [%s]\n", args_of(out));
        (void)other;
    }

    printf("%s\n", fails ? "FAILED" : "PASSED");
    return fails != 0;
}
