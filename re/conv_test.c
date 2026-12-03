/* Harness for Path B's converter modules (2026-11-12): dclimp.c,
 * is3libw.c, ne2pe.c.  Real Win32 checks, run natively on Windows:
 *   1. dcl_implode -> dcl_explode round trip on synthetic data and on
 *      every file given with -f;
 *   2. ne2pe_convert an NE _ISRES.DLL, write the PE, LoadLibrary it, and
 *      have Windows itself judge the result: CreateDialogParam on every
 *      DIALOG (control count must match the template), LoadString on
 *      every string (must equal the NE Pascal string), LoadBitmap on
 *      every BITMAP, LoadImage on every GROUP_ICON;
 *   3. is3libw_build -> is3lib_parse -> is3lib_extract round trip.
 * Build (from src32): gcc -std=c99 -Wall -Wextra -Wconversion -m32
 *   -I. -o conv_test.exe ../re/conv_test.c blast.c is3lib.c dclimp.c
 *   is3libw.c ne2pe.c -lgdi32 -luser32
 * usage: conv_test <NE _ISRES.DLL> <out.dll> [-f file...] */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "blast.h"
#include "dclimp.h"
#include "is3lib.h"
#include "is3libw.h"
#include "ne2pe.h"

static int fails, oks;
#define CHECK(c, ...) do { if (c) oks++; else { printf("FAIL "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static int a2w(const char *s, size_t n, unsigned short *o, size_t cap)
{
    int k = MultiByteToWideChar(CP_ACP, 0, s, (int)n, (LPWSTR)o, (int)cap);
    return (n && !k) ? -1 : k;
}

static unsigned char *slurp(const char *p, size_t *n)
{
    FILE *f = fopen(p, "rb"); long l; unsigned char *b;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); l = ftell(f); rewind(f);
    b = malloc((size_t)l + 1);
    if (b && fread(b, 1, (size_t)l, f) != (size_t)l) { free(b); b = NULL; }
    fclose(f); *n = (size_t)l; return b;
}

static int roundtrip(const unsigned char *d, size_t n, const char *what)
{
    size_t cap = DCL_IMPLODE_BOUND(n), cl = 0, ol = 0;
    unsigned char *c = malloc(cap), *o = malloc(n + 1);
    int ok = c && o && dcl_implode(d, n, c, cap, &cl) == 0
          && dcl_explode(c, cl, o, n + 1, &ol) == DCL_OK && ol == n
          && !memcmp(o, d, n);
    CHECK(ok, "implode round trip: %s", what);
    if (ok) printf("ok   implode %-28s %8lu -> %8lu\n", what, (unsigned long)n, (unsigned long)cl);
    free(c); free(o);
    return ok;
}

static INT_PTR CALLBACK dproc(HWND h, UINT m, WPARAM w, LPARAM l)
{ (void)h; (void)w; (void)l; return m == WM_INITDIALOG; }

static BOOL CALLBACK count_child(HWND h, LPARAM l)
{ if (GetParent(h) == (HWND)((void **)l)[1]) (*(int *)((void **)l)[0])++; return TRUE; }

int main(int argc, char **argv)
{
    unsigned char *ne, *pe;
    size_t nen, pen;
    ne2pe_list L;
    HMODULE mod;
    int i, ndlg = 0, nstr = 0, nbmp = 0, nico = 0;

    if (argc < 3) { fprintf(stderr, "usage: conv_test <NE dll> <out.dll> [-f files]\n"); return 2; }

    /* 1. implode */
    {
        static unsigned char z[70000], r[70000], t[70000];
        unsigned s = 12345;
        for (i = 0; i < 70000; i++) { s = s * 1103515245u + 12345u; r[i] = (unsigned char)(s >> 16); }
        for (i = 0; i < 70000; i++) t[i] = (unsigned char)("the quick brown fox "[i % 20] ^ (i % 977 == 0));
        roundtrip(z, 0, "empty");
        roundtrip(z, 1, "one byte");
        roundtrip(z, sizeof z, "70000 zeros");
        roundtrip(r, sizeof r, "70000 random");
        roundtrip(t, sizeof t, "70000 periodic text");
        for (i = 3; i < argc; i++) {
            size_t n; unsigned char *b;
            if (!strcmp(argv[i], "-f")) continue;
            b = slurp(argv[i], &n);
            if (b) { roundtrip(b, n, strrchr(argv[i], '/') ? strrchr(argv[i], '/') + 1 : argv[i]); free(b); }
        }
    }

    /* 2. NE -> PE, judged by Windows */
    ne = slurp(argv[1], &nen);
    if (!ne) { printf("FAIL cannot read %s\n", argv[1]); return 1; }
    memset(&L, 0, sizeof L);
    CHECK(ne2pe_convert(ne, nen, a2w, &L) == 0, "ne2pe_convert: %s", L.log);
    printf("conversion log:\n%s", L.log);
    CHECK(ne2pe_write_dll(&L, &pe, &pen) == 0, "write dll");
    {
        FILE *f = fopen(argv[2], "wb");
        fwrite(pe, 1, pen, f); fclose(f);
    }
    mod = LoadLibraryA(argv[2]);
    CHECK(mod != NULL, "LoadLibrary %s (error %lu)", argv[2], GetLastError());
    if (!mod) return 1;
    for (i = 0; i < L.count; i++) {
        const ne2pe_res *r = &L.r[i];
        if (r->type.is_name || r->name.is_name) continue;
        if (r->type.id == 5) {
            /* WS_CHILD templates (the engine's panes) need a parent */
            unsigned long st = (unsigned long)r->data[0] | ((unsigned long)r->data[1] << 8)
                             | ((unsigned long)r->data[2] << 16) | ((unsigned long)r->data[3] << 24);
            static HWND parent;
            HWND h;
            if (!parent) parent = CreateWindowA("STATIC", "", WS_POPUP, 0, 0, 800, 600, NULL, NULL, NULL, NULL);
            h = CreateDialogParamA(mod, MAKEINTRESOURCEA(r->name.id),
                                   (st & WS_CHILD) ? parent : NULL, dproc, 0);
            int want = r->data[8] | (r->data[9] << 8), got = 0;
            void *ctx[2]; ctx[0] = &got; ctx[1] = h;
            CHECK(h != NULL, "CreateDialog %u (error %lu)", r->name.id, GetLastError());
            if (h) {
                EnumChildWindows(h, count_child, (LPARAM)ctx);
                CHECK(got == want, "dialog %u: %d controls, template says %d", r->name.id, got, want);
                DestroyWindow(h);
            }
            ndlg++;
        } else if (r->type.id == 2) {
            HBITMAP b = LoadBitmapA(mod, MAKEINTRESOURCEA(r->name.id));
            CHECK(b != NULL, "LoadBitmap %u", r->name.id);
            if (b) DeleteObject(b);
            nbmp++;
        } else if (r->type.id == 14) {
            HICON ic = (HICON)LoadImageA(mod, MAKEINTRESOURCEA(r->name.id), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
            CHECK(ic != NULL, "LoadImage icon %u", r->name.id);
            if (ic) DestroyIcon(ic);
            nico++;
        }
    }
    /* strings: walk the NE string blocks directly and compare */
    {
        unsigned long h = (unsigned long)ne[0x3C] | ((unsigned long)ne[0x3D] << 8);
        size_t tab = h + (size_t)(ne[h + 0x24] | (ne[h + 0x25] << 8)), p = tab + 2;
        unsigned shift = ne[tab] | (unsigned)(ne[tab + 1] << 8);
        for (;;) {
            unsigned tid = ne[p] | (unsigned)(ne[p + 1] << 8), cnt = ne[p + 2] | (unsigned)(ne[p + 3] << 8), k;
            if (!tid) break;
            p += 8;
            for (k = 0; k < cnt; k++, p += 12) {
                size_t off = (size_t)(ne[p] | (ne[p + 1] << 8)) << shift;
                unsigned rid = (ne[p + 6] | (unsigned)(ne[p + 7] << 8)) & 0x7FFF, j;
                if (tid != 0x8006) continue;
                for (j = 0; j < 16; j++) {
                    unsigned n = ne[off++];
                    char got[512];
                    int gl = LoadStringA(mod, (rid - 1) * 16 + j, got, sizeof got);
                    if (n) {
                        CHECK(gl == (int)n && !memcmp(got, ne + off, n),
                              "string %u: \"%.*s\" vs \"%s\"", (rid - 1) * 16 + j, (int)n, ne + off, got);
                        nstr++;
                    } else {
                        CHECK(gl == 0, "string %u should be empty", (rid - 1) * 16 + j);
                    }
                    off += n;
                }
            }
        }
    }
    printf("ok   Windows accepted %d dialogs, %d strings, %d bitmaps, %d icons\n",
           ndlg, nstr, nbmp, nico);

    /* 3. archive round trip */
    {
        is3libw_member m[2];
        unsigned char *a; size_t al; is3lib_archive ar;
        memset(m, 0, sizeof m);
        strcpy(m[0].name, "_ISRES.DLL"); m[0].data = pe; m[0].size = pen; m[0].attrib = 0x20;
        m[0].ver_ms = 0x00030000; m[0].ver_ls = 0x00510000; m[0].dosdate = 0x2096; m[0].dostime = 0x8356;
        strcpy(m[1].name, "BCWDEF.OBR"); m[1].data = ne; m[1].size = 247; m[1].attrib = 0x20;
        CHECK(is3libw_build(m, 2, 0x2099, 0x8C86, &a, &al) == 0, "build archive");
        CHECK(is3lib_parse(a, al, &ar) == IS3LIB_OK && ar.count == 2, "archive parses");
        for (i = 0; i < 2; i++) {
            unsigned char *o = malloc(m[i].size);
            CHECK(is3lib_extract(a, al, &ar.file[i], o, m[i].size) == IS3LIB_OK &&
                  !memcmp(o, m[i].data, m[i].size), "member %d round trip", i);
            free(o);
        }
        CHECK(ar.file[0].ver_ms == 0x00030000 && ar.file[0].ver_ls == 0x00510000 &&
              ar.file[0].dostime == (0x2096UL | (0x8356UL << 16)) && ar.file[0].attrib == 0x20,
              "member metadata read back");
        CHECK(is3lib_engine_compat(a, al, &ar) == IS3LIB_COMPAT_OK, "engine compat OK on new archive");
        free(a);
    }
    printf("\n%d ok, %d failed\n", oks, fails);
    return fails ? 1 : 0;
}
