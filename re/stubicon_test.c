/* Harness: icon 7001 from the package's own setup program (setupres.c
 * is3_setupres_set_stub / is3_setupres_stub_icon; is3util.c
 * is3_pkg_switch_file).  Owner field round 3, 2026-11-16, Magaya: its
 * SETUP.EXE stub and _SETUP.DLL carry a later computer-with-CD icon; the
 * original draws its own module's 7001 (sub_5158 falls back from
 * _SETUP.DLL to hInstance, the stub), the port drew the repo SETUP.EXE's
 * disk icon.  Checks:
 *   - -is3pkg value parsing (quoted, unquoted, directory, absent);
 *   - the stub's 7001 loads from an NE stub and matches its pixels
 *     (rendered against the original repo setup.exe's 7001: they differ);
 *   - a PE (the launcher itself), a non-image and a missing file give NULL.
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -I../src32 -o stubicon.exe stubicon_test.c
 *     ../src32/setupres.c ../src32/ne2pe.c ../src32/is3util.c -lgdi32
 * usage: stubicon <package stub, e.g. Magaya's SETUP.EXE> <original setup.exe> <a PE exe> */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "setupres.h"
#include "is3util.h"

static int fails, total;

static void check(const char *what, int ok)
{
    total++;
    if (!ok) fails++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

/* 32x32 pixels of icon h drawn on gray; returns a checksum. */
static unsigned long render(HICON h)
{
    HDC sc = GetDC(NULL), dc = CreateCompatibleDC(sc);
    HBITMAP b = CreateCompatibleBitmap(sc, 32, 32), ob;
    RECT r = { 0, 0, 32, 32 };
    unsigned long sum = 0;
    int x, y;
    HBRUSH g = CreateSolidBrush(RGB(192, 192, 192));
    ob = (HBITMAP)SelectObject(dc, b);
    FillRect(dc, &r, g);
    DrawIconEx(dc, 0, 0, h, 32, 32, 0, NULL, DI_NORMAL);
    for (y = 0; y < 32; y++)
        for (x = 0; x < 32; x++)
            sum = sum * 31u + (unsigned long)GetPixel(dc, x, y);
    SelectObject(dc, ob);
    DeleteObject(b);
    DeleteObject(g);
    DeleteDC(dc);
    ReleaseDC(NULL, sc);
    return sum;
}

int main(int argc, char **argv)
{
    char f[MAX_PATH];
    HICON a, o;
    unsigned long sa = 0, so = 0;

    if (argc < 4) { printf("usage: stubicon <stub> <original setup.exe> <pe exe>\n"); return 2; }

    /* ---- -is3pkg value */
    check("pkg_switch_file quoted",
          is3_pkg_switch_file("-is3pkg\"C:\\A B\\IS_SETUP.EXE\" -s", f, sizeof f) &&
          !strcmp(f, "C:\\A B\\IS_SETUP.EXE"));
    check("pkg_switch_file any case, leading blanks",
          is3_pkg_switch_file("  -IS3Pkg\"D:\\SETUP.EXE\"", f, sizeof f) &&
          !strcmp(f, "D:\\SETUP.EXE"));
    check("pkg_switch_file blank after the switch: empty value, none",
          !is3_pkg_switch_file("/is3pkg C:\\P\\SETUP32.EXE", f, sizeof f) && !f[0]);
    check("pkg_switch_file unquoted value",
          is3_pkg_switch_file("/IS3PKGC:\\P\\SETUP32.EXE -x", f, sizeof f) &&
          !strcmp(f, "C:\\P\\SETUP32.EXE"));
    check("pkg_switch_file directory: none",
          !is3_pkg_switch_file("-is3pkg\"C:\\P\\\"", f, sizeof f) && !f[0]);
    check("pkg_switch_file absent", !is3_pkg_switch_file("-s -f\"x\"", f, sizeof f) && !f[0]);
    check("pkg_switch_file too long",
          !is3_pkg_switch_file("-is3pkg\"C:\\0123456789\\X.EXE\"", f, 8) && !f[0]);

    /* ---- the stub's icon */
    is3_setupres_set_stub(argv[1]);
    a = is3_setupres_stub_icon(7001, 32, 32);
    check("stub 7001 loads from the NE stub", a != NULL);
    check("stub has no 7002 (NULL, the animation stops)", is3_setupres_stub_icon(7002, 32, 32) == NULL);
    is3_setupres_set_stub(argv[2]);
    o = is3_setupres_stub_icon(7001, 32, 32);
    check("original setup.exe 7001 loads", o != NULL);
    if (a) sa = render(a);
    if (o) so = render(o);
    printf("     (checksums stub %08lX, original %08lX)\n", sa, so);
    check("the stub's icon is its own, not the original's", a && o && sa != so);
    if (a) DestroyIcon(a);
    if (o) DestroyIcon(o);

    is3_setupres_set_stub(argv[3]);
    check("a PE (the launcher) gives NULL", is3_setupres_stub_icon(7001, 32, 32) == NULL);
    is3_setupres_set_stub("C:\\no\\such\\SETUP.EXE");
    check("a missing stub gives NULL", is3_setupres_stub_icon(7001, 32, 32) == NULL);
    is3_setupres_set_stub("");
    check("no stub gives NULL", is3_setupres_stub_icon(7001, 32, 32) == NULL);

    printf("%d/%d passed\n", total - fails, total);
    return fails != 0;
}
