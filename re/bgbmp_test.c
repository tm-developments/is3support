/* Harness for the SETUP.BMP / SETUP16.BMP background bitmap (src32
 * bgbitmap.c + statusdlg.c).  Drives is3_status_show() the way main.c
 * does and reads window classes, placement and pixels back.
 * 2026-11-12.  Build (from src32/, after `make win`):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -m32 -D_WIN32_WINNT=0x0501
 *     -I. -o ../re/bgprobe.exe ../re/bgbmp_test.c statusdlg.c setupres.c
 *     ne2pe.c gauge.c tbar.c
 *     bgbitmap.c w95box.c is3util.c launcher.res -mwindows -lcomctl32
 * Name it without "inst"/"setup" (UAC installer detection) and run it via
 * PowerShell from a project folder, not %TEMP%.
 * usage: bgprobe <scratch dir inside the project> [_SETUP.DLL]   (writes
 * bgprobe.txt there: ok/FAIL lines; default _SETUP.DLL: the _setup.dll
 * one folder above this exe, i.e. the repo root's original) */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "statusdlg.h"

static int fails;
static FILE *out;
#define CHECK(c, msg) do { if (c) fprintf(out, "ok   %s\n", msg); \
    else { fprintf(out, "FAIL %s\n", msg); fails++; } fflush(out); } while (0)

/* Solid bitmap of color rgb.  bpp 24, 8 or 4; rle != 0 writes a BI_RLE8
 * header (content irrelevant: it must be refused). */
static void write_bmp(const char *path, int w, int h, int bpp, int rle,
                      COLORREF rgb)
{
    BITMAPFILEHEADER fh;
    BITMAPINFOHEADER ih;
    int stride = ((w * bpp + 31) / 32) * 4, ncol = bpp <= 8 ? 1 << bpp : 0;
    int x, y;
    FILE *f = fopen(path, "wb");
    RGBQUAD q[256];
    unsigned char *row = (unsigned char *)calloc(1, (size_t)stride);

    memset(q, 0, sizeof q);
    if (ncol) {
        q[ncol - 1].rgbRed = GetRValue(rgb);
        q[ncol - 1].rgbGreen = GetGValue(rgb);
        q[ncol - 1].rgbBlue = GetBValue(rgb);
    }
    for (x = 0; x < w; x++) {
        if (bpp == 24) {
            row[3 * x] = GetBValue(rgb); row[3 * x + 1] = GetGValue(rgb);
            row[3 * x + 2] = GetRValue(rgb);
        } else if (bpp == 8) row[x] = (unsigned char)(ncol - 1);
        else row[x / 2] = 0xFF;                       /* index 15 */
    }
    memset(&ih, 0, sizeof ih);
    ih.biSize = sizeof ih; ih.biWidth = w; ih.biHeight = h; ih.biPlanes = 1;
    ih.biBitCount = (WORD)bpp; ih.biCompression = rle ? BI_RLE8 : BI_RGB;
    memset(&fh, 0, sizeof fh);
    fh.bfType = 0x4D42;
    fh.bfOffBits = (DWORD)(sizeof fh + sizeof ih + (size_t)ncol * 4);
    fh.bfSize = fh.bfOffBits + (DWORD)(stride * h);
    fwrite(&fh, sizeof fh, 1, f);
    fwrite(&ih, sizeof ih, 1, f);
    if (ncol) fwrite(q, 4, (size_t)ncol, f);
    for (y = 0; y < h; y++) fwrite(row, 1, (size_t)stride, f);
    fclose(f);
    free(row);
}

static void pump_ms(DWORD ms)
{
    DWORD t0 = GetTickCount();
    while (GetTickCount() - t0 < ms) { is3_status_pump(); Sleep(10); }
}

static HWND find_bmp(void) { return FindWindowA("LgoBitmapCls", "LgoBitmapWin"); }

static HWND find_dlg(void)
{
    /* DIALOG 7500 is the only #32770 of this process. */
    HWND h = NULL;
    while ((h = FindWindowExA(NULL, h, "#32770", NULL)) != NULL) {
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        if (pid == GetCurrentProcessId()) return h;
    }
    return NULL;
}

/* Center pixel of a window's own content (PrintWindow, DWM copy). */
static COLORREF centre_pixel(HWND h)
{
    RECT r;
    HDC sdc = GetDC(NULL), mdc = CreateCompatibleDC(sdc);
    HBITMAP bm;
    COLORREF c;
    GetWindowRect(h, &r);
    bm = CreateCompatibleBitmap(sdc, r.right - r.left, r.bottom - r.top);
    SelectObject(mdc, bm);
    PrintWindow(h, mdc, 2 /* PW_RENDERFULLCONTENT */);
    c = GetPixel(mdc, (r.right - r.left) / 2, (r.bottom - r.top) / 2);
    DeleteDC(mdc); DeleteObject(bm); ReleaseDC(NULL, sdc);
    return c;
}

static void expect_corner(HWND d, int tray)
{
    RECT r, s, t, i, tmp;
    int div = 30, sw, sh;
    char m[160];
    GetWindowRect(d, &r);
    SetRect(&s, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
    if (tray) {
        HWND tw = FindWindowA("Shell_TrayWnd", NULL);
        if (tw) { div = 70; GetWindowRect(tw, &t); IntersectRect(&i, &t, &s);
                  tmp = s; SubtractRect(&s, &tmp, &i); }
    }
    sw = s.right - s.left; sh = s.bottom - s.top;
    sprintf(m, "dialog bottom-right (div %d): at %ld,%ld size %ldx%ld, want %ld,%ld",
            div, r.left, r.top, r.right - r.left, r.bottom - r.top,
            sw - sw / div - (r.right - r.left) + s.left,
            sh - sh / div - (r.bottom - r.top) + s.top);
    CHECK(r.left == sw - sw / div - (r.right - r.left) + s.left &&
          r.top == sh - sh / div - (r.bottom - r.top) + s.top, m);
}

static void expect_centred(HWND h, const char *what)
{
    RECT r;
    char m[160];
    int w, d;
    GetWindowRect(h, &r);
    w = r.right - r.left; d = r.bottom - r.top;
    sprintf(m, "%s centered: at %ld,%ld size %dx%d", what, r.left, r.top, w, d);
    CHECK(r.left == (GetSystemMetrics(SM_CXSCREEN) - w) / 2 &&
          r.top == (GetSystemMetrics(SM_CYSCREEN) - d) / 2, m);
}

/* The package _SETUP.DLL each case folder gets.  Since 2026-11-13 the
 * launcher has no built-in DIALOG 7500 (it comes from the package's own
 * _SETUP.DLL, setupres.c), so without one no dialog is created and the
 * dialog checks fail.  Default: the original _setup.dll in the repo root,
 * one folder above this exe (copied, never modified). */
static char g_setupdll[MAX_PATH];

static void mkcase(char *dir, const char *root, const char *name)
{
    char p[MAX_PATH];
    sprintf(dir, "%s\\%s", root, name);
    CreateDirectoryA(dir, NULL);
    sprintf(p, "%s\\setup.bmp", dir);   DeleteFileA(p);
    sprintf(p, "%s\\SETUP16.BMP", dir); DeleteFileA(p);
    sprintf(p, "%s\\_SETUP.DLL", dir);
    if (g_setupdll[0] && !CopyFileA(g_setupdll, p, FALSE))
        fprintf(out, "note: could not copy %s (%lu)\n", g_setupdll, GetLastError());
}

int main(int argc, char **argv)
{
    char dir[MAX_PATH], p[MAX_PATH], m[200];
    const char *root = argc > 1 ? argv[1] : ".";
    HWND b, d;
    RECT r;
    HDC dc = GetDC(NULL);
    int bits = GetDeviceCaps(dc, BITSPIXEL) * GetDeviceCaps(dc, PLANES);
    ReleaseDC(NULL, dc);

    sprintf(p, "%s\\bgprobe.txt", root);
    out = fopen(p, "w");
    if (!out) return 2;
    if (argc > 2) {
        lstrcpynA(g_setupdll, argv[2], sizeof g_setupdll);
    } else {
        char *s;
        GetModuleFileNameA(NULL, g_setupdll, sizeof g_setupdll);
        if ((s = strrchr(g_setupdll, '\\')) != NULL) *s = '\0';
        if ((s = strrchr(g_setupdll, '\\')) != NULL) *s = '\0';
        lstrcatA(g_setupdll, "\\_setup.dll");
    }
    if (GetFileAttributesA(g_setupdll) == INVALID_FILE_ATTRIBUTES) {
        fprintf(out, "FAIL no package _SETUP.DLL at %s (pass one as 2nd argument)\n", g_setupdll);
        fclose(out);
        return 2;
    }
    fprintf(out, "package _SETUP.DLL: %s\n", g_setupdll);
    { char cl[64]; if (GetEnvironmentVariableA("__COMPAT_LAYER", cl, sizeof cl))
          fprintf(out, "__COMPAT_LAYER=%s\n", cl); }
    fprintf(out, "display depth %d bpp, screen %dx%d, Shell_TrayWnd %p\n", bits,
            GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
            (void *)FindWindowA("Shell_TrayWnd", NULL));

    /* 1. setup.bmp only (24 bpp), dialog on, taskbar-aware. */
    mkcase(dir, root, "c1");
    sprintf(p, "%s\\setup.bmp", dir); write_bmp(p, 320, 200, 24, 0, RGB(200, 30, 40));
    is3_status_show(1, 1, "Test", dir, 1);
    b = find_bmp(); d = find_dlg();
    CHECK(b && IsWindowVisible(b), "1 bitmap window LgoBitmapCls/LgoBitmapWin visible");
    CHECK(d && IsWindowVisible(d), "1 dialog visible");
    if (b) {
        LONG st = GetWindowLongA(b, GWL_STYLE);
        GetWindowRect(b, &r);
        sprintf(m, "1 bitmap size %ldx%ld style %08lX", r.right - r.left,
                r.bottom - r.top, (unsigned long)st);
        CHECK(r.right - r.left == 320 && r.bottom - r.top == 200 &&
              (st & ~WS_VISIBLE) == (LONG)(WS_POPUP | WS_CLIPSIBLINGS | WS_CLIPCHILDREN), m);
        expect_centred(b, "1 bitmap");
        pump_ms(150);
        { COLORREF c = centre_pixel(b);
          sprintf(m, "1 bitmap pixel %06lX", (unsigned long)c);
          CHECK(c == RGB(200, 30, 40) || (bits == 8 && c != 0), m); }
        CHECK(GetWindow(b, GW_OWNER) == NULL, "1 bitmap unowned");
    }
    if (d) expect_corner(d, 1);
    if (b && d) {
        /* z-order: the dialog is above the bitmap. */
        HWND z = GetWindow(d, GW_HWNDNEXT);
        int below = 0;
        while (z) { if (z == b) { below = 1; break; } z = GetWindow(z, GW_HWNDNEXT); }
        CHECK(below, "1 dialog above bitmap in z-order");
    }
    CHECK(is3_status_active(), "1 status active (-cx)");
    /* Escape on the bitmap window -> IDCANCEL to the dialog -> cancel. */
    if (b) SendMessageA(b, WM_KEYUP, VK_ESCAPE, 0);
    pump_ms(50);
    CHECK(is3_status_cancelled(), "1 Esc on bitmap reaches dialog IDCANCEL");
    is3_status_hide();
    pump_ms(50);
    CHECK(!find_bmp(), "1 bitmap destroyed with the dialog");

    /* 2. both present: deep display prefers setup.bmp (16-color prefers 16). */
    mkcase(dir, root, "c2");
    sprintf(p, "%s\\setup.bmp", dir);   write_bmp(p, 100, 80, 24, 0, RGB(10, 200, 10));
    sprintf(p, "%s\\SETUP16.BMP", dir); write_bmp(p, 120, 90, 4, 0, RGB(0, 0, 255));
    is3_status_show(1, 1, "", dir, 1);
    b = find_bmp();
    if (b) GetWindowRect(b, &r);
    sprintf(m, "2 both files: %s chosen (display %d bpp)",
            b && r.right - r.left == 100 ? "setup.bmp" : "setup16.bmp", bits);
    CHECK(b && (bits <= 4 ? r.right - r.left == 120 : r.right - r.left == 100), m);
    is3_status_hide();

    /* 3. only setup16.bmp (4 bpp) is taken on a deep display. */
    mkcase(dir, root, "c3");
    sprintf(p, "%s\\SETUP16.BMP", dir); write_bmp(p, 120, 90, 4, 0, RGB(0, 0, 255));
    is3_status_show(1, 1, "", dir, 0);
    b = find_bmp(); d = find_dlg();
    pump_ms(150);
    { COLORREF c = b ? centre_pixel(b) : 0;
      sprintf(m, "3 setup16.bmp only: shown, pixel %06lX", (unsigned long)c);
      CHECK(b && c == RGB(0, 0, 255), m); }
    if (d) expect_corner(d, 0);
    is3_status_hide();

    /* 4. no bitmap: dialog centered, no bitmap window. */
    mkcase(dir, root, "c4");
    is3_status_show(1, 1, "", dir, 1);
    d = find_dlg();
    CHECK(!find_bmp(), "4 no bitmap window");
    if (d) expect_centred(d, "4 dialog");
    is3_status_hide();

    /* 5. EnableStatusDlg=N with a bitmap: dialog exists hidden. */
    mkcase(dir, root, "c5");
    sprintf(p, "%s\\setup.bmp", dir); write_bmp(p, 64, 64, 8, 0, RGB(255, 128, 0));
    is3_status_show(1, 0, "", dir, 1);
    b = find_bmp(); d = find_dlg();
    CHECK(b && IsWindowVisible(b), "5 bitmap shown (8 bpp)");
    pump_ms(150);
    if (b) { COLORREF c = centre_pixel(b);
             sprintf(m, "5 8-bpp pixel %06lX", (unsigned long)c);
             CHECK(c == RGB(255, 128, 0) || (bits == 8 && c != 0), m); }
    CHECK(d && !IsWindowVisible(d), "5 dialog created but hidden");
    CHECK(is3_status_active(), "5 status active (-cx sent)");
    /* LOGOCLOSE after the 2 s minimum takes both down. */
    SendMessageA(HWND_BROADCAST, RegisterWindowMessageA("LOGO_MSG_LOGOCLOSE_30"), 0, 0);
    pump_ms(2600);
    CHECK(!find_bmp() && !find_dlg(), "5 LOGOCLOSE closes dialog and bitmap");
    is3_status_hide();

    /* 6. EnableStatusDlg=N, no bitmap: nothing at all. */
    mkcase(dir, root, "c6");
    is3_status_show(1, 0, "", dir, 1);
    CHECK(!find_dlg() && !is3_status_active(), "6 neither: no dialog, -c");
    is3_status_hide();

    /* 7. "-s": nothing, even with a bitmap. */
    mkcase(dir, root, "c7");
    sprintf(p, "%s\\setup.bmp", dir); write_bmp(p, 64, 64, 24, 0, RGB(1, 2, 3));
    is3_status_show(0, 1, "", dir, 1);
    CHECK(!find_dlg() && !find_bmp(), "7 -s: no dialog, no bitmap");
    is3_status_hide();

    /* 8. RLE setup.bmp is refused; setup16.bmp is NOT tried instead. */
    mkcase(dir, root, "c8");
    sprintf(p, "%s\\setup.bmp", dir);   write_bmp(p, 64, 64, 8, 1, RGB(1, 2, 3));
    sprintf(p, "%s\\SETUP16.BMP", dir); write_bmp(p, 64, 64, 4, 0, RGB(0, 0, 255));
    is3_status_show(1, 1, "", dir, 1);
    d = find_dlg();
    CHECK(!find_bmp(), "8 RLE refused, no fallback to the other file");
    if (d) expect_centred(d, "8 dialog");
    is3_status_hide();

    /* 9. truncated file is refused, no crash. */
    mkcase(dir, root, "c9");
    sprintf(p, "%s\\setup.bmp", dir);
    { FILE *f = fopen(p, "wb"); fwrite("BM\x10\x00", 1, 4, f); fclose(f); }
    is3_status_show(1, 1, "", dir, 1);
    CHECK(!find_bmp() && find_dlg(), "9 truncated BMP refused, dialog centered");
    is3_status_hide();

    fprintf(out, "%s (%d failures)\n", fails ? "FAILED" : "ALL OK", fails);
    fclose(out);
    return fails ? 1 : 0;
}
