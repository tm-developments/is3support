/* Harness: a script DLL's own dialog over a page the script has just ended
 * (owner's host recording 2026-12-02, Let's Start Learning: the Welcome
 * page ends when "Program Requirements" is clicked, the script calls
 * PRG_REQ.DLL, whose DialogBoxParamA box opened UNDER the old page's
 * picture for ~300 ms: x86redir.c's closing cover and opening cover, both
 * topmost, stayed over it until it answered).
 * This exe plays the engine (is3x86.dll patches it at load, and every DLL
 * it loads after): a gray page over a blue backdrop ends (EndDialog), then
 * at once, nothing pumped, dllbox.dll's red box opens where the page was,
 * busy for 250 ms after it shows (dllbox_dll.c).  A thread samples the
 * screen at the spot's center from 40 ms after the box showed until it
 * closes: it must be the box's red, never the old page's gray.
 *   D1  no gray sample at the spot after the box showed (40 ms on)
 *   D2  red there within 100 ms of the show
 *   D3  no cover window left at the end
 * (2026-12-02, later the same day)
 *   R   the DLL's dialogs on four threads at once keep their own procedure
 *   W1/W2  between the box's close and the script's next page (150 ms on,
 *       the engine having hidden the box's visible owner, its DlgcacClsName,
 *       as the owner's DIAG log showed) the box's picture, no bare backdrop
 *   P1  the old page's picture beside the box goes once the box has painted
 *   C1/C2  the user's own pointer over the box, Windows 95's over setup's
 * With composition off it prints "skip".
 * Build (from re\):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -shared -o dllbox.dll dllbox_dll.c -lgdi32
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o dllbox_test.exe dllbox_test.c -lgdi32
 * usage: dllbox_test <is3x86.dll>   (run on the desktop, dllbox.dll beside it) */
#include <windows.h>
#include <stdio.h>
#include <string.h>

typedef INT_PTR (*dllbox_run_t)(HWND, int, int, volatile DWORD *);

static int fails;
static void check(int ok, const char *what, const char *det)
{
    printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", what, det ? "  -- " : "", det ? det : "");
    if (!ok) fails++;
}

#define FACE RGB(0xC0, 0xC0, 0xC0)
#define RED  RGB(0xFF, 0, 0)
#define BACK RGB(0, 0, 0xA0)
static int is_back(COLORREF c)              /* the backdrop's blue, give or take the screen's rounding */
{
    return GetRValue(c) < 0x20 && GetGValue(c) < 0x20 && GetBValue(c) >= 0x90 && GetBValue(c) <= 0xB0;
}

static WORD g_page[256];
static POINT g_spot;
static POINT g_side;                      /* P: inside the old page, beside the box */
static HWND g_owner;                      /* the engine's DlgcacClsName stand-in */
static volatile DWORD g_side_back_at;
static volatile DWORD g_shown, g_closed;
static volatile LONG g_run, g_gray, g_red_n, g_other, g_first_red, g_gray_cov;
static volatile DWORD g_red_at;
static volatile DWORD g_page2;
static volatile LONG g_w_back, g_w_red, g_w_other;
static volatile LONG g_cov_top;
static dllbox_run_t g_box;
static HWND g_back;

static DWORD qms(void)           /* the performance counter: is3x86 shifts GetTickCount */
{
    LARGE_INTEGER c, f;
    QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f);
    return (DWORD)(c.QuadPart * 1000 / f.QuadPart);
}

static WORD *put_str(WORD *p, const char *s) { while (*s) *p++ = (WORD)*s++; *p++ = 0; return p; }

static INT_PTR CALLBACK page_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    RECT r;
    (void)w; (void)l;
    switch (m) {
    case WM_INITDIALOG:
        SetWindowPos(h, NULL, 250, 220, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
        GetWindowRect(h, &r);
        g_side.x = r.left + 12;
        g_spot.x = (r.left + r.right) / 2;
        g_spot.y = (r.top + r.bottom) / 2 + 10;
        SetTimer(h, 1, 400, NULL);
        return TRUE;
    case WM_WINDOWPOSCHANGED:               /* W: the script's next page shows */
        if (l && (((const WINDOWPOS *)l)->flags & SWP_SHOWWINDOW) && g_closed && !g_page2) g_page2 = qms();
        return FALSE;
    case WM_TIMER:                          /* "Program Requirements": the page ends */
        KillTimer(h, 1);
        EndDialog(h, 1);
        return TRUE;
    }
    return FALSE;
}

static HCURSOR g_cur_box, g_cur_back;     /* C: the pointer over the box, then the backdrop */
static int g_cur_stage;
static DWORD g_cur_at;
static HCURSOR cur_now(void)
{
    CURSORINFO ci;
    ci.cbSize = sizeof ci;
    return GetCursorInfo(&ci) ? ci.hCursor : NULL;
}

static DWORD WINAPI sampler(LPVOID p)
{
    HDC s = GetDC(NULL);
    (void)p;
    while (g_run) {
        DWORD sh = g_shown, now = qms(), dt = now - sh;   /* shown read first: dt >= 0 */
        if (sh && !g_closed) {
            /* C (after the box's busy 250 ms): the pointer over it, then over the backdrop */
            if (g_cur_stage == 0 && dt >= 380) { SetCursorPos(g_spot.x, g_spot.y); g_cur_stage = 1; }
            else if (g_cur_stage == 1 && dt >= 500) { g_cur_box = cur_now(); g_cur_stage = 2; }
            else if (g_cur_stage == 2) { SetCursorPos(130, 600); g_cur_at = dt; g_cur_stage = 3; }
            else if (g_cur_stage == 3 && dt >= g_cur_at + 120) { g_cur_back = cur_now(); g_cur_stage = 4; }
            COLORREF c = GetPixel(s, g_spot.x, g_spot.y);
            if (c == RED && !g_red_at) g_red_at = now;
            if (g_red_at && !g_side_back_at && is_back(GetPixel(s, g_side.x, g_spot.y))) g_side_back_at = now;
            if (dt >= 40) {
                if (c == FACE) {
                    HWND cv = FindWindowA("IS3X86_PageCover", NULL);
                    InterlockedIncrement(&g_gray);
                    if (cv && IsWindowVisible(cv)) InterlockedIncrement(&g_gray_cov);
                    if (cv && (GetWindowLongA(cv, GWL_EXSTYLE) & WS_EX_TOPMOST)) InterlockedIncrement(&g_cov_top);
                }
                else if (c == RED) InterlockedIncrement(&g_red_n);
                else InterlockedIncrement(&g_other);
            }
        }
        if (g_closed && !g_page2) {         /* W: between the box's close and the next page */
            COLORREF c = GetPixel(s, g_spot.x, g_spot.y);
            if (is_back(c)) InterlockedIncrement(&g_w_back);
            else if (c == RED) InterlockedIncrement(&g_w_red);
            else InterlockedIncrement(&g_w_other);
        }
        Sleep(1);
    }
    ReleaseDC(NULL, s);
    return 0;
}

int main(int argc, char **argv)
{
    WNDCLASSA wc;
    DLGTEMPLATE *t = (DLGTEMPLATE *)g_page;
    WORD *p;
    HANDLE th;
    HMODULE dll;
    MSG msg;
    DWORD t0;
    char det[160];
    HWND c;
    int composed;

    if (argc < 2) { printf("usage: dllbox_test <is3x86.dll>\n"); return 2; }
    {
        typedef HRESULT (WINAPI *comp_t)(BOOL *);
        HMODULE d = LoadLibraryA("dwmapi.dll");
        comp_t f = d ? (comp_t)(void (*)(void))GetProcAddress(d, "DwmIsCompositionEnabled") : NULL;
        BOOL on = FALSE;
        composed = f && f(&on) == S_OK && on;
    }
    if (!LoadLibraryA(argv[1])) { printf("load failed %lu\n", GetLastError()); return 2; }
    dll = LoadLibraryA("dllbox.dll");             /* through is3x86's LoadLibraryA: patched */
    g_box = dll ? (dllbox_run_t)(void (*)(void))GetProcAddress(dll, "dllbox_run") : NULL;
    if (!g_box) { printf("dllbox.dll not loaded\n"); return 2; }
    {   /* R: the DLL's dialogs on four threads at once (under_begin's slot) */
        typedef LONG (*race_t)(LONG *);
        race_t race = (race_t)(void (*)(void))GetProcAddress(dll, "dllbox_race");
        LONG done = 0, mix = race ? race(&done) : -2;
        wsprintfA(det, "%ld of 240 dialogs ended, %ld run by another thread's procedure%s",
                  done, mix < 0 ? 0 : mix, mix == -1 ? "; some never ended" : "");
        check(mix == 0 && done == 240, "R  dialogs on four threads each keep their own procedure", det);
        if (mix == -1) { printf("FAILED (%d)\n", fails); ExitProcess(fails); }
    }
    if (!composed) { printf("skip: no desktop composition\n"); return fails; }

    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hbrBackground = CreateSolidBrush(RGB(0, 0, 0xA0));
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);     /* the engine's class: w95ui gives it Windows 95's */
    wc.lpszClassName = "DllboxBackdrop";
    RegisterClassA(&wc);
    g_back = CreateWindowExA(0, "DllboxBackdrop", "Setup", 0x86030000 | WS_CAPTION | WS_SYSMENU,
                             100, 100, 800, 650, NULL, NULL, wc.hInstance, NULL);
    ShowWindow(g_back, SW_SHOW);
    {   /* the engine's DlgcacClsName: a visible owner for script DLLs' boxes */
        WNDCLASSA oc;
        memset(&oc, 0, sizeof oc);
        oc.lpfnWndProc = DefWindowProcA;
        oc.hInstance = GetModuleHandleA(NULL);
        oc.lpszClassName = "DlgcacClsName";
        RegisterClassA(&oc);
        g_owner = CreateWindowExA(WS_EX_TOOLWINDOW, "DlgcacClsName", "DlgcacWinName", WS_POPUP | WS_VISIBLE,
                                  0, 0, 1, 1, g_back, NULL, oc.hInstance, NULL);
    }
    UpdateWindow(g_back);
    for (t0 = GetTickCount(); GetTickCount() - t0 < 300; Sleep(10))
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);

    memset(g_page, 0, sizeof g_page);
    t->style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME;
    t->cx = 250; t->cy = 150;
    p = (WORD *)(t + 1);
    *p++ = 0; *p++ = 0;
    p = put_str(p, "Welcome");
    (void)p;

    g_run = 1;
    th = CreateThread(NULL, 0, sampler, NULL, 0, NULL);
    DialogBoxIndirectParamA(GetModuleHandleA(NULL), t, g_back, page_proc, 0);   /* the engine's page */
    g_box(g_owner, g_spot.x, g_spot.y, &g_shown);                                /* at once: the DLL's box */
    g_closed = qms();
    ShowWindow(g_owner, SW_HIDE);                 /* the engine hides the box's owner (log: ~60 ms) */
    Sleep(150);                                   /* W: the script works, nothing pumped... */
    DialogBoxIndirectParamA(GetModuleHandleA(NULL), t, g_back, page_proc, 0);   /* ...then its next page */
    for (t0 = GetTickCount(); GetTickCount() - t0 < 600; Sleep(10))
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
    g_run = 0;
    WaitForSingleObject(th, 2000);

    g_first_red = g_red_at ? (LONG)(g_red_at - g_shown) : 0;
    printf("     shown %lu, red first %lu, closed %lu; gray samples with a cover up: %ld\n",
           (unsigned long)g_shown, (unsigned long)g_red_at, (unsigned long)g_closed, g_gray_cov);
    printf("     ... of them with the cover still topmost: %ld\n", g_cov_top);
    wsprintfA(det, "after the show: %ld gray (the old page), %ld red, %ld other samples; red first at %ld ms",
              g_gray, g_red_n, g_other, g_first_red);
    printf("     %s\n", det);
    check(g_shown != 0 && g_red_n > 0 && g_gray == 0, "D1 no old-page gray over the box after it showed", det);
    check(g_first_red > 0 && g_first_red <= 100, "D2 the box's red within 100 ms of its show", det);
    c = FindWindowA("IS3X86_PageCover", NULL);
    check(!(c && IsWindowVisible(c)), "D3 no cover left", NULL);
    {   /* W (owner's host recording 2026-12-02: the background showed between the
         * box's close and the script's next Welcome) */
        wsprintfA(det, "between the close and the next page (%lu ms): %ld backdrop, %ld box red, %ld other samples",
                  (unsigned long)(g_page2 - g_closed), g_w_back, g_w_red, g_w_other);
        check(g_page2 != 0 && g_w_back == 0, "W1 no bare backdrop between the box's close and the next page", det);
        check(g_w_red > 0, "W2 the box's picture stays until the next page shows", det);
    }
    {   /* P (owner's screenshot 2026-12-02: the ended page's snapshot beside the box) */
        LONG after = g_side_back_at ? (LONG)(g_side_back_at - g_red_at) : -1;
        wsprintfA(det, "the old page's spot beside the box went to the backdrop %ld ms after the box painted%s",
                  after, after < 0 ? " (never while the box was up)" : "");
        check(after >= 0 && after <= 80, "P1 the old page's picture goes once the box has painted", det);
    }
    {   /* C (owner 2026-12-02: "ignore the Win95 cursor on such windows") */
        HCURSOR user = LoadCursor(NULL, IDC_ARROW);
        wsprintfA(det, "user's arrow %p; over the box %p, over the backdrop %p (stage %d)",
                  (void *)user, (void *)g_cur_box, (void *)g_cur_back, g_cur_stage);
        check(g_cur_stage == 4 && g_cur_box == user, "C1 the user's own pointer over the DLL's box", det);
        check(g_cur_stage == 4 && g_cur_back && g_cur_back != user,
              "C2 Windows 95's pointer over setup's own window", det);
    }
    DestroyWindow(g_back);
    printf(fails ? "FAILED (%d)\n" : "PASSED\n", fails);
    return fails;
}
