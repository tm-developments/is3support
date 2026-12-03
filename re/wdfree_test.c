/* Harness: the working folder of programs the engine starts (x86redir.c
 * wd_move / wd_create / wd_winexec; owner Sandbox SX 2026-11-26: WorldNet's
 * 7-Zip, Inno and IExpress self-extractors left their temp folder empty
 * but undeletable -- a program setup started kept it as its working
 * folder).  This exe plays the engine image (is3x86.dll patches its IAT
 * at load); the folder it is started in when the DLL loads plays the
 * package folder, its own folder the private one.  Each case runs
 * cmd.exe, which writes its working folder ("cd") to a file.
 *   1  CreateProcessA, inherited package folder, a program elsewhere
 *      (cmd.exe): started in cmd.exe's own folder
 *   2  the same with an explicit folder below the package folder
 *   3  an argument names a file in the package folder by a relative
 *      path (rel.txt): left in the package folder
 *   4  an explicit folder elsewhere: left as given
 *   5  WinExec, inherited package folder: cmd.exe's folder, and the
 *      engine's own working folder is the package folder again after
 *   6  a program inside the package folder: left there
 *   7  a wildcard argument matching a file there (*.txt): left there
 *   8  a quoted program path: moved as in 1
 *   9  the private folder (this exe's own) as the working folder: moved
 *  10  IS3_X86_PKGDIR is set to the package folder for the children
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -o wdfree.exe wdfree_test.c
 * usage: wdfree <is3x86.dll> <scratch dir>  (re/_wutl95.dll beside wdfree.exe) */
#include <windows.h>
#include <stdio.h>
#include <string.h>

static int fails;
static char S[MAX_PATH], PKG[MAX_PATH], SUB[MAX_PATH], OTHER[MAX_PATH], CMDDIR[MAX_PATH];
static char SELFDIR[MAX_PATH];

static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static void trim(char *s)
{
    size_t n = strlen(s);
    while (n && (s[n - 1] == '\r' || s[n - 1] == '\n' || s[n - 1] == ' ' || s[n - 1] == '\\'))
        s[--n] = '\0';
}

static void longp(const char *in, char *out)
{
    char t[MAX_PATH];
    if (!GetLongPathNameA(in, t, sizeof t)) lstrcpynA(t, in, sizeof t);
    lstrcpynA(out, t, MAX_PATH);
    trim(out);
}

/* Waits up to 8 s for file f, returns its first line (long form). */
static int result(const char *f, char *out)
{
    int i;
    FILE *fp;
    out[0] = '\0';
    for (i = 0; i < 80; i++) {
        if ((fp = fopen(f, "r")) != NULL) {
            char line[MAX_PATH];
            if (fgets(line, sizeof line, fp)) {
                fclose(fp);
                trim(line);
                longp(line, out);
                return 1;
            }
            fclose(fp);
        }
        Sleep(100);
    }
    return 0;
}

static int run(const char *app, const char *cmdline, const char *dir)
{
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char buf[2048];
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    lstrcpynA(buf, cmdline, sizeof buf);
    if (!CreateProcessA(app, buf, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, dir, &si, &pi))
        return 0;
    WaitForSingleObject(pi.hProcess, 10000);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 1;
}

static void one(int no, const char *app, const char *fmt, const char *dir,
                const char *want, const char *label)
{
    char out[MAX_PATH], cmd[2048], got[MAX_PATH], what[1024];
    snprintf(out, sizeof out, "%s\\out%d.txt", S, no);
    DeleteFileA(out);
    snprintf(cmd, sizeof cmd, fmt, out);
    if (!run(app, cmd, dir)) {
        snprintf(what, sizeof what, "%d %s: CreateProcessA failed %lu", no, label, GetLastError());
        check(0, what);
        return;
    }
    result(out, got);
    snprintf(what, sizeof what, "%d %s: started in \"%s\" (want \"%s\")", no, label, got, want);
    check(!lstrcmpiA(got, want), what);
}

int main(int argc, char **argv)
{
    char t[MAX_PATH], out[MAX_PATH], got[MAX_PATH], what[1024], cmd[2048], cmdexe[MAX_PATH];
    char *fp;
    FILE *f;
    UINT r;

    if (argc < 3) { printf("usage: wdfree <is3x86.dll> <scratch dir>\n"); return 2; }
    longp(argv[2], S);
    CreateDirectoryA(S, NULL);
    snprintf(PKG, sizeof PKG, "%s\\pkg", S);
    snprintf(SUB, sizeof SUB, "%s\\pkg\\sub", S);
    snprintf(OTHER, sizeof OTHER, "%s\\other", S);
    CreateDirectoryA(PKG, NULL);
    CreateDirectoryA(SUB, NULL);
    CreateDirectoryA(OTHER, NULL);
    snprintf(t, sizeof t, "%s\\rel.txt", PKG);
    if ((f = fopen(t, "w")) != NULL) { fputs("x\n", f); fclose(f); }
    if (!SearchPathA(NULL, "cmd.exe", NULL, sizeof cmdexe, cmdexe, &fp)) {
        printf("FAIL no cmd.exe\n");
        return 2;
    }
    lstrcpynA(CMDDIR, cmdexe, sizeof CMDDIR);
    *strrchr(CMDDIR, '\\') = '\0';
    longp(CMDDIR, CMDDIR);
    snprintf(t, sizeof t, "%s\\cmdcopy.exe", PKG);
    CopyFileA(cmdexe, t, FALSE);
    GetModuleFileNameA(NULL, SELFDIR, sizeof SELFDIR);
    *strrchr(SELFDIR, '\\') = '\0';
    longp(SELFDIR, SELFDIR);

    SetEnvironmentVariableA("IS3_X86_PKGDIR", NULL);
    if (!SetCurrentDirectoryA(PKG)) { printf("FAIL cd %s\n", PKG); return 2; }
    if (!LoadLibraryA(argv[1])) { printf("FAIL load %s: %lu\n", argv[1], GetLastError()); return 2; }
    longp(PKG, PKG);
    printf("     package \"%s\", cmd.exe in \"%s\", private \"%s\"\n", PKG, CMDDIR, SELFDIR);

    one(1, NULL, "cmd.exe /c cd > \"%s\"", NULL, CMDDIR, "inherited package folder");
    one(2, NULL, "cmd.exe /c cd > \"%s\"", SUB, CMDDIR, "explicit folder below the package folder");
    one(3, NULL, "cmd.exe /c cd > \"%s\" & rem rel.txt", NULL, PKG, "relative argument rel.txt");
    longp(OTHER, t);
    one(4, NULL, "cmd.exe /c cd > \"%s\"", OTHER, t, "explicit folder elsewhere");

    snprintf(out, sizeof out, "%s\\out5.txt", S);
    DeleteFileA(out);
    snprintf(cmd, sizeof cmd, "cmd.exe /c cd > \"%s\"", out);
    r = WinExec(cmd, SW_HIDE);
    result(out, got);
    snprintf(what, sizeof what, "5 WinExec: %u, started in \"%s\" (want \"%s\")", r, got, CMDDIR);
    check(r > 31 && !lstrcmpiA(got, CMDDIR), what);
    GetCurrentDirectoryA(sizeof t, t);
    longp(t, t);
    snprintf(what, sizeof what, "5 the engine's own folder after WinExec: \"%s\"", t);
    check(!lstrcmpiA(t, PKG), what);

    snprintf(t, sizeof t, "\"%s\\cmdcopy.exe\" /c cd > \"%%s\"", PKG);
    one(6, NULL, t, NULL, PKG, "a program inside the package folder");
    one(7, NULL, "cmd.exe /c cd > \"%s\" & rem *.txt", NULL, PKG, "wildcard argument *.txt");
    snprintf(t, sizeof t, "\"%s\" /c cd > \"%%s\"", cmdexe);
    one(8, NULL, t, NULL, CMDDIR, "quoted program path");
    one(9, NULL, "cmd.exe /c cd > \"%s\"", SELFDIR, CMDDIR, "private folder");

    t[0] = '\0';
    GetEnvironmentVariableA("IS3_X86_PKGDIR", t, sizeof t);
    longp(t, t);
    snprintf(what, sizeof what, "10 IS3_X86_PKGDIR = \"%s\"", t);
    check(!lstrcmpiA(t, PKG), what);

    {   /* 11: WUTL95's own WinExec (its folder windows, FR8) */
        typedef UINT (WINAPI *Exec_t)(LPCSTR, UINT);
        char wp[MAX_PATH];
        HMODULE w;
        Exec_t ex;
        GetModuleFileNameA(NULL, wp, sizeof wp);
        strcpy(strrchr(wp, '\\') + 1, "_wutl95.dll");
        w = LoadLibraryA(wp);
        ex = w ? (Exec_t)(void (*)(void))GetProcAddress(w, "UqWinExec") : NULL;
        check(ex != NULL, "11 stand-in _wutl95.dll UqWinExec");
        if (ex) {
            snprintf(out, sizeof out, "%s\\out11.txt", S);
            DeleteFileA(out);
            snprintf(cmd, sizeof cmd, "cmd.exe /c cd > \"%s\"", out);
            r = ex(cmd, SW_HIDE);
            result(out, got);
            snprintf(what, sizeof what, "11 WUTL95 WinExec: %u, started in \"%s\" (want \"%s\")",
                     r, got, CMDDIR);
            check(r > 31 && !lstrcmpiA(got, CMDDIR), what);
            GetCurrentDirectoryA(sizeof t, t);
            longp(t, t);
            snprintf(what, sizeof what, "11 the engine's own folder after: \"%s\"", t);
            check(!lstrcmpiA(t, PKG), what);
        }
    }

    SetCurrentDirectoryA(S);
    printf(fails ? "FAILED %d\n" : "PASSED\n", fails);
    return fails ? 1 : 0;
}
