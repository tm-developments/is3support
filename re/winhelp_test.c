/* Harness: WINHELP.EXE -> WinHlp32 (x86redir.c winhelp_standin, owner
 * 2026-11-18: IS332 sample TWO's SetupFinish runs WINDIR ^ "WINHELP.EXE"
 * on its README.HLP; 64-bit Windows has no WINHELP.EXE).  This exe plays
 * the engine image (is3x86.dll patches its IAT at load).  Each launch is
 * made suspended, its image and command line read, then ended at once.
 *   1  CreateProcessA("\"<WINDIR>\WINHELP.EXE\" <dir>\README.HLP"):
 *      %WINDIR%\winhlp32.exe runs, its command line the same arguments
 *   2  bare "winhelp -k topic <file>" (switches kept)
 *   3  the program in CreateProcessA's first argument (app), the
 *      command line repeating it
 *   4  other programs untouched: "cmd.exe /c exit 7" is cmd.exe
 * Needs %WINDIR%\winhlp32.exe (Windows ships the stub; the real one is an
 * optional update), else everything is reported skipped.  64-bit Windows
 * only: on 32-bit Windows the stand-in steps aside (owner 2026-11-18;
 * WINHELP.EXE runs as written there), so 1-3 would fail by design; not
 * run on 32-bit Windows.
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o winhelpt.exe winhelp_test.c
 * usage: winhelpt <is3x86.dll> */
#include <windows.h>
#include <stdio.h>
#include <string.h>

static int fails;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

typedef BOOL (WINAPI *QueryFullProcessImageNameA_t)(HANDLE, DWORD, LPSTR, PDWORD);
typedef LONG (WINAPI *NtQIP_t)(HANDLE, int, PVOID, ULONG, PULONG);

/* The child's command line from its PEB (32-bit layout: harness only). */
static void child_cmdline(HANDLE ph, char *out, size_t cap)
{
    NtQIP_t q = (NtQIP_t)(void (*)(void))GetProcAddress(GetModuleHandleA("ntdll.dll"),
                                                         "NtQueryInformationProcess");
    struct { LONG exit; PVOID peb; ULONG_PTR mask, prio, pid, parent; } pbi;
    ULONG len = 0;
    DWORD params = 0, buf = 0;
    USHORT n = 0;
    WCHAR w[1024];
    SIZE_T got = 0;
    out[0] = '\0';
    if (!q || q(ph, 0, &pbi, sizeof pbi, &len) != 0 || !pbi.peb) return;
    if (!ReadProcessMemory(ph, (BYTE *)pbi.peb + 0x10, &params, 4, &got) || !params) return;
    if (!ReadProcessMemory(ph, (BYTE *)(ULONG_PTR)params + 0x40, &n, 2, &got) ||
        !ReadProcessMemory(ph, (BYTE *)(ULONG_PTR)params + 0x44, &buf, 4, &got) || !buf) return;
    if (n > sizeof w - 2) n = sizeof w - 2;
    if (!ReadProcessMemory(ph, (BYTE *)(ULONG_PTR)buf, w, n, &got)) return;
    w[n / 2] = 0;
    WideCharToMultiByte(CP_ACP, 0, w, -1, out, (int)cap, NULL, NULL);
}

/* Starts cmd suspended; 1 and its image and command line when it ran. */
static int start(const char *app, const char *cmd, char *img, DWORD cap, char *line, size_t lcap)
{
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char buf[1024];
    QueryFullProcessImageNameA_t q = (QueryFullProcessImageNameA_t)(void (*)(void))
        GetProcAddress(GetModuleHandleA("kernel32.dll"), "QueryFullProcessImageNameA");
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    lstrcpynA(buf, cmd, sizeof buf);
    img[0] = '\0';
    line[0] = '\0';
    if (!CreateProcessA(app, buf, NULL, NULL, FALSE, CREATE_SUSPENDED, NULL, NULL, &si, &pi))
        return 0;
    if (q) q(pi.hProcess, 0, img, &cap);
    child_cmdline(pi.hProcess, line, lcap);
    TerminateProcess(pi.hProcess, 0);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 1;
}

static const char *leaf(const char *p)
{
    const char *s = strrchr(p, '\\');
    return s ? s + 1 : p;
}

/* line ends with the given arguments */
static int ends_with(const char *line, const char *args)
{
    size_t a = strlen(args), l = strlen(line);
    return l >= a && !strcmp(line + l - a, args);
}

int main(int argc, char **argv)
{
    char win[MAX_PATH], help[MAX_PATH + 16], cmd[1024], img[MAX_PATH], line[1024], what[1400];
    int ok;

    if (argc < 2) { printf("usage: winhelpt <is3x86.dll>\n"); return 2; }
    if (!LoadLibraryA(argv[1])) { printf("FAIL load %s: %lu\n", argv[1], GetLastError()); return 2; }
    GetWindowsDirectoryA(win, sizeof win);
    snprintf(help, sizeof help, "%s\\winhlp32.exe", win);
    if (GetFileAttributesA(help) == INVALID_FILE_ATTRIBUTES) {
        printf("skip 1-3: no %s\n", help);
    } else {
        snprintf(cmd, sizeof cmd, "\"%s\\WINHELP.EXE\" C:\\IS3\\TWO\\PROGRAM\\README.HLP", win);
        ok = start(NULL, cmd, img, sizeof img, line, sizeof line);
        snprintf(what, sizeof what, "1 <WINDIR>\\WINHELP.EXE README.HLP ran %.200s, command line %.300s",
                 img, line);
        check(ok && !lstrcmpiA(leaf(img), "winhlp32.exe") &&
              ends_with(line, " C:\\IS3\\TWO\\PROGRAM\\README.HLP"), what);

        ok = start(NULL, "winhelp -k setup C:\\IS3\\A.HLP", img, sizeof img, line, sizeof line);
        snprintf(what, sizeof what, "2 bare winhelp -k setup A.HLP ran %.200s, command line %.300s",
                 img, line);
        check(ok && !lstrcmpiA(leaf(img), "winhlp32.exe") && ends_with(line, " -k setup C:\\IS3\\A.HLP"),
              what);

        snprintf(cmd, sizeof cmd, "%s\\winhelp.exe", win);
        ok = start(cmd, "winhelp.exe C:\\IS3\\B.HLP", img, sizeof img, line, sizeof line);
        snprintf(what, sizeof what, "3 app = <WINDIR>\\winhelp.exe ran %.200s, command line %.300s",
                 img, line);
        check(ok && !lstrcmpiA(leaf(img), "winhlp32.exe") && ends_with(line, " C:\\IS3\\B.HLP"), what);
    }
    ok = start(NULL, "cmd.exe /c exit 7", img, sizeof img, line, sizeof line);
    snprintf(what, sizeof what, "4 cmd.exe untouched: ran %.200s", img);
    check(ok && !lstrcmpiA(leaf(img), "cmd.exe"), what);

    printf("%s: %d failure(s)\n", fails ? "FAILED" : "PASSED", fails);
    return fails ? 1 : 0;
}
