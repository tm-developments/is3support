/* Harness for is3x86.dll's disk-meters panel background (2026-11-13).
 * This exe plays the engine image (is3x86.dll patches its IAT at load)
 * and registers window classes through it, as the engines register
 * "VBarClassName" (v104 0x4720D5) and "FWinWindowNm" (0x415089).  Checks the class background that
 * results.
 * Build: i686-w64-mingw32-gcc -std=c99 -o hkvbar.exe hkvbar_test.c -lgdi32
 * 2026-11-15: also creates the panel and reads its border (black) and
 * client (#C0C0C0) from its window DC.
 * usage: hkvbar <is3x86.dll>   (run via PowerShell) */
#include <windows.h>
#include <stdio.h>

static int fails;
static int g_ncpaint;                  /* WM_NCPAINTs that reached the class's own procedure */

static LRESULT CALLBACK wp(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_NCPAINT) g_ncpaint++;
    return DefWindowProcA(h, m, w, l);
}

/* Register name with background bg; return the class's background. */
static HBRUSH reg(const char *name, HBRUSH bg)
{
    WNDCLASSA wc;
    ZeroMemory(&wc, sizeof wc);
    wc.lpfnWndProc = wp;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hbrBackground = bg;
    wc.lpszClassName = name;
    if (!RegisterClassA(&wc)) { printf("RegisterClassA(%s) failed %lu\n", name, GetLastError()); return NULL; }
    if (!GetClassInfoA(GetModuleHandleA(NULL), name, &wc)) return NULL;
    return wc.hbrBackground;
}

static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static int is_c0(HBRUSH b)
{
    LOGBRUSH lb;
    if ((ULONG_PTR)b <= 0x40) return 0;              /* a system color index */
    if (GetObjectA(b, sizeof lb, &lb) != sizeof lb) return 0;
    return lb.lbStyle == BS_SOLID && lb.lbColor == RGB(0xC0, 0xC0, 0xC0);
}

int main(int argc, char **argv)
{
    HBRUSH face = (HBRUSH)(ULONG_PTR)(COLOR_BTNFACE + 1), b;

    if (argc != 2) return 2;
    if (!LoadLibraryA(argv[1])) { printf("load failed %lu\n", GetLastError()); return 2; }

    b = reg("VBarClassName", face);
    check(is_c0(b), "VBarClassName with COLOR_BTNFACE+1 -> #C0C0C0 brush");

    b = reg("FWinWindowNm", face);
    check(is_c0(b), "FWinWindowNm (the panel) with COLOR_BTNFACE+1 -> #C0C0C0 brush");

    b = reg("FWinClassNm", face);
    check(b == face, "FWinClassNm (the window title, not a class) keeps its brush");

    b = reg("OtherClass", face);
    check(b == face, "other class keeps COLOR_BTNFACE+1");

    b = reg("vbarclassname2", face);
    check(b == face, "similar name keeps its brush");

    b = reg("VBARCLASSNAME_X", (HBRUSH)(ULONG_PTR)(COLOR_WINDOW + 1));
    check(b == (HBRUSH)(ULONG_PTR)(COLOR_WINDOW + 1), "other name, other brush untouched");

    /* 2026-11-15: the panel's WS_BORDER in Windows 95 black (today's
     * COLOR_WINDOWFRAME is #646464), its own procedure still called. */
    {
        HWND top, pan;
        HDC dc;
        MSG msg;
        COLORREF px[5];
        int i, black = 1;
        top = CreateWindowExA(WS_EX_TOOLWINDOW, "OtherClass", "hkvbar", WS_POPUP | WS_VISIBLE,
                              40, 40, 200, 220, NULL, NULL, GetModuleHandleA(NULL), NULL);
        pan = CreateWindowExA(0, "FWinWindowNm", "FWinClassNm", 0x46800000 | WS_VISIBLE,
                              20, 20, 108, 162, top, NULL, GetModuleHandleA(NULL), NULL);
        check(pan != NULL, "panel created (style 0x46800000, 108 x 162)");
        if (pan) {
            UpdateWindow(top);
            RedrawWindow(pan, NULL, NULL, RDW_FRAME | RDW_INVALIDATE | RDW_UPDATENOW);
            while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
            dc = GetWindowDC(pan);
            px[0] = GetPixel(dc, 0, 80);      /* left   */
            px[1] = GetPixel(dc, 107, 80);    /* right  */
            px[2] = GetPixel(dc, 54, 0);      /* top    */
            px[3] = GetPixel(dc, 54, 161);    /* bottom */
            px[4] = GetPixel(dc, 54, 80);     /* client */
            ReleaseDC(pan, dc);
            for (i = 0; i < 4; i++) {
                printf("     border %d: %06lX\n", i, (unsigned long)px[i]);
                if (px[i] != RGB(0, 0, 0)) black = 0;
            }
            printf("     client: %06lX\n", (unsigned long)px[4]);
            check(black, "panel WS_BORDER drawn black on all four sides");
            check(px[4] == RGB(0xC0, 0xC0, 0xC0), "panel client still #C0C0C0");
            check(g_ncpaint > 0, "panel's own procedure still gets WM_NCPAINT");
        }
        DestroyWindow(top);
    }

    UnregisterClassA("VBarClassName", GetModuleHandleA(NULL));
    b = reg("VBarClassName", (HBRUSH)(ULONG_PTR)(COLOR_WINDOW + 1));
    check(b == (HBRUSH)(ULONG_PTR)(COLOR_WINDOW + 1), "VBarClassName with another brush untouched");

    printf("%s (%d failure%s)\n", fails ? "FAILED" : "PASSED", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
