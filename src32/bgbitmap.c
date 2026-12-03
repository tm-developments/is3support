#include "bgbitmap.h"
#include "is3util.h"
#include "w95box.h"
#include "setupres.h"

#include <stdlib.h>
#include <string.h>

/* The package's background bitmap, as setup.exe v116 seg1 shows it.
 *
 *  sub_4458  which file.  GetDeviceCaps(screen) BITSPIXEL * PLANES <= 4
 *            (16 colors or fewer) tries setup16.bmp then setup.bmp,
 *            anything deeper setup.bmp then setup16.bmp, in the
 *            launcher's own directory.  The first that exists is loaded
 *            and the other is never tried, even if the load fails.  No
 *            16- / 32-bit platform test is involved.
 *  sub_5586  load: whole file into memory; "BM" or -8; biCompression != 0
 *            -> -16 (RLE refused); color table sized from biBitCount
 *            alone (1: 8, 4: 0x40, 8: 0x400, 24: 0, else -8 -- biClrUsed
 *            ignored, kept); an 8-bpp bitmap on an 8-bpp (palettized)
 *            screen gets a palette (sub_57A0); CreateDIBitmap(screen,
 *            CBM_INIT, DIB_RGB_COLORS) with that palette selected.
 *  sub_57A0  LOGPALETTE of 256: 10..245 = bitmap colors 0..235 (read at
 *            header + 0x28, PC_NOCOLLAPSE), 0..9 and 246..255 = the
 *            system palette's static entries.
 *  sub_483E  class LgoBitmapCls: CS_HREDRAW | CS_VREDRAW, no icon, no
 *            background brush, IDC_ARROW, 4 bytes of window extra.
 *  sub_475C  CreateWindow("LgoBitmapCls", "LgoBitmapWin", WS_POPUP |
 *            WS_CLIPSIBLINGS | WS_CLIPCHILDREN, centered, bitmap-sized,
 *            no owner), not shown here.
 *  0x48C0    WM_PAINT BitBlt at 0,0 with the palette selected (FALSE);
 *            WM_QUERYNEWPALETTE / WM_PALETTECHANGED (not from itself)
 *            reselect + realize and repaint if anything changed;
 *            WM_KEYUP Esc posts WM_COMMAND IDCANCEL to the dialog;
 *            WM_DESTROY deletes the bitmap and palette.
 *
 * Deviations, each deliberate:
 *  - The original reads the file into a GHND block of size + 10 and
 *    trusts the header; a short or truncated file makes it read past the
 *    data.  The port zero-pads the buffer far enough for every header
 *    and color-table read, and refuses (-8) a bitmap whose pixel data
 *    would run more than the original's 10 zero bytes past the end of
 *    the file, instead of handing CreateDIBitmap an out-of-bounds
 *    pointer.  Every file the original reads within its own block
 *    behaves the same (including biClrUsed < 256 bitmaps such as Full
 *    Tilt's, whose last row uses that slack).
 *  - The existence test is GetFileAttributesA (not a directory) rather
 *    than OpenFile(OF_EXIST), which is limited to 128-character paths.
 *  - The original's 0x9E-byte window block is never freed; the port
 *    frees its own at WM_DESTROY.  Not observable. */

struct bgblock {                 /* the 0x9E block */
    HBITMAP  hbm;                /* +0 / +0x6E[0] (bitmap kind) */
    HPALETTE hpal;               /* +4 */
    HWND     dlg;                /* [0xDE2], the Escape target */
    int      icon;               /* +2 kind (1 bitmap, 0 icon): here != 0 = icon */
    int      count;              /* +6 */
    int      index;              /* +8 */
    HICON    cur;                /* +0 (icon kind) */
    HICON    icons[IS3_LGO_MAXICONS];        /* +0x6E */
    unsigned char owned[IS3_LGO_MAXICONS];   /* port: may DestroyIcon */
    DWORD    tick;               /* +0x96 */
    HICON    stub_sm, stub_big;  /* port: the package stub's icon (RC43) */
};

/* sub_57A0 */
static HPALETTE make_palette(const BYTE *bih)
{
    LOGPALETTE *lp;
    HPALETTE pal;
    HDC dc;
    int i, j;

    lp = (LOGPALETTE *)calloc(1, sizeof(LOGPALETTE) +
                                 255 * sizeof(PALETTEENTRY));
    if (!lp) return NULL;
    for (j = 0, i = 10; j < 236; j++, i++) {
        const BYTE *q = bih + 0x28 + 4 * j;            /* RGBQUAD: B G R x */
        lp->palPalEntry[i].peRed   = q[2];
        lp->palPalEntry[i].peGreen = q[1];
        lp->palPalEntry[i].peBlue  = q[0];
        lp->palPalEntry[i].peFlags = PC_NOCOLLAPSE;
    }
    dc = GetDC(NULL);
    if (dc) {
        GetSystemPaletteEntries(dc, 0,   10, &lp->palPalEntry[0]);
        GetSystemPaletteEntries(dc, 246, 10, &lp->palPalEntry[246]);
        ReleaseDC(NULL, dc);
    }
    lp->palVersion    = 0x300;
    lp->palNumEntries = 0x100;
    pal = CreatePalette(lp);
    free(lp);
    return pal;
}

static DWORD rd32(const BYTE *p)
{
    return (DWORD)p[0] | ((DWORD)p[1] << 8) | ((DWORD)p[2] << 16) |
           ((DWORD)p[3] << 24);
}

static WORD rd16(const BYTE *p)
{
    return (WORD)(p[0] | (p[1] << 8));
}

/* sub_5586.  Zero padding behind the file data: header (40) plus the
 * largest color table (0x400), so every read the original makes lands
 * inside the buffer. */
#define PAD (14 + 40 + 0x400 + 16)

static int load_file(const char *path, HBITMAP *hbm, HPALETTE *hpal)
{
    HANDLE f;
    DWORD size, got, table, bisize;
    BYTE *buf, *data, *bih;
    long long w, h, stride;
    unsigned long long off, need;
    WORD bpp;
    HDC dc;
    HPALETTE old = NULL;
    int palettized;

    f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return -2;
    size = GetFileSize(f, NULL);
    if (size == INVALID_FILE_SIZE || size > 0x7FFFFFFFUL - PAD) {
        CloseHandle(f);
        return -1;
    }
    /* Read at +2 so the BITMAPINFOHEADER (file offset 14) is 4-aligned. */
    buf = (BYTE *)calloc(1, (size_t)size + 2 + PAD);
    if (!buf) { CloseHandle(f); return -1; }
    data = buf + 2;
    if (!ReadFile(f, data, size, &got, NULL)) got = 0;
    CloseHandle(f);
    size = got;                                  /* _hread's count */

    if (data[0] != 'B' || data[1] != 'M') { free(buf); return -8; }
    bih = data + 14;
    if (rd32(bih + 0x10)) { free(buf); return -16; }     /* biCompression */

    bpp = rd16(bih + 0x0E);
    switch (bpp) {
    case 1:  table = 8;     break;
    case 4:  table = 0x40;  break;
    case 8:  table = 0x400; break;
    case 24: table = 0;     break;
    default: free(buf); return -8;
    }
    bisize = rd32(bih);

    /* Port bound check (see the header comment).  The original's block
     * is the file size + 10 bytes, zeroed (GHND), so reads up to 10 bytes
     * past the data are part of its normal behavior.  Full Tilt's
     * SETUP.BMP (8 bpp, biClrUsed 255, pixels at 1074) relies on it: the
     * fixed 0x400 color table puts the pixels at 1078 and the last row
     * ends 2 bytes past the file.  Field report 2026-11-12: refusing that
     * hid a bitmap the original shows.  PAD > 10, so it stays in bounds. */
#define ORIG_SLACK 10
    w = (long)rd32(bih + 4);
    h = (long)rd32(bih + 8);
    if (h < 0) h = -h;
    stride = ((w * bpp + 31) / 32) * 4;
    off  = 14ULL + bisize + table;
    need = (w > 0 && h > 0) ? (unsigned long long)(stride * h) : 0ULL;
    if (w <= 0 || h <= 0 || off > (unsigned long long)size + ORIG_SLACK ||
        need > (unsigned long long)size + ORIG_SLACK - off) {
        free(buf);
        return -8;
    }

    dc = GetDC(NULL);
    if (!dc) { free(buf); return -2; }
    palettized = GetDeviceCaps(dc, BITSPIXEL) == 8;
    if (bpp == 8 && palettized) {
        *hpal = make_palette(bih);
        if (*hpal) {
            old = SelectPalette(dc, *hpal, FALSE);
            RealizePalette(dc);
        }
    }
    *hbm = CreateDIBitmap(dc, (const BITMAPINFOHEADER *)(const void *)bih,
                          CBM_INIT, data + off,
                          (const BITMAPINFO *)(const void *)bih,
                          DIB_RGB_COLORS);
    if (bpp == 8 && palettized && old) SelectPalette(dc, old, FALSE);
    ReleaseDC(NULL, dc);
    free(buf);
    return 0;
}

static int file_exists(const char *path)          /* sub_589A */
{
    DWORD a = GetFileAttributesA(path);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

/* sub_4458 */
int is3_bgbmp_load(const char *dir, HBITMAP *hbm, HPALETTE *hpal,
                   char *used, size_t usedcap)
{
    static const char *const deep[2] = { "setup.bmp",   "setup16.bmp" };
    static const char *const low[2]  = { "setup16.bmp", "setup.bmp"   };
    const char *const *order;
    char path[MAX_PATH];
    HDC dc;
    int lowcolor = 0, k;

    *hbm = NULL;
    *hpal = NULL;
    if (used && usedcap) used[0] = '\0';

    dc = GetDC(NULL);
    if (dc) {
        int bits = GetDeviceCaps(dc, BITSPIXEL);
        int planes = GetDeviceCaps(dc, PLANES);
        lowcolor = planes * bits <= 4;           /* [0xDDE] */
        ReleaseDC(NULL, dc);
    }
    order = lowcolor ? low : deep;

    for (k = 0; k < 2; k++) {
        if (!is3_path_join(path, sizeof path, dir, order[k])) continue;
        if (file_exists(path)) {
            if (used && usedcap) lstrcpynA(used, path, (int)usedcap);
            return load_file(path, hbm, hpal);
        }
    }
    return -2;
}

/* sub_4A0E, bitmap kind */
static void paint(HDC dc, const struct bgblock *b)
{
    HPALETTE old = NULL;
    HBITMAP oldbm;
    HDC mem;
    BITMAP bm;

    if (b->icon) {                               /* icon kind: 0x4AA4 */
        if (b->cur) DrawIcon(dc, 0, 0, b->cur);
        return;
    }
    if (!b->hbm) return;
    if (b->hpal) {
        old = SelectPalette(dc, b->hpal, FALSE);
        RealizePalette(dc);
    }
    mem = CreateCompatibleDC(dc);
    if (mem) {
        memset(&bm, 0, sizeof bm);
        GetObjectA(b->hbm, (int)sizeof bm, &bm);
        oldbm = (HBITMAP)SelectObject(mem, b->hbm);
        BitBlt(dc, 0, 0, bm.bmWidth, bm.bmHeight, mem, 0, 0, SRCCOPY);
        SelectObject(mem, oldbm);
        DeleteDC(mem);
    }
    if (old) SelectPalette(dc, old, FALSE);
}

/* LOGOBWNDPROC, 0x48C0 */
static LRESULT CALLBACK bgproc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    struct bgblock *b = (struct bgblock *)GetWindowLongPtrA(h, 0);

    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        if (b && dc) paint(dc, b);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_DESTROY:                              /* sub_4AB6 */
        if (!b) break;
        {
            /* Every frame: DestroyIcon for the icon kind.  PORT
             * DEVIATION, not observable: only icons the port created
             * (the package's, CreateIconFromResourceEx); a shared
             * LoadIcon one must not be destroyed on Win32. */
            int i;
            for (i = 0; i < b->count; i++)
                if (b->icons[i] && b->owned[i]) DestroyIcon(b->icons[i]);
        }
        if (b->stub_sm)  DestroyIcon(b->stub_sm);
        if (b->stub_big) DestroyIcon(b->stub_big);
        if (b->hbm)  DeleteObject(b->hbm);
        if (b->hpal) DeleteObject(b->hpal);
        SetWindowLongPtrA(h, 0, 0);
        free(b);
        return 0;
    case WM_KEYUP:
        if (wp == VK_ESCAPE && b && b->dlg)
            PostMessageA(b->dlg, WM_COMMAND, IDCANCEL, 0);
        break;
    case WM_PALETTECHANGED:
        if ((HWND)wp == h) return 0;
        /* fall through */
    case WM_QUERYNEWPALETTE:
        if (b && b->hpal) {
            HDC dc = GetDC(h);
            UINT n = 0;
            if (dc) {
                SelectPalette(dc, b->hpal, FALSE);   /* never reselected */
                n = RealizePalette(dc);
                ReleaseDC(h, dc);
            }
            if (n && n != GDI_ERROR && (dc = GetDC(h)) != NULL) {
                paint(dc, b);
                ReleaseDC(h, dc);
            }
            return 0;
        }
        break;
    }
    return DefWindowProcA(h, msg, wp, lp);
}

/* sub_483E */
int is3_bgbmp_register(HINSTANCE inst)
{
    WNDCLASSA wc;

    if (GetClassInfoA(inst, IS3_BGBMP_CLASS, &wc)) return 1;
    memset(&wc, 0, sizeof wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = bgproc;
    wc.cbClsExtra    = 4;
    wc.cbWndExtra    = (int)sizeof(LONG_PTR);
    wc.hInstance     = inst;
    wc.hIcon         = NULL;
    wc.hCursor       = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.lpszMenuName  = NULL;
    wc.lpszClassName = IS3_BGBMP_CLASS;
    return RegisterClassA(&wc) != 0;
}

/* sub_475C */
HWND is3_bgbmp_create(HINSTANCE inst, HBITMAP hbm, HPALETTE hpal, HWND dlg)
{
    struct bgblock *b;
    BITMAP bm;
    HWND h;
    int x, y;

    if (!hbm) return NULL;
    b = (struct bgblock *)calloc(1, sizeof *b);
    if (!b) return NULL;
    memset(&bm, 0, sizeof bm);
    GetObjectA(hbm, (int)sizeof bm, &bm);
    x = (GetSystemMetrics(SM_CXSCREEN) - bm.bmWidth)  / 2;
    y = (GetSystemMetrics(SM_CYSCREEN) - bm.bmHeight) / 2;
    h = CreateWindowA(IS3_BGBMP_CLASS, IS3_BGBMP_TITLE,
                      WS_POPUP | WS_CLIPSIBLINGS | WS_CLIPCHILDREN,
                      x, y, bm.bmWidth, bm.bmHeight,
                      NULL, NULL, inst, NULL);
    if (!h) { free(b); return NULL; }
    /* PORT DEVIATION, cosmetic (owner 2026-11-14): no compositor fade on
     * the background bitmap, so it appears and goes at once as on
     * Windows 95 (w95box.c; nothing on XP). */
    w95_no_fade(h);
    b->hbm  = hbm;
    b->hpal = hpal;
    b->dlg  = dlg;
    SetWindowLongPtrA(h, 0, (LONG_PTR)b);
    /* RC43 (owner, RC42 Sandbox: Mr. Photo's taskbar button showed the
     * standard setup icon while its DIALOG 7500 showed the package's hat;
     * Magaya, with no SETUP.BMP, showed its own icon).  The original's
     * class has no icon (sub_483E), so Windows 95 gave this window's
     * button the 16-bit SETUP.EXE's own icon: the package's stub, whose
     * icon may differ from the original's (setupres.c).  Without a stub
     * icon, the launcher's own (w95box.c w95_default_icon), as before. */
    b->stub_big = is3_setupres_stub_icon(7001, GetSystemMetrics(SM_CXICON),
                                         GetSystemMetrics(SM_CYICON));
    b->stub_sm  = is3_setupres_stub_icon(7001, GetSystemMetrics(SM_CXSMICON),
                                         GetSystemMetrics(SM_CYSMICON));
    if (b->stub_big) SendMessageA(h, WM_SETICON, ICON_BIG, (LPARAM)b->stub_big);
    if (b->stub_sm || b->stub_big)
        SendMessageA(h, WM_SETICON, ICON_SMALL, (LPARAM)(b->stub_sm ? b->stub_sm : b->stub_big));
    return h;
}

/* sub_3DC4 0x3E40..0x3EB6, after sub_4250 found at least one icon:
 * CreateWindow("LgoBitmapCls", "LgoBitmapWin", WS_CHILD, x, y,
 * SM_CXICON, SM_CYICON, hDlg, 7201, hInst, block), then
 * SetWindowLong(h, 0, block).  sub_4250 set index 0, the current frame
 * to icons[0] and the tick to GetTickCount(). */
HWND is3_lgoicon_create(HINSTANCE inst, HWND dlg, int x, int y,
                        const HICON *icons, const unsigned char *owned,
                        int count)
{
    struct bgblock *b;
    HWND h;
    int i;

    if (count <= 0 || count > IS3_LGO_MAXICONS || !icons) return NULL;
    b = (struct bgblock *)calloc(1, sizeof *b);
    if (!b) return NULL;
    h = CreateWindowA(IS3_BGBMP_CLASS, IS3_BGBMP_TITLE, WS_CHILD,
                      x, y, GetSystemMetrics(SM_CXICON),
                      GetSystemMetrics(SM_CYICON), dlg,
                      (HMENU)(ULONG_PTR)IS3_ID_LGOICON, inst, NULL);
    if (!h) { free(b); return NULL; }
    b->icon  = 1;
    b->count = count;
    for (i = 0; i < count; i++) {
        b->icons[i] = icons[i];
        b->owned[i] = (unsigned char)(owned && owned[i]);
    }
    b->index = 0;
    b->cur   = b->icons[0];
    b->tick  = GetTickCount();
    b->dlg   = NULL;      /* a child: never focused, Escape goes nowhere */
    SetWindowLongPtrA(h, 0, (LONG_PTR)b);
    return h;
}

/* sub_42E0 0x434E..0x43F7 and sub_4B4E. */
void is3_lgoicon_step(HWND h)
{
    struct bgblock *b;
    DWORD now;
    HDC dc;
    HRGN rgn;

    if (!h || !IsWindow(h)) return;
    b = (struct bgblock *)GetWindowLongPtrA(h, 0);
    if (!b || !b->icon) return;
    /* 0x43A2: GetTickCount() > tick + 90, unsigned 32-bit.  The
     * original compares the sum without wrap handling, so its icon could
     * stop for good when the tick wrapped (49.7 days of uptime); the
     * elapsed time below is wrap-safe (fix, same 90 ms otherwise). */
    now = GetTickCount();
    if (now - b->tick <= 0x5A) return;
    if (++b->index >= b->count) b->index = 0;      /* 0x43BE: jg keeps */
    b->cur  = b->icons[b->index];
    b->tick = GetTickCount();
    /* sub_4B4E: GetDC; SelectClipRgn(CreateRectRgn(22, 20, 30, 25));
     * DrawIcon at 0,0; ReleaseDC; DeleteObject.  Only that patch is
     * redrawn: the frames of the copies that have two (Full Tilt, RDL1:
     * 7001 / 7002) differ in three pixels there, (23..25, 21). */
    dc = GetDC(h);
    if (!dc) return;
    rgn = CreateRectRgn(0x16, 0x14, 0x1E, 0x19);
    if (rgn) SelectClipRgn(dc, rgn);
    paint(dc, b);
    ReleaseDC(h, dc);
    if (rgn) DeleteObject(rgn);
}
