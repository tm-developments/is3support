/* tbarwatch.c -- field diagnostic: why the engine gets no taskbar
 * progress, thumbnail buttons or thumbnail (owner, Sandbox, 2026-11-17:
 * the launcher's and UNINST.EXE's bars work, the engine's does not).
 *
 * Read-only.  Every 500 ms it looks at each running _INS0432._MP (the
 * engine) and writes a snapshot whenever it differs from the last one:
 *   - modules: is3x86.dll (base), explorerframe.dll (loaded only once
 *     tbar.c's watcher made its ITaskbarList3), dwmapi.dll;
 *   - threads: id and start address as module+RVA (tbar.c's watcher is
 *     the is3x86.dll thread whose start is tb_thread);
 *   - top-level windows: handle, class, title, visible / minimized,
 *     style, ex-style, owner, window procedure as module+RVA (is3x86.dll
 *     when tbar.c or the look subclassed it), rectangle;
 *   - the visible ISBarCls gauges and their window word 8 (the percent).
 * Output: the console and tbarwatch.log on the Desktop (the Sandbox's
 * mapped folders are read-only).  Stop with Ctrl+C.
 *
 * Must run elevated (the engine is elevated): requireAdministrator
 * manifest.  32-bit, as the engine.
 *
 * Build (from re\, w64devkit first on PATH):
 *   echo 1 24 "stallwatch.manifest" > tbarwatch.rc
 *   i686-w64-mingw32-windres tbarwatch.rc -O coff -o tbarwatch.res
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -O2 -o tbarwatch.exe \
 *       tbarwatch.c tbarwatch.res -lpsapi
 */
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0600
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

typedef LONG (WINAPI *NtQIT_t)(HANDLE, int, PVOID, ULONG, PULONG);

#define MAXMOD 256
typedef struct { BYTE *base; DWORD size; char name[64]; } mod;
static mod g_mod[MAXMOD];
static int g_nmod;

static char g_snap[65536], g_last[65536];
static size_t g_len;
static FILE *g_log;

static void put(const char *f, ...)
{
    va_list a;
    int n;
    va_start(a, f);
    n = vsnprintf(g_snap + g_len, sizeof g_snap - g_len, f, a);
    va_end(a);
    if (n > 0 && g_len + (size_t)n < sizeof g_snap) g_len += (size_t)n;
}

static void where(DWORD_PTR a, char *out, size_t cap)
{
    int i;
    for (i = 0; i < g_nmod; i++)
        if (a >= (DWORD_PTR)g_mod[i].base && a < (DWORD_PTR)g_mod[i].base + g_mod[i].size) {
            snprintf(out, cap, "%s+0x%lX", g_mod[i].name,
                     (unsigned long)(a - (DWORD_PTR)g_mod[i].base));
            return;
        }
    snprintf(out, cap, "0x%08lX", (unsigned long)a);
}

static void modules(DWORD pid)
{
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    MODULEENTRY32 me;
    int frame = 0, dwm = 0;
    g_nmod = 0;
    if (s == INVALID_HANDLE_VALUE) { put("  modules: snapshot failed (%lu)\n", GetLastError()); return; }
    me.dwSize = sizeof me;
    if (Module32First(s, &me)) do {
        if (g_nmod < MAXMOD) {
            g_mod[g_nmod].base = me.modBaseAddr;
            g_mod[g_nmod].size = me.modBaseSize;
            lstrcpynA(g_mod[g_nmod].name, me.szModule, sizeof g_mod[0].name);
            g_nmod++;
        }
        if (!lstrcmpiA(me.szModule, "is3x86.dll"))
            put("  is3x86.dll at %p\n", (void *)me.modBaseAddr);
        if (!lstrcmpiA(me.szModule, "explorerframe.dll")) frame = 1;
        if (!lstrcmpiA(me.szModule, "dwmapi.dll")) dwm = 1;
    } while (Module32Next(s, &me));
    CloseHandle(s);
    put("  explorerframe.dll %s, dwmapi.dll %s, %d modules\n",
        frame ? "LOADED (taskbar object made)" : "not loaded (no taskbar object)",
        dwm ? "loaded" : "not loaded", g_nmod);
}

static void threads(DWORD pid)
{
    static NtQIT_t qit;
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 te;
    if (!qit) qit = (NtQIT_t)(void *)GetProcAddress(GetModuleHandleA("ntdll.dll"),
                                                   "NtQueryInformationThread");
    if (s == INVALID_HANDLE_VALUE) return;
    te.dwSize = sizeof te;
    if (Thread32First(s, &te)) do {
        HANDLE t;
        DWORD_PTR start = 0;
        char w[96];
        if (te.th32OwnerProcessID != pid) continue;
        t = OpenThread(THREAD_QUERY_INFORMATION, FALSE, te.th32ThreadID);
        if (t && qit) qit(t, 9 /* ThreadQuerySetWin32StartAddress */, &start, sizeof start, NULL);
        if (t) CloseHandle(t);
        where(start, w, sizeof w);
        put("  thread %5lu start %s\n", te.th32ThreadID, w);
    } while (Thread32Next(s, &te));
    CloseHandle(s);
}

static BOOL CALLBACK gauge_cb(HWND h, LPARAM lp)
{
    char cls[32];
    (void)lp;
    if (GetClassNameA(h, cls, sizeof cls) && !lstrcmpiA(cls, "ISBarCls"))
        put("      ISBarCls %p %s word8=%ld parent %p\n", (void *)h,
            IsWindowVisible(h) ? "visible" : "hidden", GetWindowLongA(h, 8),
            (void *)GetParent(h));
    return TRUE;
}

static BOOL CALLBACK win_cb(HWND h, LPARAM lp)
{
    DWORD pid = 0;
    char cls[64], title[80], wp[96];
    RECT r;
    GetWindowThreadProcessId(h, &pid);
    if (pid != (DWORD)lp) return TRUE;
    cls[0] = title[0] = '\0';
    GetClassNameA(h, cls, sizeof cls);
    GetWindowTextA(h, title, sizeof title);
    GetWindowRect(h, &r);
    where((DWORD_PTR)GetWindowLongPtrA(h, GWLP_WNDPROC), wp, sizeof wp);
    put("    %p %-18s \"%s\" %s%s style %08lX ex %08lX owner %p proc %s (%ld,%ld)-(%ld,%ld)\n",
        (void *)h, cls, title, IsWindowVisible(h) ? "VISIBLE" : "hidden",
        IsIconic(h) ? " MIN" : "", (unsigned long)GetWindowLongA(h, GWL_STYLE),
        (unsigned long)GetWindowLongA(h, GWL_EXSTYLE), (void *)GetWindow(h, GW_OWNER), wp,
        r.left, r.top, r.right, r.bottom);
    EnumChildWindows(h, gauge_cb, 0);
    return TRUE;
}

static void snapshot(void)
{
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32 pe;
    int n = 0;
    g_len = 0;
    g_snap[0] = '\0';
    if (s == INVALID_HANDLE_VALUE) return;
    pe.dwSize = sizeof pe;
    if (Process32First(s, &pe)) do {
        if (lstrcmpiA(pe.szExeFile, "_INS0432._MP")) continue;
        n++;
        put("engine pid %lu\n", pe.th32ProcessID);
        modules(pe.th32ProcessID);
        threads(pe.th32ProcessID);
        put("  top-level windows:\n");
        EnumWindows(win_cb, (LPARAM)pe.th32ProcessID);
    } while (Process32Next(s, &pe));
    CloseHandle(s);
    if (!n) put("no engine running\n");
}

int main(void)
{
    char path[MAX_PATH];
    DWORD n = GetEnvironmentVariableA("USERPROFILE", path, MAX_PATH - 32);
    if (n && n < MAX_PATH - 32) lstrcatA(path, "\\Desktop\\tbarwatch.log");
    else lstrcpyA(path, "tbarwatch.log");
    g_log = fopen(path, "w");
    printf("tbarwatch: writing %s; start the setup now, Ctrl+C to stop\n", path);
    for (;;) {
        snapshot();
        if (strcmp(g_snap, g_last)) {
            SYSTEMTIME t;
            GetLocalTime(&t);
            printf("---- %02u:%02u:%02u.%03u\n%s", t.wHour, t.wMinute, t.wSecond,
                   t.wMilliseconds, g_snap);
            if (g_log) {
                fprintf(g_log, "---- %02u:%02u:%02u.%03u\n%s", t.wHour, t.wMinute, t.wSecond,
                        t.wMilliseconds, g_snap);
                fflush(g_log);
            }
            fflush(stdout);
            memcpy(g_last, g_snap, g_len + 1);
        }
        Sleep(500);
    }
}
