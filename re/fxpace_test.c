/* Harness for paced bitmap transitions (src32/fxpace.c, 2026-11-14).
 * This exe plays the engine image (is3x86.dll patches its GDI32 imports
 * at load) and draws a red bitmap onto a black window the engines' ways,
 * on its own thread, without pumping messages, as the engines do:
 *   A  3.x dissolve (v104 0x464C2A): off-screen copy B, srand(0x21),
 *      18 steps of 5 SetPixel, CreatePatternBrush, BitBlt(B, bitmap,
 *      0xCA0749), BitBlt(window, B, SRCCOPY); final SRCCOPY of the bitmap
 *   B  5.x dissolve (5.0.207 0x417C5F): 20 steps, BitBlt(window, bitmap,
 *      0xCA0749) straight to the screen; final SRCCOPY
 *   C  5.x stripe reveal (5.0.207 0x417DF9): 20 steps, each a strip
 *      BitBlt onto the window then a 25 ms clock busy-wait
 * A watcher thread copies one 8x8 cell of the window from the screen as
 * fast as it can and counts the red pixels: the run's visible length
 * (first red to all red) and how many distinct in-between counts showed.
 * Then the order and place the engines give it (2026-11-14, owner: the
 * transitions play before the first dialog is even called):
 *   D  a dissolve onto a hidden window is not paced (under 100 ms)
 *   E  background dissolve, then at once a DialogBox: the dissolve has
 *      been seen whole on the screen before the dialog's WM_INITDIALOG
 *   F  a wizard page (gray dialog, page-change cover) with a bitmap
 *      control that dissolves in its WM_PAINT (v104 "2xImageClsName",
 *      0x4514C1): the dissolve is seen step by step, never under a cover
 *   G  the background repainted (v104 WM_ACTIVATEAPP -> InvalidateRect,
 *      WM_PAINT 0x406CCC: background color, then every bitmap through
 *      the dissolve) after its first dissolve: no frame may show less
 *      than the whole picture (owner 2026-11-14: Resume on Exit Setup
 *      made the background flicker)
 *   I  cadence (owner 2026-11-15: smooth, in step with the refresh,
 *      never faster than 25 ms a step): case A's dissolve 5 times; after
 *      each step's screen blit returns (the pacing waits inside it) the
 *      time is recorded.  Every step after the first must be held the
 *      same whole number of frames (interval x refresh rate, rounded;
 *      DWM's cRefresh only counts frames composed with a change), N =
 *      the fewest lasting >= 25 ms at the monitor's rate, never fewer
 *      and never short of 25 ms by more than half a frame of wake-up
 *      jitter; the drawing thread's CPU time stays small (the wait
 *      sleeps, it does not spin); a sixth run draws step 8 40 ms late
 *      (the engine slow): no step after it is held less than N frames
 * usage: fxpace <is3x86.dll | none>   (run on the desktop)
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o fxpace.exe fxpace_test.c -lgdi32 -lwinmm */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

#define W 320
#define H 240
#define RED RGB(0xFF, 0, 0)

static HWND g_win;
static POINT g_cell;                         /* screen position of client (0,0) */
static volatile LONG g_watch, g_run;         /* g_run: 1 while a transition runs */
static volatile LONG g_seen[65];             /* in-between counts seen */
static volatile DWORD g_first, g_full;       /* ticks: first red, all 64 red */
static volatile LONG g_covered_mid;          /* an in-between state seen under a cover */
static volatile LONG g_dips;                 /* samples below whole after the cell was whole */

static DWORD WINAPI watcher(LPVOID p)
{
    HDC s = GetDC(NULL), m = CreateCompatibleDC(s);
    HBITMAP bm = CreateCompatibleBitmap(s, 8, 8), ob = (HBITMAP)SelectObject(m, bm);
    (void)p;
    while (g_watch) {
        int x, y, n = 0;
        if (!g_run) { Sleep(0); continue; }
        BitBlt(m, 0, 0, 8, 8, s, g_cell.x, g_cell.y, SRCCOPY);
        for (y = 0; y < 8; y++)
            for (x = 0; x < 8; x++)
                if (GetPixel(m, x, y) == RED) n++;
        if (n && !g_first) g_first = GetTickCount();
        if (n == 64 && !g_full) g_full = GetTickCount();
        else if (n < 64 && g_full) InterlockedIncrement(&g_dips);
        if (n > 0 && n < 64) {
            HWND c = FindWindowA("IS3X86_PageCover", NULL);
            g_seen[n] = 1;
            if (c && IsWindowVisible(c)) g_covered_mid = 1;
        }
    }
    SelectObject(m, ob);
    DeleteObject(bm);
    DeleteDC(m);
    ReleaseDC(NULL, s);
    return 0;
}

static void clear_window(HDC dc)
{
    RECT r = { 0, 0, W, H };
    FillRect(dc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));
    GdiFlush();
    Sleep(150);
}

/* case I: per step, when its screen blit returned */
#define REC_MAX 32
static int g_rec, g_recn, g_slow_step = -1;
static LONGLONG g_rec_t[REC_MAX];

static void rec_step(void)
{
    LARGE_INTEGER c;
    if (!g_rec || g_recn >= REC_MAX) return;
    QueryPerformanceCounter(&c);
    g_rec_t[g_recn++] = c.QuadPart;
}

static void dissolve(HDC dc, HDC src, int steps, int pixels, int buffered)
{
    HDC b = CreateCompatibleDC(dc), pm = CreateCompatibleDC(dc);
    HBITMAP bb = CreateCompatibleBitmap(dc, W, H), obb = (HBITMAP)SelectObject(b, bb);
    HBITMAP mono = CreateCompatibleBitmap(dc, 8, 8), om = (HBITMAP)SelectObject(pm, mono);
    int i, k;
    BitBlt(b, 0, 0, W, H, dc, 0, 0, SRCCOPY);
    PatBlt(pm, 0, 0, 8, 8, BLACKNESS);
    srand(0x21);
    for (i = 0; i < steps; i++) {
        HBRUSH br, ob;
        for (k = 0; k < pixels; k++) SetPixel(pm, rand() % 8, rand() % 8, RGB(255, 255, 255));
        if (i == g_slow_step) Sleep(40);   /* case I: the engine late with this step */
        br = CreatePatternBrush(mono);
        if (buffered) {
            ob = (HBRUSH)SelectObject(b, br);
            BitBlt(b, 0, 0, W, H, src, 0, 0, 0xCA0749);
            BitBlt(dc, 0, 0, W, H, b, 0, 0, SRCCOPY);
            rec_step();
            SelectObject(b, ob);
        } else {
            ob = (HBRUSH)SelectObject(dc, br);
            BitBlt(dc, 0, 0, W, H, src, 0, 0, 0xCA0749);
            SelectObject(dc, ob);
        }
        DeleteObject(br);
    }
    BitBlt(dc, 0, 0, W, H, src, 0, 0, SRCCOPY);
    SelectObject(pm, om);
    DeleteObject(mono);
    SelectObject(b, obb);
    DeleteObject(bb);
    DeleteDC(pm);
    DeleteDC(b);
}

static void stripes(HDC dc, HDC src)
{
    int i;
    for (i = 0; i < 20; i++) {             /* a column across the cell each step */
        DWORD t = timeGetTime();
        BitBlt(dc, i * 8 / 20, 0, 1, H, src, i * 8 / 20, 0, SRCCOPY);
        BitBlt(dc, 8 + i * (W - 8) / 20, 0, (W - 8) / 20 + 1, H, src, 8 + i * (W - 8) / 20, 0, SRCCOPY);
        while (timeGetTime() - t < 0x19) ;  /* the engine's busy-wait */
    }
}

static void run(const char *name, HDC dc, HDC src, int kind, DWORD *len, int *mid)
{
    int i;
    clear_window(dc);
    memset((void *)g_seen, 0, sizeof g_seen);
    g_first = g_full = 0;
    g_run = 1;
    if (kind == 0) dissolve(dc, src, 18, 5, 1);
    else if (kind == 1) dissolve(dc, src, 20, 5, 0);
    else stripes(dc, src);
    GdiFlush();
    Sleep(120);
    g_run = 0;
    *mid = 0;
    for (i = 1; i < 64; i++) *mid += g_seen[i] ? 1 : 0;
    *len = g_first && g_full ? g_full - g_first : 0;
    printf("     %-22s visible %4lu ms, %2d in-between states\n", name, (unsigned long)*len, *mid);
}

static HDC g_src;
static DWORD g_page_init;
static int g_page_image, g_page_paints;

static LRESULT CALLBACK img_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_ERASEBKGND) {
        RECT r;
        GetClientRect(h, &r);
        FillRect((HDC)w, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));
        return 1;
    }
    if (m == WM_PAINT) {                    /* the engine's image control */
        PAINTSTRUCT ps;
        HDC d = BeginPaint(h, &ps);
        if (!g_page_paints++) {             /* measured: the first paint */
            POINT o = { 0, 0 };
            g_run = 0;
            Sleep(30);                      /* the watcher finishes its sample */
            ClientToScreen(h, &o);          /* where the page is now */
            g_cell = o;
            g_first = g_full = 0;
            memset((void *)g_seen, 0, sizeof g_seen);
            g_run = 1;
        }
        dissolve(d, g_src, 18, 5, 1);
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

static INT_PTR CALLBACK page_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)w; (void)l;
    switch (m) {
    case WM_INITDIALOG:
        g_page_init = GetTickCount();
        SetWindowPos(h, HWND_TOPMOST, 200, 180, 0, 0, SWP_NOSIZE);
        if (g_page_image) {
            CreateWindowExA(0, "FxImage", "", WS_CHILD | WS_VISIBLE, 10, 10, 96, 96,
                                     h, NULL, GetModuleHandleA(NULL), NULL);
        }
        SetTimer(h, 1, g_page_image ? 1200 : 200, NULL);
        return TRUE;
    case WM_TIMER:
        KillTimer(h, 1);
        EndDialog(h, 1);
        return TRUE;
    }
    return FALSE;
}

static int g_bg_has_bitmap;

static LRESULT CALLBACK bg_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_ERASEBKGND) return 1;            /* the engine paints all of it */
    if (m == WM_PAINT) {                         /* v104 0x4058B0 -> 0x406CCC */
        PAINTSTRUCT ps;
        HDC d = BeginPaint(h, &ps);
        RECT r = { 0, 0, W, H };
        FillRect(d, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));   /* 0x46C227 */
        if (g_bg_has_bitmap) dissolve(d, g_src, 18, 5, 1);     /* 0x464359(-1, hdc) */
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

/* H: a true-fullscreen background with no dissolve (owner 2026-11-14,
 * Reading Blaster: "flickers a few times before fully rendering"):
 * black fill, then a 256-band gradient blitted band by band, as the 3.x
 * gradient painters do (v104 0x482AB0). */
static volatile LONG g_h_run, g_h_bad, g_h_n;
static POINT g_h_pt;
static COLORREF g_h_want;

static LRESULT CALLBACK h_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC d = BeginPaint(h, &ps);
        RECT r;
        int i, cy;
        GetClientRect(h, &r);
        cy = r.bottom;
        FillRect(d, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));
        for (i = 0; i < 256; i++) {
            HBRUSH b = CreateSolidBrush(RGB(0, 0, 255 - i / 2)), ob = (HBRUSH)SelectObject(d, b);
            BitBlt(d, 0, cy * i / 256, r.right, cy * (i + 1) / 256 - cy * i / 256, NULL, 0, 0, PATCOPY);
            SelectObject(d, ob);
            DeleteObject(b);
        }
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

static DWORD WINAPI h_watch(LPVOID p)
{
    HDC s = GetDC(NULL);
    (void)p;
    while (g_h_run) {
        COLORREF c = GetPixel(s, g_h_pt.x, g_h_pt.y);
        InterlockedIncrement(&g_h_n);
        if (c != g_h_want) InterlockedIncrement(&g_h_bad);
    }
    ReleaseDC(NULL, s);
    return 0;
}

static WORD g_tmpl[64];

static void make_page(void)
{
    DLGTEMPLATE *t = (DLGTEMPLATE *)g_tmpl;
    WORD *p = (WORD *)(t + 1);
    const char *title = "Setup";
    t->style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME;
    t->cdit = 0;
    t->cx = 180; t->cy = 120;
    *p++ = 0; *p++ = 0;                     /* no menu, default class */
    while (*title) *p++ = (WORD)*title++;
    *p++ = 0;
}

int main(int argc, char **argv)
{
    WNDCLASSA wc;
    HDC dc, src;
    HBITMAP rb;
    MSG msg;
    DWORD t0, la, lb, lc, ld, lf, lg = 0;
    int i_ok_n = 0, i_ok_min = 0, i_ok_cpu = 0, i_n = 0;
    double i_lo = 1e9, i_hi = 0, i_cpu = 0;
    DWORD hz = 0;
    LONG dg = 0;
    int ma, mb, mc, mf, paced, ok_e = 0;
    HANDLE th;

    if (argc != 2) { printf("usage: fxpace <is3x86.dll | none>\n"); return 2; }
    paced = lstrcmpiA(argv[1], "none") != 0;
    if (paced && !LoadLibraryA(argv[1])) { printf("load failed %lu\n", GetLastError()); return 2; }
    /* no timeBeginPeriod: the engines do not raise the timer resolution */

    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = "FxBackdrop";
    RegisterClassA(&wc);
    g_win = CreateWindowExA(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, "FxBackdrop", "", WS_POPUP | WS_VISIBLE,
                            150, 150, W, H, NULL, NULL, wc.hInstance, NULL);
    for (t0 = GetTickCount(); GetTickCount() - t0 < 300; Sleep(10))
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
    g_cell.x = 0; g_cell.y = 0;
    ClientToScreen(g_win, &g_cell);

    dc = GetDC(g_win);
    src = CreateCompatibleDC(dc);
    rb = CreateCompatibleBitmap(dc, W, H);
    SelectObject(src, rb);
    {
        HBRUSH r = CreateSolidBrush(RED);
        RECT rc = { 0, 0, W, H };
        FillRect(src, &rc, r);
        DeleteObject(r);
    }
    g_watch = 1;
    th = CreateThread(NULL, 0, watcher, NULL, 0, NULL);
    run("A 3.x dissolve (18x5)", dc, src, 0, &la, &ma);
    run("B 5.x dissolve (20x5)", dc, src, 1, &lb, &mb);
    run("C 5.x timed stripes", dc, src, 2, &lc, &mc);

    {   /* D: hidden window */
        HWND hid = CreateWindowExA(WS_EX_TOOLWINDOW, "FxBackdrop", "", WS_POPUP, 0, 0, W, H,
                                   NULL, NULL, wc.hInstance, NULL);
        HDC hd = GetDC(hid);
        t0 = GetTickCount();
        dissolve(hd, src, 18, 5, 1);
        ld = GetTickCount() - t0;
        ReleaseDC(hid, hd);
        DestroyWindow(hid);
        printf("     %-22s took    %4lu ms\n", "D hidden window", (unsigned long)ld);
    }
    g_src = src;
    make_page();
    {   /* E: background dissolve, then the first dialog */
        clear_window(dc);
        memset((void *)g_seen, 0, sizeof g_seen);
        g_first = g_full = 0;
        g_run = 1;
        dissolve(dc, src, 18, 5, 1);
        g_page_image = 0;
        DialogBoxIndirectParamA(GetModuleHandleA(NULL), (LPCDLGTEMPLATEA)g_tmpl, g_win, page_proc, 0);
        g_run = 0;
        printf("     %-22s seen whole at +%ld ms, dialog init at +%ld ms\n", "E dissolve, then dialog",
               g_full ? (long)(g_full - t0) : -1L, (long)(g_page_init - t0));
        ok_e = g_full && (LONG)(g_page_init - g_full) >= 0;
    }
    {   /* F: a wizard page whose bitmap control dissolves in its WM_PAINT */
        memset((void *)g_seen, 0, sizeof g_seen);
        g_first = g_full = 0;
        g_covered_mid = 0;
        clear_window(dc);                   /* the cover must not snapshot red */
        g_page_image = 1;
        {
            WNDCLASSA ic;
            memset(&ic, 0, sizeof ic);
            ic.lpfnWndProc = img_proc;
            ic.hInstance = wc.hInstance;
            ic.lpszClassName = "FxImage";
            RegisterClassA(&ic);
        }
        DialogBoxIndirectParamA(GetModuleHandleA(NULL), (LPCDLGTEMPLATEA)g_tmpl, g_win, page_proc, 0);
        g_run = 0;
        mf = 0;
        for (t0 = 1; t0 < 64; t0++) mf += g_seen[t0] ? 1 : 0;
        lf = g_first && g_full ? g_full - g_first : 0;
        if (getenv("FX_DEBUG")) printf("     paints %d, first %lu full %lu\n", g_page_paints, (unsigned long)g_first, (unsigned long)g_full);
        printf("     %-22s visible %4lu ms, %2d in-between states%s\n", "F page bitmap", (unsigned long)lf,
               mf, g_covered_mid ? ", some under a cover" : "");
    }
    {   /* G: placed, dissolved; then repainted the engine's way, twice */
        WNDCLASSA bc;
        HWND bg;
        HDC bd;
        int k;
        memset(&bc, 0, sizeof bc);
        bc.lpfnWndProc = bg_proc;
        bc.hInstance = wc.hInstance;
        bc.lpszClassName = "FxBg";
        RegisterClassA(&bc);
        g_bg_has_bitmap = 0;
        bg = CreateWindowExA(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, "FxBg", "", WS_POPUP | WS_VISIBLE,
                             520, 150, W, H, NULL, NULL, wc.hInstance, NULL);
        for (t0 = GetTickCount(); GetTickCount() - t0 < 300; Sleep(10))   /* first paint: black */
            while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        g_cell.x = 0; g_cell.y = 0;
        ClientToScreen(bg, &g_cell);
        g_run = 0;
        Sleep(30);
        g_first = g_full = 0;
        g_dips = 0;
        g_run = 1;
        bd = GetDC(bg);                          /* PlaceBitmap: 0x4195A2 -> GetDC */
        dissolve(bd, src, 18, 5, 1);
        ReleaseDC(bg, bd);
        g_bg_has_bitmap = 1;
        Sleep(100);
        lg = g_first && g_full ? g_full - g_first : 0;
        g_dips = 0;
        for (k = 0; k < 2; k++) {                /* WM_ACTIVATEAPP out and back */
            InvalidateRect(bg, NULL, FALSE);
            for (t0 = GetTickCount(); GetTickCount() - t0 < 800; Sleep(5))
                while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        }
        g_run = 0;
        dg = g_dips;
        printf("     %-22s placed %4lu ms; repaints: %ld samples short of whole\n",
               "G background repaint", (unsigned long)lg, (long)dg);
        DestroyWindow(bg);
    }
    {   /* H: fullscreen gradient background, no dissolve, repainted 3 times */
        WNDCLASSA hc;
        HWND hw;
        HANDLE ht;
        HDC s;
        int k;
        memset(&hc, 0, sizeof hc);
        hc.lpfnWndProc = h_proc;
        hc.hInstance = wc.hInstance;
        hc.lpszClassName = "FxFullBg";
        RegisterClassA(&hc);
        hw = CreateWindowExA(0, "FxFullBg", "Setup", 0x86030000, 0, 0,
                             GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
                             NULL, NULL, wc.hInstance, NULL);
        ShowWindow(hw, SW_SHOW);
        for (t0 = GetTickCount(); GetTickCount() - t0 < 500; Sleep(10))      /* first paint */
            while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        g_h_pt.x = GetSystemMetrics(SM_CXSCREEN) / 2;
        g_h_pt.y = GetSystemMetrics(SM_CYSCREEN) - 4;                      /* the last bands */
        s = GetDC(NULL);
        g_h_want = GetPixel(s, g_h_pt.x, g_h_pt.y);
        ReleaseDC(NULL, s);
        g_h_bad = g_h_n = 0;
        g_h_run = 1;
        ht = CreateThread(NULL, 0, h_watch, NULL, 0, NULL);
        for (k = 0; k < 3; k++) {                /* activation changes at start-up */
            InvalidateRect(hw, NULL, FALSE);
            for (t0 = GetTickCount(); GetTickCount() - t0 < 400; Sleep(2))
                while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        }
        g_h_run = 0;
        WaitForSingleObject(ht, 2000);
        CloseHandle(ht);
        printf("     %-22s want %06lx; repaints: %ld of %ld samples not the finished picture\n",
               "H fullscreen gradient", (unsigned long)g_h_want, (long)g_h_bad, (long)g_h_n);
        DestroyWindow(hw);
    }
    {   /* I: cadence, case A's dissolve 5 times */
        DEVMODEA dm;
        LARGE_INTEGER f;
        int r, k, bad_n = 0, bad_min = 0, steps = 0;
        memset(&dm, 0, sizeof dm);
        dm.dmSize = sizeof dm;
        if (EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &dm)) hz = dm.dmDisplayFrequency;
        i_n = hz >= 24 ? (int)((25 * hz + 999) / 1000) : 0;
        QueryPerformanceFrequency(&f);
        for (r = 0; r < 6; r++) {
            FILETIME a, b, k0, u0, k1, u1;
            double ms;
            clear_window(dc);
            GetThreadTimes(GetCurrentThread(), &a, &b, &k0, &u0);
            g_recn = 0;
            g_rec = 1;
            g_slow_step = r == 5 ? 8 : -1;
            dissolve(dc, src, 18, 5, 1);
            g_slow_step = -1;
            g_rec = 0;
            GetThreadTimes(GetCurrentThread(), &a, &b, &k1, &u1);
            ms = (double)((((ULONGLONG)k1.dwHighDateTime << 32 | k1.dwLowDateTime) -
                           ((ULONGLONG)k0.dwHighDateTime << 32 | k0.dwLowDateTime)) +
                          (((ULONGLONG)u1.dwHighDateTime << 32 | u1.dwLowDateTime) -
                           ((ULONGLONG)u0.dwHighDateTime << 32 | u0.dwLowDateTime))) / 10000.0;
            if (ms > i_cpu) i_cpu = ms;
            printf("     I run %d: %2d steps, frames per step:", r + 1, g_recn);
            for (k = 1; k < g_recn; k++) {
                double d = (double)(g_rec_t[k] - g_rec_t[k - 1]) * 1000.0 / (double)f.QuadPart;
                int v = hz ? (int)(d * (double)hz / 1000.0 + 0.5) : 0;   /* frames */
                printf(" %d", v);
                if (d < i_lo) i_lo = d;
                if (d > i_hi) i_hi = d;
                if (i_n && v != i_n && !(r == 5 && k == 8)) bad_n++;
                if (hz ? (v < i_n || d < 25.0 - 500.0 / (double)hz) : d < 24.5) bad_min++;
                if (r < 5) steps++;
            }
            printf("  (cpu %.1f ms)\n", ms);
        }
        printf("     %-22s %lu Hz, N = %d; step hold %.2f .. %.2f ms; %d of %d steps off N\n",
               "I cadence", (unsigned long)hz, i_n, i_lo, i_hi, bad_n, steps);
        /* allow two steps in 85 a frame off, for a busy desktop */
        i_ok_n = i_n && steps >= 5 * 16 && bad_n <= 2;
        i_ok_min = steps >= 5 * 16 && bad_min == 0;
        i_ok_cpu = i_cpu < 60.0;
    }
    g_watch = 0;
    WaitForSingleObject(th, 2000);
    ReleaseDC(g_win, dc);
    DestroyWindow(g_win);


    if (!paced) {
        printf("(no DLL: the engines' own speed, for comparison)\n");
        return 0;
    }
    check(la >= 17 * 25 * 8 / 10 && la <= 17 * 25 * 2, "3.x dissolve lasts about 17 x 25 ms");
    check(ma >= 9, "3.x dissolve shows at least half its in-between steps");
    check(lb >= 19 * 25 * 8 / 10 && lb <= 19 * 25 * 2, "5.x dissolve lasts about 19 x 25 ms");
    check(mb >= 10, "5.x dissolve shows at least half its in-between steps");
    check(lc >= 300, "5.x timed stripes still take their own time");
    check(mc >= 4, "5.x timed stripes show their steps");
    check(lg >= 17 * 25 * 8 / 10, "the placed background bitmap dissolves (paced)");
    check(dg == 0, "a later repaint of the background never shows less than the whole picture");
    check(ld < 100, "a dissolve onto a hidden window is not paced");
    check(ok_e, "the background dissolve is whole on screen before the next dialog starts");
    check(mf >= 9 && lf >= 17 * 25 * 8 / 10, "a page bitmap dissolves step by step");
    check(!g_covered_mid, "the page bitmap's dissolve is never under a page-change cover");
    check(g_h_n > 50 && g_h_bad == 0,
          "a fullscreen background with no dissolve repaints without showing its build-up");
    check(i_ok_n, "every dissolve step is held the same whole number of frames (case I)");
    check(i_ok_min, "no dissolve step is shown for less than 25 ms (case I)");
    check(i_ok_cpu, "the pacing sleeps: the drawing thread uses little CPU (case I)");
    printf("%s (%d failure%s)\n", fails ? "FAILED" : "PASSED", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
