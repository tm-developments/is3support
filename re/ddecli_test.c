/* Harness: Program Manager DDE must not wait on windows that do not
 * answer (owner 2026-11-15: ShadowPlay stall, wait chain "_INS0432._MP
 * is waiting for nvcontainer.exe"; "make sure the fix can apply to any
 * other apps that may cause it").  This exe plays the engine: its only
 * DDEML imports are the ten every IS3 engine imports (17 engines on
 * disk checked), so is3x86.dll routes them to ddecli.c.
 *  - "server" mode: a DDEML server (service IS3DdeTest, topic Topic) in
 *    a child process: XTYP_EXECUTE records the command ("[Fail]" is
 *    refused), XTYP_POKE stores, XTYP_REQUEST "Last" / "Poked" answer
 *    them in CF_TEXT;
 *  - "busy" mode: a top-level window in a child process that stops
 *    pumping (nvcontainer's window, or any other program's);
 *  - the checks run with the server only, then with two busy windows.
 * Checks: execute / request / poke round trips and a refused execute
 * (DdeGetLastError DMLERR_NOTPROCESSED); with the busy windows the first
 * connect under 1.5 s, the next ones under 0.4 s, Explorer's PROGMAN
 * connect under 1.5 s, an unknown service refused (NO_CONV_ESTABLISHED)
 * within 7 s, and a SendMessageA to a busy window back within 6 s.
 * "none" shows the stock behavior (15 s connects; the send never
 * returns: watchdog).
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o ddecli.exe ddecli_test.c
 * usage: ddecli <is3x86.dll | none>   (run on the desktop) */
#include <windows.h>
#include <ddeml.h>
#include <stdio.h>
#include <string.h>

static int fails;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    fflush(stdout);
    if (!ok) fails++;
}

/* ---- server mode (real DDEML; extra calls by GetProcAddress so the
 * exe's imports stay the engine's ten) ---- */

typedef BOOL (WINAPI *QS_t)(DWORD, HSZ, LPSTR, DWORD, int);
typedef HDDEDATA (WINAPI *NS_t)(DWORD, HSZ, HSZ, UINT);
typedef HDDEDATA (WINAPI *CDH_t)(DWORD, LPBYTE, DWORD, DWORD, HSZ, UINT, UINT);
static DWORD s_inst;
static HSZ s_svc, s_topic;
static char s_last[512] = "(none)", s_poked[512] = "(none)";
static CDH_t p_CreateDataHandle;
static DWORD (WINAPI *p_QueryString)(DWORD, HSZ, LPSTR, DWORD, int);

static HDDEDATA CALLBACK srv_cb(UINT type, UINT fmt, HCONV hc, HSZ h1, HSZ h2,
                                HDDEDATA hd, ULONG_PTR d1, ULONG_PTR d2)
{
    char item[64];
    (void)hc; (void)d1; (void)d2;
    switch (type) {
    case XTYP_CONNECT:
        return (HDDEDATA)(ULONG_PTR)(DdeCmpStringHandles(h1, s_topic) == 0);
    case XTYP_EXECUTE: {
        DWORD n = DdeGetData(hd, (LPBYTE)s_last, sizeof s_last - 1, 0);
        s_last[n < sizeof s_last ? n : sizeof s_last - 1] = 0;
        return (HDDEDATA)(ULONG_PTR)(strstr(s_last, "[Fail]") ? DDE_FNOTPROCESSED : DDE_FACK);
    }
    case XTYP_POKE: {
        DWORD n = DdeGetData(hd, (LPBYTE)s_poked, sizeof s_poked - 1, 0);
        s_poked[n < sizeof s_poked ? n : sizeof s_poked - 1] = 0;
        return (HDDEDATA)DDE_FACK;
    }
    case XTYP_REQUEST:
        if (fmt != CF_TEXT) return NULL;
        p_QueryString(s_inst, h2, item, sizeof item, CP_WINANSI);
        if (!lstrcmpiA(item, "Last"))
            return p_CreateDataHandle(s_inst, (LPBYTE)s_last, (DWORD)strlen(s_last) + 1, 0, h2, CF_TEXT, 0);
        if (!lstrcmpiA(item, "Poked"))
            return p_CreateDataHandle(s_inst, (LPBYTE)s_poked, (DWORD)strlen(s_poked) + 1, 0, h2, CF_TEXT, 0);
        return NULL;
    default:
        return NULL;
    }
}

static int server_main(void)
{
    HMODULE u = GetModuleHandleA("user32.dll");
    NS_t ns = (NS_t)(void (*)(void))GetProcAddress(u, "DdeNameService");
    MSG m;
    p_CreateDataHandle = (CDH_t)(void (*)(void))GetProcAddress(u, "DdeCreateDataHandle");
    p_QueryString = (DWORD (WINAPI *)(DWORD, HSZ, LPSTR, DWORD, int))(void (*)(void))GetProcAddress(u, "DdeQueryStringA");
    if (!ns || !p_CreateDataHandle || !p_QueryString) return 3;
    if (DdeInitializeA(&s_inst, srv_cb, APPCLASS_STANDARD | CBF_SKIP_REGISTRATIONS | CBF_SKIP_UNREGISTRATIONS, 0))
        return 2;
    s_svc = DdeCreateStringHandleA(s_inst, "IS3DdeTest", CP_WINANSI);
    s_topic = DdeCreateStringHandleA(s_inst, "Topic", CP_WINANSI);
    ns(s_inst, s_svc, NULL, DNS_REGISTER);
    printf("server up\n");
    fflush(stdout);
    while (GetMessageA(&m, NULL, 0, 0) > 0) DispatchMessageA(&m);
    return 0;
}

static int busy_main(void)
{
    WNDCLASSA wc;
    MSG m;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "DdeCliBusy";
    RegisterClassA(&wc);
    CreateWindowExA(WS_EX_TOOLWINDOW, "DdeCliBusy", "busy", WS_POPUP, 0, 0, 10, 10,
                    NULL, NULL, wc.hInstance, NULL);
    PeekMessageA(&m, NULL, 0, 0, PM_REMOVE);
    Sleep(120000);                                 /* never pumps again */
    return 0;
}

/* ---- client side (the "engine") ---- */

static HDDEDATA CALLBACK cli_cb(UINT t, UINT f, HCONV c, HSZ a, HSZ b, HDDEDATA d,
                                ULONG_PTR x, ULONG_PTR y)
{
    (void)t; (void)f; (void)c; (void)a; (void)b; (void)d; (void)x; (void)y;
    return NULL;
}

static DWORD g_inst;

/* The engine's own pattern (v116 0x4831C6 / 0x483251): connect, one
 * transaction, DdeGetLastError, disconnect. */
static DWORD ms_since(DWORD t0) { return GetTickCount() - t0; }

static HCONV dde_connect(const char *svc, const char *topic, DWORD *ms)
{
    HSZ a = DdeCreateStringHandleA(g_inst, svc, CP_WINANSI);
    HSZ b = DdeCreateStringHandleA(g_inst, topic, CP_WINANSI);
    DWORD t0 = GetTickCount();
    HCONV c = DdeConnect(g_inst, a, b, NULL);
    *ms = ms_since(t0);
    DdeFreeStringHandle(g_inst, a);
    DdeFreeStringHandle(g_inst, b);
    return c;
}

static int execute(const char *cmd, UINT *err)
{
    DWORD ms, res = 0;
    HCONV c = dde_connect("IS3DdeTest", "Topic", &ms);
    HDDEDATA r = DdeClientTransaction((LPBYTE)cmd, (DWORD)strlen(cmd) + 1, c, NULL, 0,
                                      XTYP_EXECUTE, 10000, &res);
    *err = DdeGetLastError(g_inst);
    if (c) DdeDisconnect(c);
    return r != NULL;
}

static int request(const char *item, char *out, DWORD n)
{
    DWORD ms, res = 0;
    HCONV c = dde_connect("IS3DdeTest", "Topic", &ms);
    HSZ h = DdeCreateStringHandleA(g_inst, item, CP_WINANSI);
    HDDEDATA r;
    out[0] = 0;
    r = DdeClientTransaction(NULL, 0, c, h, CF_TEXT, XTYP_REQUEST, 10000, &res);
    DdeGetLastError(g_inst);
    if (r) {
        DWORD got = DdeGetData(r, (LPBYTE)out, n - 1, 0);
        out[got < n ? got : n - 1] = 0;
        DdeFreeDataHandle(r);
    }
    if (c) DdeDisconnect(c);
    DdeFreeStringHandle(g_inst, h);
    return r != NULL;
}

static int poke(const char *item, const char *val)
{
    DWORD ms, res = 0;
    HCONV c = dde_connect("IS3DdeTest", "Topic", &ms);
    HSZ h = DdeCreateStringHandleA(g_inst, item, CP_WINANSI);
    HDDEDATA r = DdeClientTransaction((LPBYTE)val, (DWORD)strlen(val) + 1, c, h, CF_TEXT,
                                      XTYP_POKE, 10000, &res);
    DdeGetLastError(g_inst);
    if (c) DdeDisconnect(c);
    DdeFreeStringHandle(g_inst, h);
    return r != NULL;
}

/* The helpers run from a copy of this exe under another name
 * (ddecli_helper.exe beside it).  Since 2026-11-16 (f9fd8ca, chained
 * scripts) is3x86.dll injects itself into a child that runs the engine's
 * OWN image, which would hand the test server's DDEML calls to ddecli.c
 * as well; its GetProcAddress hook returns the same CreateProcessA hook,
 * so only another file name keeps the helpers plain (freeze sweep
 * 2026-11-27: 15 FAIL, the server never answering; bisected). */
static HANDLE spawn(const char *mode)
{
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char self[MAX_PATH], cmd[MAX_PATH + 16], *slash;
    DWORD k = GetModuleFileNameA(NULL, self, MAX_PATH);
    if (!k || k >= MAX_PATH) return NULL;
    lstrcpyA(cmd, self);
    slash = strrchr(cmd, '\\');
    if (!slash || (size_t)(slash - cmd) + 20 >= sizeof cmd) return NULL;
    lstrcpyA(slash + 1, "ddecli_helper.exe");
    if (!CopyFileA(self, cmd, FALSE) && GetFileAttributesA(cmd) == INVALID_FILE_ATTRIBUTES)
        return NULL;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    lstrcatA(cmd, " ");
    lstrcatA(cmd, mode);
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return NULL;
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

static DWORD WINAPI send_busy(LPVOID p)
{
    SendMessageA((HWND)p, WM_NULL, 0, 0);
    return 0;
}

static void round_trips(const char *tag)
{
    char buf[256], what[400];
    UINT err = 0;
    int ok = execute("[Hello(1)]", &err);
    sprintf(what, "%s: XTYP_EXECUTE acknowledged", tag);
    check(ok && err == DMLERR_NO_ERROR, what);
    ok = request("Last", buf, sizeof buf);
    sprintf(what, "%s: XTYP_REQUEST returns the executed command (\"%s\")", tag, buf);
    check(ok && !strcmp(buf, "[Hello(1)]"), what);
    ok = poke("Poked", "value 42");
    sprintf(what, "%s: XTYP_POKE acknowledged", tag);
    check(ok, what);
    ok = request("Poked", buf, sizeof buf);
    sprintf(what, "%s: the poked value comes back (\"%s\")", tag, buf);
    check(ok && !strcmp(buf, "value 42"), what);
    ok = execute("[Fail]", &err);
    sprintf(what, "%s: a refused execute fails with DMLERR_NOTPROCESSED (0x%X)", tag, err);
    check(!ok && err == DMLERR_NOTPROCESSED, what);
}

int main(int argc, char **argv)
{
    HANDLE srv, b1, b2;
    HCONV c;
    DWORD ms, t0;
    char what[200];
    int i, none;

    if (argc == 2 && !strcmp(argv[1], "server")) return server_main();
    if (argc == 2 && !strcmp(argv[1], "busy")) return busy_main();
    if (argc != 2) { printf("usage: ddecli <is3x86.dll | none>\n"); return 2; }
    none = !lstrcmpiA(argv[1], "none");
    if (!none && !LoadLibraryA(argv[1])) { printf("load failed %lu\n", GetLastError()); return 2; }

    srv = spawn("server");
    Sleep(800);
    if (DdeInitializeA(&g_inst, cli_cb, APPCMD_CLIENTONLY, 0)) { printf("DdeInitializeA failed\n"); return 2; }

    c = dde_connect("IS3DdeTest", "Topic", &ms);
    printf("     no busy window: connect %lu ms\n", (unsigned long)ms);
    check(c != NULL && ms < 1500, "connect to the test server");
    if (c) DdeDisconnect(c);
    round_trips("quiet desktop");

    b1 = spawn("busy");
    b2 = spawn("busy");
    Sleep(800);
    c = dde_connect("IS3DdeTest", "Topic", &ms);
    printf("     two busy windows: first connect %lu ms\n", (unsigned long)ms);
    sprintf(what, "two busy windows: first connect within 1.5 s (%lu ms)", (unsigned long)ms);
    check(c != NULL && ms < 1500, what);
    if (c) DdeDisconnect(c);
    for (i = 0; i < 3; i++) {
        c = dde_connect("IS3DdeTest", "Topic", &ms);
        sprintf(what, "two busy windows: connect %d within 0.4 s (%lu ms)", i + 2, (unsigned long)ms);
        check(c != NULL && ms < 400, what);
        if (c) DdeDisconnect(c);
    }
    round_trips("two busy windows");

    c = dde_connect("PROGMAN", "PROGMAN", &ms);
    sprintf(what, "Explorer's PROGMAN server reached within 1.5 s (%lu ms)", (unsigned long)ms);
    check(c != NULL && ms < 1500, what);
    if (c) DdeDisconnect(c);

    c = dde_connect("IS3NoSuchService", "Topic", &ms);
    {
        UINT e = DdeGetLastError(g_inst);
        sprintf(what, "unknown service refused (0x%X) within 7 s (%lu ms)", e, (unsigned long)ms);
        check(c == NULL && e == DMLERR_NO_CONV_ESTABLISHED && ms < 7000, what);
    }

    {
        HWND bw = FindWindowA("DdeCliBusy", NULL);
        HANDLE th = CreateThread(NULL, 0, send_busy, bw, 0, NULL);
        int done;
        t0 = GetTickCount();
        done = WaitForSingleObject(th, 8000) == WAIT_OBJECT_0;
        sprintf(what, "SendMessageA to another process's silent window returns within 6 s (%s, %lu ms)",
                done ? "returned" : "STUCK", (unsigned long)ms_since(t0));
        check(bw && done && ms_since(t0) < 6000, what);
    }

    DdeUninitialize(g_inst);
    if (b1) TerminateProcess(b1, 0);
    if (b2) TerminateProcess(b2, 0);
    if (srv) TerminateProcess(srv, 0);
    printf("%s (%d failure%s)\n", fails ? "FAILED" : "PASSED", fails, fails == 1 ? "" : "s");
    fflush(stdout);
    ExitProcess(fails ? 1 : 0);
    return 0;
}
