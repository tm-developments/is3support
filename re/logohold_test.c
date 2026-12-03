/* Harness: LOGO_MSG_LOGOCLOSE_30 waits for the launcher again (x86redir.c
 * logo_broadcast, statusdlg.c hold_minshow; owner field round 2,
 * 2026-11-15: SimCity 2000 demo's window came up before DIALOG 7500 had
 * closed).  The original launcher spins in its LOGOCLOSE handler until its
 * minimum display time is up, and the engine's broadcast SendMessage waits
 * for that, so the engine shows nothing until the dialog is gone.
 * This exe plays the engine image (is3x86.dll patches its SendMessageA
 * import); a second copy of it ("launcher" mode) plays setup32.exe: a
 * top-level window whose LOGOCLOSE handler holds the reply 1500 ms,
 * pumping, when the message was sent.  A busy window on a thread of the
 * engine that stops pumping stands for a program that does not answer.
 * Checks: the engine's (HWND)-1 LOGOCLOSE returns only after the
 * launcher's hold (>= 1400 ms) but well before any stall (< 5 s), and the
 * launcher saw it as a sent message; LOGO_MSG_LOGOSTATUS_30 still returns
 * at once (< 200 ms).
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o logohold.exe logohold_test.c
 * usage: logohold <is3x86.dll | none>   (run on the desktop) */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

#define ENGINE_BCAST ((HWND)(LONG_PTR)-1)
#define HOLD_MS 1500

static int fails;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

/* ---- launcher mode ---- */
static UINT g_close;
static int  g_seen;                 /* 1 sent, 2 not sent */

static LRESULT CALLBACK launcher_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (g_close && m == g_close) {
        if (InSendMessage()) {
            DWORD t0 = GetTickCount();
            while (GetTickCount() - t0 < HOLD_MS) {
                MSG q;
                MsgWaitForMultipleObjects(0, NULL, FALSE, 50, QS_ALLINPUT);
                while (PeekMessageA(&q, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&q);
            }
            g_seen = 1;
        } else {
            g_seen = 2;
        }
        return 1;
    }
    return DefWindowProcA(h, m, w, l);
}

static int launcher(void)
{
    WNDCLASSA wc;
    HWND h;
    HANDLE ready = OpenEventA(EVENT_MODIFY_STATE, FALSE, "Local\\is3_logohold_ready");
    DWORD t0;
    g_close = RegisterWindowMessageA("LOGO_MSG_LOGOCLOSE_30");
    ZeroMemory(&wc, sizeof wc);
    wc.lpfnWndProc = launcher_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "Is3LogoHoldLauncher";
    RegisterClassA(&wc);
    h = CreateWindowExA(0, wc.lpszClassName, "launcher", WS_POPUP, 0, 0, 10, 10,
                        NULL, NULL, wc.hInstance, NULL);
    if (!h) return 9;
    if (ready) SetEvent(ready);
    t0 = GetTickCount();
    while (!g_seen && GetTickCount() - t0 < 15000) {
        MSG q;
        MsgWaitForMultipleObjects(0, NULL, FALSE, 100, QS_ALLINPUT);
        while (PeekMessageA(&q, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&q);
    }
    DestroyWindow(h);
    return g_seen;
}

/* ---- engine mode ---- */
static DWORD WINAPI busy_thread(LPVOID p)
{
    HWND h = CreateWindowExA(0, "STATIC", "busy", WS_POPUP, 0, 0, 10, 10,
                             NULL, NULL, NULL, NULL);
    SetEvent((HANDLE)p);
    (void)h;
    Sleep(INFINITE);                 /* never pumps again */
    return 0;
}

typedef struct { UINT m; DWORD ms; } send_job;

static DWORD WINAPI send_thread(LPVOID p)
{
    send_job *j = (send_job *)p;
    DWORD t0 = GetTickCount();
    SendMessageA(ENGINE_BCAST, j->m, 0, 0);
    j->ms = GetTickCount() - t0;
    return 0;
}

static DWORD timed_send(UINT m, DWORD limit)
{
    send_job j;
    HANDLE t;
    j.m = m;
    j.ms = (DWORD)-1;
    t = CreateThread(NULL, 0, send_thread, &j, 0, NULL);
    if (!t) return (DWORD)-1;
    if (WaitForSingleObject(t, limit) != WAIT_OBJECT_0) {
        CloseHandle(t);              /* left hanging: a stall */
        return (DWORD)-1;
    }
    CloseHandle(t);
    return j.ms;
}

int main(int argc, char **argv)
{
    char self[MAX_PATH], cmd[MAX_PATH + 32], pid[16];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    HANDLE ready, busy;
    DWORD ms_close, ms_status, code = 0;
    if (argc == 2 && !lstrcmpA(argv[1], "launcher")) return launcher();
    if (argc != 2) { printf("usage: logohold <is3x86.dll | none>\n"); return 2; }

    busy = CreateEventA(NULL, TRUE, FALSE, NULL);
    CloseHandle(CreateThread(NULL, 0, busy_thread, busy, 0, NULL));
    WaitForSingleObject(busy, 5000);

    ready = CreateEventA(NULL, TRUE, FALSE, "Local\\is3_logohold_ready");
    GetModuleFileNameA(NULL, self, sizeof self);
    wsprintfA(cmd, "\"%s\" launcher", self);
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        printf("could not start the launcher copy %lu\n", GetLastError());
        return 2;
    }
    if (WaitForSingleObject(ready, 10000) != WAIT_OBJECT_0) {
        printf("launcher copy not ready\n");
        TerminateProcess(pi.hProcess, 1);
        return 2;
    }
    wsprintfA(pid, "%lu", (unsigned long)pi.dwProcessId);
    SetEnvironmentVariableA("IS3_X86_LAUNCHER", pid);
    if (lstrcmpiA(argv[1], "none") && !LoadLibraryA(argv[1])) {
        printf("load failed %lu\n", GetLastError());
        TerminateProcess(pi.hProcess, 1);
        return 2;
    }

    ms_status = timed_send(RegisterWindowMessageA("LOGO_MSG_LOGOSTATUS_30"), 8000);
    ms_close  = timed_send(RegisterWindowMessageA("LOGO_MSG_LOGOCLOSE_30"), 8000);
    if (WaitForSingleObject(pi.hProcess, 20000) == WAIT_OBJECT_0)
        GetExitCodeProcess(pi.hProcess, &code);
    else
        TerminateProcess(pi.hProcess, 99);
    printf("     LOGOSTATUS returned in %ld ms; LOGOCLOSE in %ld ms; launcher saw %s\n",
           (long)ms_status, (long)ms_close,
           code == 1 ? "a sent message" : code == 2 ? "a posted / notified message" : "nothing");
    check(ms_close != (DWORD)-1 && ms_close >= HOLD_MS - 100 && ms_close < 5000,
          "LOGOCLOSE waits for the launcher's hold, and for nothing else");
    check(code == 1, "the launcher receives LOGOCLOSE as a sent message (it can hold the engine)");
    check(ms_status != (DWORD)-1 && ms_status < 200, "LOGOSTATUS does not wait at all");
    printf("%s (%d failure%s)\n", fails ? "FAILED" : "PASSED", fails, fails == 1 ? "" : "s");
    ExitProcess(fails ? 1 : 0);      /* the busy thread never ends */
}
