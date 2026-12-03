#include "gauge.h"
#include "statusdlg.h"      /* IS3_STR_PERCENT */
#include <string.h>
#include "setupres.h"

/* Exactly one %d conversion ("%%" is a literal). */
static int one_percent_d(const char *f)
{
    int n = 0;
    for (; *f; f++) {
        if (*f != '%') continue;
        if (f[1] == '%') { f++; continue; }
        if (f[1] != 'd') return 0;
        n++;
        f++;
    }
    return n == 1;
}

/* ISBarCls, ported from setup.exe v116 seg1.  See re/FINDINGS.md,
 * "the bootstrap dialog's progress gauge".
 *
 *  sub_6046  RegisterClass once ([0xF1C]): style CS_HREDRAW|CS_VREDRAW,
 *            cbWndExtra 0x14, IDC_ARROW, no icon, no background brush.
 *  0x60FC    window proc.  Window longs:
 *              0x00  show-text flag          (WM_CREATE: 0)
 *              0x04  bar color              (WM_CREATE: 0x00800000)
 *              0x08  percent                 (WM_CREATE: 0)
 *              0x0C  font                    (WM_CREATE: 0)
 *              0x10  text color             (WM_CREATE: 0x00FFFFFF)
 *  0x62A4    paint(hwnd, hdc, edge, old): client rect, optional sunken
 *            edge (0x63AA), InflateRect -2, bold copy of the font
 *            (lfWeight 700), then the fill (0x6598).
 *  0x6598    fill: split = left + width*pct/100; bar part in the bar
 *            color; the rest in hard-coded white, repainted only when
 *            the percent went down (or on WM_PAINT, which passes 10000);
 *            then the text twice with ETO_OPAQUE|ETO_CLIPPED, clipped to
 *            each side with the colors swapped.
 *
 * Win16 -> Win32: MoveTo -> MoveToEx, GetTextExtentPoint ->
 * GetTextExtentPoint32A, 16-bit window words -> LONG window longs at
 * the same offsets.  The original's GetTextMetrics call (0x66E9) has no
 * effect on the output and is omitted. */

#define GW_FLAG   0x00
#define GW_BAR    0x04
#define GW_POS    0x08
#define GW_FONT   0x0C
#define GW_TEXT   0x10
#define GW_BYTES  0x14

#define BAR_NAVY  0x00800000L   /* RGB(0,0,0x80) */
#define WHITE     0x00FFFFFFL

static int g_registered;        /* [0xF1C] */

static LONG gw(HWND h, int off)            { return GetWindowLongA(h, off); }
static void sw(HWND h, int off, LONG v)    { SetWindowLongA(h, off, v); }

/* 0x63AA: the sunken edge.  The original treats the rect's right and
 * bottom as left+right / top+bottom (si, di); with GetClientRect's 0,0
 * origin that is simply right / bottom.  The outermost white lines land
 * one pixel outside the client area and are clipped, as in the
 * original. */
/* PORT DEVIATION (owner request 2026-11-13), cosmetic: the launcher's
 * DIALOG 7500 takes the Windows 95 look of the engine's dialogs -- face
 * #C0C0C0, shadow #808080 -- instead of today's near-white system colors,
 * which the original's GetSysColor calls would now return.  Under High
 * Contrast the system colors are used, as the original did. */
static int w95_ok(void)
{
    HIGHCONTRASTA hc;
    memset(&hc, 0, sizeof hc);
    hc.cbSize = sizeof hc;
    return !(SystemParametersInfoA(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0) &&
             (hc.dwFlags & HCF_HIGHCONTRASTON));
}

COLORREF is3_w95_face(void)
{
    return w95_ok() ? RGB(0xC0, 0xC0, 0xC0) : GetSysColor(COLOR_BTNFACE);
}

COLORREF is3_w95_shadow(void)
{
    return w95_ok() ? RGB(0x80, 0x80, 0x80) : GetSysColor(COLOR_BTNSHADOW);
}

static void sunken_edge(HDC dc, const RECT *r)
{
    HPEN black  = CreatePen(PS_SOLID, 1, 0x00000000L);
    HPEN white  = CreatePen(PS_SOLID, 1, WHITE);
    HPEN shadow = CreatePen(PS_SOLID, 1, is3_w95_shadow());
    HPEN face   = CreatePen(PS_SOLID, 1, is3_w95_face());
    int L = r->left, T = r->top;
    int si = r->right + r->left, di = r->bottom + r->top;
    int saved = SaveDC(dc);

    SelectObject(dc, shadow);
    MoveToEx(dc, L, T, NULL);          LineTo(dc, si + 1, T);
    MoveToEx(dc, L, T, NULL);          LineTo(dc, L, di + 1);

    SelectObject(dc, black);
    MoveToEx(dc, L + 1, T + 1, NULL);  LineTo(dc, si - 1, T + 1);
    MoveToEx(dc, L + 1, T + 1, NULL);  LineTo(dc, L + 1, di - 1);

    SelectObject(dc, face);
    MoveToEx(dc, si - 2, T + 2, NULL); LineTo(dc, si - 2, di - 2);
                                       LineTo(dc, L + 1, di - 2);

    SelectObject(dc, white);
    MoveToEx(dc, L + 1, di, NULL);     LineTo(dc, si, di);
                                       LineTo(dc, si, T);
    MoveToEx(dc, si - 1, T + 1, NULL); LineTo(dc, si - 1, di - 1);
                                       LineTo(dc, L, di - 1);

    RestoreDC(dc, saved);
    DeleteObject(white);
    DeleteObject(shadow);
    DeleteObject(face);
    DeleteObject(black);
}

static HBRUSH solid(COLORREF c) { return CreateSolidBrush(c); }

/* 0x6598 */
static void fill(HDC dc, int pct, int old, const RECT *rc,
                 COLORREF text, COLORREF bar, int show_text)
{
    RECT r1, r2;
    int split = rc->left + (int)(((long)(rc->right - rc->left) * pct) / 100);

    SetRectEmpty(&r1);
    SetRectEmpty(&r2);

    if (pct != 0) {
        HBRUSH b = solid(bar);
        r1 = *rc;
        r1.right = split;
        FillRect(dc, &r1, b);
        DeleteObject(b);
    }
    if (pct != 100) {
        r2 = *rc;
        r2.left = split;
        if (old > pct) {
            HBRUSH b = solid(WHITE);           /* hard-coded, not GW_TEXT */
            FillRect(dc, &r2, b);
            DeleteObject(b);
        }
    }
    if (show_text) {
        /* txt: the original's 0x26 bytes overflowed with a package
         * format longer than ~36 characters (security review 2026-11-27).
         * 0x40 holds any: at most 49 characters, its one %d grows by at
         * most 9 (an int), every other % only shrinks. */
        char fmt[0x32], txt[0x40];
        SIZE ext;
        int len, x, y;

        /* LoadString(11146, 0x32) from the resource module -- the
         * package's _SETUP.DLL (owner decision 2026-11-13; the launchers
         * no longer carry it) -- or ds:0x0F27 "%d %%" if that fails.  A
         * package string is used only with exactly one %d. */
        if (is3_setupres_pkgstring(IS3_STR_PERCENT, fmt, (int)sizeof fmt) <= 0 ||
            !one_percent_d(fmt))
            lstrcpyA(fmt, "%d %%");
        len = wsprintfA(txt, fmt, pct);
        if (!GetTextExtentPoint32A(dc, txt, len, &ext)) {
            ext.cx = 0;
            ext.cy = 0;
        }
        y = rc->top  + ((rc->bottom - rc->top)  - ext.cy) / 2;
        x = rc->left + ((rc->right  - rc->left) - ext.cx) / 2;

        SetTextColor(dc, text);
        SetBkColor(dc, bar);
        ExtTextOutA(dc, x, y, ETO_OPAQUE | ETO_CLIPPED, &r1,
                    txt, (UINT)len, NULL);
        SetTextColor(dc, bar);
        SetBkColor(dc, text);
        ExtTextOutA(dc, x, y, ETO_OPAQUE | ETO_CLIPPED, &r2,
                    txt, (UINT)len, NULL);
    }
}

/* 0x62A4 */
static void paint(HWND h, HDC dc, int edge, int old)
{
    RECT rc;
    HFONT font, bold = NULL;
    int saved, show_text, pct;
    COLORREF bar, text;

    GetClientRect(h, &rc);
    if (edge) sunken_edge(dc, &rc);
    InflateRect(&rc, -2, -2);

    show_text = (int)(WORD)gw(h, GW_FLAG);    /* read as a word at 0x62DC */
    bar       = (COLORREF)gw(h, GW_BAR);
    text      = (COLORREF)gw(h, GW_TEXT);
    pct       = (int)(short)gw(h, GW_POS);
    font      = (HFONT)SendMessageA(h, WM_GETFONT, 0, 0);

    saved = SaveDC(dc);
    if (font) {
        LOGFONTA lf;
        if (GetObjectA(font, (int)sizeof lf, &lf)) {
            lf.lfWeight = FW_BOLD;              /* 0x2BC */
            bold = CreateFontIndirectA(&lf);
            if (bold) SelectObject(dc, bold);
        }
    }
    fill(dc, pct, old, &rc, text, bar, show_text);
    RestoreDC(dc, saved);
    if (bold) DeleteObject(bold);
}

static LRESULT CALLBACK gauge_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE:
        sw(h, GW_FLAG, 0);
        sw(h, GW_BAR,  BAR_NAVY);
        sw(h, GW_TEXT, WHITE);
        sw(h, GW_POS,  0);
        sw(h, GW_FONT, 0);
        break;                                   /* -> DefWindowProc */

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        paint(h, dc, 1, 10000);
        EndPaint(h, &ps);
        break;                                   /* -> DefWindowProc */
    }

    case IS3_GM_SETPOS: {
        int pct = (int)(short)LOWORD(wp);        /* 16-bit wParam */
        int old;
        if (pct < 0)   pct = 0;
        if (pct > 100) pct = 100;
        old = (int)(short)gw(h, GW_POS);
        if (old != pct) {
            HDC dc;
            sw(h, GW_POS, pct);
            dc = GetDC(h);
            if (dc) {
                paint(h, dc, 0, old);
                ReleaseDC(h, dc);
            }
        }
        return 0;
    }
    case IS3_GM_GETPOS:
        return gw(h, GW_POS);

    case IS3_GM_SETBARCLR:  sw(h, GW_BAR,  (LONG)lp); goto invalidate;
    case IS3_GM_SETTEXTCLR: sw(h, GW_TEXT, (LONG)lp); goto invalidate;
    case IS3_GM_SHOWTEXT:   sw(h, GW_FLAG, (LONG)lp); goto invalidate;

    case WM_SETFONT:
        sw(h, GW_FONT, (LONG)(LONG_PTR)wp);
        if (LOWORD(lp)) goto invalidate;
        return 0;

    case WM_GETFONT:
        return (LRESULT)gw(h, GW_FONT);
    }
    return DefWindowProcA(h, msg, wp, lp);

invalidate:
    InvalidateRect(h, NULL, TRUE);
    return 0;
}

int is3_gauge_register(HINSTANCE inst)
{
    WNDCLASSA wc;

    if (g_registered) return 1;
    if (GetClassInfoA(inst, IS3_GAUGE_CLASS, &wc)) {   /* USER.404 */
        g_registered = 1;
        return 1;
    }
    ZeroMemory(&wc, sizeof wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = gauge_proc;
    wc.cbClsExtra    = 0;
    wc.cbWndExtra    = GW_BYTES;
    wc.hInstance     = inst;
    wc.hIcon         = NULL;
    wc.hCursor       = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.lpszMenuName  = NULL;
    wc.lpszClassName = IS3_GAUGE_CLASS;
    if (!RegisterClassA(&wc)) return 0;
    g_registered = 1;
    return 1;
}
