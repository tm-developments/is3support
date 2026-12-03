/* Harness for is3x86.dll's Windows 95 look on old-style file dialogs
 * (2026-11-13): IS3's "Choose Directory" is GetOpenFileNameA with
 * _ISRES.DLL DIALOG 10500 ("Choose Folder") as an old-style template.
 * This exe plays the engine image (its comdlg32 import is patched) and
 * opens that template from a real _isres.dll, with and without its own
 * hook procedure; a thread timer inspects the dialog and cancels it.
 * Build: i686-w64-mingw32-gcc -std=c99 -o hkofn.exe hkofn_test.c -lcomdlg32 -lgdi32
 * usage: hkofn <is3x86.dll> <_isres.dll> [shot.bmp | -manual]   (run on the desktop;
 *        -manual: just open the dialog for hand testing)
 * Input: an _isres.dll whose DIALOG 10500 is captioned "Choose Folder",
 * e.g. the repo's _sys1\English_Intel_32_Files\_isres.dll (77/77).
 * Rugrats' re\hktest\rag32\_isres.dll captions it "Choose Directory",
 * which this harness does not look for: 3 ok / 14 FAIL (2026-11-15). */
#include <windows.h>
#include <commdlg.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#ifndef BCM_GETIDEALSIZE
#define BCM_GETIDEALSIZE 0x1601
#endif

/* today's highlight color: this exe plays the engine image, whose
 * GetSysColor (and GetProcAddress) is3x86.dll patches */
static COLORREF g_real_hl;       /* read in main() before is3x86.dll loads */
static COLORREF real_hl(void) { return g_real_hl; }

static int fails;
static int g_cues, g_face_seen, g_face_ok;            /* focus / shortcut cues not hidden */
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static int brush_is_c0(HBRUSH b)
{
    LOGBRUSH lb;
    return b && GetObjectA(b, sizeof lb, &lb) == sizeof lb &&
           lb.lbStyle == BS_SOLID && lb.lbColor == RGB(0xC0, 0xC0, 0xC0);
}

static int g_seen, g_grey, g_classic, g_btnproc, g_hook_calls, g_net, g_net_seen, g_lists,
           g_hover, g_hover_seen;
static COLORREF g_hover_px;
static const char *g_shot;

/* One screen pixel watched from another thread while the dialog closes:
 * the compositor's fade steps through blends, no fade jumps once (owner
 * field recording 2026-11-13: Choose Directory's close "flicker"). */
static volatile LONG g_pw_on, g_pw_n;
static POINT g_pw_pt;
static COLORREF g_pw_seen[64];
static HANDLE g_pw_th;

static DWORD WINAPI pixel_watch(LPVOID p)
{
    HDC sdc = GetDC(NULL);
    (void)p;
    while (g_pw_on) {
        COLORREF c = GetPixel(sdc, g_pw_pt.x, g_pw_pt.y);
        LONG k;
        for (k = 0; k < g_pw_n && g_pw_seen[k] != c; k++) ;
        if (k == g_pw_n && g_pw_n < 64) g_pw_seen[g_pw_n++] = c;
    }
    ReleaseDC(NULL, sdc);
    return 0;
}

/* debugging: this thread's top-level windows overlapping the dialog */
static BOOL CALLBACK list_tops(HWND w, LPARAM l)
{
    const RECT *dr = (const RECT *)l;
    RECT r, x;
    char cls[64] = "";
    GetWindowRect(w, &r);
    if (!IntersectRect(&x, &r, dr)) return TRUE;
    GetClassNameA(w, cls, sizeof cls);
    printf("     top-level %-16s vis %d style %08lx ex %08lx (%ld,%ld)-(%ld,%ld) rel (%ld,%ld)\n", cls, IsWindowVisible(w),
           (unsigned long)GetWindowLongA(w, GWL_STYLE), (unsigned long)GetWindowLongA(w, GWL_EXSTYLE),
           r.left, r.top, r.right, r.bottom, r.left - dr->left, r.top - dr->top);
    return TRUE;
}

static void save_shot(HWND d)
{
    RECT r;
    HDC sdc, dc;
    HBITMAP bm;
    BITMAPINFOHEADER bi;
    BITMAPFILEHEADER bf;
    void *bits;
    FILE *f;
    int w, h;
    if (!g_shot) return;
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
    if ((f = fopen(g_shot, "wb")) != NULL) {
        fwrite(&bf, sizeof bf, 1, f); fwrite(&bi, sizeof bi, 1, f); fwrite(bits, bi.biSizeImage, 1, f);
        fclose(f);
    }
    DeleteDC(dc);
    ReleaseDC(NULL, sdc);
    g_shot = NULL;
}

/* Held-button checks (owner field run 2026-11-13: white track while
 * scrolling, no pressed arrows).  A click on the Directories scroll bar
 * is sent; while is3x86.dll's tracking loop runs, a thread timer samples
 * the bar's pixels and then releases the button with a posted
 * WM_LBUTTONUP (and, for the thumb, first a WM_MOUSEMOVE). */
static HWND g_lst;
static int g_step, g_px_arrow, g_px_track, g_px_page, g_thumb_moved, g_top_moved, g_after_ok;


static COLORREF wpx(HWND w, int sx, int sy)
{
    RECT wr;
    HDC dc;
    COLORREF c;
    GetWindowRect(w, &wr);
    dc = GetWindowDC(w);
    c = GetPixel(dc, sx - wr.left, sy - wr.top);
    ReleaseDC(w, dc);
    return c;
}

/* two neighboring pixels form the a / b dither */
static int dith(HWND w, int sx, int sy, COLORREF a, COLORREF b)
{
    COLORREF p = wpx(w, sx, sy), q = wpx(w, sx + 1, sy);
    return (p == a && q == b) || (p == b && q == a);
}

static int g_thumb_pressed, g_thumb_raised, g_thumb_top, g_thumb_sz, g_cmb_seen, g_cmb_arrow, g_cmb_track, g_cmb_after;

static void CALLBACK probe(HWND h, UINT m, UINT_PTR id, DWORD t)
{
    SCROLLBARINFO s;
    RECT *b;
    int cx, len, btn;
    (void)h; (void)m; (void)t;
    KillTimer(NULL, id);
    memset(&s, 0, sizeof s);
    s.cbSize = sizeof s;
    GetScrollBarInfo(g_lst, OBJID_VSCROLL, &s);
    b = &s.rcScrollBar;
    cx = b->left + (b->right - b->left) / 2;
    len = b->bottom - b->top;
    btn = s.dxyLineButton;
    if (g_step == 1) {          /* down arrow held: flat #808080 frame, track dither */
        g_px_arrow = wpx(g_lst, b->left, b->top + len - btn) == RGB(0x80, 0x80, 0x80);
        g_px_track = dith(g_lst, cx, b->top + (s.xyThumbBottom + len - btn) / 2,
                          RGB(0xFF, 0xFF, 0xFF), RGB(0xC0, 0xC0, 0xC0));
    } else if (g_step == 2) {   /* track below the thumb held: inverted dither, black / #3F3F3F */
        g_px_page = dith(g_lst, cx, b->top + len - btn - 3, RGB(0, 0, 0), RGB(0x3F, 0x3F, 0x3F));
    } else if (g_step == 3) {   /* thumb dragged 40 px: solid face there, list followed */
        int y = b->top + g_thumb_top + 40 + g_thumb_sz / 2;
        g_thumb_moved = wpx(g_lst, cx, y) == RGB(0xC0, 0xC0, 0xC0) &&
                        wpx(g_lst, cx + 1, y) == RGB(0xC0, 0xC0, 0xC0);
        g_top_moved = SendMessageA(g_lst, LB_GETTOPINDEX, 0, 0) > 0;
        {   /* held thumb drawn pushed: #808080 outer frame, no white edge */
            int ty = b->top + g_thumb_top + 40;
            g_thumb_pressed = wpx(g_lst, b->left, ty) == RGB(0x80, 0x80, 0x80) &&
                              wpx(g_lst, b->left + 1, ty + 1) == RGB(0xC0, 0xC0, 0xC0) &&
                              wpx(g_lst, cx, ty) == RGB(0x80, 0x80, 0x80);
        }
        g_px_track = g_px_track && dith(g_lst, cx, b->top + btn + 2,
                                        RGB(0xFF, 0xFF, 0xFF), RGB(0xC0, 0xC0, 0xC0));
    } else if (g_step == 4) {   /* Drives drop-down: down arrow held, track gray, still dropped */
        g_cmb_arrow = wpx(g_lst, b->left, b->top + len - btn) == RGB(0x80, 0x80, 0x80);
        g_cmb_track = len > 2 * btn + 4 &&
                      (dith(g_lst, cx, b->top + btn + 1, RGB(0xFF, 0xFF, 0xFF), RGB(0xC0, 0xC0, 0xC0)) ||
                       dith(g_lst, cx, b->top + len - btn - 2, RGB(0xFF, 0xFF, 0xFF), RGB(0xC0, 0xC0, 0xC0)));
    }
    PostMessageA(g_lst, WM_LBUTTONUP, 0, 0);
}

static void press(HWND lst, int sx, int sy, int step)
{
    g_step = step;
    SetTimer(NULL, 0, 150, probe);
    SendMessageA(lst, WM_NCLBUTTONDOWN, HTVSCROLL, MAKELPARAM(sx, sy));
}

static void held_checks(HWND lst)
{
    SCROLLBARINFO s;
    RECT *b;
    int cx;
    memset(&s, 0, sizeof s);
    s.cbSize = sizeof s;
    g_lst = lst;
    if (!GetScrollBarInfo(lst, OBJID_VSCROLL, &s) || (s.rgstate[0] & STATE_SYSTEM_INVISIBLE)) return;
    b = &s.rcScrollBar;
    cx = b->left + (b->right - b->left) / 2;
    SendMessageA(lst, LB_SETTOPINDEX, 0, 0);
    press(lst, cx, b->bottom - s.dxyLineButton / 2, 1);
    SendMessageA(lst, LB_SETTOPINDEX, 0, 0);
    GetScrollBarInfo(lst, OBJID_VSCROLL, &s);
    press(lst, cx, b->bottom - s.dxyLineButton - 2, 2);
    SendMessageA(lst, LB_SETTOPINDEX, 0, 0);
    GetScrollBarInfo(lst, OBJID_VSCROLL, &s);
    {   /* thumb: press on it, then move 40 px down before the probe */
        POINT c;
        g_step = 3;
        g_thumb_top = s.xyThumbTop;
        g_thumb_sz = s.xyThumbBottom - s.xyThumbTop;
        SetTimer(NULL, 0, 150, probe);
        c.x = cx; c.y = b->top + s.xyThumbTop + 2 + 40;
        ScreenToClient(lst, &c);
        PostMessageA(lst, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(c.x, c.y));
        SendMessageA(lst, WM_NCLBUTTONDOWN, HTVSCROLL, MAKELPARAM(cx, b->top + s.xyThumbTop + 2));
    }
    GetScrollBarInfo(lst, OBJID_VSCROLL, &s);
    g_thumb_raised = s.xyThumbBottom > s.xyThumbTop &&      /* released: white inner edge again */
                     wpx(lst, b->left + 1, b->top + s.xyThumbTop + 1) == RGB(0xFF, 0xFF, 0xFF);
    g_after_ok = GetCapture() != lst &&
                 !(s.rgstate[1] & STATE_SYSTEM_PRESSED) && !(s.rgstate[5] & STATE_SYSTEM_PRESSED) &&
                 wpx(lst, b->left, b->bottom - s.dxyLineButton) == RGB(0xC0, 0xC0, 0xC0);

}

/* The Drives combo's drop-down list (ComboLBox) holds the capture while
 * open, so a click on its scroll bar arrives as WM_LBUTTONDOWN in client
 * coordinates outside the client area (owner field run 2026-11-13). The
 * list is made short so it needs a scroll bar whatever drives exist. */
static void combo_checks(HWND cmb)
{
    COMBOBOXINFO ci;
    SCROLLBARINFO s;
    RECT wr;
    POINT c;
    LRESULT ih, n;
    memset(&ci, 0, sizeof ci);
    ci.cbSize = sizeof ci;
    if (!cmb || !GetComboBoxInfo(cmb, &ci) || !ci.hwndList) return;
    SendMessageA(cmb, CB_SHOWDROPDOWN, TRUE, 0);
    n = SendMessageA(ci.hwndList, LB_GETCOUNT, 0, 0);
    ih = SendMessageA(ci.hwndList, LB_GETITEMHEIGHT, 0, 0);
    if (n < 2 || ih <= 0) { SendMessageA(cmb, CB_SHOWDROPDOWN, FALSE, 0); return; }
    GetWindowRect(ci.hwndList, &wr);
    SetWindowPos(ci.hwndList, NULL, 0, 0, wr.right - wr.left, (int)ih * (n > 3 ? 3 : 1) + 2,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    if (n <= 3) SetWindowPos(ci.hwndList, NULL, 0, 0, wr.right - wr.left, 60,
                             SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    SendMessageA(ci.hwndList, LB_SETTOPINDEX, 0, 0);
    RedrawWindow(ci.hwndList, NULL, NULL, RDW_FRAME | RDW_INVALIDATE | RDW_UPDATENOW);
    memset(&s, 0, sizeof s);
    s.cbSize = sizeof s;
    if (GetCapture() == ci.hwndList && GetScrollBarInfo(ci.hwndList, OBJID_VSCROLL, &s) &&
        !(s.rgstate[0] & (STATE_SYSTEM_INVISIBLE | STATE_SYSTEM_UNAVAILABLE))) {
        g_cmb_seen = 1;
        g_lst = ci.hwndList;
        g_step = 4;
        c.x = s.rcScrollBar.left + (s.rcScrollBar.right - s.rcScrollBar.left) / 2;
        c.y = s.rcScrollBar.bottom - s.dxyLineButton / 2;
        ScreenToClient(ci.hwndList, &c);
        SetTimer(NULL, 0, 150, probe);
        SendMessageA(ci.hwndList, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(c.x, c.y));
        g_cmb_after = SendMessageA(cmb, CB_GETDROPPEDSTATE, 0, 0) && GetCapture() == ci.hwndList &&
                      SendMessageA(ci.hwndList, LB_GETTOPINDEX, 0, 0) > 0;
    }
    SendMessageA(cmb, CB_SHOWDROPDOWN, FALSE, 0);
}

/* Selection highlight (owner 2026-11-13: Windows 95 navy): the selected
 * item's rectangle holds #000080 and none of today's highlight color. */
static int g_list_watch_seen, g_list_watch_hits, g_watch_total_hits, g_edit_edge, g_edit_odd, g_edit_seen, g_edit_hooked, g_hl_off, g_hl_dir, g_hl_drv, g_hl_seen, g_hl_click_down, g_hl_click, g_hl_nofocus, g_hl_click_seen;

static int navy_item(HWND lb, int idx, int redraw)
{
    RECT r;
    HDC dc;
    int x, y, navy = 0, now = 0;
    COLORREF cur = real_hl();   /* this exe's own GetSysColor is patched */
    if (idx < 0 || SendMessageA(lb, LB_GETITEMRECT, (WPARAM)idx, (LPARAM)&r) == LB_ERR) return 0;
    if (redraw) RedrawWindow(lb, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
    dc = GetDC(lb);
    for (y = r.top; y < r.bottom; y++)
        for (x = r.left; x < r.right; x++) {
            COLORREF c = GetPixel(dc, x, y);
            if (c == RGB(0, 0, 0x80)) navy++;
            else if (c == cur) now++;
        }
    if (getenv("HKOFN_COLORS")) {   /* debugging: the row's distinct colors */
        static COLORREF seen[64];
        static int cnt[64];
        int ns = 0, k;
        for (y = r.top; y < r.bottom; y++)
            for (x = r.left; x < r.right; x++) {
                COLORREF c = GetPixel(dc, x, y);
                for (k = 0; k < ns && seen[k] != c; k++) ;
                if (k == ns && ns < 64) { seen[ns] = c; cnt[ns++] = 0; }
                if (k < ns) cnt[k]++;
            }
        printf("     colors:");
        for (k = 0; k < ns; k++) printf(" %02x%02x%02x x%d", GetRValue(seen[k]), GetGValue(seen[k]),
                                        GetBValue(seen[k]), cnt[k]);
        printf("\n");
    }
    ReleaseDC(lb, dc);
    return navy > 0 && now == 0;
}

/* The list painted into a memory DC (as during fast scrolling): the
 * selected row there must be navy too (owner field report 2026-11-13:
 * "rapidly scrolling makes the highlight brighter for a split second"). */
static int navy_offscreen(HWND lb, int idx)
{
    RECT cr, r;
    HDC wdc, mdc;
    HBITMAP bm, ob;
    int x, y, navy = 0, now = 0;
    COLORREF cur = real_hl();
    if (idx < 0 || !GetClientRect(lb, &cr) ||
        SendMessageA(lb, LB_GETITEMRECT, (WPARAM)idx, (LPARAM)&r) == LB_ERR) return 0;
    wdc = GetDC(lb);
    mdc = CreateCompatibleDC(wdc);
    bm = CreateCompatibleBitmap(wdc, cr.right, cr.bottom);
    ob = (HBITMAP)SelectObject(mdc, bm);
    SendMessageA(lb, WM_PRINTCLIENT, (WPARAM)mdc, PRF_CLIENT | PRF_ERASEBKGND);
    for (y = r.top; y < r.bottom; y++)
        for (x = r.left; x < r.right; x++) {
            COLORREF c = GetPixel(mdc, x, y);
            if (c == RGB(0, 0, 0x80)) navy++;
            else if (c == cur) now++;
        }
    SelectObject(mdc, ob);
    DeleteObject(bm);
    DeleteDC(mdc);
    ReleaseDC(lb, wdc);
    return navy > 0 && now == 0;
}

/* Any color in the edit's client area outside the expected Windows 95
 * set (white, black, navy, #C0C0C0, #808080): counted, first few printed. */
static COLORREF g_oddc[32];
static int g_oddn[32], g_nodd;
static const char *g_oddw[32];

/* Screen watcher: another thread copies a screen rectangle as fast as it
 * can and records whether any frame ever showed a bluish pixel (blue well
 * above red and green, i.e. today's highlight or its blends; navy and
 * the Windows 95 grays don't count). Catches transients that are gone by
 * the time a message returns. */
static volatile LONG g_watch_on;
static int g_watch_mode;   /* 0 bluish, 1 light gray */
static volatile LONG g_watch_hits, g_watch_frames;
static RECT g_watch_rc;
static COLORREF g_watch_first;

static DWORD WINAPI watch_thread(LPVOID p)
{
    HDC sdc = GetDC(NULL), mdc = CreateCompatibleDC(sdc);
    int w = g_watch_rc.right - g_watch_rc.left, h = g_watch_rc.bottom - g_watch_rc.top;
    BITMAPINFO bi;
    DWORD *bits;
    HBITMAP bm;
    (void)p;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    bm = CreateDIBSection(mdc, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    SelectObject(mdc, bm);
    while (g_watch_on) {
        int i;
        BitBlt(mdc, 0, 0, w, h, sdc, g_watch_rc.left, g_watch_rc.top, SRCCOPY);
        GdiFlush();
        g_watch_frames++;
        for (i = 0; i < w * h; i++) {
            DWORD px = bits[i];
            int b = (int)(px & 0xFF), g = (int)((px >> 8) & 0xFF), r = (int)((px >> 16) & 0xFF);
            if (g_watch_mode ? (r == g && g == b && r > 0xC8 && r < 0xFF)        /* today's light grays */
                             : (b > 0x80 && b > r + 40 && b > g + 20)) {          /* bluish */
                if (!g_watch_hits) {
                    const char *dump = getenv("HKOFN_HITMAP");
                    g_watch_first = RGB(r, g, b);
                    if (dump) {                /* debugging: the first hit frame as text */
                        FILE *f = fopen(dump, "w");
                        int yy, xx;
                        if (f) {
                            for (yy = 0; yy < h; yy++) {
                                for (xx = 0; xx < w; xx++) {
                                    DWORD q = bits[yy * w + xx];
                                    int qb = (int)(q & 0xFF), qg = (int)((q >> 8) & 0xFF), qr = (int)((q >> 16) & 0xFF);
                                    fputc(qr == 0xFF && qg == 0xFF && qb == 0xFF ? 'W' : qr == 0xC0 && qg == 0xC0 && qb == 0xC0 ? '.' :
                                          qr == 0x80 && qg == 0x80 && qb == 0x80 ? 'd' : !qr && !qg && !qb ? 'K' :
                                          qr == qg && qg == qb && qr > 0xC8 ? 'L' : '?', f);
                                }
                                fputc('\n', f);
                            }
                            fclose(f);
                        }
                    }
                }
                g_watch_hits++;
                break;
            }
        }
    }
    DeleteObject(bm);
    DeleteDC(mdc);
    ReleaseDC(NULL, sdc);
    return 0;
}

/* Is window c the topmost window at its four corners and center? */
static int on_top(HWND c)
{
    RECT r;
    POINT pt[5];
    int i;
    GetWindowRect(c, &r);
    pt[0].x = r.left + 1;  pt[0].y = r.top + 1;
    pt[1].x = r.right - 2; pt[1].y = r.top + 1;
    pt[2].x = r.left + 1;  pt[2].y = r.bottom - 2;
    pt[3].x = r.right - 2; pt[3].y = r.bottom - 2;
    pt[4].x = (r.left + r.right) / 2; pt[4].y = (r.top + r.bottom) / 2;
    for (i = 0; i < 5; i++)
        if (WindowFromPoint(pt[i]) != c) return 0;
    return 1;
}

static int odd_pixels(HWND e, const char *when)
{
    RECT cr;
    HDC dc;
    int x, y, odd = 0;
    GetClientRect(e, &cr);
    dc = GetDC(e);
    for (y = 0; y < cr.bottom; y++)
        for (x = 0; x < cr.right; x++) {
            COLORREF c = GetPixel(dc, x, y);
            if (c != RGB(255, 255, 255) && c != 0 && c != RGB(0, 0, 0x80) &&
                c != RGB(0xC0, 0xC0, 0xC0) && c != RGB(0x80, 0x80, 0x80)) {
                if (getenv("HKOFN_ODD")) {     /* histogram, with the first step seen */
                    int k;
                    for (k = 0; k < g_nodd && g_oddc[k] != c; k++) ;
                    if (k == g_nodd && g_nodd < 32) { g_oddc[k] = c; g_oddn[k] = 0; g_oddw[k] = when; g_nodd++; }
                    if (k < g_nodd) g_oddn[k]++;
                }
                odd++;
            }
        }
    ReleaseDC(e, dc);
    return odd;
}

/* Push buttons and the Drives combo button pressed (owner question
 * 2026-11-13: the press-down state on buttons other than the scroll bar).
 * Windows 95 pushed button: flat, one #808080 frame inside the black
 * default / focus frame, no white edge; released: white top-left edge. */
static int g_cmbbtn_open_up, g_btn_seen, g_btn_down, g_btn_up, g_cmbbtn_seen, g_cmbbtn_down, g_cmbbtn_up;

static COLORREF cpx(HWND w, int x, int y)
{
    HDC dc = GetDC(w);
    COLORREF c = GetPixel(dc, x, y);
    ReleaseDC(w, dc);
    return c;
}

/* Windows' own interim scroll bar paint (owner recording 2026-11-13: the
 * Directories bar flashed light while scrolling fast).  The scroll
 * position is moved straight through user32, past every message is3x86
 * repaints after, and the bar is read at once: arrow face, track and
 * thumb face must already be Windows 95 (#C0C0C0 / white dither), none
 * of today's #F0F0F0 / #CDCDCD grays. */
static int g_interim_seen, g_interim_ok;

/* Fast keyboard scrolling in the Directories list under the watcher, on
 * the scroll bar only: no frame may show today's light grays there
 * (owner recording 2026-11-13). */
static int g_kbd_seen, g_kbd_hits;

static void kbd_scroll_check(HWND d)
{
    HWND lst = GetDlgItem(d, 1121);
    SCROLLBARINFO s;
    MSG msg;
    HANDLE th;
    int k;
    memset(&s, 0, sizeof s);
    s.cbSize = sizeof s;
    if (!lst || !GetScrollBarInfo(lst, OBJID_VSCROLL, &s) || (s.rgstate[0] & STATE_SYSTEM_INVISIBLE)) return;
    SetForegroundWindow(d);
    SetFocus(lst);
    SendMessageA(lst, LB_SETCURSEL, 0, 0);
    SendMessageA(lst, LB_SETTOPINDEX, 0, 0);
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
    g_watch_rc = s.rcScrollBar;
    { POINT c; c.x = (g_watch_rc.left + g_watch_rc.right) / 2; c.y = (g_watch_rc.top + g_watch_rc.bottom) / 2;
      if (WindowFromPoint(c) != lst) return; }
    g_kbd_seen = 1;
    g_watch_mode = 1;
    g_watch_hits = g_watch_frames = 0;
    g_watch_on = 1;
    th = CreateThread(NULL, 0, watch_thread, NULL, 0, NULL);
    Sleep(40);
    for (k = 0; k < 40; k++) {
        SendMessageA(lst, WM_KEYDOWN, k < 20 ? VK_DOWN : VK_UP, 0);
        SendMessageA(lst, WM_KEYUP, k < 20 ? VK_DOWN : VK_UP, 0xC0000001);
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_COMMAND) continue;
            DispatchMessageA(&msg);
        }
        Sleep(12);
    }
    g_watch_on = 0;
    WaitForSingleObject(th, 2000);
    CloseHandle(th);
    g_watch_mode = 0;
    g_kbd_hits = g_watch_hits;
    if (getenv("HKOFN_ODD") || g_watch_hits)
        printf("     keyboard scroll: %ld frames, %ld with light grays on the bar (first %06lx)\n",
               (long)g_watch_frames, (long)g_watch_hits, (unsigned long)g_watch_first);
}

static void interim_check(HWND lst)
{
    SCROLLBARINFO s;
    RECT wr;
    HDC dc;
    int x, y, light = 0, face = 0;
    memset(&s, 0, sizeof s);
    s.cbSize = sizeof s;
    if (!lst || !GetScrollBarInfo(lst, OBJID_VSCROLL, &s) || (s.rgstate[0] & STATE_SYSTEM_INVISIBLE)) return;
    g_interim_seen = 1;
    SetScrollPos(lst, SB_VERT, GetScrollPos(lst, SB_VERT) + 2, TRUE);
    GetWindowRect(lst, &wr);
    dc = GetWindowDC(lst);
    for (y = s.rcScrollBar.top; y < s.rcScrollBar.bottom; y++)
        for (x = s.rcScrollBar.left; x < s.rcScrollBar.right; x++) {
            COLORREF c = GetPixel(dc, x - wr.left, y - wr.top);
            if (c == RGB(0xC0, 0xC0, 0xC0)) face++;
            else if (c != RGB(0xFF, 0xFF, 0xFF) && c != 0 && c != RGB(0x80, 0x80, 0x80) &&
                     GetRValue(c) > 0xC8 && GetRValue(c) == GetGValue(c) && GetGValue(c) == GetBValue(c)) {
                if (getenv("HKOFN_ODD") && light < 400 && !(light % 40))
                    printf("     light %06lx at %d,%d (bar %ld,%ld-%ld,%ld)\n", (unsigned long)c, x - s.rcScrollBar.left,
                           y - s.rcScrollBar.top, 0L, 0L, (long)(s.rcScrollBar.right - s.rcScrollBar.left),
                           (long)(s.rcScrollBar.bottom - s.rcScrollBar.top));
                light++;
            }
        }
    ReleaseDC(lst, dc);
    if (getenv("HKOFN_ODD")) printf("     interim bar: %d face, %d light\n", face, light);
    g_interim_ok = face > 0 && light == 0;
    SetScrollPos(lst, SB_VERT, GetScrollPos(lst, SB_VERT) - 2, TRUE);
}

static void press_checks(HWND d)
{
    HWND b = GetDlgItem(d, IDCANCEL), cmb = GetDlgItem(d, 1137);
    MSG msg;
    if (b && IsWindowVisible(b)) {
        RECT r;
        GetClientRect(b, &r);
        g_btn_seen = 1;
        SendMessageA(b, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(r.right / 2, r.bottom / 2));
        /* pushed: no white anywhere on the left edge's first two columns */
        g_btn_down = (SendMessageA(b, BM_GETSTATE, 0, 0) & BST_PUSHED) &&
                     cpx(b, 1, r.bottom / 2) == RGB(0x80, 0x80, 0x80) &&
                     cpx(b, 0, r.bottom / 2) != RGB(0xFF, 0xFF, 0xFF) &&
                     cpx(b, 1, r.bottom / 2) != RGB(0xFF, 0xFF, 0xFF);
        if (getenv("HKOFN_ODD"))
            printf("     Cancel held: state %lx px0 %06lx px1 %06lx\n", (unsigned long)SendMessageA(b, BM_GETSTATE, 0, 0),
                   (unsigned long)cpx(b, 0, r.bottom / 2), (unsigned long)cpx(b, 1, r.bottom / 2));
        /* release away from the button so it does not click (no Cancel) */
        SendMessageA(b, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(r.right + 40, r.bottom + 40));
        SendMessageA(b, WM_LBUTTONUP, 0, MAKELPARAM(r.right + 40, r.bottom + 40));
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_COMMAND) continue;
            DispatchMessageA(&msg);
        }
        g_btn_up = !(SendMessageA(b, BM_GETSTATE, 0, 0) & BST_PUSHED) &&
                   (cpx(b, 0, r.bottom / 2) == RGB(0xFF, 0xFF, 0xFF) || cpx(b, 1, r.bottom / 2) == RGB(0xFF, 0xFF, 0xFF));
    }
    if (cmb && IsWindowVisible(cmb)) {
        COMBOBOXINFO ci;
        memset(&ci, 0, sizeof ci);
        ci.cbSize = sizeof ci;
        if (GetComboBoxInfo(cmb, &ci) && !(ci.stateButton & STATE_SYSTEM_INVISIBLE)) {
            LPARAM at = MAKELPARAM((ci.rcButton.left + ci.rcButton.right) / 2, (ci.rcButton.top + ci.rcButton.bottom) / 2);
            g_cmbbtn_seen = 1;
            SendMessageA(cmb, WM_LBUTTONDOWN, MK_LBUTTON, at);
            GetComboBoxInfo(cmb, &ci);
            g_cmbbtn_down = cpx(cmb, ci.rcButton.left, ci.rcButton.top) == RGB(0x80, 0x80, 0x80) &&
                            cpx(cmb, ci.rcButton.left + 1, ci.rcButton.top + 1) != RGB(0xFF, 0xFF, 0xFF);
            if (getenv("HKOFN_ODD"))
                printf("     Drives button held: state %lx px %06lx %06lx\n", (unsigned long)ci.stateButton,
                       (unsigned long)cpx(cmb, ci.rcButton.left, ci.rcButton.top),
                       (unsigned long)cpx(cmb, ci.rcButton.left + 1, ci.rcButton.top + 1));
            /* the dropped list has the capture; release there, then close */
            if (ci.hwndList) {      /* released over the button, as a real click */
                POINT up;
                up.x = (ci.rcButton.left + ci.rcButton.right) / 2; up.y = (ci.rcButton.top + ci.rcButton.bottom) / 2;
                ClientToScreen(cmb, &up);
                ScreenToClient(GetCapture() ? GetCapture() : ci.hwndList, &up);
                SendMessageA(GetCapture() ? GetCapture() : ci.hwndList, WM_LBUTTONUP, 0, MAKELPARAM(up.x, up.y));
                while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
                GetComboBoxInfo(cmb, &ci);
                g_cmbbtn_open_up = !(ci.stateButton & STATE_SYSTEM_PRESSED) &&
                                   cpx(cmb, ci.rcButton.left, ci.rcButton.top) == RGB(0xC0, 0xC0, 0xC0) &&
                                   cpx(cmb, ci.rcButton.left + 1, ci.rcButton.top + 1) == RGB(0xFF, 0xFF, 0xFF);
                if (getenv("HKOFN_ODD"))
                    printf("     Drives button up, list open %d: state %lx px %06lx %06lx\n",
                           (int)SendMessageA(cmb, CB_GETDROPPEDSTATE, 0, 0), (unsigned long)ci.stateButton,
                           (unsigned long)cpx(cmb, ci.rcButton.left, ci.rcButton.top),
                           (unsigned long)cpx(cmb, ci.rcButton.left + 1, ci.rcButton.top + 1));
            }
            SendMessageA(cmb, CB_SHOWDROPDOWN, FALSE, 0);
            while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
            GetComboBoxInfo(cmb, &ci);
            g_cmbbtn_up = cpx(cmb, ci.rcButton.left, ci.rcButton.top) == RGB(0xC0, 0xC0, 0xC0) &&
                          cpx(cmb, ci.rcButton.left + 1, ci.rcButton.top + 1) == RGB(0xFF, 0xFF, 0xFF);
            if (getenv("HKOFN_ODD"))
                printf("     Drives button released: state %lx px %06lx %06lx\n", (unsigned long)ci.stateButton,
                       (unsigned long)cpx(cmb, ci.rcButton.left, ci.rcButton.top),
                       (unsigned long)cpx(cmb, ci.rcButton.left + 1, ci.rcButton.top + 1));
        }
    }
}

static void hl_checks(HWND d)
{
    HWND lst = GetDlgItem(d, 1121), cmb = GetDlgItem(d, 1137);
    COMBOBOXINFO ci;
    if (!lst || !cmb) return;
    g_hl_seen = 1;
    SetFocus(lst);
    g_hl_dir = navy_item(lst, (int)SendMessageA(lst, LB_GETCURSEL, 0, 0), 1);
    g_hl_off = navy_offscreen(lst, (int)SendMessageA(lst, LB_GETCURSEL, 0, 0));
    {   /* a real click on another folder, as painted by the click itself,
         * then the same list without the focus */
        RECT ir;
        int n = (int)SendMessageA(lst, LB_GETCOUNT, 0, 0), it = n > 2 ? 2 : n - 1;
        MSG msg;
        if (it > 0 && SendMessageA(lst, LB_GETITEMRECT, (WPARAM)it, (LPARAM)&ir) != LB_ERR) {
            LPARAM at = MAKELPARAM((ir.left + ir.right) / 2, (ir.top + ir.bottom) / 2);
            SendMessageA(lst, WM_LBUTTONDOWN, MK_LBUTTON, at);
            g_hl_click_down = navy_item(lst, it, 0);
            SendMessageA(lst, WM_LBUTTONUP, 0, at);
            while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
            g_hl_click = navy_item(lst, (int)SendMessageA(lst, LB_GETCURSEL, 0, 0), 0);
            /* double-click: comdlg32 opens the folder and rebuilds the list */
            SendMessageA(lst, WM_LBUTTONDBLCLK, MK_LBUTTON, at);
            SendMessageA(lst, WM_LBUTTONUP, 0, at);
            while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
            g_hl_nofocus = navy_item(lst, (int)SendMessageA(lst, LB_GETCURSEL, 0, 0), 0);
            g_hl_click_seen = 1;
        }
    }
    {   /* the dialog's edit boxes: fast drag-select, focus away and back
         * (owner field report: brief flicker of today's highlight) */
        HWND c;
        MSG msg;
        for (c = GetWindow(d, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
            char cls[16];
            int k;
            if (!GetClassNameA(c, cls, sizeof cls) || lstrcmpiA(cls, "Edit") || !IsWindowVisible(c)) continue;
            g_edit_seen++;
            if (GetPropA(c, "IS3X86_CtlProc")) g_edit_hooked++;
            SetWindowTextA(c, "C:\\Program Files\\Some Folder\\Setup");
            SetFocus(c);
            SendMessageA(c, EM_SETSEL, 0, 0);
            SendMessageA(c, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(2, 4));
            g_edit_odd += odd_pixels(c, "button down");
            for (k = 1; k <= 10; k++) {
                SendMessageA(c, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(2 + 12 * k, 4));
                g_edit_odd += odd_pixels(c, "drag");
            }
            SendMessageA(c, WM_LBUTTONUP, 0, MAKELPARAM(122, 4));
            g_edit_odd += odd_pixels(c, "button up");
            while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
            g_edit_odd += odd_pixels(c, "after drag");
            SendMessageA(c, EM_SETSEL, 0, -1);
            g_edit_odd += odd_pixels(c, "select all");
            SetFocus(GetDlgItem(d, IDOK));
            g_edit_odd += odd_pixels(c, "focus lost");
            while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
            g_edit_odd += odd_pixels(c, "focus lost, pumped");
            SetFocus(c);
            g_edit_odd += odd_pixels(c, "focus back");
            while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
            g_edit_odd += odd_pixels(c, "focus back, pumped");
            {   /* the edit's border with the focus and the mouse on it, after
                 * any theme animation had time to run: Windows 95 sunken
                 * edge (#808080 outer top-left), no blue */
                RECT wr;
                HDC wdc;
                int i, ex, blue = 0;
                GetWindowRect(c, &wr);
                SendMessageA(c, WM_MOUSEMOVE, 0, MAKELPARAM(10, 4));
                for (i = 0; i < 25; i++) {
                    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
                    Sleep(20);
                }
                wdc = GetWindowDC(c);
                for (ex = 0; ex < wr.right - wr.left; ex++) {
                    COLORREF p0 = GetPixel(wdc, ex, 0), p1 = GetPixel(wdc, ex, wr.bottom - wr.top - 1);
                    if (GetBValue(p0) > GetRValue(p0) + 40 || GetBValue(p1) > GetRValue(p1) + 40) blue++;
                }
                if (GetPixel(wdc, 0, 0) == CLR_INVALID) g_edit_edge++;      /* clipped: nothing to see */
                else if (GetPixel(wdc, 0, 0) == RGB(0x80, 0x80, 0x80) && !blue) g_edit_edge++;
                else printf("     edit edge: corner %06lx, %d bluish edge pixels\n",
                            (unsigned long)GetPixel(wdc, 0, 0), blue);
                ReleaseDC(c, wdc);
            }
            /* paced sequence under the watcher: only for an edit that is on
             * top at its own place (the watcher reads the real screen) */
            SetForegroundWindow(d);
            GetWindowRect(c, &g_watch_rc);
            if (on_top(c)) {
                HANDLE th;
                int i;
                g_watch_hits = g_watch_frames = 0;
                g_watch_on = 1;
                th = CreateThread(NULL, 0, watch_thread, NULL, 0, NULL);
                Sleep(50);
                for (i = 0; i < 3; i++) {
                    SetFocus(c);
                    SendMessageA(c, EM_SETSEL, 0, 0);
                    SendMessageA(c, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(2, 4));
                    for (k = 1; k <= 10; k++) {
                        SendMessageA(c, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(2 + 12 * k, 4));
                        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
                        Sleep(16);
                    }
                    SendMessageA(c, WM_LBUTTONUP, 0, MAKELPARAM(122, 4));
                    Sleep(30);
                    SetFocus(GetDlgItem(d, IDOK));
                    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
                    Sleep(60);
                }
                g_watch_on = 0;
                WaitForSingleObject(th, 2000);
                CloseHandle(th);
                if (on_top(c)) g_watch_total_hits += g_watch_hits;   /* else covered meanwhile */
                if (getenv("HKOFN_ODD") || g_watch_hits)
                    printf("     watcher: %ld frames, %ld with bluish pixels (first %06lx)\n",
                           (long)g_watch_frames, (long)g_watch_hits, (unsigned long)g_watch_first);
            }
        }
    }
    {   /* Directories list: drag across the folders, then open the Drives
         * list (which takes the folder highlight away), under the watcher */
        MSG msg;
        SetForegroundWindow(d);
        GetWindowRect(lst, &g_watch_rc);
        if (on_top(lst)) {
            HANDLE th;
            RECT ir;
            int i, k, n = (int)SendMessageA(lst, LB_GETCOUNT, 0, 0);
            g_watch_hits = g_watch_frames = 0;
            g_watch_on = 1;
            th = CreateThread(NULL, 0, watch_thread, NULL, 0, NULL);
            Sleep(50);
            for (i = 0; i < 2; i++) {
                SetFocus(lst);
                SendMessageA(lst, LB_GETITEMRECT, 0, (LPARAM)&ir);
                SendMessageA(lst, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(20, ir.top + 2));
                for (k = 0; k < n && k < 8; k++) {
                    SendMessageA(lst, LB_GETITEMRECT, (WPARAM)k, (LPARAM)&ir);
                    SendMessageA(lst, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(20, (ir.top + ir.bottom) / 2));
                    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
                    Sleep(16);
                }
                SendMessageA(lst, WM_LBUTTONUP, 0, MAKELPARAM(20, ir.top + 2));
                Sleep(30);
                SetFocus(cmb);
                SendMessageA(cmb, CB_SHOWDROPDOWN, TRUE, 0);
                while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
                Sleep(60);
                SendMessageA(cmb, CB_SHOWDROPDOWN, FALSE, 0);
                while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
                Sleep(30);
            }
            g_watch_on = 0;
            WaitForSingleObject(th, 2000);
            CloseHandle(th);
            g_list_watch_seen = 1;
            if (on_top(lst)) g_list_watch_hits = g_watch_hits;
            if (getenv("HKOFN_ODD") || g_watch_hits)
                printf("     list watcher: %ld frames, %ld with bluish pixels (first %06lx)\n",
                       (long)g_watch_frames, (long)g_watch_hits, (unsigned long)g_watch_first);
        }
    }
    memset(&ci, 0, sizeof ci);
    ci.cbSize = sizeof ci;
    if (GetComboBoxInfo(cmb, &ci) && ci.hwndList) {
        SendMessageA(cmb, CB_SHOWDROPDOWN, TRUE, 0);
        {   /* the drop-down slides open (combo box animation): let it finish */
            MSG msg;
            DWORD t0;
            for (t0 = GetTickCount(); GetTickCount() - t0 < 300; Sleep(5))
                while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
                    if (msg.message == WM_COMMAND) continue;
                    DispatchMessageA(&msg);
                }
        }
        g_hl_drv = navy_item(ci.hwndList, (int)SendMessageA(ci.hwndList, LB_GETCURSEL, 0, 0), 1);
        SendMessageA(cmb, CB_SHOWDROPDOWN, FALSE, 0);
    }
}

static void CALLBACK tick(HWND h, UINT m, UINT_PTR id, DWORD t)
{
    HWND d = FindWindowA("#32770", "Choose Folder");
    SIZE sz = { 0, 0 };
    HWND ok;
    (void)h; (void)m; (void)t;
    if (!d) return;
    KillTimer(NULL, id);
    g_seen = 1;
    if (getenv("HKOFN_KIDS")) {   /* debugging: every child, hidden ones too */
        HWND c;
        RECT dr;
        static const POINT probe_pts[3] = { { 245, 260 }, { 100, 260 }, { 245, 235 } };
        int pi;
        GetClientRect(d, &dr);
        printf("     dialog client %ldx%ld\n", dr.right, dr.bottom);
        for (pi = 0; pi < 3; pi++) {
            HWND at = ChildWindowFromPointEx(d, probe_pts[pi], CWP_ALL);
            char cls[32] = "", txt[40] = "";
            if (at) { GetClassNameA(at, cls, sizeof cls); GetWindowTextA(at, txt, sizeof txt); }
            printf("     child at (%ld,%ld): %s id %d [%s] %s\n", probe_pts[pi].x, probe_pts[pi].y, cls,
                   at ? GetDlgCtrlID(at) : 0, txt, at == d ? "(dialog)" : "");
        }
        for (c = GetWindow(d, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
            char cls[32] = "", txt[40] = "";
            RECT r;
            GetClassNameA(c, cls, sizeof cls);
            GetWindowTextA(c, txt, sizeof txt);
            GetWindowRect(c, &r);
            MapWindowPoints(NULL, d, (POINT *)&r, 2);
            printf("     %-10s id %5d vis %d style %08lx ex %08lx (%ld,%ld)-(%ld,%ld) [%s]\n", cls, GetDlgCtrlID(c),
                   IsWindowVisible(c), (unsigned long)GetWindowLongA(c, GWL_STYLE),
                   (unsigned long)GetWindowLongA(c, GWL_EXSTYLE), r.left, r.top, r.right, r.bottom, txt);
        }
    }
    {   /* focus / shortcut cues always shown (owner decision 2026-11-13) */
        LRESULT ud = SendMessageA(d, WM_QUERYUISTATE, 0, 0), ul = SendMessageA(GetDlgItem(d, 1121), WM_QUERYUISTATE, 0, 0);
        if (getenv("HKOFN_ODD")) printf("     ui state: dialog %lx, list %lx\n", (long)ud, (long)ul);
        g_cues = !(ud & (UISF_HIDEFOCUS | UISF_HIDEACCEL)) && !(ul & (UISF_HIDEFOCUS | UISF_HIDEACCEL));
    }
    if (getenv("HKOFN_REDRAW_FIRST"))   /* debugging: force a full repaint first */
        RedrawWindow(d, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN | RDW_UPDATENOW);
    if (getenv("HKOFN_SHOT_EARLY")) {   /* debugging: the dialog before any check */
        const char *keep = g_shot;
        g_shot = getenv("HKOFN_SHOT_EARLY");
        save_shot(d);
        g_shot = keep;
    }
    g_grey = brush_is_c0((HBRUSH)SendMessageA(d, WM_CTLCOLORDLG, 0, (LPARAM)d));
    ok = GetDlgItem(d, IDOK);
    g_classic = ok && !SendMessageA(ok, BCM_GETIDEALSIZE, 0, (LPARAM)&sz);
    g_btnproc = ok && GetPropA(ok, "IS3X86_BtnProc") != NULL;
    {   /* comdlg32 adds "Network..." (psh14 = 1037) after WM_INITDIALOG */
        HWND net = GetDlgItem(d, 1037);
        g_net = !net || !IsWindowVisible(net) || GetPropA(net, "IS3X86_BtnProc") != NULL;
        g_net_seen = net && IsWindowVisible(net);
    }
    {
        HWND lst = GetDlgItem(d, 1121), cmb = GetDlgItem(d, 1137);
        g_lists = lst && GetPropA(lst, "IS3X86_CtlProc") && cmb && GetPropA(cmb, "IS3X86_CmbProc");
    }
    RedrawWindow(d, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    {   /* hover over the Directories list's down arrow (hot tracking) */
        HWND lst = GetDlgItem(d, 1121);
        SCROLLBARINFO s;
        RECT wr;
        memset(&s, 0, sizeof s);
        s.cbSize = sizeof s;
        if (lst && GetScrollBarInfo(lst, OBJID_VSCROLL, &s) &&
            !(s.rgstate[0] & STATE_SYSTEM_INVISIBLE) && GetWindowRect(lst, &wr)) {
            int x = s.rcScrollBar.left + 4, y = s.rcScrollBar.bottom - 4;
            HDC wdc;
            MSG msg;
            int i;
            SendMessageA(lst, WM_NCMOUSEMOVE, HTVSCROLL, MAKELPARAM(x, y));
            for (i = 0; i < 25; i++) {          /* let any hover animation run */
                while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
                Sleep(20);
            }
            wdc = GetWindowDC(lst);
            g_hover = GetPixel(wdc, x - wr.left, y - wr.top - 2) == RGB(0xC0, 0xC0, 0xC0) ||
                      GetPixel(wdc, x - wr.left - 2, y - wr.top - 2) == RGB(0xC0, 0xC0, 0xC0);
            g_hover_px = GetPixel(wdc, x - wr.left - 2, y - wr.top - 2);
            ReleaseDC(lst, wdc);
            g_hover_seen = 1;
            held_checks(lst);
            combo_checks(GetDlgItem(d, 1137));
            interim_check(GetDlgItem(d, 1121));
            kbd_scroll_check(d);
            press_checks(d);
            hl_checks(d);
        }
    }
    {   /* let the dialog repaint what the checks above uncovered */
        MSG msg;
        DWORD t0;
        for (t0 = GetTickCount(); GetTickCount() - t0 < 150; Sleep(5))
            while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_COMMAND) continue;
                DispatchMessageA(&msg);
            }
    }
    {   /* the area right of Network and below Drives is the gray face, not
         * white (owner field report 2026-11-14, Nick Tunes; cause: a
         * misaligned PolyPatBlt array on a combo box's parent-clipped DC) */
        HWND net = GetDlgItem(d, 1037), cmb = GetDlgItem(d, 1137);
        RECT nr, cr, dc;
        HDC sdc = GetDC(NULL);
        int x, bad = 0, n = 0;
        if (net && cmb && IsWindowVisible(net) && GetWindowRect(net, &nr) && GetWindowRect(cmb, &cr) &&
            GetClientRect(d, &dc)) {
            POINT br = { dc.right, dc.bottom };
            ClientToScreen(d, &br);
            for (x = nr.right + 2; x < br.x - 2; x++, n++)
                if (GetPixel(sdc, x, (nr.top + nr.bottom) / 2) != RGB(0xC0, 0xC0, 0xC0)) bad++;
            for (x = cr.left + 4; x < cr.right - 4; x++, n++)
                if (GetPixel(sdc, x, cr.bottom + (br.y - cr.bottom) / 2) != RGB(0xC0, 0xC0, 0xC0)) bad++;
            g_face_seen = n > 0;
            g_face_ok = n > 0 && !bad;
        }
        ReleaseDC(NULL, sdc);
    }
    if (getenv("HKOFN_ODD")) {   /* which window is at the dialog's lower right */
        RECT dr;
        POINT pt;
        HWND at;
        char cls[64] = "";
        GetWindowRect(d, &dr);
        pt.x = dr.right - 10; pt.y = dr.bottom - 15;
        at = WindowFromPoint(pt);
        if (at) GetClassNameA(at, cls, sizeof cls);
        printf("     at dialog lower right: %s (dialog itself %d, visible %d)\n", cls, at == d, at ? IsWindowVisible(at) : 0);
        EnumThreadWindows(GetCurrentThreadId(), list_tops, (LPARAM)&dr);
        {   /* the dialog rendered on request, to compare with the screen */
            const char *pw = getenv("HKOFN_PRINTWIN");
            if (pw) {
                const char *keep = g_shot;
                HDC sdc = GetDC(NULL), mdc = CreateCompatibleDC(sdc);
                int ww = dr.right - dr.left, wh = dr.bottom - dr.top;
                HBITMAP bm = CreateCompatibleBitmap(sdc, ww, wh), ob = (HBITMAP)SelectObject(mdc, bm);
                BITMAPINFOHEADER bi;
                BITMAPFILEHEADER bf;
                void *bits;
                HBITMAP dib;
                HDC ddc = CreateCompatibleDC(sdc);
                FILE *f;
                PrintWindow(d, mdc, 0);
                memset(&bi, 0, sizeof bi);
                bi.biSize = sizeof bi; bi.biWidth = ww; bi.biHeight = wh; bi.biPlanes = 1; bi.biBitCount = 24;
                dib = CreateDIBSection(ddc, (BITMAPINFO *)&bi, DIB_RGB_COLORS, &bits, NULL, 0);
                SelectObject(ddc, dib);
                BitBlt(ddc, 0, 0, ww, wh, mdc, 0, 0, SRCCOPY);
                GdiFlush();
                bi.biSizeImage = (DWORD)(((ww * 3 + 3) & ~3) * wh);
                memset(&bf, 0, sizeof bf);
                bf.bfType = 0x4D42; bf.bfOffBits = sizeof bf + sizeof bi; bf.bfSize = bf.bfOffBits + bi.biSizeImage;
                if ((f = fopen(pw, "wb")) != NULL) {
                    fwrite(&bf, sizeof bf, 1, f); fwrite(&bi, sizeof bi, 1, f); fwrite(bits, bi.biSizeImage, 1, f);
                    fclose(f);
                }
                DeleteDC(ddc); DeleteObject(dib);
                SelectObject(mdc, ob); DeleteObject(bm); DeleteDC(mdc); ReleaseDC(NULL, sdc);
                (void)keep;
            }
        }
    }
    save_shot(d);
    {   /* watch a navy point of the Directories selection while it closes */
        HWND lst = GetDlgItem(d, 1121);
        RECT ir;
        int sel = lst ? (int)SendMessageA(lst, LB_GETCURSEL, 0, 0) : -1;
        g_pw_th = NULL;
        if (sel >= 0 && SendMessageA(lst, LB_GETITEMRECT, (WPARAM)sel, (LPARAM)&ir) != LB_ERR) {
            SetFocus(lst);
            RedrawWindow(lst, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
            g_pw_pt.x = ir.right - 3; g_pw_pt.y = (ir.top + ir.bottom) / 2;
            ClientToScreen(lst, &g_pw_pt);
            if (WindowFromPoint(g_pw_pt) == lst) {
                g_pw_n = 0;
                g_pw_on = 1;
                g_pw_th = CreateThread(NULL, 0, pixel_watch, NULL, 0, NULL);
                Sleep(40);
            }
        }
    }
    PostMessageA(d, WM_COMMAND, IDCANCEL, 0);
}

static UINT_PTR CALLBACK enginehook(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)h; (void)w; (void)l;
    g_hook_calls++;
    return m == WM_INITDIALOG;
}

static void run(HMODULE res, LPOFNHOOKPROC hook, const char *label)
{
    OPENFILENAMEA o;
    char file[MAX_PATH] = "", what[128];
    DWORD flags = OFN_ENABLETEMPLATE | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    ZeroMemory(&o, sizeof o);
    o.lStructSize = sizeof o;
    o.hInstance = (HINSTANCE)res;
    o.lpTemplateName = MAKEINTRESOURCEA(10500);
    o.lpstrFile = file;
    o.nMaxFile = sizeof file;
    o.lpstrInitialDir = "C:\\";
    if (hook) { flags |= OFN_ENABLEHOOK; o.lpfnHook = hook; }
    o.Flags = flags;
    g_seen = g_grey = g_classic = g_btnproc = g_hook_calls = g_net = g_net_seen = g_lists = 0;
    g_hover = g_hover_seen = 0;
    g_px_arrow = g_px_track = g_px_page = g_thumb_moved = g_top_moved = g_after_ok = 0;
    g_thumb_pressed = g_thumb_raised = 0;
    g_interim_seen = g_interim_ok = g_kbd_seen = g_kbd_hits = 0;
    g_cmbbtn_open_up = 0;
    g_btn_seen = g_btn_down = g_btn_up = g_cmbbtn_seen = g_cmbbtn_down = g_cmbbtn_up = 0;
    g_cmb_seen = g_cmb_arrow = g_cmb_track = g_cmb_after = 0;
    g_face_seen = g_face_ok = 0;
    g_watch_total_hits = g_list_watch_seen = g_list_watch_hits = 0;
    g_edit_edge = g_edit_odd = g_edit_seen = g_edit_hooked = 0;
    g_hl_off = g_hl_dir = g_hl_drv = g_hl_seen = g_hl_click_down = g_hl_click = g_hl_nofocus = g_hl_click_seen = 0;
    SetTimer(NULL, 0, 200, tick);
    GetOpenFileNameA(&o);
    if (g_pw_th) {
        DWORD t0;
        for (t0 = GetTickCount(); GetTickCount() - t0 < 400; ) Sleep(5);
        g_pw_on = 0;
        WaitForSingleObject(g_pw_th, 2000);
        CloseHandle(g_pw_th);
        g_pw_th = NULL;
        if (getenv("HKOFN_ODD")) printf("     close: %ld colors\n", (long)g_pw_n);
        sprintf(what, "%s: Choose Folder closes without the compositor fade", label);
        check(g_pw_n >= 1 && g_pw_n <= 3, what);
    }
    sprintf(what, "%s: Choose Folder opened", label);         check(g_seen, what);
    sprintf(what, "%s: focus rectangles and shortcut underlines not hidden", label); check(g_cues, what);
    if (g_face_seen) {
        sprintf(what, "%s: gray face right of Network and below Drives (no white block)", label); check(g_face_ok, what);
    }
    sprintf(what, "%s: WM_CTLCOLORDLG -> #C0C0C0", label);   check(g_grey, what);
    sprintf(what, "%s: OK is the classic button", label);    check(g_classic, what);
    sprintf(what, "%s: OK drawn Windows 95 (btn_proc)", label); check(g_btnproc, what);
    sprintf(what, "%s: Network... drawn Windows 95%s", label, g_net_seen ? "" : " (not shown here)");
    check(g_net, what);
    sprintf(what, "%s: Directories list and Drives combo handed to the Windows 95 painters", label);
    check(g_lists, what);
    if (g_hover_seen) {
        sprintf(what, "%s: Directories scroll bar stays Windows 95 under the mouse (px %06lx)", label, g_hover_px);
        check(g_hover, what);
        sprintf(what, "%s: down arrow drawn pressed while held", label);           check(g_px_arrow, what);
        sprintf(what, "%s: track stays white / #C0C0C0 dither while scrolling", label); check(g_px_track, what);
        sprintf(what, "%s: held track part drawn inverted (black / #3F3F3F)", label);         check(g_px_page, what);
        sprintf(what, "%s: held thumb drawn pushed (flat, #808080 frame)", label); check(g_thumb_pressed, what);
        sprintf(what, "%s: released thumb raised again", label);                     check(g_thumb_raised, what);
        sprintf(what, "%s: thumb follows the drag", label);                         check(g_thumb_moved, what);
        sprintf(what, "%s: list scrolled by the drag", label);                      check(g_top_moved, what);
        sprintf(what, "%s: released: capture gone, arrows raised again", label);   check(g_after_ok, what);
        if (g_kbd_seen) {
            sprintf(what, "%s: Directories bar: no light frame on screen while scrolling fast by keyboard", label);
            check(g_kbd_hits == 0, what);
        }
        if (g_interim_seen) {
            sprintf(what, "%s: Directories bar as Windows itself repaints it: already Windows 95", label);
            check(g_interim_ok, what);
        }
        if (g_btn_seen) {
            sprintf(what, "%s: Cancel held: Windows 95 pushed (flat, #808080, no white edge)", label); check(g_btn_down, what);
            sprintf(what, "%s: Cancel released: raised again", label);                             check(g_btn_up, what);
        }
        if (g_cmbbtn_seen) {
            sprintf(what, "%s: Drives button held: pushed", label);    check(g_cmbbtn_down, what);
            sprintf(what, "%s: Drives button released (list open): raised", label); check(g_cmbbtn_open_up, what);
            sprintf(what, "%s: Drives button after the list closes: raised", label); check(g_cmbbtn_up, what);
        }
        if (g_hl_seen) {
            sprintf(what, "%s: Directories selection Windows 95 navy", label);  check(g_hl_dir, what);
            sprintf(what, "%s: Drives drop-down selection Windows 95 navy", label); check(g_hl_drv, what);
            if (getenv("HKOFN_ODD"))
                printf("     edits: %d visible, %d hooked, %d odd pixels\n", g_edit_seen, g_edit_hooked, g_edit_odd);
            sprintf(what, "%s: edit boxes: no bluish frame on screen while drag-selecting and losing focus", label);
            check(g_edit_seen > 0 && g_watch_total_hits == 0, what);
            if (g_list_watch_seen) {
                sprintf(what, "%s: Directories: no bluish frame while drag-selecting and opening Drives", label);
                check(g_list_watch_hits == 0, what);
            }
            sprintf(what, "%s: edit boxes keep the Windows 95 edge when focused and hovered", label);
            check(g_edit_seen > 0 && g_edit_edge == g_edit_seen, what);
            if (getenv("HKOFN_ODD")) {
                int k;
                for (k = 0; k < g_nodd; k++)
                    printf("       #%02x%02x%02x x%d (first: %s)\n", GetRValue(g_oddc[k]), GetGValue(g_oddc[k]),
                           GetBValue(g_oddc[k]), g_oddn[k], g_oddw[k]);
                g_nodd = 0;
            }
            sprintf(what, "%s: Directories painted off-screen (fast scrolling): navy", label); check(g_hl_off, what);
            if (g_hl_click_seen) {
                sprintf(what, "%s: Directories: folder clicked, button down, navy", label); check(g_hl_click_down, what);
                sprintf(what, "%s: Directories: folder clicked, navy", label);     check(g_hl_click, what);
                sprintf(what, "%s: Directories: folder opened by double-click, navy", label); check(g_hl_nofocus, what);
            }
        }
        if (g_cmb_seen) {
            sprintf(what, "%s: Drives drop-down: down arrow drawn pressed while held", label);  check(g_cmb_arrow, what);
            sprintf(what, "%s: Drives drop-down: track stays white / #C0C0C0 dither", label);   check(g_cmb_track, what);
            sprintf(what, "%s: Drives drop-down: scrolled, still open with its capture", label); check(g_cmb_after, what);
        } else {
            printf("skip %s: Drives drop-down shows no scroll bar\n", label);
        }
    } else {
        printf("skip %s: Directories list has no scroll bar here\n", label);
    }
    sprintf(what, "%s: lpfnHook and hook flag restored", label);
    check(o.lpfnHook == hook && (o.Flags & OFN_ENABLEHOOK) == (flags & OFN_ENABLEHOOK), what);
    if (hook) {
        sprintf(what, "%s: engine's own hook still called", label);
        check(g_hook_calls > 0, what);
    }
}

int main(int argc, char **argv)
{
    HMODULE res;
    if (argc < 3) return 2;
    g_real_hl = GetSysColor(COLOR_HIGHLIGHT);
    if (!LoadLibraryA(argv[1])) { printf("load failed %lu\n", GetLastError()); return 2; }
    res = LoadLibraryExA(argv[2], NULL, LOAD_LIBRARY_AS_DATAFILE);
    if (!res) { printf("_isres load failed %lu\n", GetLastError()); return 2; }
    if (argc > 3 && !strcmp(argv[3], "-manual")) {
        /* For hand testing: the dialog stays open, no checks, no cancel. */
        OPENFILENAMEA o;
        char file[MAX_PATH] = "";
        ZeroMemory(&o, sizeof o);
        o.lStructSize = sizeof o;
        o.hInstance = (HINSTANCE)res;
        o.lpTemplateName = MAKEINTRESOURCEA(10500);
        o.lpstrFile = file;
        o.nMaxFile = sizeof file;
        o.lpstrInitialDir = "C:\\";
        o.Flags = OFN_ENABLETEMPLATE | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | OFN_ENABLEHOOK;
        o.lpfnHook = enginehook;
        GetOpenFileNameA(&o);
        return 0;
    }
    g_shot = argc > 3 ? argv[3] : NULL;
    run(res, enginehook, "with engine hook");
    run(res, NULL, "without hook");
    printf("%s (%d failure%s)\n", fails ? "FAILED" : "PASSED", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
