/* defico_test.c -- the Windows flag for a top-level window with no icon
 * (w95box.c w95_default_icon), through is3x86.dll as the engine gets it.
 *
 * Owner 2026-11-15: the flag replaces only Windows' blank application
 * icon; where Windows shows something else (the EXE's own icon, e.g. the
 * launcher's 7001), leave it alone.  Windows shows the EXE's icon on the
 * taskbar for a window with none, the blank icon only when the EXE has
 * no icon either.
 *
 * Owner 2026-11-17: but such a window's taskbar thumbnail showed a blank
 * icon at its top (UNINST.EXE's boxes), so it now gets the EXE's icon as
 * its small and big icon, at the screen's real sizes; a size larger than
 * any image in the EXE is scaled up by nearest neighbor.  The Windows 95
 * caption is unchanged: a dialog's caption still has no icon.
 *
 * Owner 2026-11-19: the thumbnail header showed Windows' blank icon for a
 * moment while the window's thread was slow to answer the taskbar's
 * WM_GETICON; the window's class now carries the same picture
 * (w95_class_icon), which the taskbar reads without the thread.
 *
 * Built three times from this file:
 *   deficot0.exe  no resources       -> the box gets the flag (from the DLL)
 *   deficot1.exe  icon 7001 built in -> the box gets the EXE's icon, its
 *                 caption still none (the title starts at the left)
 *   deficot2.exe  a 16 px-only icon  -> the big icon is that image scaled
 *                 up by nearest neighbor (whole blocks)
 * Both: LoadLibrary(is3x86.dll) (it patches this image's IAT, so the
 * plain MessageBoxA below goes through th_MessageBoxA), then one box,
 * inspected from a second thread and clicked away.
 *
 * Build (from src32):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -o ../re/deficot0.exe ../re/defico_test.c -lgdi32
 *   i686-w64-mingw32-windres -i ../re/defico_test.rc -O coff -o ../re/defico_test.res
 *   i686-w64-mingw32-gcc -std=c99 -Wall -DWANT_EXE_ICON -o ../re/deficot1.exe ../re/defico_test.c ../re/defico_test.res -lgdi32
 *   i686-w64-mingw32-windres -i ../re/defico16.rc -O coff -o ../re/defico16.res
 *   i686-w64-mingw32-gcc -std=c99 -Wall -DWANT_EXE_ICON -DWANT_16_ONLY -o ../re/deficot2.exe ../re/defico_test.c ../re/defico16.res -lgdi32
 * (re/defico16.ico: SETUP.EXE's 7001 at 16 px, made with re/iconscale.py's
 * functions; derived from the original, so not in the public repo.)
 * usage: deficot0|deficot1 <is3x86.dll>   (project folder, desktop, not High Contrast) */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fail, g_ok;
static DWORD g_main_tid;
static HICON g_sm, g_big, g_csm, g_cbig;
static int g_found;
#ifdef WANT_EXE_ICON
static int g_cap_text_x = -1;     /* first title pixel from the caption's left */

/* Width of an icon (its mask). */
static int icon_w(HICON ic)
{
    ICONINFO ii;
    BITMAP bm;
    if (!ic || !GetIconInfo(ic, &ii)) return 0;
    GetObjectA(ii.hbmMask, sizeof bm, &bm);
    if (ii.hbmColor) DeleteObject(ii.hbmColor);
    DeleteObject(ii.hbmMask);
    return bm.bmWidth;
}

/* An icon drawn n x n on white: color bytes, top-down. */
static DWORD *drawn(HICON ic, int n)
{
    BITMAPINFO bi;
    DWORD *px = NULL;
    HDC dc = CreateCompatibleDC(NULL);
    HBITMAP b, ob;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = n;
    bi.bmiHeader.biHeight = -n;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    b = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&px, NULL, 0);
    ob = (HBITMAP)SelectObject(dc, b);
    PatBlt(dc, 0, 0, n, n, WHITENESS);
    DrawIconEx(dc, 0, 0, ic, n, n, 0, NULL, DI_NORMAL);
    GdiFlush();
    {
        DWORD *copy = (DWORD *)malloc((size_t)n * (size_t)n * 4);
        if (copy) for (int i = 0; i < n * n; i++) copy[i] = px[i] & 0xFFFFFF;
        SelectObject(dc, ob);
        DeleteObject(b);
        DeleteDC(dc);
        return copy;
    }
}

/* The caption as on screen: the first column (from the caption fill's
 * left) holding white title text, or -1. */
static void caption_text_x(HWND h)
{
    RECT wr;
    POINT o = { 0, 0 };
    HDC sdc = GetDC(NULL);
    int x, y, top;
    GetWindowRect(h, &wr);
    ClientToScreen(h, &o);
    top = o.y - wr.top;                                 /* frame + caption */
    for (x = 0; x < 60 && g_cap_text_x < 0; x++)
        for (y = 4; y < top - 4; y++) {
            COLORREF c = GetPixel(sdc, wr.left + 3 + x, wr.top + y);
            if (c == RGB(255, 255, 255)) { g_cap_text_x = x; break; }
        }
    ReleaseDC(NULL, sdc);
}
#endif

/* Two icons drawn at n px on white: how many pixels differ (-1: one missing). */
static int same_pic(HICON a, HICON b, int n)
{
    HDC sdc = GetDC(NULL), dc = CreateCompatibleDC(sdc);
    HBITMAP bm = CreateCompatibleBitmap(sdc, 2 * n, n), old = (HBITMAP)SelectObject(dc, bm);
    RECT rc = { 0, 0, 2 * n, n };
    int x, y, diff = 0;
    if (!a || !b) diff = -1;
    else {
        FillRect(dc, &rc, (HBRUSH)GetStockObject(WHITE_BRUSH));
        DrawIconEx(dc, 0, 0, a, n, n, 0, NULL, DI_NORMAL);
        DrawIconEx(dc, n, 0, b, n, n, 0, NULL, DI_NORMAL);
        for (y = 0; y < n; y++)
            for (x = 0; x < n; x++)
                if (GetPixel(dc, x, y) != GetPixel(dc, n + x, y)) diff++;
    }
    SelectObject(dc, old);
    DeleteObject(bm);
    DeleteDC(dc);
    ReleaseDC(NULL, sdc);
    return diff;
}

static void check(int c, const char *what)
{
    printf("%s  %s\n", c ? "ok  " : "FAIL", what);
    if (c) g_ok++; else g_fail++;
}

static BOOL CALLBACK find_box(HWND h, LPARAM lp)
{
    char cls[16];
    GetClassNameA(h, cls, sizeof cls);
    if (strcmp(cls, "#32770") == 0 && IsWindowVisible(h)) { *(HWND *)lp = h; return FALSE; }
    return TRUE;
}

static DWORD WINAPI watcher(LPVOID p)
{
    HWND h = NULL;
    DWORD_PTR r;
    int i;
    (void)p;
    for (i = 0; i < 300 && !h; i++) { Sleep(10); EnumThreadWindows(g_main_tid, find_box, (LPARAM)&h); }
    if (!h) { printf("      no box\n"); return 0; }
    Sleep(300);
    g_found = 1;
#ifdef WANT_EXE_ICON
    caption_text_x(h);
#endif
    r = 0; SendMessageTimeoutA(h, WM_GETICON, ICON_SMALL, 0, SMTO_ABORTIFHUNG, 2000, &r); g_sm = (HICON)r;
    r = 0; SendMessageTimeoutA(h, WM_GETICON, ICON_BIG, 0, SMTO_ABORTIFHUNG, 2000, &r); g_big = (HICON)r;
    g_csm = (HICON)GetClassLongPtrA(h, GCLP_HICONSM);
    g_cbig = (HICON)GetClassLongPtrA(h, GCLP_HICON);
    for (i = 0; i < 50 && IsWindow(h); i++) {
        HWND b = FindWindowExA(h, NULL, "Button", NULL);
        if (b) PostMessageA(b, BM_CLICK, 0, 0); else PostMessageA(h, WM_COMMAND, IDOK, 0);
        Sleep(100);
    }
    return 0;
}

int main(int argc, char **argv)
{
    HMODULE dll;
    HANDLE t;
    HICON fsm, fbig;
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 2) { printf("usage: %s <is3x86.dll>\n", argv[0]); return 2; }
    g_main_tid = GetCurrentThreadId();
    if (!(dll = LoadLibraryA(argv[1]))) { printf("load failed %lu\n", GetLastError()); return 2; }
    fsm = (HICON)LoadImageA(dll, MAKEINTRESOURCEA(7815), IMAGE_ICON,
                            GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED);
    fbig = (HICON)LoadImageA(dll, MAKEINTRESOURCEA(7815), IMAGE_ICON,
                             GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_SHARED);
    check(fsm && fbig, "is3x86.dll has the flag (7815) built in");

    t = CreateThread(NULL, 0, watcher, NULL, 0, NULL);
    MessageBoxA(NULL, "Default icon probe.", "defico", MB_OK | MB_ICONSTOP | MB_SETFOREGROUND);
    WaitForSingleObject(t, 8000);
    CloseHandle(t);
    check(g_found, "box found");
#ifdef WANT_EXE_ICON
    {
        int ws = icon_w(g_sm), wb = icon_w(g_big);
        printf("      small %d px, big %d px; caption title from x = %d\n", ws, wb, g_cap_text_x);
        check(g_sm && g_big && g_sm != fsm && g_big != fbig,
              "EXE has an icon: the box gets the EXE's icon, not the flag (HEAD: none: blank thumbnail icon)");
        check(ws >= 16 && wb == 2 * ws, "small and big at the screen's real sizes (16 / 32 at 100 %)");
        check(g_cap_text_x >= 0 && g_cap_text_x < 8,
              "its Windows 95 caption still shows no icon (the title starts at the left)");
#ifdef WANT_16_ONLY
        {   /* the big icon: the 16 px image scaled up by nearest neighbor */
            HICON s16 = (HICON)LoadImageA(GetModuleHandleA(NULL), MAKEINTRESOURCEA(7001), IMAGE_ICON,
                                          16, 16, 0);
            DWORD *a = s16 ? drawn(s16, 16) : NULL, *b = wb ? drawn(g_big, wb) : NULL;
            int diff = 0;
            for (int y = 0; a && b && y < wb; y++)
                for (int x = 0; x < wb; x++)
                    if (b[y * wb + x] != a[((2 * y + 1) * 16 / (2 * wb)) * 16 + (2 * x + 1) * 16 / (2 * wb)])
                        diff++;
            printf("      big vs the 16 px image in blocks: %d pixels differ\n", diff);
            check(a && b && wb > 16 && diff == 0,
                  "only a 16 px image: the big icon is it scaled up by nearest neighbor");
            free(a);
            free(b);
        }
#else
        {   /* the EXE has a 32 px image: Windows' own at that size */
            HICON own = (HICON)LoadImageA(GetModuleHandleA(NULL), MAKEINTRESOURCEA(7001), IMAGE_ICON,
                                          wb, wb, 0);
            DWORD *a = own ? drawn(own, wb) : NULL, *b = wb ? drawn(g_big, wb) : NULL;
            int diff = 0;
            for (int i = 0; a && b && i < wb * wb; i++) if (a[i] != b[i]) diff++;
            if (wb == 32)
                check(a && b && diff == 0, "big = the EXE's own 32 px image, pixel for pixel");
            else
                printf("      (big %d px, %d pixels differ from Windows' own scaling: expected)\n", wb, diff);
            free(a);
            free(b);
        }
#endif
    }
#else
    check(g_sm == fsm && g_big == fbig, "EXE has no icon: the box gets the Windows flag");
#endif
    {   /* the class carries the window's picture (the thumbnail's placeholder) */
        int ds = same_pic(g_csm, g_sm, GetSystemMetrics(SM_CXSMICON));
        int db = same_pic(g_cbig, g_big, GetSystemMetrics(SM_CXICON));
        printf("      class icons %p / %p; vs the window's: %d / %d pixels differ\n",
               (void *)g_csm, (void *)g_cbig, ds, db);
        check(g_csm && g_cbig && g_csm != g_sm && g_cbig != g_big,
              "the box's class has icons, its own copies (HEAD: none: blank while the thread is busy)");
        check(ds == 0 && db == 0, "class icons = the window's icons, pixel for pixel");
    }
    printf("%d ok, %d FAIL\n", g_ok, g_fail);
    return g_fail != 0;
}
