/* Harness: no tooltip over the Windows 95 caption buttons (owner
 * 2026-11-21: "Remove title bar tooltips ... be faithful to how Win95
 * handled it": Windows 95's USER.EXE has no caption tooltips at all;
 * Windows 98 added them, FINDINGS "No caption-button tooltips").
 * Real input: the cursor is moved over each caption button of a captioned
 * top-level window (min / max / close) and held there 1.5 s; then every
 * visible window of class tooltips_class32 (any process) near the cursor
 * is a tooltip shown for it.
 *   control  the same window without the frame (Windows' own caption):
 *            a tooltip MUST show, else the probe proves nothing (skip)
 *   framed   w95_frame_hook linked in (the launcher's path); through the
 *            DLL the engine's windows take the same fr_proc.  Then a real
 *            click on minimize (iconic) and close (destroyed): the buttons
 *            still work with the hit code they now answer (HTOBJECT).
 * HEAD (fr_proc answering HTCLOSE / HTMINBUTTON): close and minimize show
 * Windows' tooltip (2 FAIL; maximize opens Snap Layouts, no tooltip).
 * Run on the desktop, mouse untouched for ~12 s.
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -I../src32 -o captip.exe captip_test.c ../src32/w95box.c -lgdi32 -lcomdlg32
 * usage: captip [framed | control | both]   (default both) */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "w95box.h"

static int fails, skips;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static void pump(DWORD ms)
{
    MSG m;
    DWORD t0 = GetTickCount();
    while (GetTickCount() - t0 < ms) {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        Sleep(10);
    }
}

typedef struct { POINT at; HWND found; char cls[64]; DWORD pid; } tipq;

/* Every visible top-level window before the hover; a tooltip is a visible
 * window that was not there, near the cursor, of any class or process
 * (Windows 11 draws caption tooltips with a window not of
 * tooltips_class32: found by this probe, 2026-11-21). */
#define TIP_MAX 1024
static HWND g_before[TIP_MAX];
static int  g_nbefore;

static BOOL CALLBACK snap(HWND h, LPARAM lp)
{
    (void)lp;
    if (IsWindowVisible(h) && g_nbefore < TIP_MAX) g_before[g_nbefore++] = h;
    return TRUE;
}

static BOOL CALLBACK find_tip(HWND h, LPARAM lp)
{
    tipq *q = (tipq *)lp;
    RECT r;
    int i;
    DWORD pid = 0;
    if (!IsWindowVisible(h)) return TRUE;
    for (i = 0; i < g_nbefore; i++) if (g_before[i] == h) return TRUE;
    GetWindowThreadProcessId(h, &pid);
    if (!GetWindowRect(h, &r) || r.right - r.left < 4 || r.bottom - r.top < 4) return TRUE;
    if (r.right - r.left > 600 || r.bottom - r.top > 120) return TRUE;   /* not a tip */
    if (q->at.x < r.left - 300 || q->at.x > r.right + 300 ||
        q->at.y < r.top - 300 || q->at.y > r.bottom + 300) return TRUE;
    q->found = h;
    GetClassNameA(h, q->cls, sizeof q->cls);
    q->pid = pid;
    return FALSE;
}

/* A point inside the caption button answering ht.  Windows' own caption
 * answers the button's code; the Windows 95 frame answers HTOBJECT for
 * every button (no tooltip), so there the buttons are thirds of its
 * HTOBJECT run along the caption row, from the right: close, maximize,
 * minimize. */
static int find_button(HWND w, int ht, POINT *out)
{
    RECT r;
    int x, y, run = -1, in = 0, want = ht == HTCLOSE ? 0 : ht == HTMAXBUTTON ? 1 : 2;
    GetWindowRect(w, &r);
    for (y = r.top + 2; y < r.top + 40; y += 2)
        for (x = r.right - 2; x > r.right - 160; x -= 2) {
            LRESULT got = SendMessageA(w, WM_NCHITTEST, 0, MAKELPARAM(x, y));
            if (got == ht) {
                out->x = x - 3;                    /* a little inside the button */
                out->y = y + 3;
                return SendMessageA(w, WM_NCHITTEST, 0, MAKELPARAM(out->x, out->y)) == ht;
            }
        }
    y = r.top + GetSystemMetrics(SM_CYFRAME) + 9;  /* the caption row's middle */
    {   /* the three hit slices touch (Windows 95's layout, USER.EXE seg 6
         * 0x281D): one run, its right third close, then maximize, then
         * minimize */
        int a = 0, b = 0, wdt;
        for (x = r.right - 2; x > r.right - 200; x--) {
            int ob = SendMessageA(w, WM_NCHITTEST, 0, MAKELPARAM(x, y)) == HTOBJECT;
            if (ob && !in) { in = 1; run++; if (!run) b = x; }
            if (!ob && in) in = 0;
            if (ob && !run) a = x;
        }
        if (!b) return 0;
        wdt = b - a;
        out->x = want == 0 ? b - wdt / 6 : want == 1 ? b - wdt / 2 : a + wdt / 6;
        out->y = y;
        return SendMessageA(w, WM_NCHITTEST, 0, MAKELPARAM(out->x, out->y)) == HTOBJECT;
    }
    return 0;
}

static void nudge(void)
{
    INPUT in;
    memset(&in, 0, sizeof in);
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_MOVE;
    in.mi.dx = 1;
    SendInput(1, &in, sizeof in);
    in.mi.dx = -1;
    SendInput(1, &in, sizeof in);
}

/* the cursor moved from (x0,y0) to (x1,y1) by real absolute input, 20 steps */
static void glide(int x0, int y0, int x1, int y1)
{
    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN), vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    int i;
    INPUT in;
    for (i = 0; i <= 20; i++) {
        int x = x0 + (x1 - x0) * i / 20, y = y0 + (y1 - y0) * i / 20;
        memset(&in, 0, sizeof in);
        in.type = INPUT_MOUSE;
        in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
        in.mi.dx = (LONG)(((x - vx) * 65535.0) / (vw - 1) + 0.5);
        in.mi.dy = (LONG)(((y - vy) * 65535.0) / (vh - 1) + 0.5);
        SendInput(1, &in, sizeof in);
        pump(15);
    }
    (void)nudge;
}

/* hover ht's button; 1: a tooltip showed, 0: none, -1: no such button */
static int hover(HWND w, int ht, const char *name, tipq *q)
{
    POINT p;
    memset(q, 0, sizeof *q);
    if (!find_button(w, ht, &p)) { printf("     (%s: no hit point)\n", name); return -1; }
    SetCursorPos(p.x - 200, p.y + 200);           /* off the window first */
    pump(300);
    SetForegroundWindow(w);
    pump(200);
    g_nbefore = 0;
    EnumWindows(snap, 0);
    glide(p.x - 80, p.y + 60, p.x, p.y);          /* real input, as a hand moves */
    pump(2000);
    q->at = p;
    EnumWindows(find_tip, (LPARAM)q);
    printf("     %s at (%ld,%ld): %s", name, p.x, p.y, q->found ? "tooltip " : "no tooltip\n");
    if (q->found) {
        char t[80] = "";
        RECT r;
        GetWindowTextA(q->found, t, sizeof t);
        GetWindowRect(q->found, &r);
        printf("%s pid %lu%s \"%s\" (%ld,%ld)-(%ld,%ld)\n", q->cls, q->pid,
               q->pid == GetCurrentProcessId() ? " (ours)" : "", t, r.left, r.top, r.right, r.bottom);
    }
    SetCursorPos(p.x - 200, p.y + 200);
    pump(400);
    return q->found != NULL;
}

static HWND make_window(const char *title)
{
    static int reg;
    WNDCLASSA wc;
    HWND w;
    if (!reg) {
        memset(&wc, 0, sizeof wc);
        wc.lpfnWndProc = DefWindowProcA;
        wc.hInstance = GetModuleHandleA(NULL);
        wc.hbrBackground = CreateSolidBrush(RGB(0, 0, 0xA0));
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.lpszClassName = "CapTipBg";
        RegisterClassA(&wc);
        reg = 1;
    }
    w = CreateWindowExA(0, "CapTipBg", title,
                        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX,
                        200, 160, 560, 360, NULL, NULL, GetModuleHandleA(NULL), NULL);
    return w;
}

static void run(int framed)
{
    static const struct { int ht; const char *name; } b[] = {
        { HTCLOSE, "close" }, { HTMAXBUTTON, "maximize" }, { HTMINBUTTON, "minimize" } };
    HWND w = make_window(framed ? "Framed (Windows 95)" : "Control (Windows' own caption)");
    unsigned i;
    int shown = 0, tried = 0;
    tipq q;
    char what[160];
    printf("%s\n", framed ? "framed: w95_frame_hook" : "control: no frame");
    if (framed) w95_frame_hook(w);
    ShowWindow(w, SW_SHOW);
    UpdateWindow(w);
    pump(400);
    for (i = 0; i < sizeof b / sizeof b[0]; i++) {
        int r = hover(w, b[i].ht, b[i].name, &q);
        if (r < 0) continue;
        tried++;
        if (framed) {
            sprintf(what, "framed %s: no tooltip", b[i].name);
            check(r == 0, what);
        } else shown += r;
    }
    if (framed) {                                 /* the buttons still work: real clicks */
        POINT p;
        INPUT in[2];
        memset(in, 0, sizeof in);
        in[0].type = in[1].type = INPUT_MOUSE;
        in[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        in[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
        if (find_button(w, HTMINBUTTON, &p)) {
            SetForegroundWindow(w);
            glide(p.x - 40, p.y + 30, p.x, p.y);
            SendInput(2, in, sizeof in[0]);
            pump(800);
            check(IsIconic(w), "framed minimize: a real click minimizes");
            ShowWindow(w, SW_RESTORE);
            pump(800);
        }
        if (find_button(w, HTCLOSE, &p)) {
            SetForegroundWindow(w);
            glide(p.x - 40, p.y + 30, p.x, p.y);
            SendInput(2, in, sizeof in[0]);
            pump(800);
            check(!IsWindow(w), "framed close: a real click closes");
        }
        SetCursorPos(p.x - 200, p.y + 200);
    }
    if (!framed) {
        if (!tried) { printf("skip: control found no caption buttons\n"); skips++; }
        else if (!shown) { printf("skip: Windows showed no caption tooltip on the control "
                                  "(tooltips off, or not this Windows): the framed result proves nothing\n");
                           skips++; }
        else printf("ok   control: Windows' own tooltip showed %d of %d (the probe sees them)\n", shown, tried);
    }
    if (IsWindow(w)) DestroyWindow(w);
    pump(200);
}

int main(int argc, char **argv)
{
    const char *mode = argc > 1 ? argv[1] : "both";
    POINT save;
    if (!w95_classic_ok()) { printf("skip: High Contrast is on\n"); return 0; }
    GetCursorPos(&save);
    if (lstrcmpiA(mode, "framed")) run(0);
    if (lstrcmpiA(mode, "control")) run(1);
    SetCursorPos(save.x, save.y);
    if (fails) printf("FAILED (%d)\n", fails);
    else printf("PASSED%s\n", skips ? " (with skips)" : "");
    return fails ? 1 : 0;
}
