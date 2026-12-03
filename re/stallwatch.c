/* stallwatch.c -- field diagnostic for the ShadowPlay stall.
 *
 * Watches every running _INS0432._MP (the engine), UNINST.EXE and
 * setup32.exe.  When one of their threads has waited on a thread of
 * ANOTHER process for 3 s (Wait Chain Traversal, the same data as Task
 * Manager's "Analyze wait chain"), it writes, once per stalled thread:
 *   - the wait chain (process, thread, object types),
 *   - the windows owned by the thread being waited on (class / title),
 *   - the stalled thread's registers and stack: a frame walk
 *     (StackWalk64) and a raw scan of the top 1024 stack dwords that
 *     point into a loaded module (works through FPO frames),
 *     each as module!export+off or module+RVA.
 * Output: stallwatch.log beside the exe, and the console.
 *
 * 2026-11-20 (RC43 Y1, Abrams' copy stalls until the mouse moves): also
 * watches the LZW server (_INZ0432._MP), and dumps EVERY thread of the
 * watched processes (wait chain, context switches, stack) when
 *   - Ctrl+Alt+F12 is pressed (a hotkey: no mouse move, nothing drawn),
 *   - or the server's threads have not run for 4 s while it exists.
 * Same evening (capture for the cause): the engine's script chain sampled
 * every 250 ms (sampler(), below), the last 30 s printed in every dump,
 * and a dump when the script is running but has not stepped for 3 s.
 *
 * Must run elevated (the engine is elevated): built with a
 * requireAdministrator manifest.  32-bit, so it reads the 32-bit
 * engine's context directly.
 *
 * Build (from re\, w64devkit first on PATH):
 *   echo 1 24 "stallwatch.manifest" > stallwatch.rc
 *   i686-w64-mingw32-windres stallwatch.rc -O coff -o stallwatch.res
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -O2 -o stallwatch.exe \
 *       stallwatch.c stallwatch.res -ldbghelp -lpsapi -ladvapi32
 */
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0600
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <dbghelp.h>
#include <wct.h>
#ifndef WCT_MAX_NODE_COUNT
#define WCT_MAX_NODE_COUNT 16
#endif
#ifndef WCTP_GETINFO_ALL_FLAGS
#define WCTP_GETINFO_ALL_FLAGS 0x7 /* OUT_OF_PROC 1, COM 2, CS 4 */
#endif
#include <stdio.h>
#include <string.h>

static FILE *g_log;

static void out(const char *fmt, ...)
{
    va_list a;
    va_start(a, fmt); vprintf(fmt, a); va_end(a);
    if (g_log) { va_start(a, fmt); vfprintf(g_log, fmt, a); va_end(a); fflush(g_log); }
}

static const char *watched[] = { "_INS0432._MP", "_INZ0432._MP", "UNINST.EXE", "setup32.exe", "setup.exe" };

static int is_watched(const char *exe)
{
    unsigned i;
    for (i = 0; i < sizeof watched / sizeof *watched; i++)
        if (!lstrcmpiA(exe, watched[i])) return 1;
    return 0;
}

static void proc_name(DWORD pid, char *buf, size_t n)
{
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32 pe;
    lstrcpynA(buf, "?", (int)n);
    if (s == INVALID_HANDLE_VALUE) return;
    pe.dwSize = sizeof pe;
    if (Process32First(s, &pe)) do {
        if (pe.th32ProcessID == pid) { lstrcpynA(buf, pe.szExeFile, (int)n); break; }
    } while (Process32Next(s, &pe));
    CloseHandle(s);
}

/* ---- address -> name ---- */
typedef struct { DWORD base, size; char name[64]; } mod_t;
static mod_t g_mods[512];
static int g_nmods;

static void load_mods(HANDLE p)
{
    HMODULE hm[512];
    DWORD need = 0, i;
    g_nmods = 0;
    if (!EnumProcessModulesEx(p, hm, sizeof hm, &need, LIST_MODULES_32BIT)) return;
    for (i = 0; i < need / sizeof(HMODULE) && i < 512; i++) {
        MODULEINFO mi;
        if (!GetModuleInformation(p, hm[i], &mi, sizeof mi)) continue;
        g_mods[g_nmods].base = (DWORD)(ULONG_PTR)mi.lpBaseOfDll;
        g_mods[g_nmods].size = mi.SizeOfImage;
        if (!GetModuleBaseNameA(p, hm[i], g_mods[g_nmods].name, sizeof g_mods[0].name))
            lstrcpyA(g_mods[g_nmods].name, "?");
        g_nmods++;
    }
}

static const mod_t *find_mod(DWORD a)
{
    int i;
    for (i = 0; i < g_nmods; i++)
        if (a >= g_mods[i].base && a < g_mods[i].base + g_mods[i].size) return &g_mods[i];
    return NULL;
}

static void addr_name(HANDLE p, DWORD a, char *buf, size_t n)
{
    const mod_t *m = find_mod(a);
    char sb[sizeof(SYMBOL_INFO) + 256];
    SYMBOL_INFO *si = (SYMBOL_INFO *)sb;
    DWORD64 disp = 0;
    if (!m) { _snprintf(buf, n, "%08lX", (unsigned long)a); buf[n - 1] = 0; return; }
    memset(sb, 0, sizeof sb);
    si->SizeOfStruct = sizeof(SYMBOL_INFO);
    si->MaxNameLen = 255;
    if (SymFromAddr(p, a, &disp, si) && disp < 0x10000)
        _snprintf(buf, n, "%08lX %s!%s+0x%lX", (unsigned long)a, m->name, si->Name, (unsigned long)disp);
    else
        _snprintf(buf, n, "%08lX %s+0x%lX", (unsigned long)a, m->name, (unsigned long)(a - m->base));
    buf[n - 1] = 0;
}

static BOOL CALLBACK thread_wnd(HWND h, LPARAM l)
{
    char cls[128] = "", title[128] = "";
    (void)l;
    GetClassNameA(h, cls, sizeof cls);
    GetWindowTextA(h, title, sizeof title); /* other process: read directly, no message */
    out("      hwnd %08lX class \"%s\" title \"%s\" visible %d\n",
        (unsigned long)(ULONG_PTR)h, cls, title, IsWindowVisible(h) ? 1 : 0);
    return TRUE;
}

static void dump_stack(DWORD pid, DWORD tid)
{
    HANDLE p = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, tid);
    CONTEXT c;
    STACKFRAME64 f;
    DWORD stk[1024];
    SIZE_T got = 0;
    char nm[400];
    int i;

    if (!p || !t) { out("  cannot open process/thread (error %lu); run elevated\n", GetLastError()); goto done; }
    load_mods(p);
    SymSetOptions(SYMOPT_DEFERRED_LOADS | SYMOPT_UNDNAME);
    SymInitialize(p, NULL, TRUE);
    if (SuspendThread(t) == (DWORD)-1) { out("  SuspendThread failed %lu\n", GetLastError()); goto done; }
    memset(&c, 0, sizeof c);
    c.ContextFlags = CONTEXT_FULL;
    if (!GetThreadContext(t, &c)) { out("  GetThreadContext failed %lu\n", GetLastError()); ResumeThread(t); goto done; }

    addr_name(p, c.Eip, nm, sizeof nm);
    out("  EIP %s\n  ESP %08lX EBP %08lX EAX %08lX ECX %08lX EDX %08lX\n", nm,
        (unsigned long)c.Esp, (unsigned long)c.Ebp, (unsigned long)c.Eax,
        (unsigned long)c.Ecx, (unsigned long)c.Edx);

    out("  frame walk:\n");
    memset(&f, 0, sizeof f);
    f.AddrPC.Offset = c.Eip;    f.AddrPC.Mode = AddrModeFlat;
    f.AddrFrame.Offset = c.Ebp; f.AddrFrame.Mode = AddrModeFlat;
    f.AddrStack.Offset = c.Esp; f.AddrStack.Mode = AddrModeFlat;
    for (i = 0; i < 64; i++) {
        if (!StackWalk64(IMAGE_FILE_MACHINE_I386, p, t, &f, &c, NULL,
                         SymFunctionTableAccess64, SymGetModuleBase64, NULL)) break;
        if (!f.AddrPC.Offset) break;
        addr_name(p, (DWORD)f.AddrPC.Offset, nm, sizeof nm);
        out("    #%02d %s  args %08lX %08lX %08lX %08lX\n", i, nm,
            (unsigned long)f.Params[0], (unsigned long)f.Params[1],
            (unsigned long)f.Params[2], (unsigned long)f.Params[3]);
    }

    out("  raw stack (dwords pointing into modules):\n");
    ReadProcessMemory(p, (LPCVOID)(ULONG_PTR)c.Esp, stk, sizeof stk, &got);
    if (!got) {   /* near the stack top: read less */
        SIZE_T want = sizeof stk;
        while (!got && want > 64) { want /= 2; ReadProcessMemory(p, (LPCVOID)(ULONG_PTR)c.Esp, stk, want, &got); }
    }
    for (i = 0; i < (int)(got / 4); i++) {
        if (!find_mod(stk[i])) continue;
        addr_name(p, stk[i], nm, sizeof nm);
        out("    [esp+%03X] %s\n", i * 4, nm);
    }
    ResumeThread(t);
    SymCleanup(p);
done:
    if (t) CloseHandle(t);
    if (p) CloseHandle(p);
}

/* ---- per-thread stall tracking ---- */
typedef struct { DWORD tid; DWORD since; int dumped; } stall_t;
static stall_t g_st[256];
static int g_nst;

static stall_t *track(DWORD tid)
{
    int i;
    for (i = 0; i < g_nst; i++) if (g_st[i].tid == tid) return &g_st[i];
    if (g_nst == 256) return NULL;
    g_st[g_nst].tid = tid; g_st[g_nst].since = 0; g_st[g_nst].dumped = 0;
    return &g_st[g_nst++];
}

static const char *otype(WCT_OBJECT_TYPE ty)
{
    switch (ty) {
    case WctCriticalSectionType: return "CriticalSection";
    case WctSendMessageType:     return "SendMessage";
    case WctMutexType:           return "Mutex";
    case WctAlpcType:            return "ALPC";
    case WctComType:             return "COM";
    case WctThreadWaitType:      return "ThreadWait";
    case WctProcessWaitType:     return "ProcessWait";
    case WctThreadType:          return "Thread";
    case WctComActivationType:   return "ComActivation";
    case WctUnknownType:         return "Unknown";
    default:                     return "?";
    }
}

static void check_thread(HWCT s, DWORD pid, const char *exe, DWORD tid)
{
    WAITCHAIN_NODE_INFO n[WCT_MAX_NODE_COUNT];
    DWORD cnt = WCT_MAX_NODE_COUNT, i, fpid = 0, ftid = 0;
    BOOL cyc = FALSE;
    stall_t *st = track(tid);
    if (!st) return;
    if (!GetThreadWaitChain(s, 0, WCTP_GETINFO_ALL_FLAGS, tid, &cnt, n, &cyc)) { st->since = 0; return; }
    for (i = 1; i < cnt; i++)
        if (n[i].ObjectType == WctThreadType && n[i].ThreadObject.ProcessId != pid) {
            fpid = n[i].ThreadObject.ProcessId; ftid = n[i].ThreadObject.ThreadId; break;
        }
    if (!fpid) { st->since = 0; st->dumped = 0; return; }
    if (!st->since) { st->since = GetTickCount(); return; }
    if (st->dumped || GetTickCount() - st->since < 3000) return;
    st->dumped = 1;
    {
        SYSTEMTIME lt; char fn[MAX_PATH];
        GetLocalTime(&lt);
        proc_name(fpid, fn, sizeof fn);
        out("\n==== %02d:%02d:%02d  %s (pid %lu) thread %lu waits on %s (pid %lu) thread %lu ====\n",
            lt.wHour, lt.wMinute, lt.wSecond, exe, (unsigned long)pid, (unsigned long)tid,
            fn, (unsigned long)fpid, (unsigned long)ftid);
        out("  chain:\n");
        for (i = 0; i < cnt; i++) {
            if (n[i].ObjectType == WctThreadType)
                out("    thread pid %lu tid %lu wait %lu ms ctx-switches %lu\n",
                    (unsigned long)n[i].ThreadObject.ProcessId, (unsigned long)n[i].ThreadObject.ThreadId,
                    (unsigned long)n[i].ThreadObject.WaitTime, (unsigned long)n[i].ThreadObject.ContextSwitches);
            else
                out("    object %s status %d name \"%ls\"\n", otype(n[i].ObjectType),
                    (int)n[i].ObjectStatus, n[i].LockObject.ObjectName);
        }
        out("  windows of the waited-on thread:\n");
        EnumThreadWindows(ftid, thread_wnd, 0);
        out("  stack of the stalled thread:\n");
        dump_stack(pid, tid);
        out("==== end ====\n");
    }
}

/* ---- the engine's script chain, sampled (2026-11-20, RC44 Z1 capture) ----
 * FINDINGS "how the engine steps its script": Abrams' engine (2.20.908)
 * runs its script one slice per WM_TIMER 100 to ISINSTALLSCLASS, rearmed
 * by a posted 0x432 that only the top loop recognizes.  Every 250 ms this
 * reads, from that engine only (code bytes at 0x42DCC9 checked), the
 * script object (GetWindowLongA(ISINSTALLSCLASS, 0)): +0x24 busy, +0x28,
 * +0x2C / +0x30 interval, +0x34 state, +0x6C / +0x6E step; and the
 * globals [0x49719C] slice counter, [0x4916C8] 0x432 seen (WM_TIMER due
 * at idle), [0x497B70] dialog flag, [0x497184] paused, [0x49727C] engine
 * paused, [0x497368] LZW wait; whether an LZWServer window exists; the
 * main thread's context switches.  The last 30 s go into every dump. */
#define NS 120
typedef struct {
    DWORD t;
    int   ok;                               /* the engine was read */
    LONG  slices, seen, dlg, paused, epaused, lzw;
    LONG  busy, f28, f2c, f30;
    WORD  state, idx, cnt;
    DWORD obj, ctx;
    int   server;
} samp_t;
static samp_t g_ring[NS];
static int g_rn, g_rhead;
static CRITICAL_SECTION g_rcs;
static volatile LONG g_freeze_req;          /* the script has not stepped for 3 s */
static char g_eng_note[160] = "engine: not seen yet";

static LONG rd32(HANDLE p, DWORD a)
{
    LONG v = 0;
    SIZE_T got = 0;
    if (!ReadProcessMemory(p, (LPCVOID)(ULONG_PTR)a, &v, 4, &got) || got != 4) return (LONG)0xDEADBEEF;
    return v;
}

static DWORD WINAPI sampler(LPVOID unused)
{
    static const BYTE sig[] = { 0x6A, 0x00, 0x6A, 0x64, 0x68, 0x32, 0x04, 0x00, 0x00 };
    HANDLE p = NULL;
    DWORD pid_open = 0, tid = 0, frozen_since = 0;
    LONG last_slices = -1;
    int layout = 0, asked = 0;
    HWCT s = OpenThreadWaitChainSession(0, NULL);
    (void)unused;
    for (;;) {
        samp_t x;
        HWND w = FindWindowA("ISINSTALLSCLASS", NULL);
        DWORD pid = 0;
        memset(&x, 0, sizeof x);
        x.t = GetTickCount();
        x.server = FindWindowA("LZWServer", NULL) != NULL;
        if (w) tid = GetWindowThreadProcessId(w, &pid);
        if (pid != pid_open) {
            if (p) CloseHandle(p);
            p = pid ? OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, pid) : NULL;
            pid_open = pid;
            layout = 0;
            if (p) {
                BYTE b[sizeof sig];
                SIZE_T got = 0;
                layout = ReadProcessMemory(p, (LPCVOID)(ULONG_PTR)0x42DCC9, b, sizeof b, &got) &&
                         got == sizeof b && !memcmp(b, sig, sizeof b);
            }
            EnterCriticalSection(&g_rcs);
            wsprintfA(g_eng_note, "engine: pid %lu, %s", (unsigned long)pid,
                      !pid ? "none" : !p ? "cannot open (run elevated)" :
                      layout ? "Abrams 2.20.908 layout: sampled" : "other engine layout: not sampled");
            LeaveCriticalSection(&g_rcs);
        }
        if (p && layout) {
            BYTE o[0x80];
            SIZE_T got = 0;
            x.ok = 1;
            x.obj = (DWORD)GetWindowLongA(w, 0);
            x.slices = rd32(p, 0x49719C);
            x.seen = rd32(p, 0x4916C8);
            x.dlg = rd32(p, 0x497B70);
            x.paused = rd32(p, 0x497184);
            x.epaused = rd32(p, 0x49727C);
            x.lzw = rd32(p, 0x497368);
            if (x.obj && ReadProcessMemory(p, (LPCVOID)(ULONG_PTR)x.obj, o, sizeof o, &got) && got == sizeof o) {
                memcpy(&x.busy, o + 0x24, 4);
                memcpy(&x.f28, o + 0x28, 4);
                memcpy(&x.f2c, o + 0x2C, 4);
                memcpy(&x.f30, o + 0x30, 4);
                memcpy(&x.state, o + 0x34, 2);
                memcpy(&x.idx, o + 0x6C, 2);
                memcpy(&x.cnt, o + 0x6E, 2);
            }
            if (s && tid) {
                WAITCHAIN_NODE_INFO n[WCT_MAX_NODE_COUNT];
                DWORD cnt = WCT_MAX_NODE_COUNT;
                BOOL cyc = FALSE;
                if (GetThreadWaitChain(s, 0, 0, tid, &cnt, n, &cyc) && cnt && n[0].ObjectType == WctThreadType)
                    x.ctx = n[0].ThreadObject.ContextSwitches;
            }
            if (x.slices != last_slices || x.state != 1) {
                last_slices = x.slices;
                frozen_since = x.t;
                asked = 0;
            } else if (!asked && x.t - frozen_since >= 3000) {
                asked = 1;
                InterlockedExchange(&g_freeze_req, 1);
            }
        }
        EnterCriticalSection(&g_rcs);
        g_ring[g_rhead] = x;
        g_rhead = (g_rhead + 1) % NS;
        if (g_rn < NS) g_rn++;
        LeaveCriticalSection(&g_rcs);
        Sleep(250);
    }
    return 0;                               /* not reached */
}

static void print_history(void)
{
    samp_t v[NS];
    int n, i, same = 0;
    char note[160];
    DWORD now = GetTickCount();
    EnterCriticalSection(&g_rcs);
    n = g_rn;
    for (i = 0; i < n; i++) v[i] = g_ring[(g_rhead - n + i + NS) % NS];
    lstrcpyA(note, g_eng_note);
    LeaveCriticalSection(&g_rcs);
    out("\n  script chain, last %d s (%s):\n"
        "      age  slices seen dlg pau epau lzw | obj      busy +28 int(+2C/+30) state step | srv  ctx\n",
        n / 4, note);
    for (i = 0; i < n; i++) {
        samp_t *x = &v[i];
        if (i > 0 && i < n - 1 && x->ok == v[i - 1].ok && x->slices == v[i - 1].slices &&
            x->seen == v[i - 1].seen && x->dlg == v[i - 1].dlg && x->paused == v[i - 1].paused &&
            x->epaused == v[i - 1].epaused && x->lzw == v[i - 1].lzw && x->obj == v[i - 1].obj &&
            x->busy == v[i - 1].busy && x->f28 == v[i - 1].f28 && x->f2c == v[i - 1].f2c &&
            x->f30 == v[i - 1].f30 && x->state == v[i - 1].state && x->idx == v[i - 1].idx &&
            x->server == v[i - 1].server) {
            same++;
            continue;
        }
        if (same) { out("      (same for %d more samples)\n", same); same = 0; }
        if (!x->ok) {
            out("   %6.2fs  (engine not read)%s\n", (now - x->t) / -1000.0, x->server ? "  server up" : "");
            continue;
        }
        out("   %6.2fs  %6ld %4ld %3ld %3ld %4ld %3ld | %08lX %4ld %3ld %5ld/%-5ld %5u %3u/%-3u | %3s %6lu\n",
            (now - x->t) / -1000.0, (long)x->slices, (long)x->seen, (long)x->dlg, (long)x->paused,
            (long)x->epaused, (long)x->lzw, (unsigned long)x->obj, (long)x->busy, (long)x->f28,
            (long)x->f2c, (long)x->f30, (unsigned)x->state, (unsigned)x->idx, (unsigned)x->cnt,
            x->server ? "up" : "-", (unsigned long)x->ctx);
    }
    if (same) out("      (same for %d more samples)\n", same);
}

/* ---- full dumps (hotkey, or the server not running) ---- */
static void dump_thread(HWCT s, DWORD pid, const char *exe, DWORD tid)
{
    WAITCHAIN_NODE_INFO n[WCT_MAX_NODE_COUNT];
    DWORD cnt = WCT_MAX_NODE_COUNT, i;
    BOOL cyc = FALSE;
    out("\n-- %s (pid %lu) thread %lu --\n", exe, (unsigned long)pid, (unsigned long)tid);
    if (GetThreadWaitChain(s, 0, WCTP_GETINFO_ALL_FLAGS, tid, &cnt, n, &cyc)) {
        out("  chain%s:\n", cyc ? " (cycle)" : "");
        for (i = 0; i < cnt; i++) {
            if (n[i].ObjectType == WctThreadType)
                out("    thread pid %lu tid %lu wait %lu ms ctx-switches %lu\n",
                    (unsigned long)n[i].ThreadObject.ProcessId, (unsigned long)n[i].ThreadObject.ThreadId,
                    (unsigned long)n[i].ThreadObject.WaitTime, (unsigned long)n[i].ThreadObject.ContextSwitches);
            else
                out("    object %s status %d name \"%ls\"\n", otype(n[i].ObjectType),
                    (int)n[i].ObjectStatus, n[i].LockObject.ObjectName);
        }
    }
    out("  windows:\n");
    EnumThreadWindows(tid, thread_wnd, 0);
    dump_stack(pid, tid);
}

static void dump_all(HWCT s, const char *why)
{
    HANDLE ps = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS | TH32CS_SNAPTHREAD, 0);
    PROCESSENTRY32 pe;
    SYSTEMTIME lt;
    HWND fg = GetForegroundWindow();
    POINT cp = { 0, 0 };
    char cls[128] = "", title[128] = "";
    GetLocalTime(&lt);
    GetCursorPos(&cp);
    if (fg) { GetClassNameA(fg, cls, sizeof cls); GetWindowTextA(fg, title, sizeof title); }
    out("\n######## %02d:%02d:%02d  FULL DUMP (%s) ########\n"
        "foreground %08lX class \"%s\" title \"%s\"; cursor %ld,%ld\n",
        lt.wHour, lt.wMinute, lt.wSecond, why, (unsigned long)(ULONG_PTR)fg, cls, title,
        (long)cp.x, (long)cp.y);
    print_history();
    if (ps == INVALID_HANDLE_VALUE) return;
    pe.dwSize = sizeof pe;
    if (Process32First(ps, &pe)) do {
        THREADENTRY32 te;
        if (!is_watched(pe.szExeFile)) continue;
        te.dwSize = sizeof te;
        if (Thread32First(ps, &te)) do {
            if (te.th32OwnerProcessID == pe.th32ProcessID)
                dump_thread(s, pe.th32ProcessID, pe.szExeFile, te.th32ThreadID);
        } while (Thread32Next(ps, &te));
    } while (Process32Next(ps, &pe));
    CloseHandle(ps);
    out("######## end of full dump ########\n");
}

/* The server's threads: total context switches (the wait chain's first
 * node); a running thread (no chain) counts as a change.  -1 when no
 * server runs. */
static long server_switches(HWCT s)
{
    HANDLE ps = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS | TH32CS_SNAPTHREAD, 0);
    PROCESSENTRY32 pe;
    long total = -1;
    static long bump;
    if (ps == INVALID_HANDLE_VALUE) return -1;
    pe.dwSize = sizeof pe;
    if (Process32First(ps, &pe)) do {
        THREADENTRY32 te;
        if (lstrcmpiA(pe.szExeFile, "_INZ0432._MP")) continue;
        te.dwSize = sizeof te;
        if (Thread32First(ps, &te)) do {
            WAITCHAIN_NODE_INFO n[WCT_MAX_NODE_COUNT];
            DWORD cnt = WCT_MAX_NODE_COUNT;
            BOOL cyc = FALSE;
            if (te.th32OwnerProcessID != pe.th32ProcessID) continue;
            if (total < 0) total = 0;
            if (GetThreadWaitChain(s, 0, 0, te.th32ThreadID, &cnt, n, &cyc) && cnt &&
                n[0].ObjectType == WctThreadType)
                total += (long)n[0].ThreadObject.ContextSwitches;
            else
                total += ++bump;
        } while (Thread32Next(ps, &te));
    } while (Process32Next(ps, &pe));
    CloseHandle(ps);
    return total;
}

int main(void)
{
    char path[MAX_PATH], *sl;
    HWCT s;
    GetModuleFileNameA(NULL, path, sizeof path);
    sl = strrchr(path, '\\');
    lstrcpyA(sl ? sl + 1 : path, "stallwatch.log");
    g_log = fopen(path, "a");
    out("stallwatch: watching _INS0432._MP, _INZ0432._MP, UNINST.EXE, setup32.exe,\n"
        "setup.exe; log %s\n"
        "Leave this open and reproduce the stall.  When it stalls, do NOT move the\n"
        "mouse: press Ctrl+Alt+F12 (a full dump; a beep when done), then move it.\n", path);
    s = OpenThreadWaitChainSession(0, NULL);
    if (!s) { out("OpenThreadWaitChainSession failed %lu\n", GetLastError()); return 1; }
    if (!RegisterHotKey(NULL, 1, MOD_CONTROL | MOD_ALT, VK_F12))
        out("RegisterHotKey(Ctrl+Alt+F12) failed %lu: automatic dumps only\n", GetLastError());
    InitializeCriticalSection(&g_rcs);
    {
        HANDLE th = CreateThread(NULL, 0, sampler, NULL, 0, NULL);
        if (th) CloseHandle(th);
    }
    for (;;) {
        static long last_sw = -2;
        static DWORD still_since;
        static int still_dumped;
        long sw;
        MSG m;
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE))
            if (m.message == WM_HOTKEY) { dump_all(s, "Ctrl+Alt+F12"); MessageBeep(MB_OK); }
        if (InterlockedExchange(&g_freeze_req, 0)) {
            dump_all(s, "the script has not stepped for 3 s while running");
            MessageBeep(MB_OK);
        }
        sw = server_switches(s);
        if (sw < 0 || sw != last_sw) { last_sw = sw; still_since = GetTickCount(); still_dumped = 0; }
        else if (!still_dumped && GetTickCount() - still_since >= 4000) {
            still_dumped = 1;
            dump_all(s, "the LZW server has not run for 4 s");
        }
        {
        HANDLE ps = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS | TH32CS_SNAPTHREAD, 0);
        PROCESSENTRY32 pe;
        if (ps != INVALID_HANDLE_VALUE) {
            pe.dwSize = sizeof pe;
            if (Process32First(ps, &pe)) do {
                THREADENTRY32 te;
                if (!is_watched(pe.szExeFile)) continue;
                te.dwSize = sizeof te;
                if (Thread32First(ps, &te)) do {
                    if (te.th32OwnerProcessID == pe.th32ProcessID)
                        check_thread(s, pe.th32ProcessID, pe.szExeFile, te.th32ThreadID);
                } while (Thread32Next(ps, &te));
            } while (Process32Next(ps, &pe));
            CloseHandle(ps);
        }
        }
        MsgWaitForMultipleObjects(0, NULL, FALSE, 500, QS_ALLINPUT);
    }
}
