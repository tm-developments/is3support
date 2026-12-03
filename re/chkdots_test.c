/* Harness: check boxes' and option buttons' focus dots where Windows scales
 * the window (w95box.c w95_chk_hook; owner, 10 x64 at 150 %, 2026-12-02,
 * Rugrats' Finish page: the check box's focus rectangle was a solid band
 * while the push buttons had CHK44's Windows 95 dots).
 * w95box.c is linked with W95_TEST_SCALED, which makes win_scaled() 1: the
 * scaled path runs here at 100 %, where user32's own DrawFocusRect draws the
 * right dots.  So a hooked control (user32's focus hidden, ours drawn at the
 * rectangle found by its off-screen diff) must look exactly like a plain one.
 *   K1-K4  check box / option button, left text and plain: focused, hooked
 *          = focused, plain, pixel for pixel (and dots are there at all)
 *   K5     hooked and unfocused = plain unfocused (no dots left after the
 *          focus moved on)
 * No visual styles (no manifest): classic controls, as setup's.
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -DW95_TEST_SCALED -I../src32 -o chkdots_test.exe chkdots_test.c ../src32/w95box.c -lgdi32 -lcomdlg32
 * usage: chkdots_test   (run on the desktop, 100 %) */
#include <windows.h>
#include <stdio.h>
#include "w95box.h"

static int fails;
static void check(int ok, const char *what, const char *det)
{
    printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", what, det ? "  -- " : "", det ? det : "");
    if (!ok) fails++;
}

static HBRUSH g_face;
static LRESULT CALLBACK host_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_CTLCOLORBTN || m == WM_CTLCOLORSTATIC) {
        SetBkColor((HDC)w, RGB(0xC0, 0xC0, 0xC0));
        return (LRESULT)g_face;
    }
    return DefWindowProcA(h, m, w, l);
}

static void pump(DWORD ms)
{
    MSG msg;
    DWORD t0 = GetTickCount();
    do {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        Sleep(10);
    } while (GetTickCount() - t0 < ms);
}

/* The control's pixels on the screen. */
static COLORREF *grab(HWND c, int *pw, int *ph)
{
    RECT r;
    HDC s = GetDC(NULL), m = CreateCompatibleDC(s);
    int w, h;
    COLORREF *p;
    BITMAPINFO bi;
    void *bits = NULL;
    HBITMAP bm, ob;
    GetWindowRect(c, &r);
    w = r.right - r.left; h = r.bottom - r.top;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bm = CreateDIBSection(m, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    ob = (HBITMAP)SelectObject(m, bm);
    BitBlt(m, 0, 0, w, h, s, r.left, r.top, SRCCOPY | CAPTUREBLT);
    GdiFlush();
    p = (COLORREF *)HeapAlloc(GetProcessHeap(), 0, sizeof *p * (size_t)(w * h));
    memcpy(p, bits, sizeof *p * (size_t)(w * h));
    SelectObject(m, ob);
    DeleteObject(bm);
    DeleteDC(m);
    ReleaseDC(NULL, s);
    *pw = w; *ph = h;
    return p;
}

static HWND g_host, g_other;
static HFONT g_font;

static HWND make(DWORD style, const char *text)
{
    HWND c = CreateWindowExA(0, "BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | style,
                             20, 20, 220, 24, g_host, (HMENU)100, GetModuleHandleA(NULL), NULL);
    SendMessageA(c, WM_SETFONT, (WPARAM)g_font, TRUE);
    return c;
}

/* One case: the plain control focused, then a hooked one focused, then the
 * hooked one unfocused against the plain one unfocused. */
static void one(DWORD style, const char *name)
{
    HWND c;
    COLORREF *a, *b, *a0, *b0;
    int w, h, i, diff = 0, dots = 0, diff0 = 0;
    char det[160], what[96];

    c = make(style, "Yes, I want to view the Readme file.");
    SetFocus(g_other); pump(150); a0 = grab(c, &w, &h);
    SetFocus(c); pump(150); a = grab(c, &w, &h);
    DestroyWindow(c);

    c = make(style, "Yes, I want to view the Readme file.");
    w95_chk_hook(c);
    SetFocus(c); pump(150); b = grab(c, &w, &h);
    {
        RECT *fr = (RECT *)w95_prop_get(c, "IS3X86_ChkRect");
        if (fr) printf("     found focus rect %ld,%ld-%ld,%ld\n", fr->left, fr->top, fr->right, fr->bottom);
        else printf("     no focus rect found\n");
    }
    SetFocus(g_other); pump(150); b0 = grab(c, &w, &h);
    DestroyWindow(c);

    {
        int x0 = w, y0 = h, x1 = -1, y1 = -1, f0 = w, g0 = h, f1 = -1, g1 = -1;
        for (i = 0; i < w * h; i++) {
            int x = i % w, y = i / w;
            if (a[i] != b[i]) {
                if (x < x0) x0 = x;
                if (y < y0) y0 = y;
                if (x > x1) x1 = x;
                if (y > y1) y1 = y;
            }
            if (a[i] != a0[i]) {
                if (x < f0) f0 = x;
                if (y < g0) g0 = y;
                if (x > f1) f1 = x;
                if (y > g1) g1 = y;
            }
        }
        printf("     differences in %d,%d-%d,%d; the plain one's focus in %d,%d-%d,%d\n",
               x0, y0, x1 + 1, y1 + 1, f0, g0, f1 + 1, g1 + 1);
    }
    for (i = 0; i < w * h; i++) {
        if (a[i] != b[i]) diff++;
        if (a[i] != a0[i]) dots++;
        if (a0[i] != b0[i]) diff0++;
    }
    wsprintfA(det, "%d of %d pixels differ from the plain one (its focus: %d pixels)", diff, w * h, dots);
    wsprintfA(what, "%s focused: our dots = user32's at 100 %%", name);
    check(diff == 0 && dots > 0, what, det);
    wsprintfA(det, "%d pixels differ", diff0);
    wsprintfA(what, "%s unfocused again: no dots left", name);
    check(diff0 == 0, what, det);
    HeapFree(GetProcessHeap(), 0, a); HeapFree(GetProcessHeap(), 0, b);
    HeapFree(GetProcessHeap(), 0, a0); HeapFree(GetProcessHeap(), 0, b0);
}

int main(void)
{
    WNDCLASSA wc;
    LOGFONTA lf;
    g_face = CreateSolidBrush(RGB(0xC0, 0xC0, 0xC0));
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = host_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hbrBackground = g_face;
    wc.lpszClassName = "ChkdotsHost";
    RegisterClassA(&wc);
    memset(&lf, 0, sizeof lf);
    lf.lfHeight = -11;
    lstrcpyA(lf.lfFaceName, "MS Sans Serif");
    g_font = CreateFontIndirectA(&lf);
    g_host = CreateWindowExA(WS_EX_TOPMOST, "ChkdotsHost", "chkdots", WS_POPUP | WS_VISIBLE,
                             200, 200, 300, 120, NULL, NULL, wc.hInstance, NULL);
    g_other = CreateWindowExA(0, "BUTTON", "other", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                              20, 70, 80, 24, g_host, (HMENU)101, wc.hInstance, NULL);
    SetForegroundWindow(g_host);
    pump(300);
    one(BS_AUTOCHECKBOX, "K1 check box");
    one(BS_AUTORADIOBUTTON, "K2 option button");
    one(BS_AUTOCHECKBOX | BS_LEFTTEXT, "K3 check box, text left");
    one(BS_AUTO3STATE, "K4 three-state box");
    DestroyWindow(g_host);
    printf(fails ? "FAILED (%d)\n" : "PASSED\n", fails);
    return fails;
}
