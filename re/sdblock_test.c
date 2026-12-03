/* Harness: restarts wait while files are copied (owner 2026-11-21, decision
 * 4e (ii); src32/tbar.c sd_update / sd_proc / tbar_sd_lift).  While the
 * engine's gauge is up, every top-level window of the process answers
 * WM_QUERYENDSESSION FALSE and carries the shutdown reason Windows prints on
 * its "these apps are preventing restart" page; otherwise the window's own
 * answer goes through (here DefWindowProc's TRUE, as the engine's).
 * An "engine" thread with a main window (class IS3SdMain, taken as the
 * engine's background), an owned page and a copy dialog holding an
 * ISBarCls gauge (shown / hidden on request); the watcher's ticks run on
 * this thread (tbar_test_tick).  The question is sent as Windows would,
 * from another thread.
 *  S1  no gauge: every window answers TRUE, no reason on the main window
 *  S2  the gauge up: every window answers FALSE; the main window's reason
 *      is the setup sentence (HEAD: TRUE, no reason); RC52o (owner's 8.1
 *      page listed setup three times, once per window with a reason):
 *      the page and the copy dialog say "not now" with NO reason
 *      (RC52n: FAIL)
 *  S2b (RC52l, owner's 8.1 DIAG log: Windows asked the process first
 *      through its "MSCTFIME UI" window, which said TRUE, and 8.1 ended
 *      setup there) the process's input-method windows ("IME", "MSCTFIME
 *      UI") answer FALSE too while the gauge is up, TRUE again after S3.
 *      RC52k: FAIL.
 *  S2d (RC52z4, owner's 8.1 SD11: Windows lists every visible unowned
 *      window, Rugrats' box and the background) an unowned box over the
 *      background carries the sentence, and the background keeps it; the
 *      box gone, the background still has it.  RC52z3: FAIL (background
 *      bare).
 *  E1  (RC52z4, owner's U1 / SD3: the uninstaller gone after Cancel) while
 *      blocking, Cancel's WM_ENDSESSION FALSE does not reach the window's
 *      own procedure; RC52z3: FAIL.
 *  S2c (RC52m) WM_CLIENTSHUTDOWN, 0x003B, to the main window with the
 *      gauge up: 3 ("do not shut down").
 *  The main window's own procedure plays the engine's (v104 0x401CD5,
 *  static read 2026-11-24): WM_QUERYENDSESSION answered 0 (its
 *  [0x496934], 1 only for the script's own restart), 0x003B handed to
 *  DefWindowProc.
 *  S1y / S3y (RC52p, owner: "say yes outside copy") with no gauge the
 *      main window answers TRUE, and 0x003B gets 1 ("go ahead") from
 *      DefWindowProc; the watcher's probe counts the yes.  RC52o: FAIL
 *      (the engine's own 0).
 *  X1 / X2 (RC52u: as on XP, no ShutdownBlockReason API, so no block)
 *      the gauge up: the main window keeps the engine's own "no" (the
 *      original's refusal, which cancels the shut down silently on XP);
 *      after the copy too (X2, RC52x); before any copy: TRUE (X3).  RC52t:
 *      X1 FAIL (TRUE during the copy).
 *  P1-P4 (RC52v, owner: pause the copy while Windows' page is up) after
 *      the "not now" (S2's questions) the engine's thread is held: its
 *      posted messages wait (P1), sent ones are answered (P2, not "not
 *      responding"); WM_ENDSESSION FALSE (Cancel) lets it go on (P3); a
 *      new question holds it again, and WM_ENDSESSION TRUE ends the hold
 *      too (P4).  RC52u: P1 FAIL.  P5 (RC52w, owner): the taskbar bar
 *      yellow while held, green again after Cancel.  RC52v: FAIL.
 *  P7  (RC52z10, owner's Vista: "(Not Responding)" during the hold, and
 *      "Shut down now" then ended setup with no clean-up) held 5.6 s,
 *      setup is not hung.  RC52z9: FAIL.
 *  L1  (RC52x) the gauge gone after the copy: still "not now" with the
 *      sentence until the engine ends.  RC52w: FAIL.
 *  S3  before any copy (a fresh engine): TRUE, the reason gone
 *  S4  the uninstaller's decision (tbar_test_sd_update(1, 1)): its own
 *      sentence; off again afterwards
 *  S5  the script's own restart (tbar_sd_lift, as the ExitWindowsEx hook
 *      calls it) while the gauge is up: TRUE at once, no reason, and still
 *      TRUE after more ticks with the gauge up
 * Ends with the windows destroyed (sd_proc unhooks itself).
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I../src32 -o sdblock.exe
 *     sdblock_test.c ../src32/tbar.c ../src32/w95box.c -lgdi32
 * usage: sdblock   (Windows Vista or later; nothing is restarted) */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "tbar.h"
#include "w95box.h"

typedef BOOL (WINAPI *SBRQuery_t)(HWND, LPWSTR, DWORD *);

static int fails, runs;
static void check(int ok, const char *what)
{
    runs++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static void pump(DWORD ms)
{
    DWORD t = GetTickCount();
    MSG m;
    do {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        Sleep(5);
    } while (GetTickCount() - t < ms);
}

static void ticks(int n)
{
    int i;
    for (i = 0; i < n; i++) { tbar_test_tick(); pump(60); }
}

#define UI_GAUGE (WM_APP + 1)
#define UI_LIFT  (WM_APP + 2)
#define UI_QUIT  (WM_APP + 3)
#define UI_PING  (WM_APP + 4)                   /* P: counts, if the thread takes its posts */
#define UI_BOX   (WM_APP + 5)                   /* S2d: an unowned box over the background (1) or gone (0) */
static volatile LONG g_pings;
static HWND g_main, g_page, g_copy, g_gauge, g_box;
static DWORD g_ui_tid;
static HANDLE g_ready;

/* the main window's own procedure: the engine's answer to a shut down
 * (v104 0x401D0E -> 0x412886: [0x496934], 0 unless the script restarts) */
static volatile LONG g_main_ends;              /* E1: WM_ENDSESSION reaching the engine's own procedure */
static LRESULT CALLBACK main_wp(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_QUERYENDSESSION) return 0;
    if (m == WM_ENDSESSION) InterlockedIncrement(&g_main_ends);
    return DefWindowProcA(h, m, w, l);
}

static int client_shutdown(HWND w)
{
    DWORD_PTR r = 99;
    if (!SendMessageTimeoutA(w, 0x003B, 0x10E, 0, SMTO_NORMAL, 2000, &r)) return -1;
    return (int)r;
}

static HWND make(const char *cls, const char *title, DWORD style, int x, int y, int w, int h, HWND owner)
{
    return CreateWindowExA(0, cls, title, style, x, y, w, h, owner, NULL, GetModuleHandleA(NULL), NULL);
}

static DWORD WINAPI ui_thread(LPVOID p)
{
    WNDCLASSA wc;
    MSG m;
    (void)p;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = "IS3SdMain";
    wc.lpfnWndProc = main_wp;
    RegisterClassA(&wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.lpszClassName = "IS3SdPage";
    RegisterClassA(&wc);
    wc.lpszClassName = "ISBarCls";
    wc.cbWndExtra = 16;                          /* window word 8: the percentage */
    RegisterClassA(&wc);
    g_main = make("IS3SdMain", "Installing IS3 Sd Test", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 80, 80, 520, 360, NULL);
    g_page = make("IS3SdPage", "IS3 Sd Page", WS_POPUP | WS_CAPTION | WS_VISIBLE, 120, 120, 300, 160, g_main);
    g_copy = make("IS3SdPage", "IS3 Sd Copy", WS_POPUP | WS_CAPTION, 160, 300, 300, 100, g_main);
    g_gauge = make("ISBarCls", "", WS_CHILD | WS_VISIBLE, 10, 10, 200, 20, g_copy);
    SetWindowLongA(g_gauge, 8, 40);
    PeekMessageA(&m, NULL, 0, 0, PM_NOREMOVE);
    SetEvent(g_ready);
    while (GetMessageA(&m, NULL, 0, 0) > 0) {
        if (!m.hwnd && m.message == UI_GAUGE) { ShowWindow(g_copy, m.wParam ? SW_SHOWNA : SW_HIDE); continue; }
        if (!m.hwnd && m.message == UI_LIFT) { tbar_sd_lift(); continue; }
        if (!m.hwnd && m.message == UI_QUIT) { DestroyWindow(g_main); PostQuitMessage(0); continue; }
        if (!m.hwnd && m.message == UI_PING) { InterlockedIncrement(&g_pings); continue; }
        if (!m.hwnd && m.message == UI_BOX) {
            if (m.wParam) {
                g_box = make("IS3SdPage", "IS3 Sd Box", WS_POPUP | WS_CAPTION, 200, 200, 240, 100, NULL);
                SetWindowPos(g_box, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
            } else if (g_box) {
                DestroyWindow(g_box);
                g_box = NULL;
            }
            continue;
        }
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    return 0;
}

/* the question as Windows asks it: 1 = TRUE (go ahead), 0 = FALSE (not now) */
static int asks(HWND w)
{
    DWORD_PTR r = 99;
    if (!SendMessageTimeoutA(w, WM_QUERYENDSESSION, 0, 0, SMTO_NORMAL, 2000, &r)) return -1;
    return r ? 1 : 0;
}

static int reason(HWND w, char *out, int cap)
{
    static SBRQuery_t q;
    WCHAR buf[512];
    DWORD n = 512;
    if (!q) q = (SBRQuery_t)(void (*)(void))GetProcAddress(GetModuleHandleA("user32.dll"), "ShutdownBlockReasonQuery");
    out[0] = 0;
    if (!q || !q(w, buf, &n)) return 0;
    WideCharToMultiByte(CP_ACP, 0, buf, -1, out, cap, NULL, NULL);
    return 1;
}

/* this process's input-method windows (Windows' own, one per GUI thread) */
typedef struct { HWND w[16]; int n; } ime_list;
static BOOL CALLBACK ime_each(HWND h, LPARAM lp)
{
    ime_list *l = (ime_list *)lp;
    DWORD pid = 0;
    char cls[32];
    GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId() && GetClassNameA(h, cls, sizeof cls) &&
        (!lstrcmpA(cls, "IME") || !lstrcmpA(cls, "MSCTFIME UI")) && l->n < 16)
        l->w[l->n++] = h;
    return TRUE;
}
static void ime_answer(int want, const char *tag)
{
    ime_list l;
    char what[300];
    int i, bad = 0;
    l.n = 0;
    EnumWindows(ime_each, (LPARAM)&l);
    for (i = 0; i < l.n; i++) {
        char cls[32];
        int a = asks(l.w[i]);
        GetClassNameA(l.w[i], cls, sizeof cls);
        if (a != want) { bad++; printf("     %s %p (%s) answers %d\n", tag, (void *)l.w[i], cls, a); }
    }
    sprintf(what, "%s the input-method windows answer %s (%d of %d wrong)", tag, want ? "TRUE" : "FALSE", bad, l.n);
    check(l.n > 0 && !bad, what);
}

static void all_answer(int want, const char *tag)
{
    char what[200];
    int a = asks(g_main), b = asks(g_page), c = asks(g_copy);
    sprintf(what, "%s every window answers %s (main %d, page %d, copy %d)", tag, want ? "TRUE" : "FALSE", a, b, c);
    check(a == want && b == want && (c == want || !IsWindowVisible(g_copy)), what);
}

int main(void)
{
    const tbar_probe *pr = tbar_test_probe();
    char what[1000], r[300];
    int has;

    if (!GetProcAddress(GetModuleHandleA("user32.dll"), "ShutdownBlockReasonCreate")) {
        printf("SKIP no shutdown reason API (before Vista)\n");
        return 2;
    }
    g_ready = CreateEventA(NULL, TRUE, FALSE, NULL);
    tbar_test_class("IS3SdMain");
    CloseHandle(CreateThread(NULL, 0, ui_thread, NULL, 0, &g_ui_tid));
    WaitForSingleObject(g_ready, 5000);
    ticks(6);

    /* S1 */
    all_answer(1, "S1 no gauge:");
    has = reason(g_main, r, sizeof r);
    sprintf(what, "S1 no reason on the main window (%s)", has ? r : "none");
    check(!has, what);

    /* S2 */
    PostThreadMessageA(g_ui_tid, UI_GAUGE, 1, 0);
    pump(150);
    ticks(4);
    all_answer(0, "S2 the gauge up:");
    ime_answer(0, "S2b the gauge up:");
    {
        int cs = client_shutdown(g_main);
        sprintf(what, "S2c the gauge up: WM_CLIENTSHUTDOWN to the main window answers 3, do not shut down (%d)", cs);
        check(cs == 3, what);
    }
    has = reason(g_main, r, sizeof r);
    sprintf(what, "S2 the main window's reason: \"%s\"", has ? r : "none");
    check(has && strstr(r, "Installation in progress...") == r, what);
    {
        char r2[300];
        int h2 = reason(g_copy, r, sizeof r), h3 = reason(g_page, r2, sizeof r2);
        sprintf(what, "S2 no reason on the copy dialog (%s) or the page (%s): one entry on Windows' page (RC52o)",
                h2 ? r : "none", h3 ? r2 : "none");
        check(!h2 && !h3, what);
    }
    sprintf(what, "S2 probe: block on %d, reasons set %d (the main window only), blocks %d",
            pr->sd_state, pr->sd_ons, pr->sd_blocks);
    check(pr->sd_state == 1 && pr->sd_ons == 1 && pr->sd_blocks >= 3, what);

    /* P1-P4: the hold */
    {
        DWORD_PTR rr = 0;
        LONG p0;
        pump(300);                                      /* the thread takes the posted pause */
        p0 = g_pings;
        PostThreadMessageA(g_ui_tid, UI_PING, 0, 0);
        pump(400);
        sprintf(what, "P1 after the \"not now\": the engine's thread held (posts waiting %ld -> %ld, pauses %d)",
                (long)p0, (long)g_pings, pr->sd_pauses);
        check(g_pings == p0 && pr->sd_pauses == 1, what);
        check(SendMessageTimeoutA(g_main, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 1000, &rr) != 0,
              "P2 ... still answering sent messages (not \"not responding\")");
        ticks(2);
        sprintf(what, "P5 ... the taskbar bar yellow while held, as under Exit Setup (state %d, 8 = paused)",
                pr->state);
        check(pr->state == 8, what);
        SendMessageTimeoutA(g_main, WM_ENDSESSION, FALSE, 0, SMTO_NORMAL, 2000, &rr);
        pump(400);
        sprintf(what, "P3 WM_ENDSESSION FALSE (Cancel): the copy goes on (posts %ld)", (long)g_pings);
        check(g_pings == p0 + 1, what);
        ticks(2);
        sprintf(what, "P5 ... green again after Cancel (state %d, 2 = normal)", pr->state);
        check(pr->state == 2, what);
        check(asks(g_main) == 0, "P4 a new question: not now again");
        pump(300);
        PostThreadMessageA(g_ui_tid, UI_PING, 0, 0);
        pump(400);
        check(g_pings == p0 + 1 && pr->sd_pauses == 2, "P4 ... held again");
        SendMessageTimeoutA(g_main, WM_ENDSESSION, TRUE, 0, SMTO_NORMAL, 2000, &rr);
        pump(400);
        check(g_pings == p0 + 2, "P4 WM_ENDSESSION TRUE ends the hold too (the clean-up runs in it)");
    }

    /* P6 (RC52z9, owner's Vista log): Vista sends no WM_ENDSESSION FALSE
     * to the program that said "not now"; its page (BlockedShutdownResolver)
     * closing ends the hold, after a grace for a late WM_ENDSESSION TRUE */
    {
        WNDCLASSA wc;
        HWND pg;
        LONG p0 = g_pings;
        int pc = pr->sd_page_cancels;
        memset(&wc, 0, sizeof wc);
        wc.lpfnWndProc = DefWindowProcA;
        wc.hInstance = GetModuleHandleA(NULL);
        wc.lpszClassName = "BlockedShutdownResolver";
        RegisterClassA(&wc);
        check(asks(g_main) == 0, "P6 a new question: not now");
        pump(300);
        pg = CreateWindowA("BlockedShutdownResolver", "", WS_POPUP, 0, 0, 10, 10, NULL, NULL,
                           GetModuleHandleA(NULL), NULL);
        ticks(3);
        PostThreadMessageA(g_ui_tid, UI_PING, 0, 0);
        pump(300);
        check(g_pings == p0 && pr->sd_pauses == 3, "P6 ... held while Windows' page is up");
        /* P7 (RC52z10, owner's Vista SD1b / SD7: "(Not Responding)" while
         * held, and "Shut down now" then ended setup with no clean-up): a
         * hold past Windows' 5 s hung test does not make setup hung */
        PostMessageA(g_main, WM_MOUSEMOVE, 0, MAKELPARAM(5, 5));
        pump(5600);
        sprintf(what, "P7 ... held 5.6 s: not hung (IsHungAppWindow %d), posts still waiting (%ld)",
                IsHungAppWindow(g_main) ? 1 : 0, (long)g_pings);
        check(!IsHungAppWindow(g_main) && g_pings == p0, what);
        DestroyWindow(pg);
        ticks(10);                                      /* ~0.7 s: inside the grace */
        sprintf(what, "P6 ... page gone, still held within the grace (posts %ld, page cancels %d)",
                (long)g_pings, pr->sd_page_cancels);
        check(g_pings == p0 && pr->sd_page_cancels == pc, what);
        ticks(20);                                      /* past 1.5 s */
        pump(300);
        sprintf(what, "P6 ... page gone 1.5 s with no WM_ENDSESSION: taken as Cancel, the copy goes on "
                "(posts %ld, page cancels %d)", (long)g_pings, pr->sd_page_cancels);
        check(g_pings == p0 + 1 && pr->sd_page_cancels == pc + 1, what);
        ticks(2);
        sprintf(what, "P6 ... the taskbar bar green again (state %d)", pr->state);
        check(pr->state == 2, what);
        UnregisterClassA("BlockedShutdownResolver", GetModuleHandleA(NULL));
    }

    /* S2d (RC52z3): an unowned box over the background takes the sentence */
    {
        char r2[300];
        int cs, hb, hm, moves = pr->sd_moves;
        PostThreadMessageA(g_ui_tid, UI_BOX, 1, 0);
        pump(150);
        ticks(4);
        hb = reason(g_box, r, sizeof r);
        hm = reason(g_main, r2, sizeof r2);
        cs = client_shutdown(g_box);
        snprintf(what, sizeof what, "S2d an unowned box up: the sentence on it (\"%s\") and on the main window "
                 "(%s), both listed by Windows; WM_CLIENTSHUTDOWN to it: 3 (%d); box answers %d", hb ? r : "none",
                 hm ? r2 : "none", cs, asks(g_box));
        check(hb && strstr(r, "Installation in progress...") == r && hm && strstr(r2, "Installation in progress...") == r2 &&
              cs == 3, what);
        {   /* Cancel, as Windows reports it: the hold the question armed ends */
            DWORD_PTR rr;
            LONG before = g_main_ends;
            SendMessageTimeoutA(g_box, WM_ENDSESSION, FALSE, 0, SMTO_NORMAL, 2000, &rr);
            SendMessageTimeoutA(g_main, WM_ENDSESSION, FALSE, 0, SMTO_NORMAL, 2000, &rr);
            snprintf(what, sizeof what, "E1 Cancel's WM_ENDSESSION FALSE kept from the main window's own procedure (%ld)",
                     (long)(g_main_ends - before));
            check(g_main_ends == before, what);
        }
        PostThreadMessageA(g_ui_tid, UI_BOX, 0, 0);
        pump(150);
        ticks(4);
        hm = reason(g_main, r2, sizeof r2);
        snprintf(what, sizeof what, "S2d ... the box gone: the sentence still on the main window (%s), moves %d",
                 hm ? r2 : "none", pr->sd_moves - moves);
        check(hm && strstr(r2, "Installation in progress...") == r2 && pr->sd_moves == moves, what);
    }

    /* L1 (RC52x, owner's 8.1 SD5: Rugrats' engine at its "Setup Complete!"
     * box, after its copy, said yes and was ended before its finish page
     * and the closing of its uninstall log): the gauge gone after the copy,
     * the install still runs until the engine ends: still "not now", the
     * sentence kept.  RC52w: FAIL (yes as soon as the gauge went). */
    PostThreadMessageA(g_ui_tid, UI_GAUGE, 0, 0);
    pump(150);
    ticks(4);
    all_answer(0, "L1 after the copy (gauge gone), the install not ended:");
    has = reason(g_main, r, sizeof r);
    sprintf(what, "L1 ... the main window's sentence kept (%s)", has ? r : "none");
    check(has && strstr(r, "Installation in progress...") == r, what);
    {   /* that "not now" held the thread: Cancel */
        DWORD_PTR rr = 0;
        pump(300);
        SendMessageTimeoutA(g_main, WM_ENDSESSION, FALSE, 0, SMTO_NORMAL, 2000, &rr);
        pump(300);
    }

    /* S3: a fresh engine, before any copy (the harness's reset) */
    tbar_test_copy_reset();
    pump(150);
    ticks(4);
    all_answer(1, "S3 the gauge hidden:");
    ime_answer(1, "S3 the gauge hidden:");
    {
        int cs = client_shutdown(g_main);
        sprintf(what, "S3y the gauge hidden: WM_CLIENTSHUTDOWN answers 1, go ahead (%d; the engine's own: 3)", cs);
        check(cs == 1, what);
        sprintf(what, "S3y probe: the main window's yes counted (%d)", pr->sd_yes);
        check(pr->sd_yes > 0, what);
    }
    has = reason(g_main, r, sizeof r);
    sprintf(what, "S3 the reason gone (%s)", has ? r : "none");
    check(!has, what);

    /* S4 */
    tbar_test_sd_update(1, 1);
    pump(200);
    has = reason(g_main, r, sizeof r);
    sprintf(what, "S4 the uninstaller's sentence: \"%s\"", has ? r : "none");
    check(has && strstr(r, "Uninstallation in progress...") == r && asks(g_main) == 0, what);
    tbar_test_sd_update(0, 1);
    pump(200);
    check(!reason(g_main, r, sizeof r) && asks(g_main) == 1, "S4 off again: TRUE, no reason");

    /* X1 / X2 (RC52u): as on XP, no reason API, so no block.  Before S5,
     * whose lift lasts for the process. */
    tbar_test_no_sd_api(1);
    PostThreadMessageA(g_ui_tid, UI_GAUGE, 1, 0);
    pump(150);
    ticks(4);
    sprintf(what, "X1 no reason API (XP), the gauge up: the engine's own no stands (main %d, reason %s)",
            asks(g_main), reason(g_main, r, sizeof r) ? r : "none");
    check(asks(g_main) == 0 && !reason(g_main, r, sizeof r), what);
    PostThreadMessageA(g_ui_tid, UI_GAUGE, 0, 0);
    pump(150);
    ticks(4);
    sprintf(what, "X2 ... the gauge gone after the copy: the engine's own no still (main %d)", asks(g_main));
    check(asks(g_main) == 0, what);
    tbar_test_copy_reset();
    ticks(2);
    sprintf(what, "X3 ... a fresh engine before any copy: yes (main %d)", asks(g_main));
    check(asks(g_main) == 1, what);
    tbar_test_no_sd_api(0);

    /* S5 */
    PostThreadMessageA(g_ui_tid, UI_GAUGE, 1, 0);
    pump(150);
    ticks(4);
    check(asks(g_main) == 0, "S5 the gauge up again: blocking");
    {   /* that "not now" held the thread (RC52v): Cancel, as Windows reports it */
        DWORD_PTR rr = 0;
        pump(300);
        SendMessageTimeoutA(g_main, WM_ENDSESSION, FALSE, 0, SMTO_NORMAL, 2000, &rr);
        pump(300);
    }
    PostThreadMessageA(g_ui_tid, UI_LIFT, 0, 0);
    pump(200);
    has = reason(g_main, r, sizeof r);
    sprintf(what, "S5 after the script's own restart (tbar_sd_lift): TRUE %d, reason %s",
            asks(g_main), has ? r : "none");
    check(asks(g_main) == 1 && !has, what);
    ticks(6);
    all_answer(1, "S5 still lifted after more ticks with the gauge up:");

    PostThreadMessageA(g_ui_tid, UI_QUIT, 0, 0);
    pump(300);
    printf(fails ? "FAILED (%d of %d checks failed)\n" : "PASSED (%d of %d checks failed)\n", fails, runs);
    return fails ? 1 : 0;
}
