/* procwatch.c -- field diagnostic for Sandbox FR8 (2026-11-26).
 *
 * WorldNet's 7-Zip, Inno and IExpress self-extractors leave their own
 * %TEMP% folder behind EMPTY after setup (RC52z15 and RC52z17; WinRAR,
 * NSIS and every Abrams extractor clean up).  Empty means the files were
 * free and only the folder was held: most likely some process's working
 * folder.  RC52z16's guess (programs the engine starts get their own
 * folder, x86redir.c wd_*) did not cure it, so this records instead:
 *
 *   - every process that starts or ends while it runs (time, PID, parent,
 *     image path, working folder at start), and every later change of a
 *     process's working folder;
 *   - every folder that appears in or leaves %TEMP%, and how many
 *     entries it holds as that changes;
 *   - once a new %TEMP% folder is empty and the self-extractor that made
 *     it (a process started from C:\IS3\sfx) has ended: every process
 *     whose working folder is in it, and whether anyone still has the
 *     folder open (an open with no sharing; checked only after the
 *     extractor's own delete is over, so it never gets in its way).
 *
 * Output: Desktop\procwatch.log, and the console.  Stop it with Enter;
 * it then writes a summary of the %TEMP% folders still there.
 *
 * Working folders are read from each process's PEB (the 32-bit one for
 * WOW64 processes, the 64-bit one through the WOW64 calls otherwise);
 * they are UTF-16 in the target and turned into ANSI here.  A test tool
 * only, never shipped (the port's no-wide-API rule is for src32).
 *
 * Must run elevated (setup and the engine are): built with a
 * requireAdministrator manifest, like stallwatch.
 *
 * Build (from re\, w64devkit first on PATH):
 *   i686-w64-mingw32-windres procwatch.rc -O coff -o procwatch.res
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -O2 -o procwatch.exe \
 *       procwatch.c procwatch.res -ladvapi32
 */
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0600
#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <stdlib.h>

typedef LONG NTSTATUS;
typedef NTSTATUS (NTAPI *NtQIP_t)(HANDLE, ULONG, PVOID, ULONG, PULONG);
typedef NTSTATUS (NTAPI *NtWow64RVM64_t)(HANDLE, ULONGLONG, PVOID, ULONGLONG, PULONGLONG);
typedef BOOL (WINAPI *QFPIN_t)(HANDLE, DWORD, LPSTR, PDWORD);

typedef struct {
    LONG ExitStatus; ULONG pad0;
    ULONGLONG Peb, Affinity;
    LONG BasePriority; ULONG pad1;
    ULONGLONG Pid, ParentPid;
} PBI64;

typedef struct {
    LONG ExitStatus;
    ULONG Peb, Affinity;
    LONG BasePriority;
    ULONG Pid, ParentPid;
} PBI32;

#define MAXP 1024
#define MAXF 4096

typedef struct {
    DWORD pid, ppid;
    int alive, pre, sfx;
    DWORD t0;
    char name[64], path[MAX_PATH], cwd[MAX_PATH];
} proc;

typedef struct {
    char name[MAX_PATH];
    int alive, pre, count, reported;
    DWORD t0;
} tfold;

static proc g_p[MAXP];
static int g_np;
static tfold g_f[MAXF];
static int g_nf;
static char g_temp[MAX_PATH];
static FILE *g_log;
static DWORD g_start;
static volatile LONG g_stop;
static BOOL g_selfwow;
static NtQIP_t qip, wqip;
static NtWow64RVM64_t wrvm;
static QFPIN_t qfpin;

static void out(const char *fmt, ...)
{
    char b[2048];
    SYSTEMTIME st;
    va_list a;
    int n;
    GetLocalTime(&st);
    n = sprintf(b, "%02u:%02u:%02u.%03u +%6.1fs  ", st.wHour, st.wMinute, st.wSecond,
                st.wMilliseconds, (GetTickCount() - g_start) / 1000.0);
    va_start(a, fmt);
    _vsnprintf(b + n, sizeof b - n - 2, fmt, a);
    va_end(a);
    b[sizeof b - 3] = '\0';
    strcat(b, "\n");
    fputs(b, stdout);
    if (g_log) { fputs(b, g_log); fflush(g_log); }
}

static void debug_priv(void)
{
    HANDLE t;
    TOKEN_PRIVILEGES tp;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES, &t)) return;
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    if (LookupPrivilegeValueA(NULL, "SeDebugPrivilege", &tp.Privileges[0].Luid))
        AdjustTokenPrivileges(t, FALSE, &tp, sizeof tp, NULL, NULL);
    CloseHandle(t);
}

static void wide_out(const WCHAR *w, int chars, char *o, int cap)
{
    int n = WideCharToMultiByte(CP_ACP, 0, w, chars, o, cap - 1, NULL, NULL);
    o[n > 0 ? n : 0] = '\0';
}

/* The working folder of h, from its PEB; "" when it cannot be read. */
static void read_cwd(HANDLE h, char *o, int cap)
{
    WCHAR w[MAX_PATH + 1];
    ULONG rl;
    o[0] = '\0';
    if (!qip) return;
    if (g_selfwow) {
        ULONG_PTR peb32 = 0;
        if (qip(h, 26 /* ProcessWow64Information */, &peb32, sizeof peb32, &rl) >= 0 && peb32) {
            DWORD pp = 0;
            struct { USHORT len, max; DWORD buf; } us;
            if (!ReadProcessMemory(h, (LPCVOID)(peb32 + 0x10), &pp, 4, NULL) || !pp) return;
            if (!ReadProcessMemory(h, (LPCVOID)(ULONG_PTR)(pp + 0x24), &us, sizeof us, NULL)) return;
            if (us.len > sizeof w - 2) us.len = sizeof w - 2;
            if (!ReadProcessMemory(h, (LPCVOID)(ULONG_PTR)us.buf, w, us.len, NULL)) return;
            wide_out(w, us.len / 2, o, cap);
        } else if (wqip && wrvm) {
            PBI64 pbi;
            ULONGLONG pp = 0;
            struct { USHORT len, max; ULONG pad; ULONGLONG buf; } us;
            if (wqip(h, 0, &pbi, sizeof pbi, &rl) < 0 || !pbi.Peb) return;
            if (wrvm(h, pbi.Peb + 0x20, &pp, 8, NULL) < 0 || !pp) return;
            if (wrvm(h, pp + 0x38, &us, sizeof us, NULL) < 0) return;
            if (us.len > sizeof w - 2) us.len = sizeof w - 2;
            if (wrvm(h, us.buf, w, us.len, NULL) < 0) return;
            wide_out(w, us.len / 2, o, cap);
        }
    } else {
        PBI32 pbi;
        DWORD pp = 0;
        struct { USHORT len, max; DWORD buf; } us;
        if (qip(h, 0, &pbi, sizeof pbi, &rl) < 0 || !pbi.Peb) return;
        if (!ReadProcessMemory(h, (LPCVOID)(ULONG_PTR)(pbi.Peb + 0x10), &pp, 4, NULL) || !pp) return;
        if (!ReadProcessMemory(h, (LPCVOID)(ULONG_PTR)(pp + 0x24), &us, sizeof us, NULL)) return;
        if (us.len > sizeof w - 2) us.len = sizeof w - 2;
        if (!ReadProcessMemory(h, (LPCVOID)(ULONG_PTR)us.buf, w, us.len, NULL)) return;
        wide_out(w, us.len / 2, o, cap);
    }
}

static int under(const char *path, const char *dir)
{
    size_t n = strlen(dir);
    if (!n || _strnicmp(path, dir, n)) return 0;
    return path[n] == '\0' || path[n] == '\\' || dir[n - 1] == '\\';
}

static proc *find_p(DWORD pid)
{
    int i;
    for (i = 0; i < g_np; i++) if (g_p[i].alive && g_p[i].pid == pid) return &g_p[i];
    return NULL;
}

static const char *pname(DWORD pid)
{
    proc *p = find_p(pid);
    return p ? p->name : "?";
}

static void info(proc *p, int fresh)
{
    HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, p->pid);
    DWORD n = sizeof p->path;
    if (!h) h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, p->pid);
    if (!h) { if (fresh) { p->path[0] = '\0'; p->cwd[0] = '\0'; } return; }
    if (fresh && (!qfpin || !qfpin(h, 0, p->path, &n))) p->path[0] = '\0';
    {
        char c[MAX_PATH];
        read_cwd(h, c, sizeof c);
        if (fresh) {
            strcpy(p->cwd, c);
        } else if (c[0] && _stricmp(c, p->cwd)) {
            out("CWD   %5lu %-20s %s -> %s", p->pid, p->name, p->cwd[0] ? p->cwd : "(unread)", c);
            strcpy(p->cwd, c);
        }
    }
    CloseHandle(h);
}

static void scan_procs(int first)
{
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32 e;
    int i;
    for (i = 0; i < g_np; i++) g_p[i].pre = g_p[i].pre;     /* keep */
    if (s == INVALID_HANDLE_VALUE) return;
    for (i = 0; i < g_np; i++) if (g_p[i].alive) g_p[i].alive = 2;   /* unseen */
    e.dwSize = sizeof e;
    if (Process32First(s, &e)) do {
        proc *p = NULL;
        for (i = 0; i < g_np; i++)
            if (g_p[i].alive && g_p[i].pid == e.th32ProcessID &&
                !_stricmp(g_p[i].name, e.szExeFile)) { p = &g_p[i]; break; }
        if (p) {
            p->alive = 1;
            if (!p->pre || under(p->cwd, g_temp)) info(p, 0);
            continue;
        }
        if (g_np >= MAXP) {                                   /* reuse a dead slot */
            for (i = 0; i < g_np; i++) if (!g_p[i].alive) break;
            if (i == g_np) continue;
            p = &g_p[i];
        } else {
            p = &g_p[g_np++];
        }
        memset(p, 0, sizeof *p);
        p->pid = e.th32ProcessID;
        p->ppid = e.th32ParentProcessID;
        p->alive = 1;
        p->pre = first;
        p->t0 = GetTickCount();
        lstrcpynA(p->name, e.szExeFile, sizeof p->name);
        info(p, 1);
        p->sfx = under(p->path, "C:\\IS3\\sfx");
        if (!first)
            out("NEW   %5lu %-20s parent %5lu %-16s path %s  cwd %s%s", p->pid, p->name,
                p->ppid, pname(p->ppid), p->path[0] ? p->path : "(unread)",
                p->cwd[0] ? p->cwd : "(unread)", p->sfx ? "  [SFX]" : "");
        else if (under(p->cwd, g_temp))
            out("HAD   %5lu %-20s cwd in TEMP: %s", p->pid, p->name, p->cwd);
    } while (Process32Next(s, &e));
    CloseHandle(s);
    for (i = 0; i < g_np; i++)
        if (g_p[i].alive == 2) {
            g_p[i].alive = 0;
            out("GONE  %5lu %-20s after %.1fs (cwd was %s)%s", g_p[i].pid, g_p[i].name,
                (GetTickCount() - g_p[i].t0) / 1000.0, g_p[i].cwd[0] ? g_p[i].cwd : "(unread)",
                g_p[i].sfx ? "  [SFX]" : "");
        }
}

static int count_in(const char *dir)
{
    char pat[MAX_PATH + 4];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    int n = 0;
    if (strlen(dir) + 3 >= sizeof pat) return -1;
    sprintf(pat, "%s\\*", dir);
    h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return -1;
    do {
        if (strcmp(fd.cFileName, ".") && strcmp(fd.cFileName, "..")) n++;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return n;
}

static void full(const char *name, char *o)
{
    _snprintf(o, 2 * MAX_PATH, "%.259s\\%.259s", g_temp, name);
}

static int sfx_alive(void)
{
    int i;
    for (i = 0; i < g_np; i++) if (g_p[i].alive && g_p[i].sfx) return 1;
    return 0;
}

/* Who holds an empty folder: processes whose working folder is in it,
 * and whether anyone has it open at all. */
static void holders(const char *dir, const char *why)
{
    int i, any = 0;
    HANDLE h;
    out("HELD? %s  (%s)", dir, why);
    for (i = 0; i < g_np; i++)
        if (g_p[i].alive && under(g_p[i].cwd, dir)) {
            out("        cwd of %5lu %-20s parent %5lu %s  path %s", g_p[i].pid, g_p[i].name,
                g_p[i].ppid, pname(g_p[i].ppid), g_p[i].path);
            any = 1;
        }
    if (!any) out("        no process has it as its working folder");
    h = CreateFileA(dir, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        CloseHandle(h);
        out("        open with no sharing: OK (nobody has it open now)");
    } else {
        DWORD e = GetLastError();
        out("        open with no sharing: error %lu%s", e,
            e == ERROR_SHARING_VIOLATION ? " (sharing violation: someone has it open)" : "");
    }
}

static void scan_temp(int first)
{
    char pat[MAX_PATH + 4], fp[2 * MAX_PATH];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    int i;
    for (i = 0; i < g_nf; i++) if (g_f[i].alive) g_f[i].alive = 2;
    sprintf(pat, "%s\\*", g_temp);
    h = FindFirstFileA(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            tfold *f = NULL;
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
                !strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
            for (i = 0; i < g_nf; i++)
                if (g_f[i].alive && !_stricmp(g_f[i].name, fd.cFileName)) { f = &g_f[i]; break; }
            if (f) { f->alive = 1; continue; }
            if (g_nf >= MAXF) continue;
            f = &g_f[g_nf++];
            memset(f, 0, sizeof *f);
            lstrcpynA(f->name, fd.cFileName, sizeof f->name);
            f->alive = 1;
            f->pre = first;
            f->t0 = GetTickCount();
            full(f->name, fp);
            f->count = count_in(fp);
            if (!first) out("TEMP+ %s (%d entries)", f->name, f->count);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    for (i = 0; i < g_nf; i++) {
        tfold *f = &g_f[i];
        if (f->alive == 2) {
            f->alive = 0;
            if (!f->pre) out("TEMP- %s (gone after %.1fs)", f->name, (GetTickCount() - f->t0) / 1000.0);
            continue;
        }
        if (!f->alive || f->pre) continue;
        full(f->name, fp);
        {
            int c = count_in(fp);
            if (c != f->count) {
                out("TEMP~ %s  %d -> %d entries", f->name, f->count, c);
                f->count = c;
                f->reported = 0;
            }
        }
        if (f->count == 0 && !sfx_alive() && f->reported < 3 &&
            GetTickCount() - f->t0 > 2000) {
            static DWORD last[MAXF];
            if (!f->reported || GetTickCount() - last[i] > 10000) {
                holders(fp, f->reported ? "still there" : "empty, no extractor running");
                last[i] = GetTickCount();
                f->reported++;
            }
        }
    }
}

static DWORD WINAPI keys(LPVOID x)
{
    (void)x;
    getchar();
    InterlockedExchange(&g_stop, 1);
    return 0;
}

int main(int argc, char **argv)
{
    char logp[MAX_PATH + 32], fp[2 * MAX_PATH];
    HMODULE nt = GetModuleHandleA("ntdll.dll"), k32 = GetModuleHandleA("kernel32.dll");
    DWORD n;
    int i, tick = 0;
    OSVERSIONINFOA ov;
    DWORD secs = argc > 1 ? (DWORD)atoi(argv[1]) : 0;   /* test: stop after secs, log argv[2] */

    g_start = GetTickCount();
    qip = (NtQIP_t)(void (*)(void))GetProcAddress(nt, "NtQueryInformationProcess");
    wqip = (NtQIP_t)(void (*)(void))GetProcAddress(nt, "NtWow64QueryInformationProcess64");
    wrvm = (NtWow64RVM64_t)(void (*)(void))GetProcAddress(nt, "NtWow64ReadVirtualMemory64");
    qfpin = (QFPIN_t)(void (*)(void))GetProcAddress(k32, "QueryFullProcessImageNameA");
    if (!IsWow64Process(GetCurrentProcess(), &g_selfwow)) g_selfwow = FALSE;
    debug_priv();

    n = GetEnvironmentVariableA("TEMP", g_temp, sizeof g_temp);
    if (!n || n >= sizeof g_temp) { printf("no TEMP\n"); return 1; }
    {
        char lp[MAX_PATH];
        if (GetLongPathNameA(g_temp, lp, sizeof lp)) strcpy(g_temp, lp);
    }
    n = GetEnvironmentVariableA("USERPROFILE", logp, MAX_PATH);
    if (!n || n >= MAX_PATH) strcpy(logp, ".");
    strcat(logp, "\\Desktop\\procwatch.log");
    if (secs && argc > 2) lstrcpynA(logp, argv[2], MAX_PATH);
    g_log = fopen(logp, "w");

    ov.dwOSVersionInfoSize = sizeof ov;
    {   /* the real version (no compatibility manifest here) */
        typedef LONG (NTAPI *RGV_t)(OSVERSIONINFOW *);
        RGV_t rgv = (RGV_t)(void (*)(void))GetProcAddress(nt, "RtlGetVersion");
        OSVERSIONINFOW vw;
        memset(&vw, 0, sizeof vw);
        vw.dwOSVersionInfoSize = sizeof vw;
        if (!rgv || rgv(&vw) < 0) GetVersionExA(&ov);
        else { ov.dwMajorVersion = vw.dwMajorVersion; ov.dwMinorVersion = vw.dwMinorVersion; ov.dwBuildNumber = vw.dwBuildNumber; }
    }
    out("procwatch 2026-11-26 (FR8): Windows %lu.%lu.%lu, %s, TEMP %s", ov.dwMajorVersion,
        ov.dwMinorVersion, ov.dwBuildNumber, g_selfwow ? "64-bit" : "32-bit", g_temp);
    out("log %s.  Start the self-extractor now; press Enter here when every window has closed and 30 s have passed.", logp);
    scan_procs(1);
    scan_temp(1);
    out("watching (%d processes, %d TEMP folders already there)", g_np, g_nf);
    if (!secs) CreateThread(NULL, 0, keys, NULL, 0, NULL);

    while (!g_stop) {
        Sleep(100);
        scan_procs(0);
        if (++tick % 2 == 0) scan_temp(0);
        if (secs && GetTickCount() - g_start > secs * 1000) break;
    }

    scan_procs(0);
    scan_temp(0);
    out("---- summary: TEMP folders made while watching that are still there ----");
    n = 0;
    for (i = 0; i < g_nf; i++)
        if (g_f[i].alive && !g_f[i].pre) {
            full(g_f[i].name, fp);
            out("LEFT  %s (%d entries)", g_f[i].name, count_in(fp));
            holders(fp, "at stop");
            n++;
        }
    if (!n) out("none: every folder made while watching is gone");
    out("---- processes started while watching and still running ----");
    for (i = 0; i < g_np; i++)
        if (g_p[i].alive && !g_p[i].pre)
            out("ALIVE %5lu %-20s parent %5lu  path %s  cwd %s", g_p[i].pid, g_p[i].name,
                g_p[i].ppid, g_p[i].path, g_p[i].cwd);
    out("end.  Open %s, select all, copy, paste it into chat.", logp);
    if (g_log) fclose(g_log);
    if (!secs) { printf("\nPress Enter to close.\n"); getchar(); }
    return 0;
}
