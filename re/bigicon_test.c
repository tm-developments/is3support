/* bigicon_test.c -- setup32.exe's icon 7001 with the large sizes added
 * (owner 2026-11-17, re/iconscale.py): nothing that loads it at 16 or 32
 * px may change, and the new sizes must be what Windows picks for them.
 *
 * Checks, old = a setup32.exe built before the change (one 32 px image),
 * new = the current build:
 *   A  new's group has 7 images: the original 32 px 4 bpp (byte-identical
 *      to old's), then at 32 bpp 16 px (Windows' own shrink of the
 *      original, reproduced), the original's pixels at 32 px, 48, 64,
 *      128, 256.
 *   B  LookupIconIdFromDirectoryEx in new: each size picks its own 32-bpp
 *      image (Windows ranks color depth above size: with only the 4-bpp
 *      original at 32 px, it took the 48 px image for 16 and 32 too).
 *   C  LoadIcon and LoadImage at 16 and 32 px drawn into a 32-bpp DIB on
 *      white and on black: new pixel-identical to old (color bytes).
 *      20 and 24 px are reported, not checked: only Explorer asks for
 *      them (small views at 125-150 %); Windows now shrinks the same
 *      original pixels from a 32-bpp source, smoothly, where it shrank
 *      the 4-bpp one by sampling.  Our DPI-unaware windows use 16 / 32.
 *   D  LoadImage at 48 / 64 / 128 / 256 px: an icon of that size drawn
 *      exactly as the original 32 px scaled up by nearest neighbor
 *      (owner 2026-11-17: xBR images discarded), on white and on black.
 *
 * Build (from src32):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -o ../re/bigicon.exe ../re/bigicon_test.c -lgdi32
 * usage: bigicon <old setup32.exe> <new setup32.exe>   (project folder) */
#include <windows.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_ok, g_fail;

static void check(int cond, const char *what)
{
    printf("  %s  %s\n", cond ? "ok  " : "FAIL", what);
    if (cond) g_ok++; else g_fail++;
}

#pragma pack(push, 2)
typedef struct { BYTE w, h, cc, res; WORD planes, bpp; DWORD bytes; WORD id; } GRPENT;
typedef struct { WORD res, type, count; GRPENT e[1]; } GRPDIR;
#pragma pack(pop)

static const GRPDIR *group(HMODULE m, DWORD *size)
{
    HRSRC r = FindResourceA(m, MAKEINTRESOURCEA(7001), (LPCSTR)RT_GROUP_ICON);
    if (!r) return NULL;
    *size = SizeofResource(m, r);
    return (const GRPDIR *)LockResource(LoadResource(m, r));
}

static const BYTE *image(HMODULE m, WORD id, DWORD *size)
{
    HRSRC r = FindResourceA(m, MAKEINTRESOURCEA(id), (LPCSTR)RT_ICON);
    if (!r) return NULL;
    *size = SizeofResource(m, r);
    return (const BYTE *)LockResource(LoadResource(m, r));
}

/* Draw an icon at n x n on a solid background; returns a malloc'd copy
 * of the 32-bpp pixels. */
static DWORD *draw(HICON ic, int n, COLORREF bg)
{
    BITMAPINFO bi;
    void *bits;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = n;
    bi.bmiHeader.biHeight = -n;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    HDC dc = CreateCompatibleDC(NULL);
    HBITMAP bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    HGDIOBJ old = SelectObject(dc, bm);
    RECT rc = { 0, 0, n, n };
    HBRUSH br = CreateSolidBrush(bg);
    FillRect(dc, &rc, br);
    DeleteObject(br);
    DrawIconEx(dc, 0, 0, ic, n, n, 0, NULL, DI_NORMAL);
    GdiFlush();
    DWORD *copy = malloc((size_t)n * n * 4);
    memcpy(copy, bits, (size_t)n * n * 4);
    SelectObject(dc, old);
    DeleteObject(bm);
    DeleteDC(dc);
    return copy;
}

static int same_drawing(HICON a, HICON b, int n)
{
    int same = 1;
    COLORREF bgs[2] = { RGB(255, 255, 255), RGB(0, 0, 0) };
    for (int k = 0; k < 2; k++) {
        DWORD *pa = draw(a, n, bgs[k]), *pb = draw(b, n, bgs[k]);
        /* Color only: an alpha icon's draw also writes the DIB's alpha
         * byte, a mask icon's does not; the screen never shows it. */
        int diff = 0;
        for (int i = 0; i < n * n; i++)
            if ((pa[i] ^ pb[i]) & 0xFFFFFF) diff++;
        if (diff) {
            printf("        (%d px, background %06lX: %d pixels differ)\n", n, (unsigned long)bgs[k], diff);
            same = 0;
        }
        free(pa);
        free(pb);
    }
    return same;
}

static int icon_size(HICON ic)
{
    ICONINFO ii;
    BITMAP bm;
    if (!ic || !GetIconInfo(ic, &ii)) return -1;
    GetObject(ii.hbmMask, sizeof bm, &bm);
    if (ii.hbmColor) DeleteObject(ii.hbmColor);
    DeleteObject(ii.hbmMask);
    return bm.bmWidth;
}

int main(int argc, char **argv)
{
    char msg[160];
    if (argc != 3) {
        printf("usage: bigicon <old setup32.exe> <new setup32.exe>\n");
        return 2;
    }
    /* As a data file: LoadIcon / LoadImage accept such a handle; nothing
     * of the launcher runs. */
    HMODULE mo = LoadLibraryExA(argv[1], NULL, LOAD_LIBRARY_AS_DATAFILE);
    if (!mo) {
        printf("cannot load %s (%lu)\n", argv[1], GetLastError());
        return 2;
    }
    HMODULE mn = LoadLibraryExA(argv[2], NULL, LOAD_LIBRARY_AS_DATAFILE);
    if (!mn) {
        printf("cannot load %s (%lu)\n", argv[2], GetLastError());
        return 2;
    }

    printf("A  group and the original image\n");
    DWORD gso, gsn;
    const GRPDIR *go = group(mo, &gso), *gn = group(mn, &gsn);
    check(go && go->count == 1 && go->e[0].w == 32 && go->e[0].bpp == 4, "old: one 32 px 4-bpp image");
    int want[7] = { 32, 16, 32, 48, 64, 128, 256 };
    int shape = gn && gn->count == 7 && gn->e[0].bpp == 4;
    for (int i = 0; shape && i < 7; i++) {
        if (i && gn->e[i].bpp != 32) shape = 0;
        int w = gn->e[i].w ? gn->e[i].w : 256;
        if (w != want[i]) shape = 0;
    }
    check(shape, "new: 32 (4 bpp); 16, 32, 48, 64, 128, 256 px (32 bpp)");
    if (go && gn) {
        DWORD so, sn;
        const BYTE *io = image(mo, go->e[0].id, &so), *in = image(mn, gn->e[0].id, &sn);
        check(io && in && so == sn && !memcmp(io, in, so), "new 32 px image byte-identical to old's");
        check(!memcmp(&go->e[0], &gn->e[0], offsetof(GRPENT, id)), "same directory entry for it");
    }

    printf("B  which image Windows picks (LookupIconIdFromDirectoryEx)\n");
    if (gn) {
        int sizes[7] = { 16, 24, 32, 48, 64, 128, 256 };
        for (int i = 0; i < 7; i++) {
            int id = LookupIconIdFromDirectoryEx((PBYTE)gn, TRUE, sizes[i], sizes[i], LR_DEFAULTCOLOR);
            int want_px = sizes[i] == 24 ? 32 : sizes[i], expect = 0;
            for (int j = 1; j < 7 && !expect; j++)
                if ((gn->e[j].w ? gn->e[j].w : 256) == want_px) expect = gn->e[j].id;
            snprintf(msg, sizeof msg, "%d px -> image %d (expect %d)", sizes[i], id, expect);
            check(id == expect, msg);
        }
    }

    printf("C  16 and 32 px drawings unchanged\n");
    {
        HICON a = LoadIconA(mo, MAKEINTRESOURCEA(7001)), b = LoadIconA(mn, MAKEINTRESOURCEA(7001));
        int n = GetSystemMetrics(SM_CXICON);
        snprintf(msg, sizeof msg, "LoadIcon (%d px) same pixels", n);
        check(a && b && icon_size(b) == n && same_drawing(a, b, n), msg);
        int small[4] = { 16, 32, 20, 24 };
        for (int i = 0; i < 4; i++) {
            HICON x = LoadImageA(mo, MAKEINTRESOURCEA(7001), IMAGE_ICON, small[i], small[i], 0);
            HICON y = LoadImageA(mn, MAKEINTRESOURCEA(7001), IMAGE_ICON, small[i], small[i], 0);
            if (i >= 2) {
                printf("  info  LoadImage %d px (Explorer only): %s\n", small[i],
                       same_drawing(x, y, small[i]) ? "same pixels" : "drawn differently");
            } else {
                snprintf(msg, sizeof msg, "LoadImage %d px same pixels (white and black)", small[i]);
                check(x && y && same_drawing(x, y, small[i]), msg);
            }
            DestroyIcon(x);
            DestroyIcon(y);
        }
    }

    printf("D  large sizes: their own images, the original scaled up by nearest neighbor\n");
    {
        int big[4] = { 48, 64, 128, 256 };
        HICON o32 = LoadImageA(mo, MAKEINTRESOURCEA(7001), IMAGE_ICON, 32, 32, 0);
        for (int i = 0; i < 4; i++) {
            int n = big[i];
            HICON y = LoadImageA(mn, MAKEINTRESOURCEA(7001), IMAGE_ICON, n, n, 0);
            int diff = 0;
            COLORREF bgs[2] = { RGB(255, 255, 255), RGB(0, 0, 0) };
            for (int k = 0; y && o32 && k < 2; k++) {
                DWORD *pa = draw(o32, 32, bgs[k]), *pb = draw(y, n, bgs[k]);
                for (int oy = 0; oy < n; oy++)
                    for (int ox = 0; ox < n; ox++) {
                        int sx = (2 * ox + 1) * 32 / (2 * n), sy = (2 * oy + 1) * 32 / (2 * n);
                        if ((pa[sy * 32 + sx] ^ pb[oy * n + ox]) & 0xFFFFFF) diff++;
                    }
                free(pa);
                free(pb);
            }
            if (diff) printf("        (%d px: %d pixels differ from the original's blocks)\n", n, diff);
            snprintf(msg, sizeof msg, "%d px: %d px icon, exactly the original's pixels in blocks "
                     "(white and black)", n, icon_size(y));
            check(y && o32 && icon_size(y) == n && !diff, msg);
            DestroyIcon(y);
        }
        DestroyIcon(o32);
    }

    printf("\n%d ok, %d FAIL\n", g_ok, g_fail);
    return g_fail != 0;
}
