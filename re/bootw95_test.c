/* Harness for the launcher's DIALOG 7500 Windows 95 face (statusdlg.c,
 * gauge.c; owner request 2026-11-13).  Shows the bootstrap dialog from a
 * package folder's _SETUP.DLL the way main.c does and reads it back.
 * Build (from src32/, after `make win`):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -m32 -D_WIN32_WINNT=0x0501
 *     -I. -o ../re/bootw95.exe ../re/bootw95_test.c statusdlg.c setupres.c
 *     ne2pe.c gauge.c tbar.c bgbitmap.c w95box.c is3util.c launcher.res -mwindows -lcomctl32
 * usage: bootw95 <package dir with _SETUP.DLL> [shot.bmp]   (prints ok/FAIL;
 * run via PowerShell, output redirected) */
#include "statusdlg.h"
#include "gauge.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c, what) do { int ok_ = (c); printf("%s %s\n", ok_ ? "ok  " : "FAIL", what); \
                            if (!ok_) fails++; } while (0)

static void pump(DWORD ms)
{
    DWORD t0 = GetTickCount();
    while (GetTickCount() - t0 < ms) { is3_status_pump(); Sleep(10); }
}

static BOOL CALLBACK find_dlg(HWND h, LPARAM l)
{
    char cls[16];
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId() && IsWindowVisible(h) &&
        GetClassNameA(h, cls, sizeof cls) && !strcmp(cls, "#32770")) {
        *(HWND *)l = h;
        return FALSE;
    }
    return TRUE;
}

static void save(HWND d, const char *path)
{
    RECT r;
    HDC sdc, dc;
    HBITMAP bm;
    BITMAPINFOHEADER bi;
    BITMAPFILEHEADER bf;
    void *bits;
    FILE *f;
    int w, h;
    GetWindowRect(d, &r);
    w = r.right - r.left; h = r.bottom - r.top;
    sdc = GetDC(NULL);
    dc = CreateCompatibleDC(sdc);
    memset(&bi, 0, sizeof bi);
    bi.biSize = sizeof bi; bi.biWidth = w; bi.biHeight = h; bi.biPlanes = 1; bi.biBitCount = 24;
    bm = CreateDIBSection(dc, (BITMAPINFO *)&bi, DIB_RGB_COLORS, &bits, NULL, 0);
    SelectObject(dc, bm);
    BitBlt(dc, 0, 0, w, h, sdc, r.left, r.top, SRCCOPY);
    GdiFlush();
    bi.biSizeImage = (DWORD)(((w * 3 + 3) & ~3) * h);
    memset(&bf, 0, sizeof bf);
    bf.bfType = 0x4D42; bf.bfOffBits = sizeof bf + sizeof bi; bf.bfSize = bf.bfOffBits + bi.biSizeImage;
    if ((f = fopen(path, "wb")) != NULL) {
        fwrite(&bf, sizeof bf, 1, f); fwrite(&bi, sizeof bi, 1, f); fwrite(bits, bi.biSizeImage, 1, f);
        fclose(f);
    }
    DeleteDC(dc);
    ReleaseDC(NULL, sdc);
}

int main(int argc, char **argv)
{
    HWND d = NULL;
    HBRUSH b;
    LOGBRUSH lb;
    HDC mdc;

    if (argc < 2) return 2;
    is3_status_show(1, 1, "Test", argv[1], 0);
    pump(600);
    EnumWindows(find_dlg, (LPARAM)&d);
    CHECK(d != NULL, "DIALOG 7500 shown");
    if (d) {
        RECT cr;
        HDC dc;
        b = (HBRUSH)SendMessageA(d, WM_CTLCOLORDLG, 0, (LPARAM)d);
        CHECK(b && GetObjectA(b, sizeof lb, &lb) == sizeof lb && lb.lbColor == RGB(0xC0, 0xC0, 0xC0),
              "WM_CTLCOLORDLG -> #C0C0C0");
        mdc = CreateCompatibleDC(NULL);
        b = (HBRUSH)SendMessageA(d, WM_CTLCOLORSTATIC, (WPARAM)mdc, (LPARAM)GetDlgItem(d, 101));
        CHECK(b && GetBkColor(mdc) == RGB(0xC0, 0xC0, 0xC0), "WM_CTLCOLORSTATIC -> #C0C0C0 background");
        DeleteDC(mdc);
        CHECK(is3_w95_face() == RGB(0xC0, 0xC0, 0xC0) && is3_w95_shadow() == RGB(0x80, 0x80, 0x80),
              "gauge edge colors: face #C0C0C0, shadow #808080");
        GetClientRect(d, &cr);
        dc = GetDC(d);
        CHECK(GetPixel(dc, 2, cr.bottom - 2) == RGB(0xC0, 0xC0, 0xC0), "dialog face painted #C0C0C0");
        ReleaseDC(d, dc);
        if (argc > 2) save(d, argv[2]);
    }
    is3_status_hide();
    printf("%s (%d failure%s)\n", fails ? "FAILED" : "PASSED", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
