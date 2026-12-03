/* Harness: the background blinks on Alt+Tab (owner's Sandbox 2026-11-18:
 * "tabbing in and out causes the background to take about a split second
 * before reappearing"; the gap shows the background without its
 * pictures; Alt+Tab back only, not a taskbar click).
 * Alt+Tab asks for the window's live preview (WM_DWMSENDICONICLIVE-
 * PREVIEWBITMAP, 0x326), which src32/tbar.c answers with a "fresh
 * background": PrintWindow on the engine's main window.  On Windows 11
 * PrintWindow repaints the real window on the screen (scratch probe
 * 2026-11-18: its WM_ERASEBKGND and WM_PAINT output both reached the
 * screen), so the engine's background paint -- fill, then every bitmap --
 * shows in passing.
 * This exe plays the engine image (is3x86.dll patches its imports at
 * load): a visible unowned popup of class InstallShield_Win (Rugrats'
 * 3.00.104 background, the window tbar.c takes as main) whose WM_PAINT
 * fills blue, then draws a red picture over its whole client in 18
 * steps (v104 0x406CCC: background colour, then 0x464359(-1, hdc)
 * through the dissolve), with a little work per step as an engine on a
 * slow virtual GPU.  A watcher samples one point of the picture on the
 * screen from before the request to 400 ms after it.
 *  A  a live preview request (0x326, as DWM sends it on Alt+Tab): no
 *     sample may show anything but the whole picture
 *  B  the preview handed to DWM is the whole picture too (red at the
 *     sample point)
 *  C  the window's own repaint (WM_ACTIVATEAPP -> InvalidateRect, fxpace
 *     case G) still lands whole
 *  D  back from minimized (SC_RESTORE; the owner's diagnostic log put every
 *     blink on one): no sample of the window without its whole picture
 *     (HEAD before tbar.c restore_whole: 28-32 black samples a restore)
 *  F  the same restored as Show Desktop / Win+D does it: ShowWindow
 *     SW_RESTORE, no SC_RESTORE (WM_QUERYOPEN, then the restore; owner's
 *     Sandbox 2026-11-19: the blink still came after Win+D; RC10's DLL:
 *     24-25 bad samples a restore, tbar.c open_begin / open_end: 0)
 *  E  the same with a page owned through a hidden window, as the engine's
 *     ISINSTALLSCLASS from about 3.00.10x: background and page only ever
 *     both or neither (restore_whole cloaking only directly owned windows,
 *     the build of the owner's round A: bad in 15 of 15 restores).  Both
 *     points come from one screen capture (two GetPixel calls could
 *     straddle a frame).  PF_TRACE=1 prints timings and writes pf_bad.bmp
 *     (the screen at the first bad sample).
 *  U  an unowned dialog over the disabled background (the "already
 *     installed" box), both minimized and restored one by one as Show
 *     Desktop does, box first and background first (owner's RC23
 *     Sandbox: "the ownerless dialogs do have a brief flicker ... via
 *     Win+D"): box and background only ever both or neither, the box never
 *     under the background.  RC23's DLL: 6 of 6 restores bad (box first:
 *     the background stayed over the box; background first: the box came
 *     ~20 samples late); tbar.c box_proc / rest_boxes: 0 of 18 (3 runs).
 *     PF_NOFADE=1 gives both windows DWMWA_TRANSITIONS_FORCEDISABLED, as
 *     the engine's have.  PF_WIND=1 adds real Win+D presses, which only
 *     work when this harness may take the foreground (not from a session
 *     whose own window keeps it: that window comes back over the points).
 * usage: peekflash <is3x86.dll | none>   (run on the desktop, Windows 7+)
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o peekflash.exe peekflash_test.c -lgdi32 */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static int fails, skips;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

#define W 480
#define H 320
#define RED  RGB(0xFF, 0, 0)
#define BLUE RGB(0, 0, 0x80)

static HWND g_win;
static LARGE_INTEGER g_qf, g_q0;
static double qms(void)
{
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (double)(c.QuadPart - g_q0.QuadPart) * 1000.0 / (double)g_qf.QuadPart;
}
static int g_trace;                          /* PF_TRACE set: timings of case E */
#define TRACE(...) do { if (g_trace) { printf("        %8.1f ", qms()); printf(__VA_ARGS__); \
                                       printf("\n"); } } while (0)
static HDC g_src;
static volatile LONG g_paints;
static volatile LONG g_watch, g_bad, g_n;
static POINT g_pt;

static LRESULT CALLBACK bg_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC d;
        RECT r = { 0, 0, W, H };
        TRACE("bg WM_PAINT begin");
        d = BeginPaint(h, &ps);
        HBRUSH b = CreateSolidBrush(BLUE);
        int i;
        FillRect(d, &r, b);                         /* the background colour */
        DeleteObject(b);
        for (i = 0; i < 18; i++) {                  /* the picture, step by step */
            BitBlt(d, 0, i * H / 18, W, (i + 1) * H / 18 - i * H / 18, g_src, 0, i * H / 18, SRCCOPY);
            GdiFlush();
            Sleep(5);
        }
        EndPaint(h, &ps);
        TRACE("bg WM_PAINT end");
        InterlockedIncrement(&g_paints);
        return 0;
    }
    if (m == WM_SIZE || m == WM_NCPAINT || m == WM_ERASEBKGND || m == WM_WINDOWPOSCHANGED || m == WM_NCACTIVATE)
        TRACE("bg msg %04x w=%lx", m, (unsigned long)w);
    if (m == WM_ACTIVATEAPP) {                       /* v104 0x401C41 */
        TRACE("bg WM_ACTIVATEAPP %d", (int)w);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcA(h, m, w, l);
}

static DWORD WINAPI watcher(LPVOID p)
{
    HDC s = GetDC(NULL);
    (void)p;
    while (g_watch) {
        COLORREF c = GetPixel(s, g_pt.x, g_pt.y);
        InterlockedIncrement(&g_n);
        if (c != RED) InterlockedIncrement(&g_bad);
    }
    ReleaseDC(NULL, s);
    return 0;
}

/* D: from the restore on, every sample is the old screen (the window not
 * back yet), the whole picture, or a partial frame; the Windows 95 restore
 * animation's caption (IS3W95Anim, flying in over the point) is not
 * counted. */
static volatile LONG g_d_partial, g_d_n, g_d_red, g_d_after;
static COLORREF g_d_before;
static COLORREF g_d_seen[16];
static DWORD g_d_seen_t[16];
static int g_d_seen_n;
static DWORD WINAPI d_watcher(LPVOID p)
{
    HDC s = GetDC(NULL);
    (void)p;
    while (g_watch) {
        COLORREF c = GetPixel(s, g_pt.x, g_pt.y);
        HWND fly = FindWindowA("IS3W95Anim", NULL);
        InterlockedIncrement(&g_d_n);
        if (fly && IsWindowVisible(fly)) continue;
        if (c == RED) { g_d_red = 1; continue; }
        if (c == g_d_before && !g_d_red) continue;
        InterlockedIncrement(&g_d_partial);
        if (g_d_seen_n < 16 && (!g_d_seen_n || g_d_seen[g_d_seen_n - 1] != c)) {
            g_d_seen_t[g_d_seen_n] = GetTickCount();
            g_d_seen[g_d_seen_n++] = c;
        }
        if (g_d_red) g_d_after = 1;
    }
    ReleaseDC(NULL, s);
    return 0;
}

/* E: the same with a page on the background, owned through a hidden
 * window (the engine's ISINSTALLSCLASS from about 3.00.10x): two points,
 * one on the background, one on the page; the only frames allowed are
 * "neither back yet" and "both whole". */
#define GREEN RGB(0, 0x80, 0)
static POINT g_pt2;
static COLORREF g_e_before1, g_e_before2;
static volatile LONG g_e_bad, g_e_n, g_e_whole;
static COLORREF g_e_bad1, g_e_bad2;
static DWORD WINAPI e_watcher(LPVOID p)
{
    HDC s = GetDC(NULL), sm = CreateCompatibleDC(s);
    /* both points from one capture of the screen: two GetPixel calls a
     * few ms apart could straddle a frame (one point before the restore,
     * the other after) and count a mixed frame that never was */
    int x0 = g_pt.x < g_pt2.x ? g_pt.x : g_pt2.x, y0 = g_pt.y < g_pt2.y ? g_pt.y : g_pt2.y;
    int x1 = g_pt.x > g_pt2.x ? g_pt.x : g_pt2.x, y1 = g_pt.y > g_pt2.y ? g_pt.y : g_pt2.y;
    HBITMAP sb = CreateCompatibleBitmap(s, x1 - x0 + 1, y1 - y0 + 1), osb = (HBITMAP)SelectObject(sm, sb);
    (void)p;
    while (g_watch) {
        COLORREF a, b;
        HWND fly = FindWindowA("IS3W95Anim", NULL);
        BitBlt(sm, 0, 0, x1 - x0 + 1, y1 - y0 + 1, s, x0, y0, SRCCOPY);
        a = GetPixel(sm, g_pt.x - x0, g_pt.y - y0);
        b = GetPixel(sm, g_pt2.x - x0, g_pt2.y - y0);
        InterlockedIncrement(&g_e_n);
        if (fly && IsWindowVisible(fly)) continue;
        if (a == RED && b == GREEN) { if (!g_e_whole) TRACE("whole"); g_e_whole = 1; continue; }
        if (a == g_e_before1 && b == g_e_before2 && !g_e_whole) continue;
        if (!g_e_bad) {
            g_e_bad1 = a; g_e_bad2 = b;
            if (g_trace) {                          /* what is on the screen, and why */
                HWND cv = FindWindowA("IS3TbRestoreCover", NULL);
                RECT wr;
                TRACE("BAD sample %06lx / %06lx (before %06lx / %06lx) cover=%d iconic=%d vis=%d",
                      (unsigned long)a, (unsigned long)b, (unsigned long)g_e_before1,
                      (unsigned long)g_e_before2, cv && IsWindowVisible(cv), IsIconic(g_win),
                      IsWindowVisible(g_win));
                if (GetWindowRect(g_win, &wr)) {
                    HDC m = CreateCompatibleDC(s);
                    int w = wr.right - wr.left + 80, hh = wr.bottom - wr.top + 80;
                    HBITMAP bm = CreateCompatibleBitmap(s, w, hh), ob = (HBITMAP)SelectObject(m, bm);
                    BITMAPINFOHEADER bi;
                    BITMAPFILEHEADER bf;
                    DWORD *px = (DWORD *)malloc((size_t)w * (size_t)hh * 4);
                    FILE *f = fopen("pf_bad.bmp", "wb");
                    BitBlt(m, 0, 0, w, hh, s, wr.left - 40, wr.top - 40, SRCCOPY);
                    memset(&bi, 0, sizeof bi);
                    bi.biSize = sizeof bi; bi.biWidth = w; bi.biHeight = hh; bi.biPlanes = 1;
                    bi.biBitCount = 32;
                    SelectObject(m, ob);
                    if (px && f && GetDIBits(m, bm, 0, (UINT)hh, px, (BITMAPINFO *)&bi, DIB_RGB_COLORS)) {
                        memset(&bf, 0, sizeof bf);
                        bf.bfType = 0x4D42;
                        bf.bfOffBits = sizeof bf + sizeof bi;
                        bf.bfSize = bf.bfOffBits + (DWORD)w * (DWORD)hh * 4;
                        fwrite(&bf, sizeof bf, 1, f);
                        fwrite(&bi, sizeof bi, 1, f);
                        fwrite(px, 4, (size_t)w * (size_t)hh, f);
                    }
                    if (f) fclose(f);
                    free(px);
                    DeleteObject(bm);
                    DeleteDC(m);
                }
            }
        }
        InterlockedIncrement(&g_e_bad);
    }
    SelectObject(sm, osb);
    DeleteObject(sb);
    DeleteDC(sm);
    ReleaseDC(NULL, s);
    return 0;
}

static LRESULT CALLBACK page_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_PAINT) {                              /* a page that takes a moment */
        PAINTSTRUCT ps;
        HDC d;
        TRACE("page WM_PAINT");
        d = BeginPaint(h, &ps);
        HBRUSH b = CreateSolidBrush(GREEN);
        Sleep(20);
        FillRect(d, &ps.rcPaint, b);
        DeleteObject(b);
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

static void pump(DWORD ms)
{
    DWORD t = GetTickCount();
    MSG msg;
    while (GetTickCount() - t < ms) {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
        Sleep(1);
    }
}

/* Sends m to the window from another thread (as DWM's request arrives:
 * the window's thread handles it) while this thread pumps. */
static volatile LONG g_send_done;
static UINT g_send_m;
static WPARAM g_send_w;
static LPARAM g_send_l;
static DWORD WINAPI sender(LPVOID p)
{
    (void)p;
    if (g_send_m) SendMessageA(g_win, g_send_m, g_send_w, g_send_l);
    else ShowWindow(g_win, SW_RESTORE);         /* case F: no SC_RESTORE */
    g_send_done = 1;
    return 0;
}

static void watch_during(const char *what, UINT m, WPARAM w, LPARAM l, LONG *bad, LONG *n, LONG *paints)
{
    HANDLE wt, st;
    LONG p0 = g_paints;
    g_bad = g_n = 0;
    g_watch = 1;
    wt = CreateThread(NULL, 0, watcher, NULL, 0, NULL);
    pump(100);
    g_send_m = m; g_send_w = w; g_send_l = l; g_send_done = 0;
    st = CreateThread(NULL, 0, sender, NULL, 0, NULL);
    while (!g_send_done) pump(5);
    pump(400);
    g_watch = 0;
    WaitForSingleObject(wt, INFINITE);
    WaitForSingleObject(st, INFINITE);
    CloseHandle(wt);
    CloseHandle(st);
    *bad = g_bad;
    *n = g_n;
    *paints = g_paints - p0;
    printf("     %-28s %ld of %ld samples not the picture, %ld paints\n", what, *bad, *n, *paints);
}

/* U: an unowned dialog over the disabled background (the engine's "already
 * installed" box, Exit Setup; owner's RC23 Sandbox, 2026-11-20: "the
 * ownerless dialogs do have a brief flicker when restoring from the
 * desktop, especially via Win+D").  Both minimized and restored as Show
 * Desktop does (each its own ShowWindow SW_RESTORE, either order) and, with
 * PF_WIND=1, by real Win+D presses.  Two points from one capture, one on the
 * box, one on the background outside it: after the first change only the
 * whole scene (box over background) may show -- never the box covered by
 * the background, never one painted without the other. */
static HWND g_ubox;
static POINT g_pt3;
static COLORREF g_u_before1, g_u_before3;
static volatile LONG g_u_bad, g_u_n, g_u_whole, g_u_covered, g_u_apart;
static COLORREF g_u_bad1, g_u_bad3;
static volatile int g_u_order;                   /* 0 box first, 1 background first, 2 Win+D */

static INT_PTR CALLBACK ubox_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    static HBRUSH g;
    (void)h; (void)w; (void)l;
    if (m == WM_INITDIALOG) return TRUE;
    if (m == WM_CTLCOLORDLG) {                      /* a box that takes a moment */
        if (!g) g = CreateSolidBrush(GREEN);
        Sleep(15);
        return (INT_PTR)g;
    }
    return FALSE;
}

static DWORD WINAPI u_watcher(LPVOID p)
{
    HDC s = GetDC(NULL), sm = CreateCompatibleDC(s);
    int x0 = g_pt.x < g_pt3.x ? g_pt.x : g_pt3.x, y0 = g_pt.y < g_pt3.y ? g_pt.y : g_pt3.y;
    int x1 = g_pt.x > g_pt3.x ? g_pt.x : g_pt3.x, y1 = g_pt.y > g_pt3.y ? g_pt.y : g_pt3.y;
    HBITMAP sb = CreateCompatibleBitmap(s, x1 - x0 + 1, y1 - y0 + 1), osb = (HBITMAP)SelectObject(sm, sb);
    (void)p;
    while (g_watch) {
        COLORREF a, b;
        HWND fly = FindWindowA("IS3W95Anim", NULL);
        BitBlt(sm, 0, 0, x1 - x0 + 1, y1 - y0 + 1, s, x0, y0, SRCCOPY);
        a = GetPixel(sm, g_pt.x - x0, g_pt.y - y0);
        b = GetPixel(sm, g_pt3.x - x0, g_pt3.y - y0);
        InterlockedIncrement(&g_u_n);
        if (fly && IsWindowVisible(fly)) continue;
        if (a == RED && b == GREEN) { g_u_whole = 1; continue; }
        if (a == g_u_before1 && b == g_u_before3 && !g_u_whole) continue;
        if (!g_u_bad) { g_u_bad1 = a; g_u_bad3 = b; }
        if (b == RED) InterlockedIncrement(&g_u_covered);   /* the background over the box */
        else InterlockedIncrement(&g_u_apart);
        InterlockedIncrement(&g_u_bad);
    }
    SelectObject(sm, osb);
    DeleteObject(sb);
    DeleteDC(sm);
    ReleaseDC(NULL, s);
    return 0;
}

static void win_d(void)
{
    INPUT in[4];
    memset(in, 0, sizeof in);
    in[0].type = in[1].type = in[2].type = in[3].type = INPUT_KEYBOARD;
    in[0].ki.wVk = VK_LWIN;
    in[1].ki.wVk = 'D';
    in[2].ki.wVk = 'D'; in[2].ki.dwFlags = KEYEVENTF_KEYUP;
    in[3].ki.wVk = VK_LWIN; in[3].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(4, in, sizeof in[0]);
}

static DWORD WINAPI u_sender(LPVOID p)
{
    (void)p;
    if (g_u_order == 2) win_d();
    else if (g_u_order == 0) { ShowWindow(g_ubox, SW_RESTORE); ShowWindow(g_win, SW_RESTORE); }
    else { ShowWindow(g_win, SW_RESTORE); ShowWindow(g_ubox, SW_RESTORE); }
    g_send_done = 1;
    return 0;
}

static void case_u(int dll)
{
    struct { DLGTEMPLATE t; WORD menu, cls, title; } tpl;
    RECT wr;
    int order, k, nord = getenv("PF_WIND") ? 3 : 2;
    LONG bad = 0, covered = 0, apart = 0;
    int whole = 0, runs = 0;
    (void)dll;
    memset(&tpl, 0, sizeof tpl);
    tpl.t.style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | WS_VISIBLE;
    tpl.t.cx = 120; tpl.t.cy = 60;
    GetWindowRect(g_win, &wr);
    g_ubox = CreateDialogIndirectParamA(GetModuleHandleA(NULL), &tpl.t, NULL, ubox_proc, 0);
    if (!g_ubox) { printf("skip U: no dialog\n"); skips++; return; }
    SetWindowPos(g_ubox, HWND_TOP, wr.left + 60, wr.top + 50, 0, 0, SWP_NOSIZE);
    {   /* as the engine's windows have them (w95box.c w95_no_fade, every
         * top-level window of the engine) */
        typedef HRESULT (WINAPI *sa_t)(HWND, DWORD, LPCVOID, DWORD);
        sa_t sa = (sa_t)(void (*)(void))GetProcAddress(LoadLibraryA("dwmapi.dll"), "DwmSetWindowAttribute");
        BOOL on = TRUE;
        if (sa && getenv("PF_NOFADE")) { sa(g_win, 3, &on, sizeof on); sa(g_ubox, 3, &on, sizeof on); }
    }
    EnableWindow(g_win, FALSE);                       /* as the engine does for its box */
    SetForegroundWindow(g_ubox);
    pump(600);
    {
        RECT br;
        GetWindowRect(g_ubox, &br);
        g_pt3.x = (br.left + br.right) / 2; g_pt3.y = br.bottom - 12;
    }
    for (order = 0; order < nord; order++) {
        static const char *const on[] = { "box first", "background first", "real Win+D" };
        for (k = 0; k < 3; k++) {
            HANDLE wt, st;
            HDC s;
            if (order == 2) { SetForegroundWindow(g_ubox); pump(300); win_d(); pump(1200); }
            else {
                ShowWindow(g_ubox, SW_MINIMIZE);
                ShowWindow(g_win, SW_MINIMIZE);
                pump(600);
            }
            s = GetDC(NULL);
            g_u_before1 = GetPixel(s, g_pt.x, g_pt.y);
            g_u_before3 = GetPixel(s, g_pt3.x, g_pt3.y);
            ReleaseDC(NULL, s);
            if (g_u_before1 == RED || g_u_before3 == GREEN) {
                printf("skip U (%s): a point shows its color while down\n", on[order]);
                skips++;
                ShowWindow(g_win, SW_RESTORE); ShowWindow(g_ubox, SW_RESTORE); pump(600);
                break;
            }
            g_u_bad = g_u_n = g_u_whole = g_u_covered = g_u_apart = 0;
            g_u_order = order;
            g_watch = 2;
            wt = CreateThread(NULL, 0, u_watcher, NULL, 0, NULL);
            g_send_done = 0;
            st = CreateThread(NULL, 0, u_sender, NULL, 0, NULL);
            while (!g_send_done) pump(5);
            pump(order == 2 ? 900 : 500);
            g_watch = 0;
            WaitForSingleObject(wt, INFINITE);
            WaitForSingleObject(st, INFINITE);
            CloseHandle(wt);
            CloseHandle(st);
            printf("     U %-16s %d: %ld of %ld bad (%ld box covered, %ld apart)%s",
                   on[order], k + 1, g_u_bad, g_u_n, g_u_covered, g_u_apart, g_u_whole ? "" : " never whole");
            if (g_u_bad) printf(" first %06lx / %06lx", (unsigned long)g_u_bad1, (unsigned long)g_u_bad3);
            {
                HWND z;
                int boxabove = -1;
                for (z = GetTopWindow(NULL); z; z = GetWindow(z, GW_HWNDNEXT)) {
                    if (z == g_ubox) { boxabove = 1; break; }
                    if (z == g_win) { boxabove = 0; break; }
                }
                {
                    typedef HRESULT (WINAPI *ga_t)(HWND, DWORD, PVOID, DWORD);
                    static ga_t ga;
                    DWORD c1 = 0, c2 = 0;
                    if (!ga) ga = (ga_t)(void (*)(void))GetProcAddress(LoadLibraryA("dwmapi.dll"),
                                                                       "DwmGetWindowAttribute");
                    if (ga) { ga(g_win, 14, &c1, sizeof c1); ga(g_ubox, 14, &c2, sizeof c2); }
                    printf(" cloaked=%lu/%lu", (unsigned long)c1, (unsigned long)c2);
                    {
                        char cn[64] = "";
                        HWND at = WindowFromPoint(g_pt3);
                        GetClassNameA(GetAncestor(at, GA_ROOT), cn, sizeof cn);
                        printf(" at-box=%s", at == g_ubox || GetAncestor(at, GA_ROOT) == g_ubox ? "box" : cn);
                    }
                }
                printf(" fg=%s box-over-bg=%d iconic=%d/%d\n", GetForegroundWindow() == g_ubox ? "box" :
                       GetForegroundWindow() == g_win ? "background" : "other", boxabove,
                       IsIconic(g_win), IsIconic(g_ubox));
            }
            bad += g_u_bad; covered += g_u_covered; apart += g_u_apart;
            runs++;
            if (g_u_whole) whole++;
            if (IsIconic(g_win) || IsIconic(g_ubox)) {
                ShowWindow(g_win, SW_RESTORE); ShowWindow(g_ubox, SW_RESTORE); pump(600);
            }
        }
    }
    check(whole == runs, "U box and background come back");
    check(bad == 0, "U the box never covered or shown apart from the background");
    (void)covered; (void)apart;
    EnableWindow(g_win, TRUE);
    DestroyWindow(g_ubox);
}

int main(int argc, char **argv)
{
    WNDCLASSA wc;
    HDC dc;
    HBITMAP rb;
    int dll;
    LONG bad, n, paints;
    WNDPROC before;
    DWORD t;

    QueryPerformanceFrequency(&g_qf); QueryPerformanceCounter(&g_q0);
    if (argc != 2) { printf("usage: peekflash <is3x86.dll | none>\n"); return 2; }
    dll = lstrcmpiA(argv[1], "none") != 0;
    if (dll && !LoadLibraryA(argv[1])) { printf("load failed %lu\n", GetLastError()); return 2; }

    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = bg_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "InstallShield_Win";
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);       /* no brush, as the engine's class */
    RegisterClassA(&wc);

    dc = GetDC(NULL);
    g_src = CreateCompatibleDC(dc);
    rb = CreateCompatibleBitmap(dc, W, H);
    SelectObject(g_src, rb);
    {
        RECT r = { 0, 0, W, H };
        HBRUSH b = CreateSolidBrush(RED);
        FillRect(g_src, &r, b);
        DeleteObject(b);
    }
    ReleaseDC(NULL, dc);

    g_win = CreateWindowExA(0, "InstallShield_Win", "Setup", WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                            120, 120, W, H, NULL, NULL, wc.hInstance, NULL);
    if (!g_win) { printf("no window\n"); return 2; }
    SetForegroundWindow(g_win);
    before = (WNDPROC)GetWindowLongPtrA(g_win, GWLP_WNDPROC);
    t = GetTickCount();                                /* tbar.c's watcher takes it as main */
    while (GetTickCount() - t < 3000 && (WNDPROC)GetWindowLongPtrA(g_win, GWLP_WNDPROC) == before) pump(20);
    pump(500);
    if (dll && (WNDPROC)GetWindowLongPtrA(g_win, GWLP_WNDPROC) == before)
        printf("note: the window was not subclassed (no taskbar watcher?)\n");
    {
        RECT c;
        GetClientRect(g_win, &c);
        g_pt.x = c.right / 2; g_pt.y = c.bottom * 17 / 18 + 2;   /* in the last step's band */
        ClientToScreen(g_win, &g_pt);
    }
    {
        HDC s = GetDC(NULL);
        COLORREF c = GetPixel(s, g_pt.x, g_pt.y);
        ReleaseDC(NULL, s);
        if (c != RED) { printf("skip: the sample point is covered (%06lx)\n", (unsigned long)c); return 3; }
    }

    watch_during("A live preview request", 0x326, 0, 0, &bad, &n, &paints);
    if (!dll) { printf("     (no DLL: nobody answers the request)\n"); skips++; }
    check(bad == 0, "A no frame without the whole picture during the preview request");

    watch_during("C WM_ACTIVATEAPP repaint", WM_ACTIVATEAPP, 1, 0, &bad, &n, &paints);
    check(paints >= 1, "C the repaint happened");
    check(bad == 0, "C the repaint lands whole");

    /* D: back from minimized (owner's Sandbox log 2026-11-18: every blink
     * was an SC_RESTORE; the window came back before its repaint, ~45 ms)
     * F: the same restored as Show Desktop / Win+D does it, with no
     * SC_RESTORE (ShowWindow SW_RESTORE: WM_QUERYOPEN, then the restore;
     * owner's Sandbox 2026-11-19: the blink still came after Win+D) */
    int dpass;
    for (dpass = 0; dpass < 2; dpass++) {
        const char *cn = dpass ? "F" : "D";
        char msg[128];
        HDC s;
        COLORREF before;
        int k, ok_whole = 1, shown = 0;
        LONG partial = 0, total = 0;
        for (k = 0; k < 3; k++) {
            HANDLE wt, st;
            ShowWindow(g_win, SW_MINIMIZE);
            pump(500);
            s = GetDC(NULL);
            before = GetPixel(s, g_pt.x, g_pt.y);
            ReleaseDC(NULL, s);
            if (before == RED) { printf("skip: the point is red while minimized\n"); skips++; break; }
            g_d_before = before;
            g_d_partial = g_d_n = g_d_red = g_d_after = 0;
            g_watch = 2;
            wt = CreateThread(NULL, 0, d_watcher, NULL, 0, NULL);
            g_send_m = dpass ? 0 : WM_SYSCOMMAND; g_send_w = SC_RESTORE; g_send_l = 0;
            g_send_done = 0;
            st = CreateThread(NULL, 0, sender, NULL, 0, NULL);
            while (!g_send_done) pump(5);
            pump(400);
            g_watch = 0;
            WaitForSingleObject(wt, INFINITE);
            WaitForSingleObject(st, INFINITE);
            CloseHandle(wt);
            CloseHandle(st);
            printf("     %s restore %d: %ld of %ld samples showed the window without its picture%s\n",
                   cn, k + 1, g_d_partial, g_d_n, g_d_after ? " (some after the whole picture)" : "");
            {
                int q;
                for (q = 0; q < g_d_seen_n; q++)
                    printf("       seen %06lx at +%lu ms\n", (unsigned long)g_d_seen[q],
                           (unsigned long)(g_d_seen_t[q] - g_d_seen_t[0]));
                g_d_seen_n = 0;
            }
            partial += g_d_partial;
            total += g_d_n;
            if (g_d_red) shown++;
            if (g_d_after) ok_whole = 0;
        }
        (void)total;
        sprintf(msg, "%s the window comes back with its picture", cn);
        check(shown == 3, msg);
        sprintf(msg, "%s no frame of the restored window without its whole picture", cn);
        check(partial == 0 && ok_whole, msg);
    }

    /* E: background + page owned through a hidden window */
    {
        WNDCLASSA pc;
        HWND hidden, page;
        RECT wr;
        int k, whole = 0;
        LONG bad = 0;
        memset(&pc, 0, sizeof pc);
        pc.lpfnWndProc = page_proc;
        pc.hInstance = GetModuleHandleA(NULL);
        pc.lpszClassName = "IS3PfPage";
        RegisterClassA(&pc);
        pc.lpfnWndProc = DefWindowProcA;
        pc.lpszClassName = "ISINSTALLSCLASS";
        RegisterClassA(&pc);
        hidden = CreateWindowExA(0, "ISINSTALLSCLASS", "", WS_POPUP, 0, 0, 10, 10, g_win, NULL,
                                 pc.hInstance, NULL);
        GetWindowRect(g_win, &wr);
        page = CreateWindowExA(0, "IS3PfPage", "", WS_POPUP | WS_VISIBLE,
                               wr.left + 40, wr.top + 60, 160, 100, hidden, NULL, pc.hInstance, NULL);
        pump(400);
        g_pt2.x = wr.left + 120; g_pt2.y = wr.top + 110;
        for (k = 0; k < 3; k++) {
            HANDLE wt, st;
            HDC s;
            ShowWindow(g_win, SW_MINIMIZE);
            pump(500);
            s = GetDC(NULL);
            g_e_before1 = GetPixel(s, g_pt.x, g_pt.y);
            g_e_before2 = GetPixel(s, g_pt2.x, g_pt2.y);
            ReleaseDC(NULL, s);
            if (g_e_before1 == RED || g_e_before2 == GREEN) {
                printf("skip E: a point shows its color while minimized\n");
                skips++;
                break;
            }
            g_e_bad = g_e_n = g_e_whole = 0;
            g_trace = getenv("PF_TRACE") != NULL;
            TRACE("restore %d", k + 1);
            g_watch = 2;
            wt = CreateThread(NULL, 0, e_watcher, NULL, 0, NULL);
            g_send_m = WM_SYSCOMMAND; g_send_w = SC_RESTORE; g_send_l = 0; g_send_done = 0;
            st = CreateThread(NULL, 0, sender, NULL, 0, NULL);
            while (!g_send_done) pump(5);
            pump(400);
            g_watch = 0;
            WaitForSingleObject(wt, INFINITE);
            WaitForSingleObject(st, INFINITE);
            CloseHandle(wt);
            CloseHandle(st);
            printf("     E restore %d: %ld of %ld samples showed background and page apart",
                   k + 1, g_e_bad, g_e_n);
            if (g_e_bad) printf(" (first: %06lx / %06lx)", (unsigned long)g_e_bad1, (unsigned long)g_e_bad2);
            printf("\n");
            bad += g_e_bad;
            if (g_e_whole) whole++;
        }
        check(whole == 3, "E background and page come back");
        check(bad == 0, "E never one without the other, never half painted");
        DestroyWindow(page);
        DestroyWindow(hidden);
    }

    case_u(dll);

    DestroyWindow(g_win);
    printf("%s: %d failure(s)%s\n", fails ? "FAILED" : "PASSED", fails, skips ? " (some skipped)" : "");
    return fails ? 1 : 0;
}
