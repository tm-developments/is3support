/* Harness for seamless page changes (x86redir.c "seamless page changes",
 * 2026-11-14).  This exe plays the engine image (is3x86.dll patches its
 * IAT at load: DialogBoxIndirectParamA, EndDialog, ...) and runs wizard
 * pages the engine's way -- modal dialogs, EndDialog, a script step with
 * no message pumping, the next DialogBox -- over a blue backdrop like the
 * setup's background, with one floating prompt (red, so it can be told
 * apart) over a page.  A thread reads screen pixels as fast as it can:
 *   P1  the page face (gray) where no control or prompt is
 *   P2  the Next button's white top-left edge
 *   P3  inside the prompt (red), page face beneath
 * Counted: P1 samples showing the backdrop between the first page and the
 * last one's end (the gap), samples where P1 is the page face but P2 is
 * not yet the button (controls popping in), and P3 still red 60 ms after
 * the prompt closed (a lingering cover).  The prompt shows itself at the
 * end of its WM_INITDIALOG, as the engine's Exit Setup does (3.00.117
 * 0x4644EC ShowWindow SW_SHOW): 100 ms later P3 must be its red with no
 * cover over it (a cover taken then froze a half-faded prompt, owner
 * 2026-11-14).  Then Finish: the background is hidden with nothing pumped
 * (the engine's end of setup); the last page's cover must go at once and
 * the background must vanish without a fade.  At the end no cover window may be left.  Prints the counts; with composition off it prints "skip".
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o pages.exe pages_test.c -lgdi32
 * usage: pages <is3x86.dll> [pages]   (run on the desktop; default 6 pages) */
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

#define BLUE RGB(0, 0, 0xA0)
#define FACE RGB(0xC0, 0xC0, 0xC0)
#define RED  RGB(0xFF, 0, 0)

static WORD g_page[512], g_prompt[256];
static int  g_pages = 6, g_index, g_prompted;
static POINT g_p1, g_p2, g_p3, g_p4;      /* P4: backdrop only, away from every page */
static volatile LONG g_watch, g_live, g_prompt_gone, g_resume_live;
static volatile LONG g_gap, g_pop, g_linger, g_samples, g_flick;
static volatile DWORD g_prompt_closed_at;
static int g_prompt_seen = -1;            /* -1 not checked, 0 covered / faded, 1 whole */
static HBRUSH g_red;

static WORD *put_str(WORD *p, const char *s) { while (*s) *p++ = (WORD)*s++; *p++ = 0; return p; }

static WORD *item(WORD *p, DWORD style, short x, short y, short cx, short cy, WORD id,
                  WORD atom, const char *text)
{
    DLGITEMTEMPLATE *it;
    p = (WORD *)(((ULONG_PTR)p + 3) & ~(ULONG_PTR)3);
    it = (DLGITEMTEMPLATE *)p;
    it->style = WS_CHILD | WS_VISIBLE | style;
    it->x = x; it->y = y; it->cx = cx; it->cy = cy; it->id = id;
    p = (WORD *)(it + 1);
    *p++ = 0xFFFF; *p++ = atom;
    p = put_str(p, text);
    *p++ = 0;
    return p;
}

static void make(WORD *buf, const char *title, short cx, short cy, int nbtn)
{
    DLGTEMPLATE *t = (DLGTEMPLATE *)buf;
    WORD *p;
    t->style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_SETFONT;
    t->cdit = (WORD)(nbtn ? 4 : 1);
    t->x = 0; t->y = 0; t->cx = cx; t->cy = cy;
    p = (WORD *)(t + 1);
    *p++ = 0; *p++ = 0;
    p = put_str(p, title);
    *p++ = 8;
    p = put_str(p, "MS Sans Serif");
    if (nbtn) {
        p = item(p, SS_LEFT, 120, 10, 120, 40, 1400, 0x0082, "Welcome to the setup program.");
        p = item(p, BS_PUSHBUTTON, 80, cy - 22, 50, 14, 12, 0x0080, "< Back");
        p = item(p, BS_DEFPUSHBUTTON, 132, cy - 22, 50, 14, 1, 0x0080, "Next >");
        p = item(p, BS_PUSHBUTTON, 192, cy - 22, 50, 14, 2, 0x0080, "Cancel");
    } else {
        p = item(p, BS_DEFPUSHBUTTON, 50, 40, 50, 14, 1, 0x0080, "Resume");
    }
}

static INT_PTR CALLBACK prompt_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)w; (void)l;
    switch (m) {
    case WM_INITDIALOG:
        SetWindowPos(h, NULL, 470, 240, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
        SetTimer(h, 1, 300, NULL);
        SetTimer(h, 2, 100, NULL);
        ShowWindow(h, SW_SHOW);           /* the engine's Exit Setup shows itself here */
        return TRUE;
    case WM_CTLCOLORDLG:
        return (INT_PTR)g_red;            /* colors itself: told apart from the page */
    case WM_TIMER:
        if (w == 2) {
            HDC s = GetDC(NULL);
            HWND c = FindWindowA("IS3X86_PageCover", NULL);
            COLORREF px = GetPixel(s, g_p3.x, g_p3.y);
            ReleaseDC(NULL, s);
            KillTimer(h, 2);
            g_prompt_seen = px == RED && !(c && IsWindowVisible(c));
            if (!g_prompt_seen)
                printf("     prompt at 100 ms: P3 %06lx, cover %s\n", (unsigned long)px,
                       c && IsWindowVisible(c) ? "shown" : "none");
            return TRUE;
        }
        KillTimer(h, 1);
        g_prompt_closed_at = GetTickCount();
        EndDialog(h, 1);
        return TRUE;
    }
    return FALSE;
}

static INT_PTR CALLBACK page_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)w; (void)l;
    switch (m) {
    case WM_INITDIALOG:
        SetWindowPos(h, NULL, 200, 200, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
        if (g_index == 0) {
            RECT br;
            POINT o = { 8, 8 };
            ClientToScreen(h, &o);
            g_p1 = o;
            GetWindowRect(GetDlgItem(h, 1), &br);
            g_p2.x = br.left + 1; g_p2.y = br.top + 1;   /* default button: white at (1,1) */
            g_p3.x = 470 + 30; g_p3.y = 240 + 40;
        }
        SetTimer(h, 1, 250, NULL);
        return TRUE;
    case WM_TIMER:
        KillTimer(h, 1);
        if (g_resume_live) { g_resume_live = 0; g_live = 1; }
        if (g_index == 2 && !g_prompted) {      /* "Exit Setup?" -- "Resume" */
            g_prompted = 1;
            DialogBoxIndirectParamA(GetModuleHandleA("user32.dll"), (LPCDLGTEMPLATEA)g_prompt,
                                    h, prompt_proc, 0);
            g_prompt_gone = 1;
            SetTimer(h, 1, 250, NULL);
            return TRUE;
        }
        if (g_index == g_pages - 1) g_live = 0;   /* the last page's end: stop counting */
        EndDialog(h, 1);
        return TRUE;
    }
    return FALSE;
}

static DWORD WINAPI watcher(LPVOID p)
{
    HDC s = GetDC(NULL), m = CreateCompatibleDC(s);
    HBITMAP bm = NULL, ob = NULL;
    int bx = 0, by = 0, bw = 0, bh = 0;
    (void)p;
    while (g_watch) {
        COLORREF c1;
        if (!bm && g_p2.x) {                  /* one copy holds P1 and P2: read atomically */
            bx = g_p1.x < g_p2.x - 1 ? g_p1.x : g_p2.x - 1;
            by = g_p1.y < g_p2.y - 1 ? g_p1.y : g_p2.y - 1;
            bw = (g_p1.x > g_p2.x ? g_p1.x : g_p2.x) - bx + 1;
            bh = (g_p1.y > g_p2.y ? g_p1.y : g_p2.y) - by + 1;
            bm = CreateCompatibleBitmap(s, bw, bh);
            ob = (HBITMAP)SelectObject(m, bm);
        }
        if (!bm) { Sleep(1); continue; }
        BitBlt(m, 0, 0, bw, bh, s, bx, by, SRCCOPY);
        c1 = GetPixel(m, g_p1.x - bx, g_p1.y - by);
        if (g_live) {
            /* the white edge: (1,1) inside a default button's black frame,
             * (0,0) once a prompt took the default state away */
            COLORREF c2 = GetPixel(m, g_p2.x - bx, g_p2.y - by);
            if (c2 != RGB(0xFF, 0xFF, 0xFF) && GetPixel(m, g_p2.x - 1 - bx, g_p2.y - 1 - by) == RGB(0xFF, 0xFF, 0xFF))
                c2 = RGB(0xFF, 0xFF, 0xFF);
            InterlockedIncrement(&g_samples);
            if (GetPixel(s, g_p4.x, g_p4.y) != BLUE) InterlockedIncrement(&g_flick);
            if (c1 == BLUE) InterlockedIncrement(&g_gap);
            else if (c1 == FACE && c2 != RGB(0xFF, 0xFF, 0xFF) && c2 != BLUE) {
                if (getenv("PAGES_DEBUG"))
                    printf("     pop: P2 %06lx, page %d, %ld ms after the prompt closed\n",
                           (unsigned long)c2, g_index,
                           g_prompt_closed_at ? (long)(GetTickCount() - g_prompt_closed_at) : -1L);
                InterlockedIncrement(&g_pop);
            }
            if (g_prompt_gone && g_prompt_closed_at &&
                GetTickCount() - g_prompt_closed_at > 60 && GetTickCount() - g_prompt_closed_at < 200 &&
                GetPixel(s, g_p3.x, g_p3.y) == RED)
                InterlockedIncrement(&g_linger);
        }
    }
    if (bm) { SelectObject(m, ob); DeleteObject(bm); }
    DeleteDC(m);
    ReleaseDC(NULL, s);
    return 0;
}

/* Samples pt for 300 ms right after a show or hide, pumping nothing
 * unless pump; returns how many samples were neither the first color
 * nor the last (a fade's blends). */
static int blends(HDC s, POINT pt, int pump, COLORREF *first, COLORREF *last)
{
    HDC m = CreateCompatibleDC(s);
    HBITMAP b = CreateCompatibleBitmap(s, 1, 1), ob = (HBITMAP)SelectObject(m, b);
    COLORREF seq[400];
    int n = 0, k, mid = 0;
    DWORD t0;
    MSG msg;
    for (t0 = GetTickCount(); GetTickCount() - t0 < 300 && n < 400; Sleep(2)) {
        if (pump) while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        BitBlt(m, 0, 0, 1, 1, s, pt.x, pt.y, SRCCOPY | CAPTUREBLT);
        seq[n++] = GetPixel(m, 0, 0);
    }
    *first = seq[0];
    *last = seq[n - 1];
    for (k = 0; k < n; k++)
        if (seq[k] != *first && seq[k] != *last) mid++;
    SelectObject(m, ob);
    DeleteObject(b);
    DeleteDC(m);
    return mid;
}

int main(int argc, char **argv)
{
    WNDCLASSA wc;
    HWND back;
    HANDLE th;
    MSG msg;
    DWORD t0;
    int i, composed = 1;

    if (argc < 2) { printf("usage: pages <is3x86.dll> [pages]\n"); return 2; }
    if (argc > 2) g_pages = atoi(argv[2]);
    if (g_pages < 3) g_pages = 3;
    {
        typedef HRESULT (WINAPI *comp_t)(BOOL *);
        HMODULE d = LoadLibraryA("dwmapi.dll");
        comp_t f = d ? (comp_t)(void (*)(void))GetProcAddress(d, "DwmIsCompositionEnabled") : NULL;
        BOOL on = FALSE;
        composed = f && f(&on) == S_OK && on;
    }
    if (!composed) { printf("skip: no desktop composition\n"); return 0; }
    if (!LoadLibraryA(argv[1])) { printf("load failed %lu\n", GetLastError()); return 2; }

    g_red = CreateSolidBrush(RED);
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hbrBackground = CreateSolidBrush(BLUE);
    wc.lpszClassName = "PagesBackdrop";
    RegisterClassA(&wc);
    /* the engine's background (ISINSTALLSCLASS, 0x86030000) with its
     * caption on (BACKGROUNDCAPTION): Windows 11 fades captioned top-level
     * windows, not the caption-less popup; created hidden, shown later */
    if (getenv("PAGES_FULLSCREEN")) {
        /* the true-fullscreen background some titles use (owner
         * 2026-11-14, Reading Blaster: "flickers a few times"): caption-
         * less, the whole screen, taskbar included */
        back = CreateWindowExA(0, "PagesBackdrop", "Setup", 0x86030000, 0, 0,
                               GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
                               NULL, NULL, wc.hInstance, NULL);
        g_p4.x = 30; g_p4.y = 30;
        printf("     fullscreen backdrop\n");
    } else {
        back = CreateWindowExA(0, "PagesBackdrop", "Setup", 0x86030000 | WS_CAPTION | WS_SYSMENU,
                               100, 100, 800, 650, NULL, NULL, wc.hInstance, NULL);
        g_p4.x = 130; g_p4.y = 170;
    }
    ShowWindow(back, SW_SHOW);
    UpdateWindow(back);
    for (t0 = GetTickCount(); GetTickCount() - t0 < 300; Sleep(10))
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);

    make(g_page, "Setup", 250, 150, 1);
    make(g_prompt, "Exit Setup", 150, 70, 0);
    g_watch = 1;
    th = CreateThread(NULL, 0, watcher, NULL, 0, NULL);
    for (i = 0; i < g_pages; i++) {
        g_index = i;
        DialogBoxIndirectParamA(GetModuleHandleA("user32.dll"), (LPCDLGTEMPLATEA)g_page,
                                back, page_proc, 0);
        if (i == 0) g_live = 1;                 /* counting from the first change on */
        if (i == g_pages - 2) {
            /* a long busy step after a page, nothing pumped (SimCity 2000
             * demo: the directory page, then the file copy; owner
             * 2026-11-14: the page stayed nearly a second): the page's
             * cover must go by its own 400 ms, the backdrop showing */
            HDC s = GetDC(NULL);
            COLORREF mid;
            g_live = 0;                         /* the backdrop is expected here */
            Sleep(600);
            mid = GetPixel(s, g_p1.x, g_p1.y);
            ReleaseDC(NULL, s);
            Sleep(300);
            printf("     long step: page spot %06lx at 600 ms\n", (unsigned long)mid);
            check(mid == BLUE, "a page closed before a long busy step is gone within 600 ms");
            g_resume_live = 1;              /* counting again once the next page is up */
        } else {
            Sleep(40);                          /* the script's step: nothing pumped */
        }
    }
    g_live = 0;
    {
        /* Finish: the engine hides its background and leaves its message
         * loop (v104 0x405F24, 0x401A74); nothing is pumped from here.  The
         * last page's cover must go with the background (owner 2026-11-14:
         * Finish stayed nearly a second), and the background must vanish
         * at once, not fade (no compositor transition). */
        POINT q = { 110, 110 };               /* backdrop, outside every page */
        COLORREF p_early, q_early, p_late, q_late;
        HDC s = GetDC(NULL);
        int covered = FindWindowA("IS3X86_PageCover", NULL) != NULL;
        ShowWindow(back, SW_HIDE);
        check(FindWindowA("IS3X86_PageCover", NULL) == NULL,
              "hiding the background removes the last page's cover at once");
        int between;
        q.y = 160;                            /* client area, below the caption */
        between = blends(s, q, 0, &q_early, &q_late);
        p_early = GetPixel(s, g_p1.x, g_p1.y);
        Sleep(300);
        p_late = GetPixel(s, g_p1.x, g_p1.y);
        printf("     finish: cover before hide %d; page spot %06lx -> %06lx, backdrop spot "
               "%06lx -> %06lx, %d blended samples\n", covered, (unsigned long)p_early,
               (unsigned long)p_late, (unsigned long)q_early, (unsigned long)q_late, between);
        check(p_early != FACE && p_late != FACE, "the Finish page is gone with the background");
        check(between == 0 && q_late != BLUE, "the background vanishes at once (no fade)");
        {
            /* a top-level window the engine creates visible (hook path) */
            HWND v = CreateWindowExA(0, "PagesBackdrop", "Setup",
                                     WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                                     100, 100, 400, 300, NULL, NULL, wc.hInstance, NULL);
            int shown, hidden;
            POINT r = { 150, 160 };           /* outside the page (and any cover) */
            shown = blends(s, r, 0, &q_early, &q_late);
            ShowWindow(v, SW_HIDE);
            hidden = blends(s, r, 0, &q_early, &q_late);
            DestroyWindow(v);
            printf("     created visible: %d blended samples on show, %d on hide\n", shown, hidden);
            check(shown == 0 && hidden == 0, "a window created visible neither fades in nor out");
        }
        ReleaseDC(NULL, s);
        PostQuitMessage(0);                   /* as the engine; drained below */
    }
    for (t0 = GetTickCount(); GetTickCount() - t0 < 700; Sleep(10))
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
    g_watch = 0;
    WaitForSingleObject(th, 2000);

    printf("     %ld samples during %d page changes: backdrop %ld, controls missing %ld, "
           "prompt lingering %ld\n", (long)g_samples, g_pages - 1, (long)g_gap, (long)g_pop,
           (long)g_linger);
    check(g_samples > 50, "watcher sampled the page changes");
    check(g_gap == 0, "no frame shows the background between pages");
    check(g_pop == 0, "no frame shows a page without its buttons");
    check(g_prompt_seen == 1, "the prompt is whole and uncovered 100 ms after it shows itself");
    check(g_linger == 0, "the closed prompt does not linger over the page");
    printf("     backdrop spot not the backdrop in %ld samples\n", (long)g_flick);
    check(g_flick == 0, "the backdrop away from the pages never changes (no flicker)");
    check(FindWindowA("IS3X86_PageCover", NULL) == NULL, "no cover window left");
    DestroyWindow(back);
    printf("%s (%d failure%s)\n", fails ? "FAILED" : "PASSED", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
