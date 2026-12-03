/* Harness for src32/lzwserv.c (2026-11-12).  This exe plays the 32-bit
 * engine's client side exactly as disassembled from install.exe 2.20.908
 * (sub_442164 / sub_44297A / sub_45DDBC / wndproc 0x44262A / the
 * sub_43712D loop): window class IS20Client_SE, CreateProcess
 * "<server> <id> /N /S", wait for LZW_SERVER_ACK_SE, FindWindow
 * ("LZWServer", "LZWServer-<id>"), 0x65C, fields + strings, 0x658, then
 * 0x65D next-volume round trips (flag 4 off, 2 on, source path, offset,
 * cumulative limit += bytes) until 0x65E.  It also owns the "gauge"
 * window the fields name and counts the gauge messages.
 *
 * Build: gcc -std=c99 -m32 -o lzwt.exe lzw_test.c   (-mwindows not needed)
 * usage: lzwt <lzwserv.exe> <case> <out file> <expect size> <expect sum>
 *             <attr> <total> { <volume> <offset> <bytes> }...
 *   case: ok | badtarget | quitwait
 * Prints ok/FAIL lines; exit code = failures.
 *
 * The real 3-volume member (iM1A2 Abrams, images.iff, recorded at the
 * 1.0.0.0 freeze 2026-11-27 from the volumes' own headers: header 0x21 =
 * where the spanning member starts, 0x25 = where it ends in a later
 * volume, the file table's csize 1,664,204 = the three parts), with <A>
 * the folder holding DISK3..DISK5 (the owner's Downloads\Abrams\x):
 *   lzwt lzwserv.exe ok <out> 2980322 095ddf78 0 2980322
 *        <A>\DISK3\ABRAMS.1 0x1531c1 40960
 *        <A>\DISK4\ABRAMS.2 255 1429504
 *        <A>\DISK5\ABRAMS.3 255 193740
 * (size / sum from blast.c's dcl_explode of the three parts; the same
 * arguments with quitwait, and with LZWT_FAITHFUL=1.) */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c, msg) do { if (c) printf("ok   %s\n", msg); \
    else { printf("FAIL %s\n", msg); fails++; } fflush(stdout); } while (0)

static const int off32[31] = { 0, 0x000,0x004,0x008,0x00C,0x010,0x018,0x01C,0x020,
    0x024,0x028,0x02C,0x030,0x034,0x038,0x03C,0x040,0x044,0x048,0x04C,0x050,
    0x054,0x260,0x264,0x27C,0x014,0x268,0x26C,0x270,0x274,0x278 };
static const int is_handle[31] = { 0, 1,0,1,1,1,1,1,0, 0,0,0,0,0,0,0, 0,0,0,0,0,0, 0,0,0,1,0,0,0,0,0 };

static unsigned char blk[0x280];        /* the client's global block */
static DWORD stroff;
static UINT ackmsg;
static int g_race;                      /* LZWT_RACE: see client_proc's 0x474 */
static DWORD g_main_tid;
static volatile int acked, state;
static int n6bc, n6d0, n6d1, n6be, last6d0 = -1;

static DWORD *fld(unsigned char *b, int f) { return (DWORD *)(b + off32[f]); }

/* 0x45E36D with is16 = 1 (what the client's wndproc passes) */
static void handle_field(int f, DWORD v)
{
    if (f < 1 || f > 30) return;
    if (f == 18) { blk[0x48] = (unsigned char)v; return; }
    if (is_handle[f]) *fld(blk, f) = (*fld(blk, f) & 0xFFFF0000u) | (v & 0xFFFF);
    else *fld(blk, f) = v;
}

static LRESULT CALLBACK client_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == ackmsg) { acked = 1; return 0; }
    switch (m) {
    case 0x46F: handle_field((int)w, (DWORD)l); return 0;
    case 0x471: stroff = 0; return 0;
    case 0x472: case 0x473: {
        unsigned char *s = blk + (m == 0x472 ? 0x58 : 0x15C) + stroff;
        DWORD v = (DWORD)l; unsigned i;
        for (i = 0; i < (unsigned)w && i < 4; i++) s[i] = (unsigned char)(v >> (8 * i));
        stroff += (DWORD)w; return 0; }
    case 0x474:
        if (w == 0x472) blk[0x58 + l] = 0; else if (w == 0x473) blk[0x15C + l] = 0;
        stroff = 0;
        /* LZWT_RACE=1 (RC44 capture): some posted message ends a wait
         * pass just before the server's 0x65D / 0x65E, so the next pass
         * starts within the same clock tick as that post arrives */
        if (w == 0x473 && g_race) PostThreadMessageA(g_main_tid, WM_NULL, 0, 0);
        return 0;
    case 0x65D: state = 4; return 0;
    case 0x65E: state = 0x20; return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

static LRESULT CALLBACK gauge_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    static int cur;
    switch (m) {
    case 0x6BC: n6bc++; cur = (int)w; return 0;
    case 0x6BE: n6be++; return cur;
    case 0x6D0: n6d0++; last6d0 = (int)w; return 0;
    case 0x6D1: n6d1++; return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

/* 0x45E884 */
static void send_string(HWND s, UINT msg, const char *p)
{
    int len = lstrlenA(p), i, n = len / 4;
    SendMessageA(s, 0x471, 0, 0);
    for (i = 0; i <= n; i++) {
        int k = (i * 4 <= len - 4) ? 4 : len - i * 4;
        DWORD v = 0; memcpy(&v, p + i * 4, 4);
        SendMessageA(s, msg, (WPARAM)k, (LPARAM)v);
    }
    SendMessageA(s, 0x474, msg, (LPARAM)len);
}

/* 0x45DDBC */
static void send_all(HWND s, const unsigned char *b)
{
    int f;
    for (f = 1; f <= 30; f++) {
        DWORD v = f == 18 ? b[0x48] : *(const DWORD *)(b + off32[f]);
        SendMessageA(s, 0x46F, (WPARAM)f, (LPARAM)v);
    }
    send_string(s, 0x472, (const char *)b + 0x58);
    send_string(s, 0x473, (const char *)b + 0x15C);
}

/* LZWT_FAITHFUL=1 (2026-11-20, Abrams stall): wait as the real engine
 * does (0x4382F5 / 0x442DB3: one blocking GetMessage per pass, the flag
 * checked after it).  A watchdog thread wakes the loop with a WM_NULL
 * after 3 s with no message and counts a stall: a real engine would sit
 * there until the mouse moved. */
static int g_faithful, g_stalls;
static volatile LONG g_msgs;
static DWORD WINAPI watchdog(LPVOID p)
{
    LONG last = -1; int quiet = 0;
    (void)p;
    for (;;) {
        Sleep(100);
        if (g_msgs != last) { last = g_msgs; quiet = 0; continue; }
        if (++quiet == 30) {
            g_stalls++;
            printf("STALL engine loop got no message for 3 s (state %d)\n", state);
            fflush(stdout);
            PostThreadMessageA(g_main_tid, WM_NULL, 0, 0);
            quiet = 0;
        }
    }
    return 0;
}

static void pump_until(volatile int *flag, int want_nonzero, DWORD ms)
{
    DWORD t0 = GetTickCount();
    MSG m;
    if (g_faithful) {
        /* one pass = sub_4382F5(hwnd, 0, 1, 0): GetMessage / Dispatch
         * again and again until GetTickCount has left the tick the pass
         * started in (its timeout argument 0: 0x4383C6..0x4383EB); the
         * flag is checked only between passes (0x43727C).  The ACK wait
         * (sub_442DB3) checks after every message (FINDINGS "LZWSERV"). */
        int tick_pass = flag == &state;
        while ((want_nonzero ? !*flag : *flag == 1) && GetTickCount() - t0 < ms) {
            DWORD p0 = GetTickCount();
            do {
                if (GetMessageA(&m, NULL, 0, 0) <= 0) return;
                InterlockedIncrement(&g_msgs);
                TranslateMessage(&m); DispatchMessageA(&m);
            } while (tick_pass && GetTickCount() - p0 == 0);
        }
        return;
    }
    while ((want_nonzero ? !*flag : *flag == 1) && GetTickCount() - t0 < ms) {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        MsgWaitForMultipleObjects(0, NULL, FALSE, 50, QS_ALLINPUT);
    }
}

static int checksum(const char *path, long *size, unsigned long *sum)
{
    FILE *f = fopen(path, "rb"); int c;
    *size = 0; *sum = 0;
    if (!f) return 0;
    while ((c = getc(f)) != EOF) { *sum = *sum * 31 + (unsigned)c; (*size)++; }
    fclose(f); return 1;
}

int main(int argc, char **argv)
{
    WNDCLASSA wc;
    HWND me, gauge, srv;
    char cmd[MAX_PATH + 64], title[64];
    STARTUPINFOA si; PROCESS_INFORMATION pi;
    const char *mode;
    int nvol, v, rounds = 0;
    long id, size; unsigned long sum;
    DWORD limit, wr;

    if (argc < 11 || (argc - 8) % 3) { printf("usage error\n"); return 99; }
    mode = argv[2];
    nvol = (argc - 8) / 3;
    ackmsg = RegisterWindowMessageA("LZW_SERVER_ACK_SE");
    g_faithful = getenv("LZWT_FAITHFUL") != NULL;
    g_race = getenv("LZWT_RACE") != NULL;
    g_main_tid = GetCurrentThreadId();
    if (g_faithful) CloseHandle(CreateThread(NULL, 0, watchdog, NULL, 0, NULL));

    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = client_proc; wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "IS20Client_SE"; RegisterClassA(&wc);
    wc.lpfnWndProc = gauge_proc; wc.lpszClassName = "lzwtGauge"; RegisterClassA(&wc);
    me = CreateWindowExA(0, "IS20Client_SE", "", WS_POPUP, 0, 0, 0, 0, NULL, NULL, wc.hInstance, NULL);
    gauge = CreateWindowExA(0, "lzwtGauge", "", WS_POPUP, 0, 0, 0, 0, NULL, NULL, wc.hInstance, NULL);

    id = (long)GetCurrentProcessId() + 1;
    wsprintfA(cmd, "%s %ld %s %s", argv[1], id, "/N", "/S");
    memset(&si, 0, sizeof si); si.cb = sizeof si; si.wShowWindow = 1; si.dwFlags = STARTF_USESHOWWINDOW;
    CHECK(CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi), "server started");
    pump_until(&acked, 1, 60000);
    CHECK(acked, "LZW_SERVER_ACK_SE broadcast received");
    wsprintfA(title, "LZWServer-%ld", id);
    srv = FindWindowA("LZWServer", title);
    CHECK(srv != NULL, "FindWindow(\"LZWServer\", \"LZWServer-<id>\")");
    if (!srv) return fails;
    SendMessageA(srv, 0x65C, 0, (LPARAM)me);

    /* sub_442164's block */
    memset(blk, 0, sizeof blk);
    *fld(blk, 1) = (DWORD)(ULONG_PTR)gauge;            /* +0x00 gauge get   */
    *fld(blk, 5) = (DWORD)(ULONG_PTR)srv;              /* +0x10             */
    *fld(blk, 6) = (DWORD)(ULONG_PTR)gauge;            /* +0x18 gauge set   */
    *fld(blk, 7) = (DWORD)(ULONG_PTR)gauge;            /* +0x1C percentages */
    *fld(blk, 8) = 1;
    *fld(blk, 9) = (DWORD)strtoul(argv[7], 0, 0);
    *fld(blk, 10) = (DWORD)strtoul(argv[9], 0, 0);
    limit = (DWORD)strtoul(argv[10], 0, 0);
    *fld(blk, 11) = limit;
    *fld(blk, 13) = *fld(blk, 9);
    *fld(blk, 16) = (DWORD)strtoul(argv[6], 0, 0);
    *fld(blk, 17) = 2;
    *fld(blk, 20) = 100;
    *fld(blk, 26) = 4;
    *fld(blk, 30) = *fld(blk, 9);
    lstrcpyA((char *)blk + 0x58, argv[8]);
    lstrcpyA((char *)blk + 0x15C, argv[3]);
    if (!strcmp(mode, "badtarget")) lstrcpyA((char *)blk + 0x15C, "Q:\\no\\such\\dir\\x.bin");
    DeleteFileA(argv[3]);

    send_all(srv, blk);
    state = 1;
    PostMessageA(srv, 0x658, *fld(blk, 4), 0);
    for (v = 1;; ) {
        pump_until(&state, 0, 120000);
        if (state == 4) {
            rounds++;
            CHECK(*fld(blk, 8) & 4, "0x65D: block came back with flag 4 (want volume)");
            if (!strcmp(mode, "quitwait")) { PostMessageA(srv, 0x659, 0, 0); break; }
            if (v >= nvol) { printf("FAIL server wants volume %d, none left\n", v + 1); fails++; break; }
            /* the caller finds the next volume; sub_441CB5 updates the session */
            lstrcpyA((char *)blk + 0x58, argv[8 + 3 * v]);
            *fld(blk, 10) = (DWORD)strtoul(argv[9 + 3 * v], 0, 0);
            *fld(blk, 11) += (DWORD)strtoul(argv[10 + 3 * v], 0, 0);
            v++;
            blk[0x20] ^= 4; blk[0x20] |= 2;          /* sub_43712D 0x437201 */
            send_all(srv, blk);
            state = 1;
            PostMessageA(srv, 0x658, *fld(blk, 4), 0);
            continue;
        }
        break;
    }
    wr = WaitForSingleObject(pi.hProcess, 20000);
    CHECK(wr == WAIT_OBJECT_0, "server process exited after the job");

    if (!strcmp(mode, "ok")) {
        char b[96];
        CHECK(state == 0x20, "0x65E received");
        CHECK(*fld(blk, 8) == 0x20, "flags = 0x20 (done)");
        CHECK(*fld(blk, 21) == 0, "result field 0");
        wsprintfA(b, "asked for %d further volume(s) (expected %d)", rounds, nvol - 1);
        CHECK(rounds == nvol - 1, b);
        CHECK(checksum(argv[3], &size, &sum), "output exists");
        printf("     size %ld sum %08lx\n", size, sum);
        CHECK(size == strtol(argv[4], 0, 0), "output size matches the archive");
        CHECK(sum == strtoul(argv[5], 0, 16), "output bytes match the reference decoder");
        CHECK(n6d0 > 0 && last6d0 == 100, "0x6D0 percentages sent, last = 100");
        CHECK(n6d1 > 0, "0x6D1 percentages sent");
        CHECK(n6be > 0 && n6bc > 0, "gauge read (0x6BE) and set (0x6BC)");
        CHECK(!strcmp((char *)blk + 0x15C, argv[3]), "target string echoed back intact");
    } else if (!strcmp(mode, "badtarget")) {
        CHECK(*fld(blk, 8) == 0x10, "flags = 0x10 (failed)");
        CHECK(*fld(blk, 21) == (DWORD)-3 || *fld(blk, 21) == (DWORD)-38,
              "result -3 (cannot create) or -38 (no drive Q:)");
        printf("     result %ld\n", (long)*fld(blk, 21));
    } else {
        CHECK(GetFileAttributesA(argv[3]) == INVALID_FILE_ATTRIBUTES,
              "quit while waiting: partial target deleted");
    }
    if (g_faithful) { CHECK(g_stalls == 0, "no stall in the engine's blocking wait"); }
    printf(fails ? "FAILED (%d)\n" : "PASSED (0 failures)\n", fails);
    return fails;
}
