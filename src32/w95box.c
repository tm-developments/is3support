/* w95box.c -- Windows 95 push buttons and message boxes.
 *
 * PORT DEVIATION, cosmetic.  Shared by is3x86.dll (x86redir.c: the
 * engine's wizard dialogs, status windows, file dialogs and message
 * boxes) and the launcher's own processes (setup32.exe's error boxes,
 * lzwserv.exe's).
 *
 * Push buttons (owner field run, Barbie, 2026-11-13; moved here from
 * x86redir.c 2026-11-14).  The classic user32 button paints its face
 * with today's near-white system button color, which no per-window
 * setting changes, so they are drawn here the Windows 95 way: #C0C0C0
 * face; raised edge white / #C0C0C0 over #808080 / black; pushed: black
 * and #808080 frame, text one pixel down-right; default button: extra
 * black frame; focus: dotted rectangle; disabled: embossed text.  The
 * user32 button still handles input and state; it paints straight to the
 * screen on state changes, so after those messages the face is drawn
 * again.
 *
 * Message boxes (owner decision 2026-11-14, replacing the visual styles
 * they had since 2026-11-12).  user32 builds a message box itself, past
 * any dialog wrapper, and since Vista paints its text on a white panel
 * above a gray button strip -- with or without visual styles, Windows 7's
 * classic theme included; only High Contrast drops the panel.  Windows
 * 95's box was one flat face.  For the length of the MessageBoxA call a
 * thread-local CBT hook catches the box's #32770 window as it is created
 * (and is removed at once); the box is subclassed: background, text and
 * icon statics on #C0C0C0, push buttons as above, focus cues always
 * shown, no compositor fade.  Icons and font stay Windows' own (owner:
 * the font does not matter).  Nothing under High Contrast. */
#include "w95box.h"
#include "w95icons.h"
#include <stdlib.h>
#include <string.h>

/* Scratch diagnostics (TB_DIAG builds only, never a release): lines to
 * %USERPROFILE%\Desktop\is3diag.log, as tbar.c's tb_log (a copy of its
 * own: lzwserv.exe links this file without tbar.c). */
#ifdef TB_DIAG
#include <stdarg.h>
#include <stdio.h>
static void w95_diag_log(const char *fmt, ...)
{
    char path[MAX_PATH], line[600];
    DWORD n;
    HANDLE f;
    va_list ap;
    int k;
    n = GetEnvironmentVariableA("USERPROFILE", path, MAX_PATH - 32);
    if (!n || n >= MAX_PATH - 32) return;
    lstrcatA(path, "\\Desktop\\is3diag.log");
    k = _snprintf(line, sizeof line - 3, "%7lu pid %lu tid %lu  ", (unsigned long)GetTickCount(),
                  GetCurrentProcessId(), GetCurrentThreadId());
    if (k < 0) k = 0;
    va_start(ap, fmt);
    _vsnprintf(line + k, sizeof line - 3 - (size_t)k, fmt, ap);
    va_end(ap);
    line[sizeof line - 3] = 0;
    lstrcatA(line, "\r\n");
    f = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                    OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    WriteFile(f, line, (DWORD)lstrlenA(line), &n, NULL);
    CloseHandle(f);
}
#define W95_LOG(...) w95_diag_log(__VA_ARGS__)
#else
#define W95_LOG(...) ((void)0)
#endif

typedef void (*w95_anyfn)(void);

static const COLORREF W95_WHITE = RGB(0xFF, 0xFF, 0xFF), W95_FACE = RGB(0xC0, 0xC0, 0xC0),
                      W95_DARK = RGB(0x80, 0x80, 0x80), W95_BLACK = RGB(0, 0, 0);

int w95_classic_ok(void)
{
    HIGHCONTRASTA hc;
    memset(&hc, 0, sizeof hc);
    hc.cbSize = sizeof hc;
    return !(SystemParametersInfoA(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0) &&
             (hc.dwFlags & HCF_HIGHCONTRASTON));
}

HBRUSH w95_face_brush(void)
{
    static HBRUSH b;
    if (!b) b = CreateSolidBrush(W95_FACE);
    return b;
}

void w95_hline(HDC dc, int x0, int x1, int y, COLORREF c)
{
    RECT r;
    HBRUSH b = CreateSolidBrush(c);
    SetRect(&r, x0, y, x1, y + 1);
    if (b) { FillRect(dc, &r, b); DeleteObject(b); }
}

void w95_vline(HDC dc, int x, int y0, int y1, COLORREF c)
{
    RECT r;
    HBRUSH b = CreateSolidBrush(c);
    SetRect(&r, x, y0, x + 1, y1);
    if (b) { FillRect(dc, &r, b); DeleteObject(b); }
}

void w95_frame1(HDC dc, RECT *r, COLORREF tl, COLORREF br)
{
    w95_hline(dc, r->left, r->right - 1, r->top, tl);
    w95_vline(dc, r->left, r->top, r->bottom - 1, tl);
    w95_hline(dc, r->left, r->right, r->bottom - 1, br);
    w95_vline(dc, r->right - 1, r->top, r->bottom, br);
    InflateRect(r, -1, -1);
}

/* ---- per-window values, process-local ---------------------------------
 * Open addressing, linear probing, backward-shift deletion; grows at half
 * full.  Keyed by window and name (the property names are short string
 * literals, compared by content: two modules may not share one copy).
 * A spin lock guards it: lookups are short, and the GDI color hooks call
 * get from any thread. */
typedef struct { HWND h; const char *name; void *value; } prop_ent;

static prop_ent     *g_props;
static unsigned      g_props_cap, g_props_n;
static volatile LONG g_props_lock;

static void props_lock(void)   { while (InterlockedExchange(&g_props_lock, 1)) Sleep(0); }
static void props_unlock(void) { InterlockedExchange(&g_props_lock, 0); }

static unsigned prop_hash(HWND h, const char *name)
{
    unsigned x = (unsigned)(ULONG_PTR)h * 2654435761u;
    while (*name) x = (x ^ (unsigned char)*name++) * 16777619u;
    return x;
}

static int prop_same(const prop_ent *e, HWND h, const char *name)
{
    return e->h == h && (e->name == name || !lstrcmpA(e->name, name));
}

/* Slot of (h, name), or of the empty slot where it would go. */
static unsigned prop_find(HWND h, const char *name)
{
    unsigned m = g_props_cap - 1, i = prop_hash(h, name) & m;
    while (g_props[i].h && !prop_same(&g_props[i], h, name)) i = (i + 1) & m;
    return i;
}

static int props_grow(void)
{
    unsigned cap = g_props_cap ? g_props_cap * 2 : 256, old = g_props_cap, k;
    prop_ent *was = g_props, *now;
    if (cap < old) return 0;
    now = (prop_ent *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, cap * sizeof *now);
    if (!now) return 0;
    g_props = now;
    g_props_cap = cap;
    for (k = 0; k < old; k++)
        if (was[k].h) g_props[prop_find(was[k].h, was[k].name)] = was[k];
    if (was) HeapFree(GetProcessHeap(), 0, was);
    return 1;
}

int w95_prop_set(HWND h, const char *name, void *value)
{
    unsigned i;
    int ok = 0;
    if (!h || !name) return 0;
    props_lock();
    if ((g_props_n + 1) * 2 <= g_props_cap || props_grow()) {
        i = prop_find(h, name);
        if (!g_props[i].h) {
            g_props[i].h = h;
            g_props[i].name = name;
            g_props_n++;
        }
        g_props[i].value = value;
        ok = 1;
    }
    props_unlock();
    if (ok) SetPropA(h, name, (HANDLE)1);        /* marker only, never read */
    return ok;
}

void *w95_prop_get(HWND h, const char *name)
{
    void *v = NULL;
    if (!h || !name) return NULL;
    props_lock();
    if (g_props_cap) {
        unsigned i = prop_find(h, name);
        if (g_props[i].h) v = g_props[i].value;
    }
    props_unlock();
    return v;
}

void w95_prop_del(HWND h, const char *name)
{
    if (!h || !name) return;
    props_lock();
    if (g_props_cap) {
        unsigned m = g_props_cap - 1, i = prop_find(h, name), j;
        if (g_props[i].h) {
            g_props[i].h = NULL;
            g_props_n--;
            /* backward shift: pull later entries of the run into the gap */
            for (j = (i + 1) & m; g_props[j].h; j = (j + 1) & m) {
                unsigned home = prop_hash(g_props[j].h, g_props[j].name) & m;
                if (((j - home) & m) >= ((j - i) & m)) {
                    g_props[i] = g_props[j];
                    g_props[j].h = NULL;
                    i = j;
                }
            }
        }
    }
    props_unlock();
    RemovePropA(h, name);
}

#define FOCUS_DOT 1          /* (x + y) & 1 of a dot, as DrawFocusRect */

/* ---- push buttons ---------------------------------------------------- */

int w95_btn_is_push(HWND b)
{
    LONG s = GetWindowLongA(b, GWL_STYLE);
    LONG t = s & BS_TYPEMASK;
    return (t == BS_PUSHBUTTON || t == BS_DEFPUSHBUTTON) && !(s & (BS_BITMAP | BS_ICON));
}

/* Is this window scaled by Windows (GDI scaling, 10 1703 on)? */
static int win_scaled(HWND h)
{
    RECT here, real;
    void *was;
#ifdef W95_TEST_SCALED
    (void)h; (void)here; (void)real; (void)was;
    return 1;                         /* re/chkdots_test.c: the scaled path at 100 % */
#endif
    if (!GetWindowRect(h, &here) || (was = w95_dpi_enter()) == NULL) return 0;
    if (!GetWindowRect(h, &real)) real = here;
    w95_dpi_leave(was);
    return real.right - real.left != here.right - here.left;
}

/* DrawFocusRect's dots one by one (owner, 10 at 150 %, 2026-11-30: the
 * rectangle was a thick gray band: GDI scaling draws the brush's pattern in
 * the screen's pixels, and the dots run together).  Same dots as
 * DrawFocusRect at 100 % on the gray face (focusdots). */
static void focus_dots(HDC dc, const RECT *f)
{
    int x, y;
    for (y = f->top; y < f->bottom; y++)
        for (x = f->left; x < f->right; x++) {
            if (y != f->top && y != f->bottom - 1 && x > f->left && x < f->right - 1)
                x = f->right - 1;
            if (((x + y) & 1) == FOCUS_DOT) PatBlt(dc, x, y, 1, 1, BLACKNESS);
        }
}

static void btn_draw_raw(HWND b, HDC dc)
{
    RECT r, t;
    LRESULT st = SendMessageA(b, BM_GETSTATE, 0, 0);
    int pushed = (st & BST_PUSHED) != 0, focus = GetFocus() == b;
    int def = (GetWindowLongA(b, GWL_STYLE) & BS_TYPEMASK) == BS_DEFPUSHBUTTON;
    int off = IsWindowEnabled(b) ? 0 : 1;
    char text[256];
    int len;
    HFONT font = (HFONT)SendMessageA(b, WM_GETFONT, 0, 0), old = NULL;
    UINT fmt = DT_CENTER | DT_VCENTER | DT_SINGLELINE;   /* cues always shown */

    /* Traced from Windows 95 USER.EXE (re/FINDINGS.md "Windows 95
     * USER.EXE"), the push button's paint, seg 8 0x0D2C:
     * - the default button (BS_DEFPUSHBUTTON) first gets a 1 px
     *   COLOR_WINDOWFRAME (black) frame (0x0D86); focus alone draws none
     *   (the port framed a focused button too until 2026-11-15);
     * - then DrawEdge through 0x509A with BF_SOFT (a 4.0 program): raised
     *   white / black, #C0C0C0 / #808080; pushed: sunken black / white,
     *   #808080 / #C0C0C0 -- but a pushed default button is BF_FLAT
     *   (0x0DA7): #808080 all round, then face;
     * - text (0x075E): centered in the client rect less 2 px (3 for the
     *   default), x = (l + r - w) / 2, y = (t + b - (h + 1)) / 2 -- a pixel
     *   higher than DT_VCENTER, the port's until 2026-11-15 -- one pixel
     *   down-right when pushed; disabled: DrawState DSS_DISABLED, white at
     *   +1,+1 under #808080 (the "slow machine" flags at DS:0x296 aside);
     * - focus (0x0AD5): DrawFocusRect on that text rect less 1 px: 3 px in,
     *   4 for the default button. */
    GetClientRect(b, &r);
    if (!w95_face_brush()) return;
    FillRect(dc, &r, w95_face_brush());
    if (def) w95_frame1(dc, &r, W95_BLACK, W95_BLACK);
    if (pushed && def) {
        w95_frame1(dc, &r, W95_DARK, W95_DARK);
    } else if (pushed) {
        w95_frame1(dc, &r, W95_BLACK, W95_WHITE);
        w95_frame1(dc, &r, W95_DARK, W95_FACE);
    } else {
        w95_frame1(dc, &r, W95_WHITE, W95_BLACK);
        w95_frame1(dc, &r, W95_FACE, W95_DARK);
    }

    len = GetWindowTextA(b, text, sizeof text);
    if (font) old = (HFONT)SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    GetClientRect(b, &t);
    InflateRect(&t, -(2 + def), -(2 + def));
    if (len > 0) {
        RECT m;
        int tw, th;
        SetRect(&m, 0, 0, 0, 0);
        DrawTextA(dc, text, len, &m, DT_SINGLELINE | DT_CALCRECT);
        tw = m.right - m.left;
        th = m.bottom - m.top;
        m.left = (t.left + t.right - tw) / 2;
        m.top = (t.top + t.bottom - (th + 1)) / 2;
        if (pushed) { m.left++; m.top++; }
        m.right = m.left + tw;
        m.bottom = m.top + th;
        fmt = DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOCLIP;
        if (off) {
            RECT e = m;
            OffsetRect(&e, 1, 1);
            SetTextColor(dc, W95_WHITE);
            DrawTextA(dc, text, len, &e, fmt);
            SetTextColor(dc, W95_DARK);
        } else {
            SetTextColor(dc, W95_BLACK);
        }
        DrawTextA(dc, text, len, &m, fmt);
    }
    if (font) SelectObject(dc, old);
    if (focus) {
        RECT f = t;
        InflateRect(&f, -1, -1);
        SetTextColor(dc, W95_BLACK);
        SetBkColor(dc, W95_FACE);
        if (win_scaled(b)) focus_dots(dc, &f);
        else DrawFocusRect(dc, &f);
    }
}

/* Off-screen first, then one copy: drawn straight to the window, the
 * compositor could show a frame between the face fill and the edges (a
 * one-frame plain button, re/pages_test.c, 2026-11-14). */
static void btn_draw(HWND b, HDC dc)
{
    RECT r;
    HDC m;
    HBITMAP bm, ob;
    HFONT f;
    GetClientRect(b, &r);
    m = r.right > 0 && r.bottom > 0 ? CreateCompatibleDC(dc) : NULL;
    bm = m ? CreateCompatibleBitmap(dc, r.right, r.bottom) : NULL;
    if (!bm) {
        if (m) DeleteDC(m);
        btn_draw_raw(b, dc);
        return;
    }
    ob = (HBITMAP)SelectObject(m, bm);
    f = (HFONT)GetCurrentObject(dc, OBJ_FONT);
    if (f) SelectObject(m, f);
    btn_draw_raw(b, m);
    BitBlt(dc, 0, 0, r.right, r.bottom, m, 0, 0, SRCCOPY);
    SelectObject(m, ob);
    DeleteObject(bm);
    DeleteDC(m);
}

static void btn_redraw(HWND b)
{
    HDC dc;
    if (!IsWindowVisible(b) || !(dc = GetDC(b))) return;
    btn_draw(b, dc);
    ReleaseDC(b, dc);
}

static LRESULT CALLBACK btn_proc(HWND b, UINT m, WPARAM w, LPARAM l)
{
    WNDPROC prev = (WNDPROC)(ULONG_PTR)w95_prop_get(b, W95_BTN_PROP);
    LRESULT r;
    PAINTSTRUCT ps;

    if (!prev) return DefWindowProcA(b, m, w, l);
    if (!w95_btn_is_push(b) || !w95_classic_ok()) return CallWindowProcA(prev, b, m, w, l);
    switch (m) {
    case WM_PAINT:
        if (w) { btn_draw(b, (HDC)w); return 0; }
        if (BeginPaint(b, &ps)) { btn_draw(b, ps.hdc); EndPaint(b, &ps); }
        return 0;
    case WM_PRINTCLIENT:
        btn_draw(b, (HDC)w);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_NCDESTROY:
        r = CallWindowProcA(prev, b, m, w, l);
        w95_prop_del(b, W95_BTN_PROP);
        return r;
    case BM_SETSTYLE:
        /* the dialog manager moving the default state: user32 would paint
         * its own classic button first (lParam TRUE), then this one */
        r = CallWindowProcA(prev, b, m, w, FALSE);
        if (l && IsWindow(b)) btn_redraw(b);
        return r;
    case BM_SETSTATE: case BM_CLICK:
    case WM_SETFOCUS: case WM_KILLFOCUS: case WM_ENABLE: case WM_SETTEXT:
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: case WM_LBUTTONUP:
    case WM_MOUSEMOVE: case WM_CAPTURECHANGED: case WM_KEYDOWN: case WM_KEYUP:
    case WM_UPDATEUISTATE: case WM_SYSCOLORCHANGE:
        r = CallWindowProcA(prev, b, m, w, l);
        if (IsWindow(b)) btn_redraw(b);
        return r;
    }
    return CallWindowProcA(prev, b, m, w, l);
}

void w95_btn_hook(HWND b)
{
    WNDPROC prev;
    if (!b || w95_prop_get(b, W95_BTN_PROP) || !w95_btn_is_push(b)) return;
    prev = (WNDPROC)GetWindowLongPtrA(b, GWLP_WNDPROC);
    if (prev && w95_prop_set(b, W95_BTN_PROP, (HANDLE)(ULONG_PTR)prev)) {
        SetWindowLongPtrA(b, GWLP_WNDPROC, (LONG_PTR)btn_proc);
        InvalidateRect(b, NULL, TRUE);
    }
}

/* ---- check boxes and option buttons on a scaled display -----------------
 * (owner, 10 x64 at 150 %, 2026-12-02, Rugrats' Finish page: "tab highlight
 * on checkboxes is not the same as the fixed ones on Finish")  user32 draws
 * their focus rectangle itself, and under GDI scaling its dots run together
 * into a solid band, as push buttons' did (focus_dots, CHK44).  Where
 * Windows scales the window, each such control has its own focus drawing
 * turned off (its UI state, UISF_HIDEFOCUS: user32 still draws everything
 * else) and gets focus_dots' Windows 95 dots instead, at exactly the
 * rectangle user32 uses: found once per text / size by drawing the control
 * off-screen (WM_PRINTCLIENT, unscaled) without and with its focus
 * rectangle and taking the box of the pixels that differ.  Not under High
 * Contrast (w95_classic_ok), not at 100 %. */
#define W95_CHK_PROP  "IS3X86_ChkProc"
#define W95_CHK_RECT  "IS3X86_ChkRect"     /* RECT *, heap; NULL = not found yet */

static int chk_is_target(HWND b)
{
    LONG s = GetWindowLongA(b, GWL_STYLE), t = s & BS_TYPEMASK;
    char cls[16];
    if (!GetClassNameA(b, cls, sizeof cls) || lstrcmpiA(cls, "Button")) return 0;
    if (s & (BS_PUSHLIKE | BS_BITMAP | BS_ICON)) return 0;
    return t == BS_CHECKBOX || t == BS_AUTOCHECKBOX || t == BS_RADIOBUTTON ||
           t == BS_AUTORADIOBUTTON || t == BS_3STATE || t == BS_AUTO3STATE;
}

/* One off-screen 32-bpp drawing of the control's client area. */
static DWORD *chk_render(HWND b, WNDPROC prev, int cx, int cy, HDC *pdc, HBITMAP *pbm, HBITMAP *pold)
{
    BITMAPINFO bi;
    void *bits = NULL;
    HDC m = CreateCompatibleDC(NULL);
    HBITMAP bm;
    if (!m) return NULL;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = cx;
    bi.bmiHeader.biHeight = -cy;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bm = CreateDIBSection(m, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!bm || !bits) { if (bm) DeleteObject(bm); DeleteDC(m); return NULL; }
    *pold = (HBITMAP)SelectObject(m, bm);
    CallWindowProcA(prev, b, WM_PRINTCLIENT, (WPARAM)m, PRF_CLIENT | PRF_ERASEBKGND);
    GdiFlush();
    *pdc = m;
    *pbm = bm;
    return (DWORD *)bits;
}

static void chk_unrender(HDC m, HBITMAP bm, HBITMAP old)
{
    SelectObject(m, old);
    DeleteObject(bm);
    DeleteDC(m);
}

/* The focus rectangle user32 draws for b (b has the focus); 0 if none. */
static int chk_find_rect(HWND b, WNDPROC prev, RECT *out)
{
    RECT c;
    int cx, cy, x, y, found = 0;
    HDC m1 = NULL, m2 = NULL;
    HBITMAP b1 = NULL, b2 = NULL, o1 = NULL, o2 = NULL;
    DWORD *p1, *p2;
    if (!GetClientRect(b, &c) || (cx = c.right) <= 0 || (cy = c.bottom) <= 0 || cx * cy > 1 << 20) return 0;
    p1 = chk_render(b, prev, cx, cy, &m1, &b1, &o1);         /* focus hidden (our state) */
    /* with it: shown for this drawing only, nothing painted on the screen */
    CallWindowProcA(prev, b, WM_SETREDRAW, FALSE, 0);
    CallWindowProcA(prev, b, WM_UPDATEUISTATE, MAKEWPARAM(UIS_CLEAR, UISF_HIDEFOCUS), 0);
    p2 = p1 ? chk_render(b, prev, cx, cy, &m2, &b2, &o2) : NULL;
    CallWindowProcA(prev, b, WM_UPDATEUISTATE, MAKEWPARAM(UIS_SET, UISF_HIDEFOCUS), 0);
    CallWindowProcA(prev, b, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(b, NULL, TRUE);        /* redraw off left it unpainted: once, the rect is kept */
    if (p1 && p2) {
        SetRect(out, cx, cy, -1, -1);
        for (y = 0; y < cy; y++)
            for (x = 0; x < cx; x++)
                if ((p1[y * cx + x] & 0xFFFFFF) != (p2[y * cx + x] & 0xFFFFFF)) {
                    if (x < out->left) out->left = x;
                    if (y < out->top) out->top = y;
                    if (x > out->right) out->right = x;
                    if (y > out->bottom) out->bottom = y;
                    found = 1;
                }
        if (found) { out->right++; out->bottom++; }
    }
    if (p1) chk_unrender(m1, b1, o1);
    if (p2) chk_unrender(m2, b2, o2);
    return found;
}

static void chk_forget(HWND b)
{
    RECT *r = (RECT *)w95_prop_get(b, W95_CHK_RECT);
    if (r) { w95_prop_del(b, W95_CHK_RECT); HeapFree(GetProcessHeap(), 0, r); }
}

static void chk_dots(HWND b, WNDPROC prev)
{
    RECT *r = (RECT *)w95_prop_get(b, W95_CHK_RECT);
    HDC dc;
    if (GetFocus() != b || !IsWindowVisible(b)) return;
    if (!r) {
        RECT f;
        if (!chk_find_rect(b, prev, &f)) return;
        if (!(r = (RECT *)HeapAlloc(GetProcessHeap(), 0, sizeof *r))) return;
        *r = f;
        if (!w95_prop_set(b, W95_CHK_RECT, r)) { HeapFree(GetProcessHeap(), 0, r); return; }
    }
    if ((dc = GetDC(b)) != NULL) {
        focus_dots(dc, r);
        ReleaseDC(b, dc);
    }
}

static LRESULT CALLBACK chk_proc(HWND b, UINT m, WPARAM w, LPARAM l)
{
    WNDPROC prev = (WNDPROC)(ULONG_PTR)w95_prop_get(b, W95_CHK_PROP);
    LRESULT r;
    if (!prev) return DefWindowProcA(b, m, w, l);
    if (m == WM_NCDESTROY) {
        r = CallWindowProcA(prev, b, m, w, l);
        chk_forget(b);
        w95_prop_del(b, W95_CHK_PROP);
        return r;
    }
    if (!w95_classic_ok() || !win_scaled(b)) return CallWindowProcA(prev, b, m, w, l);
    if (m == WM_UPDATEUISTATE && LOWORD(w) == UIS_CLEAR && (HIWORD(w) & UISF_HIDEFOCUS)) {
        WORD keep = (WORD)(HIWORD(w) & ~UISF_HIDEFOCUS);   /* our dots stand for its focus */
        if (!keep) return 0;
        w = MAKEWPARAM(UIS_CLEAR, keep);
    }
    if (m == WM_SETTEXT || m == WM_SIZE || m == WM_SETFONT) chk_forget(b);
    r = CallWindowProcA(prev, b, m, w, l);
    if (!IsWindow(b)) return r;
    switch (m) {
    case WM_KILLFOCUS:
        InvalidateRect(b, NULL, TRUE);           /* the dots go with a repaint */
        break;
    case WM_PAINT: case WM_SETFOCUS: case WM_ENABLE: case WM_SETTEXT: case BM_SETSTATE:
    case BM_SETCHECK: case BM_CLICK: case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_KEYDOWN:
    case WM_KEYUP: case WM_UPDATEUISTATE: case WM_CAPTURECHANGED: case WM_SIZE:
        chk_dots(b, prev);
        break;
    }
    return r;
}

/* A check box / option button of setup's own dialogs (x86redir.c btn_hook_one). */
void w95_chk_hook(HWND b)
{
    WNDPROC prev;
    if (!b || w95_prop_get(b, W95_CHK_PROP) || !chk_is_target(b)) return;
    prev = (WNDPROC)GetWindowLongPtrA(b, GWLP_WNDPROC);
    if (!prev || !w95_prop_set(b, W95_CHK_PROP, (HANDLE)(ULONG_PTR)prev)) return;
    SetWindowLongPtrA(b, GWLP_WNDPROC, (LONG_PTR)chk_proc);
    if (w95_classic_ok() && win_scaled(b)) {
        CallWindowProcA(prev, b, WM_UPDATEUISTATE, MAKEWPARAM(UIS_SET, UISF_HIDEFOCUS), 0);
        InvalidateRect(b, NULL, TRUE);
    }
}

/* ---- window helpers ---------------------------------------------------- */

/* The next composed frame, waited for at most max_ms (RC29, owner's RC28
 * Sandbox, 2026-11-20: Rugrats' and Abrams' file copy stalled now and
 * then until a click anywhere in setup).  DwmFlush blocks until the
 * compositor's next present, and the port waits on it with no limit in
 * the engine's own thread: every dissolve step (fxpace.c, Rugrats'
 * billboards during the copy), the page / prompt cover (x86redir.c
 * dwm_frame, Abrams' disk prompts), the restore (tbar.c), the caption
 * flight.  On the host (240 Hz) it returns every frame (scratch
 * flushprobe: 4.1 ms average on a still screen); where the compositor
 * presents only when something changes -- a remote or virtual display
 * such as the Sandbox's -- a frame already shown leaves it waiting for
 * the next change, which the mouse makes.  So DwmFlush runs on a thread
 * of its own and the caller waits for it at most max_ms; a flush still
 * pending is shared by the next caller.  Returns 1 if a frame came, 0 if
 * not (no compositor, or timed out: the caller goes on as without one). */
typedef HRESULT (WINAPI *w95_DwmFlush_t)(void);
static HMODULE w95_sys_lib(const char *name);
static w95_DwmFlush_t g_fr_flush;
static HANDLE g_fr_req, g_fr_done;
static volatile LONG g_fr_state;                          /* 0 none, 1 starting, 2 ready, 3 failed */

static DWORD WINAPI fr_flusher(LPVOID p)
{
    (void)p;
    while (WaitForSingleObject(g_fr_req, INFINITE) == WAIT_OBJECT_0) {
        (void)g_fr_flush();
        SetEvent(g_fr_done);
    }
    return 0;
}

int w95_frame_wait(DWORD max_ms)
{
    LONG s = InterlockedCompareExchange(&g_fr_state, 1, 0);
    if (s == 0) {                                         /* first caller sets it up */
        HMODULE d = w95_sys_lib("dwmapi.dll");
        HANDLE th = NULL;
        g_fr_flush = d ? (w95_DwmFlush_t)(w95_anyfn)GetProcAddress(d, "DwmFlush") : NULL;
        g_fr_req = CreateEventA(NULL, FALSE, FALSE, NULL);
        g_fr_done = CreateEventA(NULL, TRUE, TRUE, NULL); /* idle: done */
        if (g_fr_flush && g_fr_req && g_fr_done)
            th = CreateThread(NULL, 0, fr_flusher, NULL, 0, NULL);
        if (th) CloseHandle(th);
        InterlockedExchange(&g_fr_state, th ? 2 : 3);
        s = th ? 2 : 3;
    }
    while (s == 1) { Sleep(0); s = g_fr_state; }         /* another caller is setting it up */
    if (s != 2) return 0;
    if (WaitForSingleObject(g_fr_done, 0) == WAIT_OBJECT_0) {   /* none pending: ask for one */
        ResetEvent(g_fr_done);
        SetEvent(g_fr_req);
    }
    return WaitForSingleObject(g_fr_done, max_ms) == WAIT_OBJECT_0;
}

typedef HRESULT (WINAPI *w95_DwmSetWindowAttribute_t)(HWND, DWORD, LPCVOID, DWORD);

/* Windows 11's compositor fades a top-level window in and out over
 * ~130 ms, blending it with what lies behind (owner screen recording,
 * 2026-11-13).  dwmapi is loaded from the system folder, on demand. */
void w95_no_fade(HWND h)
{
    static w95_DwmSetWindowAttribute_t fn;
    static int tried;
    BOOL on = TRUE;
    if (!tried) {
        char p[MAX_PATH];
        UINT n = GetSystemDirectoryA(p, MAX_PATH - 12);
        HMODULE dwm = NULL;
        tried = 1;
        if (n && n < MAX_PATH - 12) {
            lstrcatA(p, "\\dwmapi.dll");
            dwm = LoadLibraryA(p);
        }
        if (dwm) fn = (w95_DwmSetWindowAttribute_t)(w95_anyfn)GetProcAddress(dwm, "DwmSetWindowAttribute");
    }
    if (fn && h && !(GetWindowLongA(h, GWL_STYLE) & WS_CHILD))
        fn(h, 3 /* DWMWA_TRANSITIONS_FORCEDISABLED */, &on, sizeof on);
}

int w95_cues_hide(WPARAM w)
{
    WORD act = LOWORD(w), flags = HIWORD(w);
    if (!w95_classic_ok()) return 0;
    if (act == UIS_INITIALIZE) return 1;
    return act == UIS_SET && (flags & (UISF_HIDEFOCUS | UISF_HIDEACCEL));
}

/* ---- the Windows 95 frame and title bar of a top-level window ----------
 * PORT DEVIATION, cosmetic (owner decision 2026-11-14: message boxes,
 * the wizard dialogs, Browse, a captioned setup background "and more").
 * Under the compositor a top-level window's frame and caption are drawn
 * by DWM (Windows 11's white title bar) and cannot be painted over.  So
 * for each such window: DWM's non-client rendering is turned off
 * (DWMWA_NCRENDERING_POLICY), the window is unthemed (classic user32
 * frame and metrics), corners are square (Windows 11), and after every
 * non-client update the frame is painted the Windows 95 way: the gray
 * bevelled border, a solid navy caption (#808080 when inactive -- the
 * Windows 98 gradient did not exist yet), the small icon where Windows
 * 95 showed one, the title in bold MS Sans Serif 8 (white; #C0C0C0
 * inactive) and raised gray caption buttons with black glyphs.  The
 * client area keeps its size (the window is resized for the new
 * frame).  Nothing under High Contrast.  The frame is owned outright
 * since the second version, below (Windows 95 sizes, no flicker). */
typedef HRESULT (WINAPI *w95_SetWindowTheme_t)(HWND, LPCWSTR, LPCWSTR);
#define W95_FRAME_ACT "IS3X86_FrameActive"     /* 2 active, 1 inactive */
#define W95_FRAME_CHILD "IS3X86_FrameChild"    /* set: a captioned child */
#define W95_NAVY RGB(0x00, 0x00, 0x80)

static HMODULE w95_sys_lib(const char *name)
{
    char p[MAX_PATH + 32];
    UINT n = GetSystemDirectoryA(p, MAX_PATH);
    if (n == 0 || n >= MAX_PATH || (UINT)lstrlenA(name) + n + 2 > sizeof p) return NULL;
    p[n] = '\\';
    lstrcpyA(p + n + 1, name);
    return LoadLibraryA(p);
}

void w95_untheme(HWND h)
{
    static w95_SetWindowTheme_t fn;
    static int tried;
    static const WCHAR none[1] = { 0 };
    if (!tried) {
        HMODULE ux = w95_sys_lib("uxtheme.dll");
        tried = 1;
        if (ux) fn = (w95_SetWindowTheme_t)(w95_anyfn)GetProcAddress(ux, "SetWindowTheme");
    }
    if (fn && h) fn(h, none, none);
}

static void w95_dwm_set(HWND h, DWORD attr, DWORD value)
{
    static w95_DwmSetWindowAttribute_t fn;
    static int tried;
    if (!tried) {
        HMODULE d = w95_sys_lib("dwmapi.dll");
        tried = 1;
        if (d) fn = (w95_DwmSetWindowAttribute_t)(w95_anyfn)GetProcAddress(d, "DwmSetWindowAttribute");
    }
    if (fn) fn(h, attr, &value, sizeof value);
}

static HFONT fr_font(void)                  /* bold MS Sans Serif 8, as Windows 95 */
{
    static HFONT f;
    if (!f) {
        LOGFONTA lf;
        HDC dc = GetDC(NULL);
        memset(&lf, 0, sizeof lf);
        lf.lfHeight = -MulDiv(8, dc ? GetDeviceCaps(dc, LOGPIXELSY) : 96, 72);
        if (dc) ReleaseDC(NULL, dc);
        lf.lfWeight = FW_BOLD;
        lf.lfCharSet = DEFAULT_CHARSET;
        lstrcpyA(lf.lfFaceName, "MS Sans Serif");
        f = CreateFontIndirectA(&lf);
    }
    return f;
}

HFONT w95_caption_font(void) { return fr_font(); }

static void fr_fill(HDC dc, const RECT *r, COLORREF c)
{
    HBRUSH b;
    if (r->right <= r->left || r->bottom <= r->top) return;
    if ((b = CreateSolidBrush(c)) != NULL) { FillRect(dc, r, b); DeleteObject(b); }
}

/* Marlett at cell height s, cached per size; NULL when the system has no
 * Marlett (then the glyphs are drawn by hand, below). */
static HFONT w95_marlett(int s)
{
    static HFONT f[64];
    static char tried[64];
    if (s <= 0 || s >= 64) return NULL;
    if (!tried[s]) {
        HDC dc = GetDC(NULL);
        tried[s] = 1;
        /* USER.EXE seg 6 0x0882: CreateFont(s, 0, 0, 0, FW_NORMAL, 0, 0, 0,
         * SYMBOL_CHARSET, 0, 0, 0, 0, "MARLETT").  Quality 0 then meant no
         * smoothing (Windows 95 had none); today it may be ClearType, so
         * NONANTIALIASED_QUALITY keeps the 1995 pixels. */
        f[s] = CreateFontA(s, 0, 0, 0, FW_NORMAL, 0, 0, 0, SYMBOL_CHARSET, 0, 0,
                           NONANTIALIASED_QUALITY, 0, "Marlett");
        if (f[s] && dc) {
            char face[LF_FACESIZE];
            HFONT of = (HFONT)SelectObject(dc, f[s]);
            if (!GetTextFaceA(dc, sizeof face, face) || lstrcmpiA(face, "Marlett")) {
                SelectObject(dc, of);
                DeleteObject(f[s]);
                f[s] = NULL;
            } else {
                SelectObject(dc, of);
            }
        }
        if (dc) ReleaseDC(NULL, dc);
    }
    return f[s];
}

/* Caption button glyph: 0 close, 1 minimize, 2 maximize, 3 restore, 4 help.
 * Traced from Windows 95 USER.EXE (re/FINDINGS.md "Windows 95 USER.EXE"):
 * DrawFrameControl(DFC_CAPTION) (seg 6 0x07C2) draws the glyph as one
 * Marlett character -- 'r' close, '0' minimize, '1' maximize, '2' restore,
 * 's' help (0x0927 / 0x075C) -- in a font as tall as the smaller side of
 * the button inside its 2 px edge, at (left + (w - s) / 2, top + (h - s) / 2)
 * of that inner rect (0x068E), one pixel down-right when pushed or
 * disabled; disabled: white there, then #808080 at the unmoved spot.
 * A 16x14 button: a 10 px cell at (3, 2).  Until 2026-11-15 the port drew
 * hand-measured glyphs; they stay as the fallback without Marlett. */
static void fr_glyph(HDC dc, const RECT *r, int kind, int pushed, int off)
{
    int w = r->right - r->left, h = r->bottom - r->top, n = ((w < h ? w : h) * 4) / 7, pass, i;
    {
        static const char ch[5] = { 'r', '0', '1', '2', 's' };
        int iw = w - 4, ih = h - 4, s = iw < ih ? iw : ih;
        HFONT mf = w95_marlett(s);
        if (mf && kind >= 0 && kind < 5) {
            int x = r->left + 2 + (iw - s) / 2, y = r->top + 2 + (ih - s) / 2;
            HFONT of = (HFONT)SelectObject(dc, mf);
            int obk = SetBkMode(dc, TRANSPARENT);
            COLORREF otc;
            if (pushed || off) { x++; y++; }
            otc = SetTextColor(dc, off ? W95_WHITE : W95_BLACK);
            TextOutA(dc, x, y, &ch[kind], 1);
            if (off) {
                SetTextColor(dc, W95_DARK);
                TextOutA(dc, x - 1, y - 1, &ch[kind], 1);
            }
            SetTextColor(dc, otc);
            SetBkMode(dc, obk);
            SelectObject(dc, of);
            return;
        }
    }
    /* no Marlett: the earlier hand-drawn glyphs, 8 px in a 14 px button */
    if (n < 4) n = 4;
    for (pass = off ? 0 : 1; pass < 2; pass++) {
        COLORREF c = pass ? (off ? W95_DARK : W95_BLACK) : W95_WHITE;
        int d = (pass ? 0 : 1) + (pushed ? 1 : 0);
        int x0 = r->left + (w - n) / 2 + d, y0 = r->top + (h - n) / 2 + d;
        switch (kind) {
        case 0:                                         /* X, two pixels wide */
            for (i = 0; i < n - 1; i++) {
                w95_hline(dc, x0 + i, x0 + i + 2, y0 + i, c);
                w95_hline(dc, x0 + n - 2 - i, x0 + n - i, y0 + i, c);
            }
            break;
        case 1:
            w95_hline(dc, x0, x0 + n - 1, y0 + n - 2, c);
            w95_hline(dc, x0, x0 + n - 1, y0 + n - 1, c);
            break;
        case 2:
            w95_hline(dc, x0, x0 + n, y0, c);
            w95_hline(dc, x0, x0 + n, y0 + 1, c);
            w95_hline(dc, x0, x0 + n, y0 + n - 2, c);
            w95_vline(dc, x0, y0, y0 + n - 1, c);
            w95_vline(dc, x0 + n - 1, y0, y0 + n - 1, c);
            break;
        case 3: {
            int m = n - 3;
            w95_hline(dc, x0 + 3, x0 + 3 + m, y0, c);
            w95_hline(dc, x0 + 3, x0 + 3 + m, y0 + 1, c);
            w95_vline(dc, x0 + 3 + m - 1, y0, y0 + m - 1, c);
            w95_hline(dc, x0, x0 + m, y0 + 3, c);
            w95_hline(dc, x0, x0 + m, y0 + 4, c);
            w95_hline(dc, x0, x0 + m, y0 + 3 + m - 2, c);
            w95_vline(dc, x0, y0 + 3, y0 + 3 + m - 1, c);
            w95_vline(dc, x0 + m - 1, y0 + 3, y0 + 3 + m - 1, c);
            break;
        }
        default: {                                      /* ? */
            int cx = x0 + n / 2;
            w95_hline(dc, cx - 2, cx + 2, y0, c);
            w95_vline(dc, cx - 3, y0 + 1, y0 + 3, c);
            w95_vline(dc, cx + 2, y0 + 1, y0 + 4, c);
            w95_vline(dc, cx, y0 + 4, y0 + n - 4, c);
            w95_hline(dc, cx, cx + 2, y0 + 4, c);
            w95_hline(dc, cx, cx + 1, y0 + n - 2, c);
            w95_hline(dc, cx, cx + 1, y0 + n - 1, c);
            break;
        }
        }
    }
}

/* The frame is owned here, not user32's classic one painted over (owner
 * 2026-11-14, after the first version: "the titlebar is not small
 * enough", "the title flickers when hovered", "the X button is
 * overridden when held down").  Windows 95 geometry at 96 dpi, scaled:
 * a 3 px border (4 px resizable, 1 px plain), a 19 px caption (20 for a
 * captioned child; fr_cap_h) whose
 * last row is the face-colored separator, 16x14 caption buttons 2 px
 * from the caption's top and right, the minimize button flush against
 * maximize, 2 px before close.  This window answers WM_NCCALCSIZE and
 * WM_NCHITTEST itself, paints the whole non-client area off-screen and
 * puts it on the screen in one blit, keeps user32 from painting the
 * caption first (WM_NCACTIVATE with lParam -1; WS_VISIBLE dropped for
 * the length of WM_SETTEXT / WM_SETICON, the usual way), and tracks a
 * held caption button itself: sunken while the mouse is over it, raised
 * when it leaves, the command (close, maximize / restore, minimize,
 * help) only on release over it.  Windows with a menu bar or window
 * scroll bars (none in setup) are left as Windows draws them. */
enum { FR_CLOSE, FR_MAX, FR_MIN, FR_HELP, FR_NBTN };

/* Windows 95 popup menus, below: the frame's window menu uses them. */
static int  mn_owner_msg(HWND h, UINT m, WPARAM w, LPARAM l, LRESULT *res);
static int  mn_convert(HMENU m);
static void mn_restore(HMENU m);
static void mn_restore_thread(void);
static void mn_hook_thread(void);
static void mn_anim_pause(void);
static void mn_anim_resume(void);
static HICON fr_winlogo(int sz);
static HMODULE mb_self(void);

typedef struct {
    int  w, h;                 /* window size */
    int  b;                    /* border */
    RECT cap;                  /* caption fill, window coordinates */
    int  ctop;                 /* first client row */
    RECT btn[FR_NBTN];         /* the buttons as drawn */
    RECT hit[FR_NBTN];         /* their hit-test slices (USER.EXE seg 6 0x281D) */
    int  sysw;                 /* the system-menu slice at the caption's left */
    int  on[FR_NBTN], off[FR_NBTN];
    int  icon;
    int  dpi;
} fr_geo;

static struct { HWND h; int which, down; } fr_track;

static int fr_owned(HWND h)
{
    LONG st = GetWindowLongA(h, GWL_STYLE);
    return (!(st & WS_CHILD) || w95_prop_get(h, W95_FRAME_CHILD)) &&
           (st & WS_CAPTION) == WS_CAPTION &&
           !(st & (WS_VSCROLL | WS_HSCROLL)) && !GetMenu(h);
}

static int fr_dpi(HWND h)
{
    HDC dc = GetDC(h);
    int d = dc ? GetDeviceCaps(dc, LOGPIXELSY) : 96;
    if (dc) ReleaseDC(h, dc);
    return d > 0 ? d : 96;
}

static int fr_border(LONG st, int dpi)
{
    if (st & WS_THICKFRAME) return MulDiv(4, dpi, 96);
    if (st & WS_DLGFRAME)   return MulDiv(3, dpi, 96);     /* every WS_CAPTION window */
    return MulDiv(1, dpi, 96);
}

/* Caption plus its separator row, measured on the owner's Windows 95
 * screenshots (2026-11-15): a top-level window (message box) 18 navy rows
 * + 1, the engine's captioned child status window ("Setup", Netscape
 * Navigator Gold's setup) 19 + 1.  The first version (2026-11-14) drew
 * 17 + 1 for both.
 * Windows 95 USER.EXE (traced 2026-11-15, re/FINDINGS.md "Windows 95
 * USER.EXE"): the frame painter (seg 6 0x332A) fills SM_CYSIZE (18) rows
 * and one separator row for every captioned window, child or not
 * (SM_CYCAPTION = CaptionHeight 18 + SM_CYBORDER, seg 21 0x11DB); the
 * child's 19 rows are kept as measured on the owner's screenshot (open
 * question in FINDINGS).  A tool window: SmCaptionHeight 13 + 1 = 14
 * (seg 21 0x121A; the port drew 15 until 2026-11-15). */
static int fr_cap_h(HWND h, LONG ex, int dpi)
{
    if (ex & WS_EX_TOOLWINDOW) return MulDiv(14, dpi, 96);
    return MulDiv(w95_prop_get(h, W95_FRAME_CHILD) ? 20 : 19, dpi, 96);
}

/* The flag icon w95_default_icon gave a window: Windows 95's "default icon"
 * for the caption-icon rule below. */
static HICON g_flag_sm, g_flag_big;

/* Has the window an icon of its own?  USER.EXE seg 6 0x31AE: the small /
 * big icon property, else the class icon, each unless it is the default
 * icon (DS:0x188 / 0x924). */
static int fr_own_icon(HWND h)
{
    HICON a = (HICON)SendMessageA(h, WM_GETICON, ICON_SMALL, 0);
    HICON b = (HICON)SendMessageA(h, WM_GETICON, ICON_BIG, 0);
    HICON app = LoadIconA(NULL, (LPCSTR)IDI_APPLICATION);
    HICON c = (HICON)GetClassLongPtrA(h, GCLP_HICON), d = (HICON)GetClassLongPtrA(h, GCLP_HICONSM);
    /* the EXE's icon given for the thumbnail (w95_default_icon) is not
     * the window's own either: Windows 95 drew none for it */
    if (a && a != g_flag_sm && a != g_flag_big && !w95_icon_injected(a)) return 1;
    if (b && b != g_flag_sm && b != g_flag_big && !w95_icon_injected(b)) return 1;
    /* nor is a class icon w95_class_icon set for the thumbnail */
    return (c && c != app && !w95_icon_placeholder(c)) || (d && d != app && !w95_icon_placeholder(d));
}

/* Traced from Windows 95 USER.EXE (re/FINDINGS.md "Windows 95 USER.EXE"):
 * - buttons (frame painter seg 6 0x332A, sizes seg 21 0x0E4B): each
 *   SM_CXSIZE - 2 x SM_CYSIZE - 4 (16x14), 2 px (SM_CXEDGE / SM_CYEDGE)
 *   from the caption's top and right, close; 2 px; maximize; minimize
 *   flush; a tool window has only close, SM_CXSMSIZE - 2 x SM_CYSMSIZE - 4
 *   (11x9; the port drew 13x11 and all buttons until 2026-11-15);
 * - hit test (seg 6 0x281D): full-caption-height SM_CXSIZE (18) slices
 *   from the right -- close, then maximize, then minimize, or help -- and
 *   the system menu in the first 18 px at the left (HTCAPTION there when
 *   no icon is drawn); until 2026-11-15 the port hit only the 16x14
 *   buttons;
 * - caption icon (seg 6 0x31AE): with WS_SYSMENU, never on a tool window;
 *   on a WS_EX_DLGMODALFRAME window only when it has an icon of its own
 *   (the port showed none there until 2026-11-15). */
static void fr_layout(HWND h, int w, int hh, fr_geo *g)
{
    LONG st = GetWindowLongA(h, GWL_STYLE), ex = GetWindowLongA(h, GWL_EXSTYLE);
    int ch, bh, bw, x, y, k, tool = (ex & WS_EX_TOOLWINDOW) != 0, slice, sx;
    memset(g, 0, sizeof *g);
    g->dpi = fr_dpi(h);
    g->w = w;
    g->h = hh;
    g->b = fr_border(st, g->dpi);
    ch = fr_cap_h(h, ex, g->dpi);
    SetRect(&g->cap, g->b, g->b, w - g->b, g->b + ch - 1);
    g->ctop = g->b + ch;
    bh = MulDiv(tool ? 9 : 14, g->dpi, 96);
    bw = MulDiv(tool ? 11 : 16, g->dpi, 96);
    slice = MulDiv(tool ? 13 : 18, g->dpi, 96);           /* SM_CXSMSIZE / SM_CXSIZE */
    y = g->b + MulDiv(2, g->dpi, 96);
    x = w - g->b - MulDiv(2, g->dpi, 96) - bw;
    sx = w - g->b;
    for (k = 0; k < FR_NBTN; k++) { SetRectEmpty(&g->btn[k]); SetRectEmpty(&g->hit[k]); }
    if (st & WS_SYSMENU) {
        HMENU sm = GetSystemMenu(h, FALSE);
        UINT cs = sm ? GetMenuState(sm, SC_CLOSE, MF_BYCOMMAND) : 0;
        SetRect(&g->btn[FR_CLOSE], x, y, x + bw, y + bh);
        SetRect(&g->hit[FR_CLOSE], sx - slice, g->b, sx, g->ctop);
        sx -= slice;
        g->on[FR_CLOSE] = 1;
        g->off[FR_CLOSE] = (cs != (UINT)-1 && (cs & (MF_GRAYED | MF_DISABLED))) ||
                           (GetClassLongA(h, GCL_STYLE) & CS_NOCLOSE);
        x -= MulDiv(2, g->dpi, 96) + bw;
        if (tool) {
            /* only close */
        } else if (st & (WS_MINIMIZEBOX | WS_MAXIMIZEBOX)) {
            SetRect(&g->btn[FR_MAX], x, y, x + bw, y + bh);
            SetRect(&g->hit[FR_MAX], sx - slice, g->b, sx, g->ctop);
            sx -= slice;
            g->on[FR_MAX] = 1;
            g->off[FR_MAX] = !(st & WS_MAXIMIZEBOX);
            x -= bw;
            SetRect(&g->btn[FR_MIN], x, y, x + bw, y + bh);
            SetRect(&g->hit[FR_MIN], sx - slice, g->b, sx, g->ctop);
            g->on[FR_MIN] = 1;
            g->off[FR_MIN] = !(st & WS_MINIMIZEBOX);
        } else if (ex & WS_EX_CONTEXTHELP) {
            SetRect(&g->btn[FR_HELP], x, y, x + bw, y + bh);
            SetRect(&g->hit[FR_HELP], sx - slice, g->b, sx, g->ctop);
            g->on[FR_HELP] = 1;
        }
        g->sysw = slice;
        g->icon = !tool && (!(ex & WS_EX_DLGMODALFRAME) || fr_own_icon(h));
    }
}

static void fr_geo_of(HWND h, fr_geo *g)
{
    RECT wr;
    GetWindowRect(h, &wr);
    fr_layout(h, wr.right - wr.left, wr.bottom - wr.top, g);
}

/* The caption's small icon and title, inside the caption fill `cap`; the
 * title ends at `right_end`.  Traced from Windows 95 USER.EXE DrawCaption
 * (seg 6 0x2E46, icon 0x2CA0): the icon gets a square cell as tall as the
 * caption fill, the icon SM_CXSMICON = (18 - 2) & ~1 = 16 px at
 * (left + (h - 16) / 2 + SM_CXBORDER, top + (h - 16) / 2); the title starts
 * SM_CXEDGE (2) after that cell and runs to the first button (ExtTextOut
 * clipped, or DrawTextEx DT_END_ELLIPSIS with a 2 px left margin and none
 * on the right), vertically centered on the font height.  Until 2026-11-15
 * the port put the icon and the title one pixel further left and stopped
 * the title 2 px short of the buttons. */
static void fr_title(HWND h, HDC dc, RECT cap, int right_end, int icon, int dpi, int active)
{
    char text[256];
    if (icon) {                                           /* the small icon */
        HICON ic = (HICON)SendMessageA(h, WM_GETICON, ICON_SMALL, 0);
        int ch = cap.bottom - cap.top, sz = (ch - MulDiv(2, dpi, 96)) & ~1;
        if (w95_icon_injected(ic)) ic = NULL;           /* given for the thumbnail only */
        if (!ic) ic = (HICON)SendMessageA(h, WM_GETICON, ICON_BIG, 0);
        if (w95_icon_injected(ic)) ic = NULL;
        if (!ic) ic = (HICON)GetClassLongPtrA(h, GCLP_HICONSM);
        if (w95_icon_placeholder(ic)) ic = NULL;        /* the thumbnail's placeholder */
        if (!ic) ic = (HICON)GetClassLongPtrA(h, GCLP_HICON);
        if (w95_icon_placeholder(ic)) ic = NULL;
        if (!ic && sz > 0) ic = fr_winlogo(sz);          /* none: Windows 95's flag */
        if (ic && sz > 0)
            DrawIconEx(dc, cap.left + (ch - sz) / 2 + MulDiv(1, dpi, 96), cap.top + (ch - sz) / 2, ic,
                       sz, sz, 0, NULL, DI_NORMAL);
        cap.left += ch;
    }
    {                                                     /* the title */
        int len = GetWindowTextA(h, text, sizeof text);
        RECT tr = cap;
        tr.left += MulDiv(2, dpi, 96);
        tr.right = right_end;
        if (len > 0 && tr.right > tr.left) {
            HFONT f = fr_font(), of = f ? (HFONT)SelectObject(dc, f) : NULL;
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, active ? W95_WHITE : W95_FACE);
            DrawTextA(dc, text, len, &tr,
                      DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX | DT_END_ELLIPSIS);
            if (of) SelectObject(dc, of);
        }
    }
}

static void fr_draw(HWND h, HDC dc, const fr_geo *g, int active)
{
    RECT e, band, cap = g->cap;
    int k, right_end = g->cap.right;

    SetRect(&e, 0, 0, g->w, g->h);
    fr_fill(dc, &e, W95_FACE);                            /* border, separator */
    w95_frame1(dc, &e, W95_FACE, W95_BLACK);
    w95_frame1(dc, &e, W95_WHITE, W95_DARK);
    fr_fill(dc, &cap, active ? W95_NAVY : W95_DARK);
    band = cap; band.top = cap.bottom; band.bottom = g->ctop;
    fr_fill(dc, &band, W95_FACE);

    for (k = 0; k < FR_NBTN; k++) {                       /* caption buttons */
        RECT f = g->btn[k];
        int pushed, kind;
        if (!g->on[k]) continue;
        pushed = fr_track.h == h && fr_track.which == k && fr_track.down;
        kind = k == FR_CLOSE ? 0 : k == FR_MAX ? (IsZoomed(h) ? 3 : 2) : k == FR_MIN ? 1 : 4;
        fr_fill(dc, &f, W95_FACE);
        /* USER.EXE seg 6 0x509A: EDGE_RAISED / EDGE_SUNKEN with BF_SOFT
         * (DrawEdge 0x4E12): raised = white over black, then the light
         * #C0C0C0 over #808080; sunken = black over white, then #808080
         * over the light.  The port drew the raised one unsoftened (the
         * window frame's order, white one row in) until 2026-11-15. */
        if (pushed) {
            w95_frame1(dc, &f, W95_BLACK, W95_WHITE);
            w95_frame1(dc, &f, W95_DARK, W95_FACE);
        } else {
            w95_frame1(dc, &f, W95_WHITE, W95_BLACK);
            w95_frame1(dc, &f, W95_FACE, W95_DARK);
        }
        fr_glyph(dc, &g->btn[k], kind, pushed, g->off[k]);
        if (g->btn[k].left < right_end) right_end = g->btn[k].left;
    }

    fr_title(h, dc, cap, right_end, g->icon, g->dpi, active);
}

/* The whole non-client area, drawn off-screen and put on the screen in
 * one blit (the client area clipped out), so nothing half-drawn shows. */
static void fr_paint(HWND h)
{
    fr_geo g;
    HDC wdc, mdc;
    HBITMAP bm, ob;
    RECT cr;
    POINT o = { 0, 0 };
    RECT wr;
    int active;

    if (!w95_classic_ok() || IsIconic(h) || !fr_owned(h)) return;
    fr_geo_of(h, &g);
    if (g.w <= 0 || g.h <= 0) return;
    active = (int)(ULONG_PTR)w95_prop_get(h, W95_FRAME_ACT);
    active = active ? active == 2 : GetActiveWindow() == h;
    if (w95_prop_get(h, W95_FRAME_CHILD)) active = 1;     /* as the old child path drew it */
    if (!(wdc = GetWindowDC(h))) return;
    mdc = CreateCompatibleDC(wdc);
    bm = mdc ? CreateCompatibleBitmap(wdc, g.w, g.h) : NULL;
    if (bm) {
        ob = (HBITMAP)SelectObject(mdc, bm);
        fr_draw(h, mdc, &g, active);
        GetWindowRect(h, &wr);
        GetClientRect(h, &cr);
        ClientToScreen(h, &o);
        OffsetRect(&cr, o.x - wr.left, o.y - wr.top);
        ExcludeClipRect(wdc, cr.left, cr.top, cr.right, cr.bottom);
        BitBlt(wdc, 0, 0, g.w, g.h, mdc, 0, 0, SRCCOPY);
        SelectObject(mdc, ob);
        DeleteObject(bm);
    }
    if (mdc) DeleteDC(mdc);
    ReleaseDC(h, wdc);
}

/* ---- Windows 95's minimize / maximize animation -------------------------
 * PORT DEVIATION, cosmetic (owner request 2026-11-15: "can the maximize
 * and minimizing animations from Win95 also be ported over"; "let's go").
 * Windows 95 USER.EXE (4.00.950, re/USER.EXE, not in the repo):
 * xxxMinMaximize (seg 13, 0x2768) calls DrawAnimatedRects(hwnd,
 * IDANI_CAPTION, from, to) (0x2FD6, worker 0x3106) BEFORE the window
 * moves, when the minimize animation setting is on (DS:0x11C) and the
 * window is visible and not a child (MDI children aside):
 *   minimize:            window rect -> the shell's HSHELL_GETMINRECT rect
 *   restore a minimized: that rect   -> the new rect
 *   anything else (maximize, un-maximize): window rect -> new rect
 *   (0x2AC9: only WS_MINIMIZE decides; the first trace, 2026-11-15,
 *   wrongly read un-maximize as not animated)
 * (none on minimize / restore when the shell gives no rect).  The worker draws an active caption
 * (DrawCaption DC_ACTIVE | DC_ICON | DC_TEXT, 0xD) SM_CYCAPTION - 1 rows
 * tall and as wide as the wider rect into a memory bitmap; a rect taller
 * than SM_CYCAPTION is first inset by the window's border.  Then, for
 * 250 ms by the system clock (GetSystemMsecCount, 0xFA): position = from
 * + (to - from) * elapsed / 250 for left, top and width (MulDiv), wait
 * for the clock to tick, put back the screen saved under the last
 * caption, save the screen under the new one, blit the caption's left
 * `width` columns there.  The last caption is erased at the end.
 * Under the compositor DrawAnimatedRects draws nothing (Windows 11, probe
 * 2026-11-15) and the screen cannot be drawn on, so the caption is a
 * click-through topmost layered window moved once per composed frame
 * (DwmFlush) instead of once per clock tick; the arithmetic is the same.
 * Without the compositor (XP, Windows 7 Basic) Windows animates the
 * window itself, so nothing is added there.  Where the caption goes when
 * minimizing: the program's own taskbar button, found through
 * accessibility (an_button_rect), else the middle of the taskbar. */
#define W95_FRAME_STATE "IS3X86_FrameState"    /* 1 normal, 2 maximized, 3 minimized */
#define W95_FRAME_CMD   "IS3X86_FrameCmd"      /* inside its own WM_SYSCOMMAND (depth) */
#define W95_FRAME_SD    "IS3X86_FrameShowDesk" /* set: minimized by Show Desktop */
#define AN_MS 250                              /* USER.EXE 0x3260: 0xFA */
typedef HRESULT (WINAPI *w95_DwmBool_t)(BOOL *);
typedef HRESULT (WINAPI *w95_DwmVoid_t)(void);

static w95_DwmBool_t an_dwm_on;
static w95_DwmVoid_t an_dwm_flush;

static int an_composed(void)
{
    static int tried;
    BOOL on = FALSE;
#ifdef W95_TEST_NOCOMP
    return 0;                         /* re/xpact_test.c: XP's no-compositor path on the host */
#endif
    if (!tried) {
        HMODULE d = w95_sys_lib("dwmapi.dll");
        tried = 1;
        if (d) {
            an_dwm_on = (w95_DwmBool_t)(w95_anyfn)GetProcAddress(d, "DwmIsCompositionEnabled");
            an_dwm_flush = (w95_DwmVoid_t)(w95_anyfn)GetProcAddress(d, "DwmFlush");
        }
    }
    return an_dwm_on && an_dwm_flush && SUCCEEDED(an_dwm_on(&on)) && on;
}

static int an_state(HWND h)
{
    return IsIconic(h) ? 3 : IsZoomed(h) ? 2 : 1;
}

/* The state the window is shown in, as WM_WINDOWPOSCHANGED records it:
 * ShowWindow(SW_RESTORE) first sends a no-move, no-size change with the
 * style already restored and the window still at -32000 (harness case
 * "ShowWindow SW_RESTORE", re/minani_test.c). */
static int an_placed(HWND h)
{
    RECT wr;
    if (IsIconic(h) || (GetWindowRect(h, &wr) && wr.left <= -32000)) return 3;
    return IsZoomed(h) ? 2 : 1;
}

/* ---- the program's own taskbar button (MSAA) ----------------------------
 * Windows 95 flew the caption to the program's taskbar button (the shell's
 * minimize rectangle, HSHELL_GETMINRECT), which no API hands a program.
 * The taskbar publishes its buttons through accessibility (MSAA): every
 * button with its name and screen rectangle (probe 2026-11-18, Windows
 * 11's XAML taskbar; Vista / 7 list theirs the same way).  Names come as
 * wide strings (BSTR): the project's third owner-approved wide-string
 * exception (2026-11-18), read-only, each name converted to the ANSI code
 * page at once.  It only runs where an_fly does (compositor on, so Vista
 * and later; never XP, Classic or Basic, where Windows animates to the
 * button itself, nor High Contrast, where the frames step aside).
 * Matching: the window's title, else the program's name -- its version
 * description, else its file name -- as a whole name or followed by
 * " - " (Windows 11 combines a program's windows under its name: "Name -
 * 1 running window").  A title match wins over a program-name match, and
 * among equals the taskbar on the window's monitor.  oleacc, ole32,
 * oleaut32 and version are loaded from the system folder on first use, so
 * no binary gains an import.  The lookup runs on a server thread (below)
 * and is waited on for at most AN_BTN_MS: a hung Explorer leaves setup
 * the taskbar's middle, as before (an answer that comes late is freed by
 * whichever side lets go last). */
#define COBJMACROS
#include <oleacc.h>

#ifndef AN_BTN_MS
#define AN_BTN_MS    150                      /* longest wait for an answer */
#endif
#define AN_BTN_NODES 3000                     /* elements visited at most */
#define AN_BTN_TRAYS 4

typedef HRESULT (WINAPI *an_AOFW_t)(HWND, DWORD, REFIID, void **);
typedef HRESULT (WINAPI *an_AC_t)(IAccessible *, LONG, LONG, VARIANT *, LONG *);
typedef HRESULT (WINAPI *an_CoInit_t)(LPVOID, DWORD);
typedef void    (WINAPI *an_SysFree_t)(BSTR);
typedef DWORD   (WINAPI *an_VerSize_t)(LPCSTR, LPDWORD);
typedef BOOL    (WINAPI *an_VerInfo_t)(LPCSTR, DWORD, DWORD, LPVOID);
typedef BOOL    (WINAPI *an_VerQuery_t)(LPCVOID, LPCSTR, LPVOID *, PUINT);

static an_AOFW_t     an_aofw;
static an_AC_t       an_children;
static an_CoInit_t   an_coinit;
static an_SysFree_t  an_sysfree;

static const IID an_iid_acc = { 0x618736E0, 0x3C3D, 0x11CF,
                                { 0x81, 0x0C, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71 } };

typedef struct an_btn {
    volatile LONG refs;                       /* the asker and the server */
    struct an_btn *next;
    HWND tray[AN_BTN_TRAYS];
    int ntray;
    char want[3][MAX_PATH];                   /* title, description, file name */
    HMONITOR mon;                             /* the window's monitor */
    RECT best;
    int best_score;                           /* 0 none; title 4, program 2; +1 own monitor */
    int nodes;
    HANDLE done;                              /* set when the server has answered */
} an_btn;

static void an_btn_release(an_btn *b)
{
    if (InterlockedDecrement(&b->refs) == 0) {
        if (b->done) CloseHandle(b->done);
        free(b);
    }
}

/* name is the button's, want what it must be: the whole name, or the
 * name followed by " - " (Windows 11's "Name - 1 running window"). */
static int an_btn_is(const char *name, const char *want)
{
    size_t n = strlen(want);
    if (!n || _strnicmp(name, want, n)) return 0;
    return name[n] == '\0' || (name[n] == ' ' && name[n + 1] == '-' && name[n + 2] == ' ');
}

static void an_btn_check(an_btn *b, IAccessible *acc, VARIANT self, const RECT *tr)
{
    BSTR name = NULL;
    char a[MAX_PATH];
    long x = 0, y = 0, w = 0, h = 0;
    int score = 0;
    RECT r;
    if (FAILED(IAccessible_get_accName(acc, self, &name)) || !name) return;
    a[0] = '\0';
    WideCharToMultiByte(CP_ACP, 0, name, -1, a, sizeof a, NULL, NULL);
    a[sizeof a - 1] = '\0';
    an_sysfree(name);
    if (an_btn_is(a, b->want[0])) score = 4;
    else if (an_btn_is(a, b->want[1]) || an_btn_is(a, b->want[2])) score = 2;
    if (!score || FAILED(IAccessible_accLocation(acc, &x, &y, &w, &h, self)) || w <= 0 || h <= 0)
        return;
    SetRect(&r, x, y, x + w, y + h);
    if (!IntersectRect(&r, &r, tr)) return;        /* on that taskbar */
    if (MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST) == b->mon) score++;
    if (score > b->best_score) {
        b->best_score = score;
        SetRect(&b->best, x, y, x + w, y + h);
    }
}

/* The element's role (ROLE_SYSTEM_*), 0 if none. */
static long an_btn_role(IAccessible *acc, VARIANT self)
{
    VARIANT r;
    memset(&r, 0, sizeof r);
    if (FAILED(IAccessible_get_accRole(acc, self, &r)) || r.vt != VT_I4) return 0;
    return r.lVal;
}

/* Task buttons are push buttons (or menu / drop-down buttons); nothing
 * under them, or under a title bar, menu bar, scroll bar or menu, is
 * walked. */
static int an_btn_kind(long role)
{
    switch (role) {
    case ROLE_SYSTEM_PUSHBUTTON: case ROLE_SYSTEM_BUTTONMENU: case ROLE_SYSTEM_BUTTONDROPDOWN:
        return 1;                                     /* a candidate */
    case ROLE_SYSTEM_TITLEBAR: case ROLE_SYSTEM_MENUBAR: case ROLE_SYSTEM_SCROLLBAR:
    case ROLE_SYSTEM_MENUPOPUP: case ROLE_SYSTEM_MENUITEM:
        return 2;                                     /* nothing of ours under it */
    }
    return 0;                                         /* a container: walked */
}

/* ---- the lookup server --------------------------------------------------
 * Each call into Explorer costs about a millisecond (Windows 11's XAML
 * taskbar: the whole tree 137 calls, 140-200 ms; the button list alone,
 * 14 buttons, ~31 ms; probes 2026-11-18).  So one background thread (in
 * the multithreaded apartment, kept for the process's life so the objects
 * it holds stay valid) answers the lookups one at a time and keeps the
 * button lists it found -- an element with buttons among its children,
 * per taskbar.  A lookup reads those lists first and walks the whole tree
 * only when they give nothing (the first time, or after Explorer
 * restarted).  w95_frame_hook asks once ahead (an_button_warm), so the
 * lists are ready by the first minimize. */
#define AN_BTN_LISTS 8
static struct { IAccessible *acc; HWND tray; } an_lists[AN_BTN_LISTS];   /* the server's own */
static int an_nlists;
static CRITICAL_SECTION an_q_cs;
static volatile LONG an_q_state;              /* 0 none, 1 being made, 2 ready, 3 failed */
static an_btn *an_q_head, *an_q_tail;
static HANDLE an_q_sem;

static void an_list_add(IAccessible *acc, HWND tray)
{
    int i;
    for (i = 0; i < an_nlists; i++) if (an_lists[i].acc == acc) return;
    if (an_nlists >= AN_BTN_LISTS) return;
    IAccessible_AddRef(acc);
    an_lists[an_nlists].acc = acc;
    an_lists[an_nlists++].tray = tray;
}

static void an_lists_drop(void)
{
    int i;
    for (i = 0; i < an_nlists; i++) IAccessible_Release(an_lists[i].acc);
    an_nlists = 0;
}

/* The children of acc: buttons checked (and acc kept as a list when it
 * has any), containers walked when walk is set. */
static void an_btn_walk(an_btn *b, IAccessible *acc, HWND tray, const RECT *tr, int depth, int walk)
{
    long n = 0, got = 0, i;
    int buttons = 0;
    VARIANT kids[64];
    if (depth > 8 || ++b->nodes > AN_BTN_NODES || b->best_score >= 5) return;
    if (FAILED(IAccessible_get_accChildCount(acc, &n)) || n <= 0) return;
    if (n > 64) n = 64;
    memset(kids, 0, sizeof kids);
    if (FAILED(an_children(acc, 0, n, kids, &got))) return;
    for (i = 0; i < got && i < n; i++) {
        if (kids[i].vt == VT_DISPATCH && kids[i].pdispVal) {
            IAccessible *c = NULL;
            if (b->best_score < 5 &&
                SUCCEEDED(kids[i].pdispVal->lpVtbl->QueryInterface(kids[i].pdispVal, &an_iid_acc,
                                                                   (void **)&c)) && c) {
                VARIANT s;
                int k;
                memset(&s, 0, sizeof s);
                s.vt = VT_I4;
                s.lVal = CHILDID_SELF;
                k = walk ? an_btn_kind(an_btn_role(c, s)) : 1;   /* a kept list: buttons */
                if (k == 1) {
                    buttons++;
                    an_btn_check(b, c, s, tr);
                } else if (k == 0 && walk) {
                    an_btn_walk(b, c, tray, tr, depth + 1, 1);
                }
                IAccessible_Release(c);
            }
            kids[i].pdispVal->lpVtbl->Release(kids[i].pdispVal);
        } else if (kids[i].vt == VT_I4 && b->best_score < 5) {
            if (!walk || an_btn_kind(an_btn_role(acc, kids[i])) == 1) {   /* a toolbar's buttons */
                buttons++;
                an_btn_check(b, acc, kids[i], tr);
            }
            b->nodes++;
        }
    }
    if (buttons && walk) an_list_add(acc, tray);
}

static void an_btn_answer(an_btn *b)
{
    int i;
    RECT tr;
    for (i = 0; i < an_nlists && b->best_score < 5; i++)          /* the lists kept */
        if (GetWindowRect(an_lists[i].tray, &tr))
            an_btn_walk(b, an_lists[i].acc, an_lists[i].tray, &tr, 0, 0);
    if (b->best_score) return;
    an_lists_drop();                                             /* the whole tree */
    for (i = 0; i < b->ntray && b->best_score < 5; i++) {
        IAccessible *acc = NULL;
        if (!GetWindowRect(b->tray[i], &tr)) continue;
        if (SUCCEEDED(an_aofw(b->tray[i], (DWORD)OBJID_CLIENT, &an_iid_acc, (void **)&acc)) && acc) {
            an_btn_walk(b, acc, b->tray[i], &tr, 0, 1);
            IAccessible_Release(acc);
        }
    }
}

static DWORD WINAPI an_btn_server(LPVOID p)
{
    (void)p;
    if (FAILED(an_coinit(NULL, COINIT_MULTITHREADED))) {
        an_q_state = 3;
        return 0;
    }
    for (;;) {
        an_btn *b;
        WaitForSingleObject(an_q_sem, INFINITE);
        EnterCriticalSection(&an_q_cs);
        b = an_q_head;
        if (b) {
            an_q_head = b->next;
            if (!an_q_head) an_q_tail = NULL;
        }
        LeaveCriticalSection(&an_q_cs);
        if (!b) continue;
        an_btn_answer(b);
        SetEvent(b->done);
        an_btn_release(b);
    }
}

/* SECURITY (review 2026-11-27): the taskbar's MSAA objects are taken only
 * from windows of the shell's own process (GetShellWindow's, which no
 * other program can claim).  Any program can make a window of the
 * taskbar's class, and the elevated process would otherwise ask it for a
 * COM object and call into it. */
static int an_shell_owned(HWND h)
{
    DWORD a = 0, b = 0;
    HWND s = GetShellWindow();
    if (!h || !s) return 0;
    GetWindowThreadProcessId(s, &a);
    GetWindowThreadProcessId(h, &b);
    return a && a == b;
}

static BOOL CALLBACK an_btn_trays(HWND h, LPARAM lp)
{
    an_btn *b = (an_btn *)lp;
    char cls[32];
    if (b->ntray < AN_BTN_TRAYS && GetClassNameA(h, cls, sizeof cls) &&
        !lstrcmpA(cls, "Shell_SecondaryTrayWnd") && an_shell_owned(h))
        b->tray[b->ntray++] = h;
    return TRUE;
}

/* The program's version description (the name Windows 11 groups its
 * windows under), "" when it has none. */
static void an_btn_describe(const char *exe, char *out, int cap)
{
    static an_VerSize_t vsize;
    static an_VerInfo_t vinfo;
    static an_VerQuery_t vquery;
    static int tried;
    DWORD hnd = 0, n;
    void *buf, *val = NULL;
    UINT len = 0;
    WORD *tr = NULL;
    char key[64];
    out[0] = '\0';
    if (!tried) {
        HMODULE v = w95_sys_lib("version.dll");
        tried = 1;
        if (v) {
            vsize  = (an_VerSize_t)(w95_anyfn)GetProcAddress(v, "GetFileVersionInfoSizeA");
            vinfo  = (an_VerInfo_t)(w95_anyfn)GetProcAddress(v, "GetFileVersionInfoA");
            vquery = (an_VerQuery_t)(w95_anyfn)GetProcAddress(v, "VerQueryValueA");
        }
    }
    if (!vsize || !vinfo || !vquery || (n = vsize(exe, &hnd)) == 0 || n > 1 << 20) return;
    if (!(buf = malloc(n))) return;
    if (vinfo(exe, 0, n, buf) &&
        vquery(buf, "\\VarFileInfo\\Translation", (void **)&tr, &len) && tr && len >= 4) {
        wsprintfA(key, "\\StringFileInfo\\%04x%04x\\FileDescription", tr[0], tr[1]);
        if (vquery(buf, key, &val, &len) && val && len > 1) lstrcpynA(out, (const char *)val, cap);
    }
    free(buf);
}

/* The server, started on first use; 0 when the accessibility DLLs or the
 * thread are not there. */
static int an_btn_ready(void)
{
    LONG st = InterlockedCompareExchange(&an_q_state, 1, 0);
    if (st == 0) {
        HMODULE acc = w95_sys_lib("oleacc.dll"), ole = w95_sys_lib("ole32.dll"),
                aut = w95_sys_lib("oleaut32.dll");
        HANDLE th = NULL;
        if (acc && ole && aut) {
            an_aofw     = (an_AOFW_t)(w95_anyfn)GetProcAddress(acc, "AccessibleObjectFromWindow");
            an_children = (an_AC_t)(w95_anyfn)GetProcAddress(acc, "AccessibleChildren");
            an_coinit   = (an_CoInit_t)(w95_anyfn)GetProcAddress(ole, "CoInitializeEx");
            an_sysfree  = (an_SysFree_t)(w95_anyfn)GetProcAddress(aut, "SysFreeString");
        }
        if (an_aofw && an_children && an_coinit && an_sysfree &&
            (an_q_sem = CreateSemaphoreA(NULL, 0, 0x7FFF, NULL)) != NULL) {
            InitializeCriticalSection(&an_q_cs);
            th = CreateThread(NULL, 0, an_btn_server, NULL, 0, NULL);
        }
        if (th) CloseHandle(th);
        an_q_state = th ? 2 : 3;
        return th != NULL;
    }
    while (an_q_state == 1) Sleep(0);
    return an_q_state == 2;
}

/* A lookup for h, queued for the server; NULL if none could be made. */
static an_btn *an_btn_ask(HWND h)
{
    an_btn *b;
    char exe[MAX_PATH];
    const char *base;
    if (!an_btn_ready() || !(b = (an_btn *)calloc(1, sizeof *b))) return NULL;
    if (!(b->done = CreateEventA(NULL, TRUE, FALSE, NULL))) {
        free(b);
        return NULL;
    }
    b->refs = 2;
    if ((b->tray[0] = FindWindowA("Shell_TrayWnd", NULL)) != NULL && an_shell_owned(b->tray[0]))
        b->ntray = 1;
    EnumWindows(an_btn_trays, (LPARAM)b);
    GetWindowTextA(h, b->want[0], MAX_PATH);
    exe[0] = '\0';
    if (GetModuleFileNameA(NULL, exe, sizeof exe) && exe[0]) {
        an_btn_describe(exe, b->want[1], MAX_PATH);
        base = strrchr(exe, '\\');
        lstrcpynA(b->want[2], base ? base + 1 : exe, MAX_PATH);
    }
    b->mon = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
    EnterCriticalSection(&an_q_cs);
    if (an_q_tail) an_q_tail->next = b; else an_q_head = b;
    an_q_tail = b;
    LeaveCriticalSection(&an_q_cs);
    ReleaseSemaphore(an_q_sem, 1, NULL);
    return b;
}

/* Ahead of the first minimize: the lists found, nothing waited on. */
static void an_button_warm(HWND h)
{
    an_btn *b = an_btn_ask(h);
    if (b) an_btn_release(b);
}

/* The program's own taskbar button for h, or 0 (not found in time). */
static int an_button_rect(HWND h, RECT *r)
{
    an_btn *b = an_btn_ask(h);
    int found = 0;
    if (!b) return 0;
    if (WaitForSingleObject(b->done, AN_BTN_MS) == WAIT_OBJECT_0 && b->best_score) {
        *r = b->best;
        found = 1;
    }
    an_btn_release(b);
    return found;
}

/* For the harness (re/minbtn_test.c): the button an_fly would use, and
 * the lookup's time in ms; 0 when not found in time. */
int w95_taskbar_button(HWND h, RECT *r, DWORD *ms)
{
    DWORD t0 = GetTickCount();
    int ok = an_button_rect(h, r);
    if (ms) *ms = GetTickCount() - t0;
    return ok;
}

/* Where a minimized window goes, or comes back from: the shell's
 * minimize rectangle, by Windows 95 the taskbar button.  The program's own
 * button (an_button_rect), else the middle of the taskbar, a button's
 * width (Windows 95: 160 px at most). */
#define AN_LAST_N 16
static struct { HWND h; RECT r; } an_last[AN_LAST_N];   /* the button each window last flew to / from */
static CRITICAL_SECTION an_last_cs;
static volatile LONG an_last_init;

static void an_last_lock(void)
{
    if (InterlockedCompareExchange(&an_last_init, 1, 0) == 0) {
        InitializeCriticalSection(&an_last_cs);
        an_last_init = 2;
    }
    while (an_last_init != 2) Sleep(0);
    EnterCriticalSection(&an_last_cs);
}

/* Kept / read back: when the lookup runs out of time (Win+Shift+M brings
 * every window back at once and the taskbar is busy: harness minani, the
 * caption came from the taskbar's middle), the button found last time,
 * where a minimized window's button still is. */
static void an_last_put(HWND h, const RECT *r)
{
    int i, free_i = -1;
    an_last_lock();
    for (i = 0; i < AN_LAST_N; i++) {
        if (an_last[i].h == h) break;
        if (free_i < 0 && (!an_last[i].h || !IsWindow(an_last[i].h))) free_i = i;
    }
    if (i == AN_LAST_N) i = free_i >= 0 ? free_i : (int)((ULONG_PTR)h % AN_LAST_N);
    an_last[i].h = h;
    an_last[i].r = *r;
    LeaveCriticalSection(&an_last_cs);
}

static void an_last_drop(HWND h)
{
    int i;
    if (an_last_init != 2) return;
    an_last_lock();
    for (i = 0; i < AN_LAST_N; i++)
        if (an_last[i].h == h) an_last[i].h = NULL;
    LeaveCriticalSection(&an_last_cs);
}

static int an_last_get(HWND h, RECT *r)
{
    int i, ok = 0;
    an_last_lock();
    for (i = 0; i < AN_LAST_N && !ok; i++)
        if (an_last[i].h == h) { *r = an_last[i].r; ok = 1; }
    LeaveCriticalSection(&an_last_cs);
    return ok;
}

static int an_min_rect(HWND h, RECT *r)
{
    HWND tray = FindWindowA("Shell_TrayWnd", NULL);
    RECT t;
    int dpi = fr_dpi(h), w = MulDiv(160, dpi, 96), cx, cy;
    if (an_button_rect(h, r)) {                           /* its own button */
        an_last_put(h, r);
        return 1;
    }
    if (an_last_get(h, r)) return 1;                      /* found last time */
    if (!tray || !GetWindowRect(tray, &t) || IsRectEmpty(&t)) return 0;
    cx = (t.left + t.right) / 2;
    cy = (t.top + t.bottom) / 2;
    if (t.right - t.left >= t.bottom - t.top) {          /* along the bottom or top */
        if (w > t.right - t.left) w = t.right - t.left;
        SetRect(r, cx - w / 2, t.top, cx - w / 2 + w, t.bottom);
    } else {                                              /* along a side */
        int hh = MulDiv(24, dpi, 96);
        SetRect(r, t.left, cy - hh / 2, t.right, cy - hh / 2 + hh);
    }
    return 1;
}

static LONGLONG an_ms(void)
{
    static LARGE_INTEGER f;
    LARGE_INTEGER c;
    if (!f.QuadPart && !QueryPerformanceFrequency(&f)) return GetTickCount();
    QueryPerformanceCounter(&c);
    return c.QuadPart * 1000 / f.QuadPart;
}

static LRESULT CALLBACK an_wndproc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    return DefWindowProcA(h, m, w, l);
}

/* The click-through topmost window class the animations draw in. */
static int an_class(void)
{
    static ATOM cls;
    if (!cls) {
        WNDCLASSA wc;
        memset(&wc, 0, sizeof wc);
        wc.lpfnWndProc = an_wndproc;
        wc.hInstance = GetModuleHandleA(NULL);
        wc.lpszClassName = "IS3W95Anim";
        cls = RegisterClassA(&wc);
        if (!cls && GetLastError() == ERROR_CLASS_ALREADY_EXISTS) cls = 1;
    }
    return cls != 0;
}

/* USER.EXE seg 13 0x3106, as a layered window. */
static void an_fly(HWND h, const RECT *from, const RECT *to)
{
    LONG st = GetWindowLongA(h, GWL_STYLE), ex = GetWindowLongA(h, GWL_EXSTYLE);
    int dpi = fr_dpi(h), b = fr_border(st, dpi), cyc = fr_cap_h(h, ex, dpi), cy = cyc - 1;
    int fx = from->left, fy = from->top, fw = from->right - from->left;
    int tx = to->left, ty = to->top, tw = to->right - to->left, mw;
    HDC sdc, mdc = NULL;
    HBITMAP bm = NULL, ob = NULL;
    HWND ov = NULL;
    HINSTANCE inst = GetModuleHandleA(NULL);
    LONGLONG t0, e;
    fr_geo g;

    if (from->bottom - from->top > cyc) { fx += b; fy += b; fw -= 2 * b; }   /* 0x3180 */
    if (to->bottom - to->top > cyc)     { tx += b; ty += b; tw -= 2 * b; }   /* 0x319C */
    if (fw < 1) fw = 1;
    if (tw < 1) tw = 1;
    mw = fw > tw ? fw : tw;                               /* 0x31C7 */
    if (cy < 1) return;

    if (!an_class()) return;
    if (!(sdc = GetDC(NULL))) return;
    mdc = CreateCompatibleDC(sdc);
    bm = mdc ? CreateCompatibleBitmap(sdc, mw, cy) : NULL;
    if (bm) {
        RECT cap;
        ob = (HBITMAP)SelectObject(mdc, bm);
        SetRect(&cap, 0, 0, mw, cy);
        fr_fill(mdc, &cap, W95_NAVY);
        fr_geo_of(h, &g);                                 /* the icon as the caption shows it */
        fr_title(h, mdc, cap, mw, g.icon, dpi, 1);
        ov = CreateWindowExA(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW |
                             WS_EX_TRANSPARENT | WS_EX_NOACTIVATE,
                             "IS3W95Anim", "", WS_POPUP, fx, fy, fw, cy, NULL, NULL, inst, NULL);
    }
    if (ov) {
        BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, 0 };
        POINT src = { 0, 0 }, pt;
        SIZE sz;
        w95_no_fade(ov);
        pt.x = fx; pt.y = fy; sz.cx = fw; sz.cy = cy;
        UpdateLayeredWindow(ov, sdc, &pt, &sz, mdc, &src, 0, &bf, ULW_ALPHA);
        SetWindowPos(ov, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        if (!w95_frame_wait(50)) Sleep(10);
        t0 = an_ms();                                     /* 0x321D: after the first caption */
        for (e = 0; e <= AN_MS; e = an_ms() - t0) {
            pt.x = fx + MulDiv(tx - fx, (int)e, AN_MS);
            pt.y = fy + MulDiv(ty - fy, (int)e, AN_MS);
            sz.cx = fw + MulDiv(tw - fw, (int)e, AN_MS);
            if (sz.cx < 1) sz.cx = 1;
            UpdateLayeredWindow(ov, sdc, &pt, &sz, mdc, &src, 0, &bf, ULW_ALPHA);
            if (!w95_frame_wait(50)) Sleep(10);            /* the next composed frame (bounded, RC29) */
        }
        DestroyWindow(ov);                                /* 0x332D: erased */
    }
    if (ob) SelectObject(mdc, ob);
    if (bm) DeleteObject(bm);
    if (mdc) DeleteDC(mdc);
    ReleaseDC(NULL, sdc);
}

/* ---- Win+M: the shell's minimize that keeps the flight ---------------------
 * Owner, 2026-11-21: Show Desktop (Win+D, the taskbar's corner button) has
 * no flight, but Win+M (Minimize All) and Win+Shift+M (its undo) keep it.
 * The window cannot tell them apart: all three minimize it from Explorer's
 * thread with no command, in the same messages (scratch sdprobe2.c, FINDINGS
 * "Show Desktop and the minimize flight"); only the key pressed differs.
 * So the minimize is Win+M when the Windows key and M are held at that
 * moment (GetAsyncKeyState: a person still holds them ~80 ms in, probe
 * winmdbg2.c; Explorer acts on the M's key-down).  For a quick tap, M let
 * go before Explorer's minimize arrives: a thread of its own receives the
 * keyboard's raw input in the background (RIDEV_INPUTSINK, a message-only
 * window; no hook, nothing in any other program's input path) and keeps
 * one thing, the time of the last M seen while a Windows key was down.
 * Raw input never gets the key-down of a key that fires a shell hotkey
 * (probe: Win+M's M arrives as its key-up only), so it is the key-up that
 * counts.  No other key is kept, logged or passed on.  Started with the
 * first framed window that can fly (compositor on, animation on), never on
 * XP's Classic / Basic path. */
#define AN_WINM_MS 500
static volatile LONG an_winm_at;                          /* GetTickCount of the last Win+M, 0 = none */
static volatile LONG an_keys_state;                       /* 0 not started, 1 starting, 2 on, 3 failed */

static LRESULT CALLBACK an_keys_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    static int lwin, rwin;
    if (m == WM_INPUT) {
        RAWINPUT ri;
        UINT sz = sizeof ri;
        if (GetRawInputData((HRAWINPUT)l, RID_INPUT, &ri, &sz, sizeof(RAWINPUTHEADER)) != (UINT)-1 &&
            ri.header.dwType == RIM_TYPEKEYBOARD) {
            int up = (ri.data.keyboard.Flags & RI_KEY_BREAK) != 0;
            USHORT vk = ri.data.keyboard.VKey;
            if (vk == VK_LWIN) lwin = !up;
            else if (vk == VK_RWIN) rwin = !up;
            else if (vk == 'M' && (lwin || rwin)) {      /* the key-up: see above */
                LONG t = (LONG)GetTickCount();
                InterlockedExchange(&an_winm_at, t ? t : 1);
            }
        }
    }
    return DefWindowProcA(h, m, w, l);
}

static DWORD WINAPI an_keys_thread(LPVOID p)
{
    WNDCLASSA wc;
    RAWINPUTDEVICE rid;
    HWND h;
    MSG msg;
    (void)p;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = an_keys_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "IS3W95Keys";
    RegisterClassA(&wc);
    h = CreateWindowExA(0, "IS3W95Keys", "", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, wc.hInstance, NULL);
    rid.usUsagePage = 0x01;                               /* generic desktop */
    rid.usUsage = 0x06;                                   /* keyboard */
    rid.dwFlags = RIDEV_INPUTSINK;
    rid.hwndTarget = h;
    if (!h || !RegisterRawInputDevices(&rid, 1, sizeof rid)) {
        if (h) DestroyWindow(h);
        an_keys_state = 3;
        return 0;
    }
    an_keys_state = 2;
    while (GetMessageA(&msg, NULL, 0, 0) > 0) DispatchMessageA(&msg);
    return 0;
}

static void an_keys_start(void)
{
    if (InterlockedCompareExchange(&an_keys_state, 1, 0) == 0) {
        HANDLE th = CreateThread(NULL, 0, an_keys_thread, NULL, 0, NULL);
        if (th) CloseHandle(th);
        else an_keys_state = 3;
    }
}

/* The shell's minimize now comes from Win+M: the keys held right now, or
 * the M of a quick tap let go in the last half second. */
static int an_winm_recent(void)
{
    LONG t = an_winm_at;
    if ((GetAsyncKeyState('M') & 0x8000) &&
        ((GetAsyncKeyState(VK_LWIN) | GetAsyncKeyState(VK_RWIN)) & 0x8000))
        return 1;
    return t && (DWORD)(GetTickCount() - (DWORD)t) < AN_WINM_MS;
}

/* WM_WINDOWPOSCHANGING with SWP_STATECHANGED (0x8000): the style already
 * has the new state, the window is still where it was (probe 2026-11-15,
 * Windows 11: SC_ / ShowWindow minimize, restore, maximize alike). */
static void an_poschanging(HWND h, const WINDOWPOS *p)
{
    ANIMATIONINFO ai;
    LONG st = GetWindowLongA(h, GWL_STYLE);
    int was = (int)(ULONG_PTR)w95_prop_get(h, W95_FRAME_STATE), now = an_state(h);
    RECT wr, nr, mr;
    if (!p || !(p->flags & 0x8000) || (p->flags & (SWP_NOMOVE | SWP_NOSIZE))) return;
    if (!was) {
        GetWindowRect(h, &wr);
        was = wr.left <= -32000 ? 3 : 1;
    }
    if (was == now || (st & WS_CHILD)) return;
    /* Show Desktop (Win+D, the taskbar's corner button) has no flight,
     * either way (owner, 2026-11-21: on Windows 95 / 98 the shell put the
     * windows down and back without it); Win+M and Win+Shift+M keep it
     * (owner, same day).  Host probes (scratch sdprobe.c / sdprobe2.c,
     * Windows 11, real keys and clicks): every route a user takes on one
     * window -- the caption's _, the window menu, its taskbar button,
     * Win+Down -- arrives as the window's own WM_SYSCOMMAND; Win+D, the
     * corner button and Win+M minimize it from Explorer's thread with no
     * command (the state change sent in from another thread), and bring it
     * back with no command either.  So: such a minimize marks the window
     * and does not fly, unless Win+M was just pressed (an_winm_recent: then
     * it flies and is not marked, so its Win+Shift+M restore flies too); a
     * restore of a marked window without a command does not fly; a command
     * restore (its taskbar button) flies as before and clears the mark.  A
     * program's own ShowWindow (same thread) flies, as Windows 95's did.
     * ELEVATED (owner's host H9 / H10 FAIL, 2026-11-21; scratch sdprobe3.c,
     * real keys and clicks, setup's own elevation): Explorer cannot reach
     * a higher-integrity window directly, and the same Win+D, corner and
     * Win+M / Win+Shift+M then arrive as WM_SYSCOMMAND SC_MINIMIZE /
     * SC_RESTORE sent in from another thread, down AND back; the user's
     * routes (taskbar button, Win+Down, caption) are the window's own
     * WM_SYSCOMMAND, not sent in, elevated or not.  So "sent in" decides,
     * a command or not: a sent-in minimize is the shell's (marked, no
     * flight, Win+M aside); a marked window's restore flies only as an
     * own command (its taskbar button). */
    {
        int cmd = w95_prop_get(h, W95_FRAME_CMD) != NULL;
        int sent = (InSendMessageEx(NULL) & ISMEX_SEND) != 0;
        if (now == 3 && sent && !an_winm_recent()) {
            w95_prop_set(h, W95_FRAME_SD, (void *)1);
            return;
        }
        if (was == 3 && w95_prop_get(h, W95_FRAME_SD)) {
            w95_prop_del(h, W95_FRAME_SD);
            if (!cmd || sent) return;
        }
    }
    if (!(st & WS_VISIBLE) || !an_composed()) return;
    memset(&ai, 0, sizeof ai);
    ai.cbSize = sizeof ai;
    if (!SystemParametersInfoA(SPI_GETANIMATION, sizeof ai, &ai, 0) || !ai.iMinAnimate) return;
    GetWindowRect(h, &wr);
    SetRect(&nr, p->x, p->y, p->x + p->cx, p->y + p->cy);
    /* No minimize button (the engine's message boxes, "already installed",
     * Exit Setup): only Win+D / Show Desktop minimize it, and on Windows
     * 95 such a window was never minimized, so it has no flight either
     * way (owner, 2026-11-20).  The flight inside tbar.c's cloaked restore
     * would also hold the background back by its 250 ms. */
    if ((now == 3 || was == 3) && !(st & WS_MINIMIZEBOX)) return;
    if (now == 3) {                                       /* minimize */
        if (an_min_rect(h, &mr)) an_fly(h, &wr, &mr);
    } else if (was == 3) {                                /* restore a minimized window */
        if (an_min_rect(h, &mr)) an_fly(h, &mr, &nr);
    } else {                                              /* maximize, un-maximize */
        an_fly(h, &wr, &nr);
    }
}

/* ---- owned windows kept up during the minimize flight ---------------------
 * Owner, 2026-11-20 (RC26): "keep main dialog(s) during the minimize
 * animation of background window instead of disappearing immediately
 * beforehand".  user32 hides a minimizing window's owned popups first --
 * WM_SHOWWINDOW(FALSE, SW_PARENTCLOSING) to each, whose DefWindowProc
 * hides it and marks it to be shown again on restore (SW_PARENTOPENING) --
 * and only then sends the owner's WM_WINDOWPOSCHANGING(SWP_STATECHANGED),
 * where the caption flies (scratch ownprobe.c, Windows 11, SC_MINIMIZE and
 * ShowWindow alike; the engine's pages, owned through the hidden
 * ISINSTALLSCLASS window, get it the same way).  So the pages were gone
 * before the flight.  Windows 95's order in xxxMinMaximize is not traced
 * (its calls are internal far calls the repo's NE tools do not name).
 * Now a framed window's SW_PARENTCLOSING hide is held while its root owner
 * is about to fly (an_will_fly: the conditions an_poschanging flies on),
 * and the owner's WM_WINDOWPOSCHANGING, after the flight, lets every held
 * hide through to the window's own procedure, so DefWindowProc hides and
 * marks it as user32 would have.  A hide whose owner never comes (a
 * minimize refused) is let through only if the owner did minimize, else
 * dropped, the window staying shown (AN_LATE_TIMER, 500 ms: Show Desktop
 * sends the hides, then other messages, and only later the owner's state
 * change, so a posted fallback ran in between: harness ownfly W). */
#define AN_HELD 32
static struct { HWND h, root; } an_held[AN_HELD];
static int  an_nheld;
static HWND an_passing;                                   /* a held hide being let through */
#define AN_LATE_TIMER 0x1E60                              /* a held hide's fallback */
#define AN_LATE_MS    500

static int an_will_fly(HWND root)
{
    ANIMATIONINFO ai;
    LONG st;
    /* Not yet placed minimized: Show Desktop sets the minimized style
     * before some of the hides arrive (harness ownfly W), so IsIconic
     * would refuse those. */
    if (!root || !IsWindow(root) || !w95_prop_get(root, W95_FRAME_PROP) || an_placed(root) == 3)
        return 0;
    st = GetWindowLongA(root, GWL_STYLE);
    if ((st & WS_CHILD) || !(st & WS_VISIBLE) || !(st & WS_MINIMIZEBOX) || !an_composed())
        return 0;
    memset(&ai, 0, sizeof ai);
    ai.cbSize = sizeof ai;
    return SystemParametersInfoA(SPI_GETANIMATION, sizeof ai, &ai, 0) && ai.iMinAnimate;
}

/* WM_SHOWWINDOW(FALSE, SW_PARENTCLOSING) to a framed window: 1 = held. */
static int an_hold_hide(HWND h)
{
    HWND root;
    DWORD pid = 0;
    int i;
    if (h == an_passing) return 0;
    root = GetAncestor(h, GA_ROOTOWNER);
    if (!root || root == h || !an_will_fly(root)) return 0;
    GetWindowThreadProcessId(root, &pid);
    if (pid != GetCurrentProcessId()) return 0;
    for (i = 0; i < an_nheld; i++)
        if (an_held[i].h == h) return 1;                  /* held already */
    if (an_nheld >= AN_HELD) return 0;
    an_held[an_nheld].h = h;
    an_held[an_nheld].root = root;
    an_nheld++;
    SetTimer(h, AN_LATE_TIMER, AN_LATE_MS, NULL);
    return 1;
}

/* Let held hide i through (DefWindowProc hides it and marks it for the
 * restore), or drop it. */
static void an_release_at(int i, int hide)
{
    HWND h = an_held[i].h;
    an_held[i] = an_held[--an_nheld];
    if (IsWindow(h)) KillTimer(h, AN_LATE_TIMER);
    if (!hide || !IsWindow(h)) return;
    an_passing = h;
    SendMessageA(h, WM_SHOWWINDOW, FALSE, SW_PARENTCLOSING);
    an_passing = NULL;
}

/* The owner's WM_WINDOWPOSCHANGING, after an_poschanging (the flight is
 * over): the hides held for it go through. */
static void an_release_for(HWND root)
{
    int i = 0;
    while (i < an_nheld) {
        if (an_held[i].root == root) an_release_at(i, 1);
        else i++;
    }
}

/* The posted fallback reached h: still held, its owner never came. */
static void an_release_late(HWND h)
{
    int i;
    for (i = 0; i < an_nheld; i++)
        if (an_held[i].h == h) {
            an_release_at(i, IsWindow(an_held[i].root) && IsIconic(an_held[i].root));
            return;
        }
}

static int fr_hit(HWND h, POINT scr)
{
    fr_geo g;
    RECT wr;
    LONG st = GetWindowLongA(h, GWL_STYLE);
    int x, y, k, corner;
    GetWindowRect(h, &wr);
    fr_layout(h, wr.right - wr.left, wr.bottom - wr.top, &g);
    x = scr.x - wr.left;
    y = scr.y - wr.top;
    if (x < 0 || y < 0 || x >= g.w || y >= g.h) return HTNOWHERE;
    if (x >= g.b && x < g.w - g.b && y >= g.ctop && y < g.h - g.b) return HTCLIENT;
    if (y >= g.b && y < g.ctop && x >= g.b && x < g.w - g.b) {
        static const int code[FR_NBTN] = { HTCLOSE, HTMAXBUTTON, HTMINBUTTON, HTHELP };
        POINT p;
        p.x = x; p.y = y;
        for (k = 0; k < FR_NBTN; k++)                     /* USER.EXE seg 6 0x281D */
            if (g.on[k] && PtInRect(&g.hit[k], p)) return code[k];
        if (g.icon && x < g.b + g.sysw) return HTSYSMENU;
        return HTCAPTION;
    }
    if (!(st & WS_THICKFRAME) || IsZoomed(h)) return HTBORDER;
    corner = MulDiv(16, g.dpi, 96);
    if (y < g.b)          return x < corner ? HTTOPLEFT : x >= g.w - corner ? HTTOPRIGHT : HTTOP;
    if (y >= g.h - g.b)   return x < corner ? HTBOTTOMLEFT : x >= g.w - corner ? HTBOTTOMRIGHT : HTBOTTOM;
    if (x < g.b)          return y < corner ? HTTOPLEFT : y >= g.h - corner ? HTBOTTOMLEFT : HTLEFT;
    return y < corner ? HTTOPRIGHT : y >= g.h - corner ? HTBOTTOMRIGHT : HTRIGHT;
}

/* No tooltip over the caption buttons (owner, 2026-11-21: "Remove title bar
 * tooltips ... be faithful to how Win95 handled it"; they came up in
 * Segoe UI).  Windows 95's USER.EXE has no caption tooltips at all; 98 SE's
 * added a ToolTips class and the texts (FINDINGS "No caption-button
 * tooltips").  Today's Windows shows one (a MicrosoftWindowsTooltip window
 * in the program's own process, re/captip_test.c) from the hit-test code
 * alone, even with WM_NCMOUSEMOVE / WM_NCMOUSEHOVER swallowed, and Windows
 * 11 opens its Snap Layouts flyout from HTMAXBUTTON the same way.  So
 * WM_NCHITTEST answers FR_HT_BUTTON (HTOBJECT, a code user32 gives no
 * meaning) over our buttons, and fr_proc turns it back into the button's
 * own code from the point for every other non-client mouse message and
 * WM_SETCURSOR, so the press / hold / release and what user32 is passed
 * stay as they were. */
#define FR_HT_BUTTON HTOBJECT

static int fr_is_button_ht(int ht)
{
    return ht == HTCLOSE || ht == HTMAXBUTTON || ht == HTMINBUTTON || ht == HTHELP;
}

/* m carries a hit code in wParam and a screen point in lParam */
static int fr_nc_mouse(UINT m)
{
    return (m >= WM_NCMOUSEMOVE && m <= WM_NCMBUTTONDBLCLK) ||
           (m >= 0x00AB /* WM_NCXBUTTONDOWN */ && m <= 0x00AD /* WM_NCXBUTTONDBLCLK */) ||
           m == WM_NCMOUSEHOVER;
}

static int fr_button_of(WPARAM ht)
{
    switch (ht) {
    case HTCLOSE:     return FR_CLOSE;
    case HTMAXBUTTON: return FR_MAX;
    case HTMINBUTTON: return FR_MIN;
    case HTHELP:      return FR_HELP;
    }
    return -1;
}

/* Is the screen point over tracked button `which`? */
static int fr_over(HWND h, int which, POINT scr)
{
    fr_geo g;
    RECT wr;
    POINT p;
    GetWindowRect(h, &wr);
    fr_layout(h, wr.right - wr.left, wr.bottom - wr.top, &g);
    p.x = scr.x - wr.left;
    p.y = scr.y - wr.top;
    return g.on[which] && PtInRect(&g.hit[which], p);
}

/* RC51 (owner, XP x64 X3b on RC50: "briefly flickers upon refocusing"):
 * XP gives the front to the page first, and tbar.c hands it to the
 * unowned box a moment later; meanwhile the page drew a navy caption and
 * rose over the box.  While tbar.c's hold answers yes, neither happens. */
static w95_nc_hold_fn g_nc_hold;
void w95_on_nc_hold(w95_nc_hold_fn fn) { g_nc_hold = fn; }

static void fr_paint(HWND h);
void w95_nc_release(HWND h)
{
    GUITHREADINFO gi;
    DWORD tid;
    int act;
    if (!h || !IsWindow(h) || !w95_prop_get(h, W95_FRAME_PROP)) return;
    tid = GetWindowThreadProcessId(h, NULL);
    memset(&gi, 0, sizeof gi);
    gi.cbSize = sizeof gi;
    act = GetGUIThreadInfo(tid, &gi) && gi.hwndActive == h && GetForegroundWindow() == h;
    w95_prop_set(h, W95_FRAME_ACT, (void *)(ULONG_PTR)(act ? 2 : 1));
    fr_paint(h);
}

/* PORT DEVIATION, cosmetic (owner 2026-11-28: the "(None)" pointers during
 * a move too, "run the move loop ourselves").  Windows runs a window move
 * (a drag on the caption, or Move from the window menu) in its own modal
 * loop in the kernel and sets the pointer there, past w95ui.c's SetCursor
 * hook: today's four-way arrow showed during a keyboard Move (scratch
 * movecur.c).  The framed windows' SC_MOVE runs here instead, as Windows
 * 95's loop did: the window follows the mouse (with full-window drag on;
 * off, Windows 95's gray outline follows instead and the window moves when
 * the move ends, fr_outline, and only mouse and key messages are taken, as
 * Windows 95's loop; owner 2026-11-28), the pointer Windows 95's arrow (by mouse) or four-way
 * arrow (by keyboard: put in the middle of the caption first), the arrow
 * keys 8 px a step, Enter or a click ends it, Escape puts the window back;
 * WM_ENTERSIZEMOVE / WM_MOVING / WM_EXITSIZEMOVE sent as Windows sends
 * them.  No Snap and no Shake (Windows 95 had neither); a maximized or
 * minimized window has no Move (fr_proc).  A captioned child window moves
 * inside its parent.  Nothing under High Contrast (fr_proc is not running
 * then). */
/* Windows 95's move outline (full-window drag off), as USER.EXE 4.00.950
 * draws it (seg 13 0x4654, called from 0x44DA): a frame of the gray
 * halftone brush (DS:0x1A8, an 8 x 8 0x55 / 0xAA pattern) PatBlt'ed
 * PATINVERT on a GetDCEx(desktop, DCX_WINDOW | DCX_CACHE |
 * DCX_LOCKWINDOWUPDATE) DC while the desktop is locked, its brush origin
 * the desktop's own corner; the frame n * SM_CXBORDER thick, n = 4
 * (BorderWidth 1 + 3) for a WS_THICKFRAME window that is not minimized,
 * else 1; a move redraws only where the old and new frames differ.
 * fr_outline(dc, NULL, &r, n) draws, (dc, &old, &new, n) moves,
 * (dc, &r, NULL, n) erases. */
/* The screen, unscaled (owner, 10 22H2 at 150 %, 2026-11-30: the snapshot
 * over a changing page showed another part of the screen, enlarged).  In a
 * GDI-scaled process (setup, "System (Enhanced)") a window's DC is scaled
 * by Windows, the screen's is not: BitBlt and PatBlt on it take its real
 * pixels, while every rectangle the process is given is in the scaled
 * ones.  Between these two calls the thread is per-monitor aware: the
 * rectangles are the real ones too, and a window made is not scaled. */
typedef HANDLE (WINAPI *w95_SetCtx_t)(HANDLE);
void *w95_dpi_enter(void)
{
    static w95_SetCtx_t fn;
    static int tried;
    if (!tried) {
        HMODULE u = GetModuleHandleA("user32.dll");
        fn = u ? (w95_SetCtx_t)(w95_anyfn)GetProcAddress(u, "SetThreadDpiAwarenessContext") : NULL;
        tried = 1;
    }
    return fn ? (void *)fn((HANDLE)(LONG_PTR)-3 /* DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE */) : NULL;
}

void w95_dpi_leave(void *was)
{
    w95_SetCtx_t fn;
    HMODULE u;
    if (!was || (u = GetModuleHandleA("user32.dll")) == NULL) return;
    fn = (w95_SetCtx_t)(w95_anyfn)GetProcAddress(u, "SetThreadDpiAwarenessContext");
    if (fn) fn((HANDLE)was);
}

static HBRUSH fr_gray_brush(void)
{
    static HBRUSH br;
    if (!br) {
        static const WORD pat[8] = { 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA };
        HBITMAP bm = CreateBitmap(8, 8, 1, 1, pat);
        if (bm) { br = CreatePatternBrush(bm); DeleteObject(bm); }
    }
    return br;
}

static HRGN fr_frame_rgn(const RECT *r, int n)
{
    HRGN o, i;
    if (!r) return CreateRectRgn(0, 0, 0, 0);
    o = CreateRectRgn(r->left, r->top, r->right, r->bottom);
    i = CreateRectRgn(r->left + n, r->top + n, r->right - n, r->bottom - n);
    if (o && i && r->right - r->left > 2 * n && r->bottom - r->top > 2 * n)
        CombineRgn(o, o, i, RGN_DIFF);
    if (i) DeleteObject(i);
    return o;
}

/* The outline's DC is the screen's (w95_dpi_enter): the window's rectangle
 * there and here, taken as the move starts; a rectangle of the move made
 * the screen's.  The same two at 100 % and before Windows 10 1607. */
static RECT g_ol_real, g_ol_here;
static void fr_to_screen(const RECT *r, RECT *o)
{
    LONG wr = g_ol_real.right - g_ol_real.left, wh = g_ol_here.right - g_ol_here.left;
    LONG hr = g_ol_real.bottom - g_ol_real.top, hh = g_ol_here.bottom - g_ol_here.top;
    if (wh <= 0 || hh <= 0 || (wr == wh && hr == hh)) { *o = *r; return; }
    o->left = g_ol_real.left + MulDiv(r->left - g_ol_here.left, wr, wh);
    o->top = g_ol_real.top + MulDiv(r->top - g_ol_here.top, hr, hh);
    o->right = o->left + MulDiv(r->right - r->left, wr, wh);
    o->bottom = o->top + MulDiv(r->bottom - r->top, hr, hh);
}

static void fr_outline(HDC dc, const RECT *old, const RECT *nw, int n)
{
    RECT so, sn;
    HRGN a, b;
    HBRUSH br = fr_gray_brush(), ob;
    RECT box;
    void *was = w95_dpi_enter();
    if (old) { fr_to_screen(old, &so); old = &so; }
    if (nw) { fr_to_screen(nw, &sn); nw = &sn; }
    if (g_ol_here.right > g_ol_here.left)                 /* as thick as Windows would scale it */
        n = MulDiv(n, g_ol_real.right - g_ol_real.left, g_ol_here.right - g_ol_here.left);
    a = fr_frame_rgn(old, n);
    b = fr_frame_rgn(nw, n);
    if (a && b && br && CombineRgn(a, a, b, RGN_XOR) != NULLREGION
        && GetRgnBox(a, &box) != NULLREGION) {
        SetBrushOrgEx(dc, 0, 0, NULL);
        ob = (HBRUSH)SelectObject(dc, br);
        SelectClipRgn(dc, a);
        PatBlt(dc, box.left, box.top, box.right - box.left, box.bottom - box.top, PATINVERT);
        SelectClipRgn(dc, NULL);
        SelectObject(dc, ob);
    }
    if (a) DeleteObject(a);
    if (b) DeleteObject(b);
    w95_dpi_leave(was);
}

/* The engine steps its script by a chain of posted 0x432s to its
 * ISINSTALLSCLASS window that only its own top loop recognizes (FINDINGS
 * "how the engine steps its script"; Rugrats 3.00.104 too: 0x401452 cmp,
 * 0x405474 post); the window procedure has no case for it, so a 0x432 that
 * another loop dispatches is lost and the chain dies. */
static int fr_engine_step(const MSG *m)
{
    char cls[24];
    return m->message == 0x432 && m->hwnd && GetClassNameA(m->hwnd, cls, sizeof cls)
        && !lstrcmpiA(cls, "ISINSTALLSCLASS");
}

/* Before the outline loop locks the desktop and stops dispatching, the
 * thread's windows finish their pending paints (owner, XP SP0 2026-11-28:
 * Move from the window menu left the page's bitmap blank under where the
 * menu had been until the move ended).  With no compositor, the closing
 * menu leaves the page erased but its children's WM_PAINT still queued;
 * Windows 95's menu put the covered pixels back from its saved bits, so
 * its loop showed the page whole.  WM_PAINT only (RDW_UPDATENOW); nothing
 * posted is dispatched. */
static BOOL CALLBACK fr_paint_now(HWND w, LPARAM l)
{
    (void)l;
    if (IsWindowVisible(w)) RedrawWindow(w, NULL, NULL, RDW_UPDATENOW | RDW_ALLCHILDREN);
    return TRUE;
}

static void fr_move(HWND h, WPARAM cmd, LPARAM l)
{
    int mouse = (cmd & 0x000F) != 0, dragfull = 1, done = 0, cancel = 0, moved = 0;
    int btn = GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON;
    HWND parent = (GetWindowLongA(h, GWL_STYLE) & WS_CHILD) ? GetParent(h) : NULL;
    HCURSOR pointer = LoadCursorA(NULL, mouse ? IDC_ARROW : IDC_SIZEALL);
    RECT orig, nr;
    POINT start, pt;
    MSG msg;
    BOOL full = TRUE;
    HDC odc = NULL;                                       /* the outline's DC (drag full off) */
    int thick = 1, locked = 0, step = 0, keyed = 0;
    MSG held;                                             /* the engine's 0x432, kept back */

    if (!GetWindowRect(h, &orig)) return;
    if (SystemParametersInfoA(SPI_GETDRAGFULLWINDOWS, 0, &full, 0)) dragfull = full != 0;
    if (mouse) {
        if (!(GetAsyncKeyState(btn) & 0x8000)) return;    /* already let go: a click, no move */
        start.x = (short)LOWORD(l);
        start.y = (short)HIWORD(l);
        if (!l) GetCursorPos(&start);
    } else {
        start.x = (orig.left + orig.right) / 2;
        start.y = orig.top + GetSystemMetrics(SM_CYFRAME) + GetSystemMetrics(SM_CYCAPTION) / 2;
        SetCursorPos(start.x, start.y);
    }
    SendMessageA(h, WM_ENTERSIZEMOVE, 0, 0);
    SetCapture(h);
    SetCursor(pointer);                                   /* w95ui.c maps it to Windows 95's */
    nr = orig;
    if (!dragfull) {                                      /* Windows 95's outline, at once */
        if ((GetWindowLongA(h, GWL_STYLE) & (WS_THICKFRAME | WS_MINIMIZE)) == WS_THICKFRAME)
            thick = 4;
        EnumThreadWindows(GetCurrentThreadId(), fr_paint_now, 0);
        locked = LockWindowUpdate(GetDesktopWindow()) != 0;
        {
            void *was = w95_dpi_enter();
            g_ol_here = orig;
            if (!GetWindowRect(h, &g_ol_real)) g_ol_real = orig;
            odc = GetDCEx(GetDesktopWindow(), NULL, DCX_WINDOW | DCX_CACHE | DCX_LOCKWINDOWUPDATE);
            w95_dpi_leave(was);
        }
        if (odc) fr_outline(odc, NULL, &nr, thick);
    }
    while (!done && IsWindow(h) && GetCapture() == h) {
        if (!dragfull) {
            /* Windows 95's outline loop (USER.EXE 13:4073..40F3, owner
             * 2026-11-28 "match Windows 95"): only the mouse (0x200..0x209)
             * and the keys (0x100..0x108) are taken off the queue, else it
             * waits; timers, paints and posted messages (the engine's 0x432
             * step) stay queued until the move ends, so nothing opens under
             * the outline's lock and the copy goes on after it.  Sent
             * messages are still answered (inside PeekMessage, as there). */
            if (!PeekMessageA(&msg, NULL, WM_MOUSEFIRST, 0x209, PM_REMOVE)
                && !PeekMessageA(&msg, NULL, WM_KEYFIRST, 0x108, PM_REMOVE)) {
                MsgWaitForMultipleObjectsEx(0, NULL, 100, QS_INPUT | QS_SENDMESSAGE, MWMO_INPUTAVAILABLE);
                continue;
            }
            /* a filtered peek returns WM_QUIT all the same: back on the
             * queue for setup's own loop, and the move is over (security
             * check 2026-11-29: it was dropped here, so setup would not
             * have ended) */
            if (msg.message == WM_QUIT) {
                PostQuitMessage((int)msg.wParam);
                break;
            }
        } else if (!GetMessageA(&msg, NULL, 0, 0)) {
            PostQuitMessage((int)msg.wParam);
            break;
        }
        switch (msg.message) {
        case WM_MOUSEMOVE: case WM_NCMOUSEMOVE:
            GetCursorPos(&pt);
            {
                RECT was = nr;
                nr = orig;
                OffsetRect(&nr, pt.x - start.x, pt.y - start.y);
                SendMessageA(h, WM_MOVING, 0, (LPARAM)&nr);
                if (odc && !EqualRect(&was, &nr)) fr_outline(odc, &was, &nr, thick);
            }
            if (dragfull) {
                POINT p;
                p.x = nr.left; p.y = nr.top;
                if (parent) ScreenToClient(parent, &p);
                SetWindowPos(h, NULL, p.x, p.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
            moved = 1;
            SetCursor(pointer);
            if (mouse && !(GetAsyncKeyState(btn) & 0x8000)) done = 1;   /* let go outside */
            continue;
        case WM_LBUTTONUP: case WM_RBUTTONUP: case WM_NCLBUTTONUP:
            if (mouse) done = 1;
            continue;
        case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_NCLBUTTONDOWN:
            if (!mouse) done = 1;                         /* a click ends a keyboard Move */
            continue;
        case WM_KEYDOWN: case WM_SYSKEYDOWN:
            switch (msg.wParam) {
            case VK_ESCAPE: cancel = 1; done = 1; break;
            case VK_RETURN: done = 1; break;
            case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN:
                if (!mouse && !keyed) {
                    /* Windows 95 (USER.EXE 13:4216, the move's first input:
                     * owner, 10 x64 2026-12-01, Notepad does it too): the
                     * four-way arrow only until the first key; that key
                     * sends WM_SETCURSOR, HTNOWHERE, and DefWindowProc puts
                     * up the arrow for the rest of the move */
                    SendMessageA(h, WM_SETCURSOR, (WPARAM)h, MAKELPARAM(HTNOWHERE, WM_MOUSEMOVE));
                    pointer = GetCursor();
                    keyed = 1;
                }
                GetCursorPos(&pt);
                pt.x += msg.wParam == VK_LEFT ? -8 : msg.wParam == VK_RIGHT ? 8 : 0;
                pt.y += msg.wParam == VK_UP ? -8 : msg.wParam == VK_DOWN ? 8 : 0;
                SetCursorPos(pt.x, pt.y);                 /* the move follows (WM_MOUSEMOVE) */
                break;
            }
            continue;
        case WM_KEYUP: case WM_SYSKEYUP: case WM_CHAR: case WM_SYSCHAR:
            continue;                                     /* the loop's own keys */
        }
        if (fr_engine_step(&msg)) {
            /* PORT DEVIATION (owner field run 2026-11-28, Rugrats: the copy
             * never came back after the progress dialog was moved).  With
             * full-window drag Windows 95's loop dispatched everything
             * (USER.EXE 13:40FA..416F), which would lose this step too; it
             * is kept back and posted again when the move ends, so the
             * engine's top loop gets it and the script goes on. */
            held = msg;
            step = 1;
            continue;
        }
        if (!dragfull) continue;                          /* any other input: the move's (Windows 95) */
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    if (!dragfull && !done) cancel = 1;                  /* taken away (a box): no move */
    if (odc) {                                            /* the outline goes first */
        fr_outline(odc, &nr, NULL, thick);
        ReleaseDC(GetDesktopWindow(), odc);
    }
    if (locked) LockWindowUpdate(NULL);
    if (step && IsWindow(held.hwnd))                      /* the script's next step, for its top loop */
        PostMessageA(held.hwnd, held.message, held.wParam, held.lParam);
    if (IsWindow(h)) {
        POINT p;
        if (cancel || !moved) nr = orig;
        p.x = nr.left; p.y = nr.top;
        if (parent) ScreenToClient(parent, &p);
        if (cancel || !dragfull)
            SetWindowPos(h, NULL, p.x, p.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        if (GetCapture() == h) ReleaseCapture();
        SendMessageA(h, WM_EXITSIZEMOVE, 0, 0);
    }
}

/* The frame-theme switch (w95_untheme_frames, w95_retheme_foreign below):
 * set only where it was turned off here (no compositor). */
typedef DWORD (WINAPI *w95_GetThemeAppProperties_t)(void);
typedef void (WINAPI *w95_SetThemeAppProperties_t)(DWORD);
static w95_GetThemeAppProperties_t g_stap_get;   /* set once frames are unthemed here */
static w95_SetThemeAppProperties_t g_stap_set;

/* Runs one message of our own window with frame theming off, as the
 * process has it, even when it comes inside one of Windows' own windows'
 * messages (rt_proc turns it on there): a message box Windows opens from
 * Map Network Drive, our page repainted during its move loop. */
static volatile LONG g_rt_live;                  /* see rt_proc */
static volatile LONG g_rt_in;
static LRESULT rt_off_call(LRESULT (*fn)(HWND, UINT, WPARAM, LPARAM), HWND h, UINT m, WPARAM w, LPARAM l)
{
    DWORD f;
    LRESULT r;
    if (!g_stap_set || !g_stap_get || !((f = g_stap_get()) & 1 /* STAP_ALLOW_NONCLIENT */))
        return fn(h, m, w, l);
    g_stap_set(f & ~(DWORD)1);
    r = fn(h, m, w, l);
    if (g_rt_in > 0 || g_rt_live > 0) g_stap_set(f);   /* not ended on another thread meanwhile */
    return r;
}

static LRESULT fr_proc_main(HWND h, UINT m, WPARAM w, LPARAM l);
static LRESULT CALLBACK fr_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    return rt_off_call(fr_proc_main, h, m, w, l);
}

static LRESULT fr_proc_main(HWND h, UINT m, WPARAM w, LPARAM l)
{
    WNDPROC prev = (WNDPROC)(ULONG_PTR)w95_prop_get(h, W95_FRAME_PROP);
    LRESULT r;
    if (!prev) return DefWindowProcA(h, m, w, l);
    if (m == WM_NCDESTROY) {
        int i;
        if (fr_track.h == h) fr_track.h = NULL;
        for (i = 0; i < an_nheld; i++)                    /* a held hide: dropped */
            if (an_held[i].h == h || an_held[i].root == h) an_held[i--] = an_held[--an_nheld];
        r = CallWindowProcA(prev, h, m, w, l);
        w95_prop_del(h, W95_FRAME_PROP);
        w95_prop_del(h, W95_FRAME_ACT);
        w95_prop_del(h, W95_FRAME_CHILD);
        w95_prop_del(h, W95_FRAME_STATE);
        w95_prop_del(h, W95_FRAME_CMD);
        w95_prop_del(h, W95_FRAME_SD);
        an_last_drop(h);
        return r;
    }
    if (!w95_classic_ok() || !fr_owned(h)) return CallWindowProcA(prev, h, m, w, l);

    /* FR_HT_BUTTON back to the button's own code (no caption tooltips) */
    if (w == FR_HT_BUTTON && fr_nc_mouse(m)) {
        POINT p;
        p.x = (short)LOWORD(l); p.y = (short)HIWORD(l);
        w = (WPARAM)fr_hit(h, p);
    } else if (m == WM_SETCURSOR && LOWORD(l) == FR_HT_BUTTON) {
        POINT p;
        GetCursorPos(&p);
        l = MAKELPARAM(fr_hit(h, p), HIWORD(l));
    }

    /* a held caption button */
    if (fr_track.h == h) {
        POINT p;
        switch (m) {
        case WM_MOUSEMOVE: {
            int over;
            p.x = (short)LOWORD(l); p.y = (short)HIWORD(l);
            ClientToScreen(h, &p);
            over = fr_over(h, fr_track.which, p);
            if (over != fr_track.down) { fr_track.down = over; fr_paint(h); }
            return 0;
        }
        case WM_LBUTTONUP: {
            static const WPARAM cmd[FR_NBTN] = { SC_CLOSE, SC_MAXIMIZE, SC_MINIMIZE, SC_CONTEXTHELP };
            int which = fr_track.which, over;
            WPARAM c;
            p.x = (short)LOWORD(l); p.y = (short)HIWORD(l);
            ClientToScreen(h, &p);
            over = fr_over(h, which, p);
            fr_track.down = 0;
            ReleaseCapture();                                 /* WM_CAPTURECHANGED ends it */
            fr_paint(h);
            c = cmd[which];
            if (which == FR_MAX && IsZoomed(h)) c = SC_RESTORE;
            if (over) PostMessageA(h, WM_SYSCOMMAND, c, 0);
            return 0;
        }
        case WM_CAPTURECHANGED:
            fr_track.h = NULL;
            fr_track.down = 0;
            fr_paint(h);
            return CallWindowProcA(prev, h, m, w, l);
        case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_RBUTTONUP:
        case WM_LBUTTONDBLCLK: case WM_SETCURSOR:
            return 0;
        }
    }

    if (mn_owner_msg(h, m, w, l, &r)) return r;           /* window menu items */
    if (m == WM_TIMER && w == AN_LATE_TIMER) {            /* a held hide whose owner never came */
        KillTimer(h, AN_LATE_TIMER);
        an_release_late(h);
        return 0;
    }
    switch (m) {
    case WM_UNINITMENUPOPUP:
        mn_restore((HMENU)w);
        break;
    case WM_ENTERMENULOOP:                                /* no slide / fade (mn_anim_pause) */
        mn_anim_pause();
        break;
    case WM_WINDOWPOSCHANGING:                            /* Windows 95's caption animation */
        if (l && g_nc_hold && !(((WINDOWPOS *)l)->flags & SWP_NOZORDER) && g_nc_hold(h))
            ((WINDOWPOS *)l)->flags |= SWP_NOZORDER;      /* RC51: not over the box */
        an_poschanging(h, (const WINDOWPOS *)l);
        /* its owned windows hidden now, at the change into minimized only:
         * Show Desktop moves the window first (no state change), and a
         * hide let through then is ignored by user32 (the owner not yet
         * minimized: the page stayed up, harness ownfly W) */
        if (an_nheld && l && (((const WINDOWPOS *)l)->flags & 0x8000) && IsIconic(h))
            an_release_for(h);
        break;
    case WM_SHOWWINDOW:                                   /* kept up while the owner flies */
        if (!w && l == SW_PARENTCLOSING && an_hold_hide(h)) return 0;
        break;
    case WM_WINDOWPOSCHANGED:
        w95_prop_set(h, W95_FRAME_STATE, (void *)(ULONG_PTR)an_placed(h));
        break;
    case WM_NCCALCSIZE: {
        RECT *rc = (RECT *)l;                             /* rgrc[0] either way */
        LONG st = GetWindowLongA(h, GWL_STYLE), ex = GetWindowLongA(h, GWL_EXSTYLE);
        int dpi = fr_dpi(h), b = fr_border(st, dpi), ch = fr_cap_h(h, ex, dpi);
        if (!rc) break;
        if (IsIconic(h)) break;
        rc->left += b;
        rc->right -= b;
        rc->top += b + ch;
        rc->bottom -= b;
        if (rc->right < rc->left) rc->right = rc->left;
        if (rc->bottom < rc->top) rc->bottom = rc->top;
        return 0;
    }
    case WM_NCHITTEST: {
        POINT p;
        int ht;
        p.x = (short)LOWORD(l); p.y = (short)HIWORD(l);
        ht = fr_hit(h, p);
        if (ht == HTCLIENT) return CallWindowProcA(prev, h, m, w, l);   /* controls decide */
        return fr_is_button_ht(ht) ? FR_HT_BUTTON : ht;                  /* no tooltip, no flyout */
    }
    case WM_NCPAINT:
        fr_paint(h);
        return 0;
    /* WM_NCUAHDRAWCAPTION / WM_NCUAHDRAWFRAME (undocumented): DefWindowProc
     * answers them by drawing today's caption, buttons or frame straight
     * to the screen, outside WM_NCPAINT.  user32 sends them to itself as a
     * press on the caption starts a move (owner field round 3, 2026-11-15,
     * Magaya's background: "clicking and holding causes the window buttons
     * on the top right to be overridden with the OS's own"; re/caphold_test.c). */
    case 0x00AE: case 0x00AF:
        fr_paint(h);
        return 0;
    case WM_SYSCOMMAND: {                                 /* a command's state change (an_poschanging) */
        ULONG_PTR d = (ULONG_PTR)w95_prop_get(h, W95_FRAME_CMD);
        w95_prop_set(h, W95_FRAME_CMD, (void *)(d + 1));
        if ((w & 0xFFF0) == SC_MOVE) {
            /* our own move loop (Windows 95's pointers); a maximized or
             * minimized window has no Move, as in Windows 95 */
            if (!IsZoomed(h) && !IsIconic(h)) fr_move(h, w, l);
            r = 0;
        } else {
            r = CallWindowProcA(prev, h, m, w, l);
        }
        if (IsWindow(h)) {
            if (d) w95_prop_set(h, W95_FRAME_CMD, (void *)d);
            else w95_prop_del(h, W95_FRAME_CMD);
            fr_paint(h);                                  /* as the case below did */
        }
        return r;
    }
    case WM_NCACTIVATE:
        w95_prop_set(h, W95_FRAME_ACT, (void *)(ULONG_PTR)
                     (w && !(g_nc_hold && g_nc_hold(h)) ? 2 : 1));   /* RC51: held gray */
        if (!an_composed()) {
            /* No compositor (XP; Vista / 7 without Aero): XP x64's theme
             * ignores lParam -1 and paints its own (taller) caption on
             * every activation change, straight to the window DC, past
             * our caption into the client's top rows (owner, XP x64 SP2,
             * 2026-11-22: a band under the gray caption of an inactive
             * DIALOG 7500; dist\xp\lunaprobe).  Hidden for the call as
             * WM_SETTEXT below: user32 then paints nothing, and the
             * client's top is repainted in case anything got through. */
            LONG st = GetWindowLongA(h, GWL_STYLE);
            RECT cr;
            if (st & WS_VISIBLE) SetWindowLongA(h, GWL_STYLE, st & ~WS_VISIBLE);
            r = CallWindowProcA(prev, h, m, w, (LPARAM)-1);
            if (st & WS_VISIBLE) SetWindowLongA(h, GWL_STYLE, st);
            if (IsWindow(h)) {
                fr_paint(h);
                if ((st & WS_VISIBLE) && GetClientRect(h, &cr)) {
                    /* Painted now only when nothing else waits to be
                     * painted: RDW_UPDATENOW paints the window's WHOLE
                     * update region, and a setup background activated as
                     * a script DLL's box closes (Let's Start Learning's
                     * PRG_REQ.DLL, owner's XP recording 2026-12-02) then
                     * drew its blue where the box was before the next
                     * page could show over it (Windows 95 / the original:
                     * the box's pixels stay until the page paints).  With
                     * a paint pending, the strip waits for it. */
                    RECT pend;
                    UINT how = RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN;
                    if (!GetUpdateRect(h, &pend, FALSE)) how |= RDW_UPDATENOW;
                    if (cr.bottom > 16) cr.bottom = 16;  /* Luna's caption: 7 more rows than ours */
                    RedrawWindow(h, &cr, NULL, how);
                }
            }
            return r;
        }
        r = CallWindowProcA(prev, h, m, w, (LPARAM)-1);   /* -1: user32 paints nothing */
        if (IsWindow(h)) fr_paint(h);
        return r;
    case WM_SETTEXT:
    case WM_SETICON: {                                    /* user32 would paint the caption */
        LONG st = GetWindowLongA(h, GWL_STYLE);
        if (st & WS_VISIBLE) SetWindowLongA(h, GWL_STYLE, st & ~WS_VISIBLE);
        r = CallWindowProcA(prev, h, m, w, l);
        if (st & WS_VISIBLE) SetWindowLongA(h, GWL_STYLE, st);
        if (m == WM_SETICON && IsWindow(h)) w95_class_icon(h);   /* the thumbnail's placeholder */
        if (IsWindow(h)) fr_paint(h);
        return r;
    }
    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK: {
        int which = fr_button_of(w);
        fr_geo g;
        if (which < 0) break;                             /* caption, icon, borders: user32 */
        fr_geo_of(h, &g);
        if (g.on[which] && !g.off[which]) {
            fr_track.h = h;
            fr_track.which = which;
            fr_track.down = 1;
            SetCapture(h);
            fr_paint(h);
        }
        return 0;
    }
    case WM_NCLBUTTONUP: case WM_NCMOUSEMOVE: case WM_NCMOUSEHOVER: case WM_NCMOUSELEAVE:
        if (fr_button_of(w) >= 0 || m == WM_NCMOUSELEAVE) return 0;   /* no user32 hot buttons */
        break;
    }
    r = CallWindowProcA(prev, h, m, w, l);
    switch (m) {                                          /* user32 may have drawn: once more */
    case WM_INITMENUPOPUP:
        mn_convert((HMENU)w);
        if (IsWindow(h)) fr_paint(h);
        break;
    case WM_EXITMENULOOP:
        mn_restore_thread();
        mn_anim_resume();
        if (IsWindow(h)) fr_paint(h);
        break;
    /* Keyboard menu mode (Alt released): user32 draws its own hot close
     * button straight to the screen, outside WM_NCPAINT (owner field
     * report 2026-11-15, Acrobat 3's About box); the frame goes back on
     * as the menu loop starts, changes selection and idles. */
    case WM_ENTERMENULOOP: case WM_INITMENU: case WM_MENUSELECT: case WM_ENTERIDLE:
    case WM_SIZE: case WM_SYSCOMMAND: case WM_ENABLE: case WM_EXITSIZEMOVE:
    case WM_STYLECHANGED: case WM_SHOWWINDOW:
        if (IsWindow(h)) fr_paint(h);
        break;
    }
    return r;
}

static int fr_covers_monitor(HWND h)
{
    MONITORINFO mi;
    RECT wr;
    HMONITOR mon = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
    memset(&mi, 0, sizeof mi);
    mi.cbSize = sizeof mi;
    if (!mon || !GetMonitorInfoA(mon, &mi) || !GetWindowRect(h, &wr)) return 0;
    return wr.left <= mi.rcMonitor.left && wr.top <= mi.rcMonitor.top &&
           wr.right >= mi.rcMonitor.right && wr.bottom >= mi.rcMonitor.bottom;
}

/* The Windows flag as the icon of a top-level window that has none
 * (owner field round 2026-11-15: "where the blank app icon is, it's
 * replaced with the Win95 flag"): its title bar, taskbar button and
 * Alt+Tab entry.  Only with the owner's icon built in (w95icons.rc);
 * otherwise Windows keeps its own default.  Only where Windows would show
 * its blank application icon (owner 2026-11-15): a process whose EXE has
 * an icon (the launcher's SETUP.EXE 7001) is left alone. */
static BOOL CALLBACK di_any(HMODULE m, LPCSTR type, LPSTR name, LONG_PTR lp)
{
    (void)m; (void)type; (void)name;
    *(int *)lp = 1;
    return FALSE;                               /* one is enough */
}

/* Does this process's EXE carry an icon?  Then Windows shows that icon on
 * the taskbar button of a window with none, not the blank application
 * icon, and the port leaves it alone. */
static int di_exe_has_icon(void)
{
    static int known = -1;
    if (known < 0) {
        int any = 0;
        EnumResourceNamesA(GetModuleHandleA(NULL), (LPCSTR)RT_GROUP_ICON, di_any, (LONG_PTR)&any);
        known = any;
    }
    return known;
}

/* ---- the EXE's own icon on its windows (owner 2026-11-17) ----------------
 * A window with no icon of its own shows the EXE's icon on its taskbar
 * button, but a blank one at the top of its taskbar thumbnail (owner's
 * Sandbox screenshots: UNINST.EXE's "Confirm File Deletion" and "Remove
 * Programs From Your Computer").  Such windows now get the EXE's icon
 * as their small and big icon: images the EXE has at the size wanted or
 * larger are Windows' own (LoadImage picks and shrinks them); a size
 * larger than any it has is its largest image scaled up by nearest
 * neighbor (owner: "Apply nearest neighbor upscaling"; UNINST.EXE has
 * one 32 px 16-color image), as the launcher's own large icon is
 * (re/iconscale.py).  Sizes are the screen's real ones (our windows are
 * DPI-unaware: 16 / 32 px at 96 dpi, 20 / 40 at 125 %), so the shell draws
 * them pixel for pixel.  These icons are not "icons of its own" for the
 * Windows 95 caption (fr_own_icon, fr_title): Windows 95 showed none on a
 * dialog's caption and the flag on others, and still does here. */
#define DI_NINJ 8
static HICON g_inj[DI_NINJ];
static int   g_inj_n;
static char  g_exe_group[64];                 /* "#<id>" or the name */

static BOOL CALLBACK di_first(HMODULE m, LPCSTR type, LPSTR name, LONG_PTR lp)
{
    (void)m; (void)type; (void)lp;
    if (IS_INTRESOURCE(name)) wsprintfA(g_exe_group, "#%u", (unsigned)(ULONG_PTR)name);
    else lstrcpynA(g_exe_group, name, sizeof g_exe_group);
    return FALSE;
}

int w95_icon_injected(HICON ic)
{
    int i;
    for (i = 0; ic && i < g_inj_n; i++)
        if (g_inj[i] == ic) return 1;
    return 0;
}

/* The largest image width in the EXE's first icon group (0: none). */
static int di_exe_max(void)
{
    HMODULE exe = GetModuleHandleA(NULL);
    HRSRC r;
    HGLOBAL g;
    const BYTE *d;
    int i, n, best = 0;
    if (!g_exe_group[0]) EnumResourceNamesA(exe, (LPCSTR)RT_GROUP_ICON, di_first, 0);
    if (!g_exe_group[0] || !(r = FindResourceA(exe, g_exe_group, (LPCSTR)RT_GROUP_ICON)) ||
        !(g = LoadResource(exe, r)) || !(d = (const BYTE *)LockResource(g)) ||
        SizeofResource(exe, r) < 6)
        return 0;
    n = d[4] | (d[5] << 8);
    for (i = 0; i < n && 6 + 14 * (DWORD)(i + 1) <= SizeofResource(exe, r); i++) {
        int w = d[6 + 14 * i] ? d[6 + 14 * i] : 256;
        if (w > best) best = w;
    }
    return best;
}

/* The screen's real DPI for the window (96 where it cannot be read: XP,
 * Vista, 7, 8; there the sizes are the classic 16 / 32 anyway). */
static int di_real_dpi(HWND h)
{
    typedef HANDLE (WINAPI *SetTDAC_t)(HANDLE);
    typedef HRESULT (WINAPI *GetDpiForMonitor_t)(HMONITOR, int, UINT *, UINT *);
    HMODULE u32 = GetModuleHandleA("user32.dll"), shc;
    SetTDAC_t set = u32 ? (SetTDAC_t)(void (*)(void))GetProcAddress(u32, "SetThreadDpiAwarenessContext") : NULL;
    GetDpiForMonitor_t get;
    char p[MAX_PATH + 16];
    UINT n, dx = 0, dy = 0;
    HANDLE old;
    if (!set) return 96;
    n = GetSystemDirectoryA(p, MAX_PATH);              /* System32 only (security) */
    if (n == 0 || n >= MAX_PATH) return 96;
    lstrcpyA(p + n, "\\shcore.dll");
    if (!(shc = LoadLibraryA(p))) return 96;
    get = (GetDpiForMonitor_t)(void (*)(void))GetProcAddress(shc, "GetDpiForMonitor");
    /* Per-monitor aware for the one call: a DPI-unaware thread is told 96. */
    old = set((HANDLE)(LONG_PTR)-4 /* DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 */);
    if (!old) old = set((HANDLE)(LONG_PTR)-3 /* PER_MONITOR_AWARE */);
    if (get && old) get(MonitorFromWindow(h, MONITOR_DEFAULTTOPRIMARY), 0 /* MDT_EFFECTIVE_DPI */,
                        &dx, &dy);
    if (old) set(old);
    FreeLibrary(shc);
    return dx >= 96 && dx <= 960 ? (int)dx : 96;
}

/* `src` (w x w) scaled to n x n by nearest neighbor, keeping its
 * transparency: alpha from a 32-bpp image, else from the AND mask (a
 * screen-inverting pixel is drawn clear, as re/iconscale.py does). */
static HICON di_nearest(HICON src, int w, int n)
{
    ICONINFO ii;
    BITMAPINFO bi;
    DWORD *col = NULL, *msk = NULL, *out = NULL;
    HDC dc = NULL;
    HBITMAP ob = NULL, mb = NULL;
    HICON res = NULL;
    int x, y, alpha = 0, mh;
    BYTE *mbits = NULL;
    if (!src || w <= 0 || n <= 0 || !GetIconInfo(src, &ii)) return NULL;
    mh = ii.hbmColor ? w : 2 * w;                   /* a monochrome icon: AND over XOR */
    col = (DWORD *)calloc((size_t)w * (size_t)w, 4);
    msk = (DWORD *)calloc((size_t)w * (size_t)mh, 4);
    dc = GetDC(NULL);
    if (!col || !msk || !dc) goto done;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biHeight = -mh;
    if (!GetDIBits(dc, ii.hbmMask, 0, (UINT)mh, msk, &bi, DIB_RGB_COLORS)) goto done;
    bi.bmiHeader.biHeight = -w;
    if (ii.hbmColor) {
        if (!GetDIBits(dc, ii.hbmColor, 0, (UINT)w, col, &bi, DIB_RGB_COLORS)) goto done;
    } else {
        for (x = 0; x < w * w; x++) col[x] = msk[w * w + x];
    }
    for (x = 0; x < w * w; x++)
        if (col[x] >> 24) alpha = 1;
    for (x = 0; x < w * w; x++) {                    /* straight BGRA, alpha 0 / 255 or own */
        DWORD c = col[x] & 0xFFFFFFu;
        int clear = (msk[x] & 0xFFFFFFu) != 0;
        if (alpha) continue;
        col[x] = clear ? 0 : (c | 0xFF000000u);
    }
    bi.bmiHeader.biWidth = n;
    bi.bmiHeader.biHeight = -n;
    ob = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&out, NULL, 0);
    mbits = (BYTE *)calloc((size_t)((n + 15) / 16 * 2) * (size_t)n, 1);
    if (!ob || !out || !mbits) goto done;
    for (y = 0; y < n; y++) {
        int sy = (2 * y + 1) * w / (2 * n), stride = (n + 15) / 16 * 2;
        for (x = 0; x < n; x++) {
            int sx = (2 * x + 1) * w / (2 * n);
            DWORD p = col[sy * w + sx];
            out[y * n + x] = p;
            if (!(p >> 24)) mbits[y * stride + (x >> 3)] |= (BYTE)(0x80 >> (x & 7));
        }
    }
    mb = CreateBitmap(n, n, 1, 1, mbits);
    if (mb) {
        ICONINFO ni;
        memset(&ni, 0, sizeof ni);
        ni.fIcon = TRUE;
        ni.hbmMask = mb;
        ni.hbmColor = ob;
        res = CreateIconIndirect(&ni);
    }
done:
    if (mb) DeleteObject(mb);
    if (ob) DeleteObject(ob);
    free(mbits);
    free(col);
    free(msk);
    if (dc) ReleaseDC(NULL, dc);
    if (ii.hbmColor) DeleteObject(ii.hbmColor);
    if (ii.hbmMask) DeleteObject(ii.hbmMask);
    return res;
}

/* The EXE's icon at n px (kept for the process: the windows share them). */
static HICON di_exe_icon(int n)
{
    static struct { int n; HICON ic; } cache[4];
    HMODULE exe = GetModuleHandleA(NULL);
    HICON ic = NULL;
    int i, max = di_exe_max();
    if (!max || n <= 0) return NULL;
    for (i = 0; i < 4; i++)
        if (cache[i].ic && cache[i].n == n) return cache[i].ic;
    if (max >= n) {                                    /* Windows' own image (shrunk if need be) */
        ic = (HICON)LoadImageA(exe, g_exe_group, IMAGE_ICON, n, n, 0);
    } else {                                           /* larger than any: nearest neighbor */
        HICON s = (HICON)LoadImageA(exe, g_exe_group, IMAGE_ICON, max, max, 0);
        ic = di_nearest(s, max, n);
        if (s) DestroyIcon(s);
    }
    if (!ic) return NULL;
    for (i = 0; i < 4 && cache[i].ic; i++) {}
    if (i < 4) { cache[i].n = n; cache[i].ic = ic; }
    if (g_inj_n < DI_NINJ) g_inj[g_inj_n++] = ic;
    return ic;
}

/* Class-icon placeholders (owner 2026-11-19: UNINST.EXE's thumbnail header
 * showed Windows' blank application icon for a moment before its own).
 * On each hover the taskbar asks the window for its icon again
 * (SendMessageCallback WM_GETICON ICON_SMALL2, then ICON_SMALL) and,
 * until the window's thread answers, draws the class icon, else the blank
 * one; a class icon is read without the window's thread (scratch
 * dist\icoprobe: a thread deaf for 1.5 s showed the blank icon for a
 * WM_SETICON-only window, the right one at once for a class-icon window;
 * idle threads answer within a frame either way).  So every framed
 * top-level window's class without an icon of its own gets the window's
 * icon as its class icon: a copy (the window may destroy its own), the
 * newest window's picture where windows of one class differ (UNINST.EXE's
 * and the engine's dialogs all carry the EXE's).  #32770 is a per-process
 * copy, so only this process's dialogs see it.  Windows 95's caption rule
 * (fr_own_icon, fr_title, x86redir's fallback caption) does not count these
 * as a class icon of the window's own.
 * Only under the compositor (owner, XP SP0 2026-11-29, kit CHK18: Map
 * Network Drive in setup and the tool's Properties still had setup's
 * icon at the caption's left): without one there are no thumbnails, and
 * XP draws a class icon on Windows' own dialogs of the same per-process
 * #32770 class (CHK17's w95_default_icon fix took only the window-level
 * one).  Host check: Windows 11's Map Network Drive is no #32770 window. */
#define DI_NCLS 16
static struct { HICON src, copy; } g_cls[DI_NCLS];
static int g_cls_n;

int w95_icon_placeholder(HICON ic)
{
    int i;
    for (i = 0; ic && i < g_cls_n; i++)
        if (g_cls[i].copy == ic) return 1;
    return 0;
}

static HICON di_cls_copy(HICON src)
{
    HICON c;
    int i;
    for (i = 0; i < g_cls_n; i++)
        if (g_cls[i].src == src) return g_cls[i].copy;
    if (g_cls_n >= DI_NCLS || !(c = CopyIcon(src))) return NULL;
    g_cls[g_cls_n].src = src;
    g_cls[g_cls_n].copy = c;
    g_cls_n++;
    return c;
}

/* Windows' own dialogs over setup (owner, Sandbox 2026-12-01: "The Browse
 * dialog in Map Network Drive is not supposed to have an icon"): shell32's
 * Browse For Folder is of the same per-process #32770 class, so the
 * placeholder showed in its title bar.  While such a dialog is there
 * (captioned, of a Windows module, not framed by us; not user32's message
 * boxes or comdlg32's pickers, which are framed) the class has no icon: from
 * its creation, before it shows, to its hiding or end.  Our windows keep
 * their own icons; only the thumbnail's placeholder is away meanwhile.  A
 * dialog made and not shown within two seconds no longer counts.  An
 * in-process event on every thread; compositor only (w95_class_icon). */
#define CI_HOLDS 8
static int w95_module_is_windows(HINSTANCE m);
static struct { HWND h; DWORD t; } g_ci[CI_HOLDS];
static HICON g_ci_sm, g_ci_big;                         /* taken off the class */
static volatile LONG g_ci_lock;

static void ci_enter(void) { while (InterlockedExchange(&g_ci_lock, 1)) Sleep(0); }
static void ci_leave(void) { InterlockedExchange(&g_ci_lock, 0); }

static int ci_held(void)
{
    int i, n = 0;
    ci_enter();
    for (i = 0; i < CI_HOLDS; i++) {
        if (!g_ci[i].h) continue;
        if (!IsWindow(g_ci[i].h) || (!IsWindowVisible(g_ci[i].h) && GetTickCount() - g_ci[i].t > 2000))
            g_ci[i].h = NULL;
        else
            n++;
    }
    ci_leave();
    return n;
}

static int ci_foreign(HWND h)
{
    char cls[16];
    HMODULE m;
    LONG st = GetWindowLongA(h, GWL_STYLE);
    if ((st & WS_CHILD) || (st & WS_CAPTION) != WS_CAPTION || !GetClassNameA(h, cls, sizeof cls) ||
        lstrcmpA(cls, "#32770") || w95_prop_get(h, W95_FRAME_PROP) || w95_prop_get(h, W95_MB_PROP))
        return 0;
    m = (HMODULE)GetWindowLongPtrA(h, GWLP_HINSTANCE);
    return m && m != GetModuleHandleA("user32.dll") && m != GetModuleHandleA("comdlg32.dll") &&
           w95_module_is_windows((HINSTANCE)m);
}

static BOOL CALLBACK ci_any(HWND h, LPARAM l)           /* a dialog of this process */
{
    DWORD pid = 0;
    char cls[16];
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !GetClassNameA(h, cls, sizeof cls) || lstrcmpA(cls, "#32770"))
        return TRUE;
    *(HWND *)l = h;
    return FALSE;
}

/* The placeholder back on the class once no such dialog is left -- not at
 * once (owner, 8.1 recording 2026-12-01: setup's icon showed in the
 * caption of the Connecting box and Browse For Folder as they faded out:
 * the compositor draws the caption of a closing window, and reads the
 * class icon meanwhile), but CI_BACK_MS after the last one hid or ended,
 * past the close animation (about 200 ms).  A dialog shown meanwhile
 * keeps the class without (ci_held). */
#define CI_BACK_MS 500
static volatile LONG g_ci_due;
static HANDLE volatile g_ci_timer;
static VOID CALLBACK ci_later(PVOID unused, BOOLEAN fired)
{
    HANDLE q = InterlockedExchangePointer((PVOID volatile *)&g_ci_timer, NULL);
    (void)unused; (void)fired;
    if (q) DeleteTimerQueueTimer(NULL, q, NULL);        /* no wait: from its own callback */
    InterlockedExchange(&g_ci_due, 0);
    if (!ci_held() && (g_ci_sm || g_ci_big)) {
        HWND any = NULL;                                /* the class is the process's */
        EnumWindows(ci_any, (LPARAM)&any);
        W95_LOG("CI back: class of %p, placeholder %p/%p", (void *)any, (void *)g_ci_big, (void *)g_ci_sm);
        if (any && !GetClassLongPtrA(any, GCLP_HICON) && !GetClassLongPtrA(any, GCLP_HICONSM)) {
            if (g_ci_big) SetClassLongPtrA(any, GCLP_HICON, (LONG_PTR)g_ci_big);
            if (g_ci_sm) SetClassLongPtrA(any, GCLP_HICONSM, (LONG_PTR)g_ci_sm);
        }
        g_ci_sm = g_ci_big = NULL;
    }
}

static void CALLBACK ci_event(HWINEVENTHOOK hk, DWORD ev, HWND h, LONG obj, LONG child, DWORD tid, DWORD t)
{
    int i, slot = -1;
    (void)hk; (void)tid; (void)t;
    if (!h || obj != 0 /* OBJID_WINDOW */ || child != 0 /* CHILDID_SELF */) return;
    if (ev == 0x8000 /* EVENT_OBJECT_CREATE */ || ev == 0x8002 /* EVENT_OBJECT_SHOW */) {
        HICON sm, big;
#ifdef TB_DIAG
        {
            char c[24] = "", tt[48] = "";
            GetClassNameA(h, c, sizeof c);
            if (!lstrcmpA(c, "#32770")) {
                GetWindowTextA(h, tt, sizeof tt);
                W95_LOG("CI %s %p '%s' tid %lu foreign %d framed %d class icon %p/%p", ev == 0x8000 ? "create" : "show",
                        (void *)h, tt, GetCurrentThreadId(), ci_foreign(h), w95_prop_get(h, W95_FRAME_PROP) != NULL,
                        (void *)GetClassLongPtrA(h, GCLP_HICON), (void *)GetClassLongPtrA(h, GCLP_HICONSM));
            }
        }
#endif
        if (!ci_foreign(h)) return;
        ci_enter();
        for (i = 0; i < CI_HOLDS; i++) {
            if (g_ci[i].h == h) { slot = i; break; }
            if (slot < 0 && (!g_ci[i].h || !IsWindow(g_ci[i].h))) slot = i;
        }
        if (slot >= 0) {
            g_ci[slot].h = h;
            g_ci[slot].t = GetTickCount();
        }
        ci_leave();
        if (slot < 0) return;
        sm = (HICON)GetClassLongPtrA(h, GCLP_HICONSM);
        big = (HICON)GetClassLongPtrA(h, GCLP_HICON);
        W95_LOG("CI held %p slot %d; class sm %p (ours %d) big %p (ours %d)", (void *)h, slot, (void *)sm,
                w95_icon_placeholder(sm), (void *)big, w95_icon_placeholder(big));
        if (!w95_icon_placeholder(sm) && !w95_icon_placeholder(big)) return;
        if (w95_icon_placeholder(big)) {
            g_ci_big = big;
            SetClassLongPtrA(h, GCLP_HICON, 0);
        }
        if (w95_icon_placeholder(sm)) {
            g_ci_sm = sm;
            SetClassLongPtrA(h, GCLP_HICONSM, 0);
        }
        /* on screen already (its SHOW, or a CREATE that reached the watcher
         * thread late): its caption again, without waiting on its thread
         * when that is not this one */
        if (ev == 0x8002 || IsWindowVisible(h))
            SetWindowPos(h, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE |
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED |
                         (GetWindowThreadProcessId(h, NULL) != GetCurrentThreadId() ? SWP_ASYNCWINDOWPOS : 0));
        return;
    }
    if (ev != 0x8001 /* EVENT_OBJECT_DESTROY */ && ev != 0x8003 /* EVENT_OBJECT_HIDE */) return;
    ci_enter();
    for (i = 0; i < CI_HOLDS; i++)
        if (g_ci[i].h == h) { g_ci[i].h = NULL; slot = i; }
    ci_leave();
    if (slot >= 0 && (g_ci_sm || g_ci_big) && !InterlockedExchange(&g_ci_due, 1)) {
        HANDLE q = NULL;
        ci_enter();
        if (CreateTimerQueueTimer(&q, NULL, ci_later, NULL, CI_BACK_MS, 0, WT_EXECUTEONLYONCE))
            InterlockedExchangePointer((PVOID volatile *)&g_ci_timer, q);
        ci_leave();
        if (!q) ci_later(NULL, FALSE);
    }
}

/* (owner, host, Windows 11 build 26300, 2026-12-03: Browse For Folder had
 * setup's icon again; the DIAG log: "CI hook 00000000".)  That build refuses
 * an in-context event hook whose code is in a DLL (error 126, any path; one
 * in the EXE itself is taken; build 26100, the Sandbox's, takes both:
 * scratch hkdll probe).  So when the in-context hook is refused, the same
 * handler runs out of context on a thread of its own that only waits for
 * the events: a moment after the dialog is made rather than inside it, and
 * a dialog already on screen gets its caption drawn again (ci_event). */
static DWORD WINAPI ci_thread(LPVOID ready)
{
    MSG m;
    HWINEVENTHOOK hk = SetWinEventHook(0x8000 /* EVENT_OBJECT_CREATE */, 0x8003 /* EVENT_OBJECT_HIDE */, NULL,
                                       ci_event, GetCurrentProcessId(), 0, 0 /* WINEVENT_OUTOFCONTEXT */);
    W95_LOG("CI hook out of context %p (thread %lu)", (void *)hk, GetCurrentThreadId());
    SetEvent((HANDLE)ready);
    if (!hk) return 0;
    while (GetMessageA(&m, NULL, 0, 0) > 0) DispatchMessageA(&m);
    return 0;
}

static void ci_hook(void)
{
    static volatile LONG done;
    HMODULE self = NULL;
    HWINEVENTHOOK hk = NULL;
    if (InterlockedExchange(&done, 1)) return;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&g_ci_lock, &self)) {
        hk = SetWinEventHook(0x8000 /* EVENT_OBJECT_CREATE */, 0x8003 /* EVENT_OBJECT_HIDE */, self,
                             ci_event, GetCurrentProcessId(), 0, 0x0004 /* WINEVENT_INCONTEXT */);
        W95_LOG("CI hook %p (module %p, thread %lu, error %lu)", (void *)hk, (void *)self, GetCurrentThreadId(),
                hk ? 0ul : GetLastError());
#ifdef W95_TEST_NOINCTX
        if (hk) UnhookWinEvent(hk);                     /* harness: as build 26300 refuses it */
        hk = NULL;
#endif
    }
    if (!hk) {
        HANDLE ready = CreateEventA(NULL, TRUE, FALSE, NULL), th;
        th = ready ? CreateThread(NULL, 0, ci_thread, ready, 0, NULL) : NULL;
        if (th) {
            WaitForSingleObject(ready, 2000);
            CloseHandle(th);
        }
        if (ready) CloseHandle(ready);
    }
}

void w95_class_icon(HWND h)
{
    HICON csm, cbig, sm, big, nsm, nbig;
    char cls[16];
    if (!h || !w95_classic_ok() || (GetWindowLongA(h, GWL_STYLE) & WS_CHILD)) return;
    if (!an_composed()) return;                         /* no thumbnails: no placeholder */
    if (GetClassNameA(h, cls, sizeof cls) && !lstrcmpA(cls, "#32770")) {
        ci_hook();
        if (ci_held()) return;                          /* a dialog of Windows' own is up */
    }
    csm = (HICON)GetClassLongPtrA(h, GCLP_HICONSM);
    cbig = (HICON)GetClassLongPtrA(h, GCLP_HICON);
    if ((csm && !w95_icon_placeholder(csm)) || (cbig && !w95_icon_placeholder(cbig)))
        return;                                         /* the class's own: Windows' answer already */
    sm = (HICON)SendMessageA(h, WM_GETICON, ICON_SMALL, 0);
    big = (HICON)SendMessageA(h, WM_GETICON, ICON_BIG, 0);
    if (!sm) sm = big;
    if (!big) big = sm;
    if (!sm) return;
    nsm = di_cls_copy(sm);
    nbig = big == sm ? nsm : di_cls_copy(big);
    if (!nsm || !nbig) return;
    W95_LOG("CI set by %p: class icon %p/%p (held %d, hook thread %lu)", (void *)h, (void *)nbig, (void *)nsm,
            ci_held(), GetCurrentThreadId());
    if (nbig != cbig) SetClassLongPtrA(h, GCLP_HICON, (LONG_PTR)nbig);
    if (nsm != (HICON)GetClassLongPtrA(h, GCLP_HICONSM)) SetClassLongPtrA(h, GCLP_HICONSM, (LONG_PTR)nsm);
}

static void di_inject_exe_icon(HWND h)
{
    int dpi = di_real_dpi(h);
    HICON sm = di_exe_icon(MulDiv(16, dpi, 96)), big = di_exe_icon(MulDiv(32, dpi, 96));
    if (sm) SendMessageA(h, WM_SETICON, ICON_SMALL, (LPARAM)sm);
    if (big) SendMessageA(h, WM_SETICON, ICON_BIG, (LPARAM)big);
}

/* RC45 (owner's recording, RC44 Sandbox, 2026-11-21: "it takes a split
 * second for the uninstall icon to reappear on the taskbar's entry when
 * yes is selected and the splash screen appears").  Frame by frame: the
 * box goes, the splash (UNINST.EXE's DeIsAbtClsName, 0x401D71: class icon
 * LoadIcon(1000), shown, then work without a message loop) is on screen
 * the next frame, and the taskbar keeps the button but draws it empty for
 * a third of a second: the taskbar asks the window for its icon
 * (WM_GETICON, a sent message) and the busy thread answers only once it
 * next looks at its queue.  So right after such a window is shown its
 * thread serves sent messages only (PM_QS_SENDMESSAGE: nothing posted is
 * taken, the program's own logic does not run early) until the icon has
 * been asked for and 50 ms more (a second size may follow), at most max_ms.  Host check: a request
 * from another thread is answered in milliseconds instead of after the
 * thread's busy stretch (re/iconask_test.c). */
#define W95_ASKED_PROP "IS3X86_IconServed"
static HWND g_ask_for;
static volatile LONG g_asked;

static LRESULT CALLBACK ask_cwp(int code, WPARAM w, LPARAM l)
{
    if (code >= 0 && l) {
        const CWPSTRUCT *c = (const CWPSTRUCT *)l;
        if (c->message == WM_GETICON && c->hwnd == g_ask_for) InterlockedExchange(&g_asked, 1);
    }
    return CallNextHookEx(NULL, code, w, l);
}

int w95_serve_icon_asks(HWND h, DWORD max_ms)
{
    HHOOK hk;
    DWORD t0, done_at = 0, now;
    LONG ex, st;
    MSG m;
    if (!h || !IsWindow(h) || !IsWindowVisible(h) || w95_prop_get(h, W95_ASKED_PROP) ||
        GetWindowThreadProcessId(h, NULL) != GetCurrentThreadId())
        return 0;
    st = GetWindowLongA(h, GWL_STYLE);
    ex = GetWindowLongA(h, GWL_EXSTYLE);
    if ((st & WS_CHILD) || (!(ex & WS_EX_APPWINDOW) && (GetWindow(h, GW_OWNER) || (ex & WS_EX_TOOLWINDOW))))
        return 0;                                       /* no taskbar button of its own */
    w95_prop_set(h, W95_ASKED_PROP, (HANDLE)1);
    g_ask_for = h;
    InterlockedExchange(&g_asked, 0);
    hk = SetWindowsHookExA(WH_CALLWNDPROC, ask_cwp, NULL, GetCurrentThreadId());
    if (!hk) return 0;
    t0 = GetTickCount();
    for (;;) {
        now = GetTickCount();
        if (now - t0 >= max_ms) break;
        if (g_asked && !done_at) done_at = now ? now : 1;
        if (done_at && now - done_at >= 50) break;
        MsgWaitForMultipleObjects(0, NULL, FALSE, done_at ? 10 : max_ms - (now - t0), QS_SENDMESSAGE);
        PeekMessageA(&m, NULL, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
    }
    UnhookWindowsHookEx(hk);
    g_ask_for = NULL;
    return g_asked != 0;
}

static int w95_module_is_windows(HINSTANCE m);

void w95_default_icon(HWND h)
{
    HMODULE src;
    int id = W95_ICO_WINLOGO;
    HICON sm, big;
    if (!h || !w95_classic_ok() || (GetWindowLongA(h, GWL_STYLE) & WS_CHILD)) return;
    /* (owner 2026-11-29, XP x64: Map Network Drive and the setup tool's
     * Properties showed the program's icon in their Luna captions; opened
     * from Explorer they have none) Windows' own windows we do not frame
     * keep Windows' own answer: no icon given */
    if (!w95_prop_get(h, W95_FRAME_PROP) &&
        w95_module_is_windows((HINSTANCE)GetWindowLongPtrA(h, GWLP_HINSTANCE)))
        return;
    if (SendMessageA(h, WM_GETICON, ICON_SMALL, 0) || SendMessageA(h, WM_GETICON, ICON_BIG, 0))
        return;
    {   /* a class icon of its own (not one of w95_class_icon's) */
        HICON c = (HICON)GetClassLongPtrA(h, GCLP_HICON), d = (HICON)GetClassLongPtrA(h, GCLP_HICONSM);
        if ((c && !w95_icon_placeholder(c)) || (d && !w95_icon_placeholder(d))) return;
    }
    /* Owner 2026-11-15: the flag replaces only Windows' blank application
     * icon.  With an icon in the EXE, Windows shows that one instead; the
     * window gets it too, for its thumbnail (owner 2026-11-17, above). */
    if (di_exe_has_icon()) {
        di_inject_exe_icon(h);
        return;
    }
    if (!(src = mb_self()) || !FindResourceA(src, MAKEINTRESOURCEA(id), (LPCSTR)RT_GROUP_ICON))
        return;
    sm = (HICON)LoadImageA(src, MAKEINTRESOURCEA(id), IMAGE_ICON,
                           GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED);
    big = (HICON)LoadImageA(src, MAKEINTRESOURCEA(id), IMAGE_ICON,
                            GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_SHARED);
    if (sm) g_flag_sm = sm;                            /* the "default icon" of fr_own_icon */
    if (big) g_flag_big = big;
    if (sm) SendMessageA(h, WM_SETICON, ICON_SMALL, (LPARAM)sm);
    if (big) SendMessageA(h, WM_SETICON, ICON_BIG, (LPARAM)big);
}

/* Themed frames with no compositor (owner's XP x64 VM, 2026-11-21: with
 * XP's default Luna theme a band of Luna caption showed under ours, on
 * DIALOG 7500 and the wizard pages; the Classic theme drew right).
 * fr_proc owns the frame's size and paint, but XP's uxtheme paints its own
 * caption (taller than Windows 95's) from DefWindowProc, straight to the
 * screen, and SetWindowTheme("", "") (w95_untheme) leaves the non-client
 * theme of a top-level window on there.  So where no compositor runs (XP;
 * Vista / 7 with Aero off) the process stops theming frames altogether
 * (SetThemeAppProperties without STAP_ALLOW_NONCLIENT: the classic frame,
 * Windows 95's own sizes, under ours), and each window hooked after its
 * creation is told with WM_THEMECHANGED; windows created later are never
 * themed.  Controls keep what they had (STAP_ALLOW_CONTROLS kept).  Under
 * the compositor (Windows 8 and later always) nothing here runs: the
 * frame there is already ours (DWMWA_NCRENDERING_POLICY + w95_untheme). */
/* Windows' own windows on ANY thread of the process (owner 2026-11-29,
 * XP x64 / XP SP0: the setup tool's Properties -- the shell opens it on a
 * thread of its own -- had the flat Luna-colored classic bar Map Network
 * Drive had before CHK12).  rt_cwp is a hook on the threads that hooked
 * their menus; this one is an in-process show event for every thread:
 * each window shown goes to w95_retheme_foreign (which takes only
 * Windows' own captioned top-level windows) on the thread showing it,
 * before its first paint. */
void w95_retheme_foreign(HWND h);
/* (owner, XP SP0 2026-11-29, kit CHK18: the tool's Properties still had
 * the flat classic bar in Luna's colors, while setup's Map Network Drive,
 * reached by rt_cwp at its WM_SHOWWINDOW, had XP's real caption.)  The
 * show event comes once the window is already on screen.  Now the
 * create event (CreateWindowEx's end, before a dialog is shown) puts
 * rt_cwp on the creating thread, so the window is taken at its
 * WM_SHOWWINDOW as setup's are; the show event catches the rest (a
 * window made visible, or a thread past the table), with its frame
 * redrawn. */
static void rt_hook_thread(void);
static int w95_module_is_windows(HINSTANCE m);
static int mn_thread_hooked(DWORD tid);
static void rt_live_begin(HWND h, const char *why);
#define W95_RTLIVE_PROP "IS3X86_RtLive"
static void CALLBACK rt_show_event(HWINEVENTHOOK hk, DWORD ev, HWND h, LONG obj, LONG child,
                                   DWORD tid, DWORD t)
{
    (void)hk; (void)tid; (void)t;
    if (ev == 0x8001 /* EVENT_OBJECT_DESTROY */ || !h || obj != 0 /* OBJID_WINDOW */ ||
        child != 0 /* CHILDID_SELF */)
        return;
    /* a window made hidden: its thread gets rt_cwp, which takes it at its
     * WM_SHOWWINDOW -- the road setup's Map Network Drive has always had */
    if (ev == 0x8000 /* EVENT_OBJECT_CREATE */ && !IsWindowVisible(h)) {
        LONG st = GetWindowLongA(h, GWL_STYLE);
        char cls[16];                 /* dialogs: helper windows live on captioned too */
        if (!(st & WS_CHILD)) {
            rt_hook_thread();
            /* the first window of its thread (owner 2026-11-30, Vista and
             * 7: Properties' pages gray, white in Explorer): no hidden
             * window before it brought rt_cbt, so its whole-life switch
             * starts here, inside CreateWindowEx, before WM_INITDIALOG
             * makes the pages (made with it off they stay gray: host) */
            if ((st & WS_CAPTION) == WS_CAPTION && GetClassNameA(h, cls, sizeof cls) &&
                !lstrcmpA(cls, "#32770") && !w95_prop_get(h, W95_FRAME_PROP) &&
                w95_module_is_windows((HINSTANCE)GetWindowLongPtrA(h, GWLP_HINSTANCE)) &&
                !mn_thread_hooked(GetCurrentThreadId()))
                rt_live_begin(h, "created");
        }
        return;
    }
    w95_retheme_foreign(h);
}

static void rt_show_hook(void)
{
    HMODULE self = NULL;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCSTR)&g_stap_get, &self))   /* an address in this module */
        return;
    if (!SetWinEventHook(0x8000 /* EVENT_OBJECT_CREATE */, 0x8002 /* EVENT_OBJECT_SHOW */, self,
                         rt_show_event, GetCurrentProcessId(), 0, 0x0004 /* WINEVENT_INCONTEXT */))
        W95_LOG("RT event hook FAILED %lu", GetLastError());
    else
        W95_LOG("RT event hook set");
}

static void w95_untheme_frames(HWND h)
{
    static int done;
    if (an_composed()) return;
    if (!done) {
        HMODULE ux = w95_sys_lib("uxtheme.dll");
        done = 1;
        if (ux) {
            w95_GetThemeAppProperties_t get =
                (w95_GetThemeAppProperties_t)(w95_anyfn)GetProcAddress(ux, "GetThemeAppProperties");
            w95_SetThemeAppProperties_t set =
                (w95_SetThemeAppProperties_t)(w95_anyfn)GetProcAddress(ux, "SetThemeAppProperties");
            if (get && set) {
                DWORD f = get();
                W95_LOG("RT untheme_frames: STAP was %lx", f);
                if (f & 1 /* STAP_ALLOW_NONCLIENT */) {
                    set(f & ~(DWORD)1);
                    g_stap_get = get;                    /* w95_retheme_foreign may undo it per window */
                    g_stap_set = set;
                    rt_show_hook();                      /* every thread's own windows */
                } else {
                    done = 2;                            /* already off: no message needed */
                }
            } else {
                done = 2;                                /* no uxtheme theming (Windows 2000) */
            }
        } else {
            done = 2;
        }
    }
    if (done == 1) SendMessageA(h, 0x031A /* WM_THEMECHANGED */, 0, 0);
}

/* Windows' own windows keep Windows' own look (owner, XP SP0 2026-11-28:
 * Choose Directory's Network... opened Map Network Drive with a classic
 * caption over its Luna body).  The switch above is process-wide, so it
 * also took the frame theme from the dialogs Windows itself opens inside
 * setup (Map Network Drive, Explorer-style pickers), whose controls kept
 * theirs.  Such a window gets its frame theme back as it is first shown:
 * the switch on for each of its messages from then on (rt_proc, below),
 * starting with a WM_THEMECHANGED to it.  "Windows' own" =
 * a captioned top-level window, not ours (no W95_FRAME_PROP), whose
 * instance is a module of Windows itself, in System32, SysWOW64 or WinSxS
 * (mpr, shell32, comdlg32 ...): setup's own windows belong to the engine,
 * _ISRES.DLL, the launcher or UNINST.EXE (<Windows>\uninst.exe, the
 * Windows folder's root, so not counted), and its message boxes (user32's)
 * are framed at creation, before they show.  One of ours framed later is unthemed again by
 * w95_untheme_frames.  Nothing runs under the compositor (g_stap_set only
 * set without one). */
#define W95_RETHEME_PROP "IS3X86_Rethemed"
static int w95_path_under(const char *p, char *dir, UINT n)
{
    if (!n || n >= MAX_PATH - 1) return 0;
    if (dir[n - 1] != '\\') { dir[n++] = '\\'; dir[n] = 0; }
    return lstrlenA(p) > (int)n &&
           CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, p, (int)n, dir, (int)n) == CSTR_EQUAL;
}

/* A module of Windows itself: in System32, SysWOW64 or WinSxS (not the
 * Windows folder's root: UNINST.EXE runs as <Windows>\uninst.exe). */
static int w95_module_is_windows(HINSTANCE m)
{
    typedef UINT (WINAPI *GetSystemWow64DirectoryA_t)(LPSTR, UINT);
    char p[MAX_PATH], d[MAX_PATH];
    UINT n;
    HMODULE k = GetModuleHandleA("kernel32.dll");
    GetSystemWow64DirectoryA_t wow = k ? (GetSystemWow64DirectoryA_t)(w95_anyfn)
                                         GetProcAddress(k, "GetSystemWow64DirectoryA") : NULL;
    if (!m || !GetModuleFileNameA((HMODULE)m, p, MAX_PATH)) return 0;
    n = GetSystemDirectoryA(d, MAX_PATH);
    if (w95_path_under(p, d, n)) return 1;
    n = wow ? wow(d, MAX_PATH) : 0;               /* none on 32-bit Windows */
    if (n && w95_path_under(p, d, n)) return 1;
    n = GetWindowsDirectoryA(d, MAX_PATH);
    if (!n || n + 8 >= MAX_PATH) return 0;
    if (d[n - 1] != '\\') d[n++] = '\\';
    lstrcpyA(d + n, "WinSxS");                     /* comctl32 6's dialogs */
    return w95_path_under(p, d, n + 6);
}

/* V1b on CHK11 (owner, XP SP0 2026-11-29): one WM_THEMECHANGED with the
 * switch on was not enough.  Map Network Drive then had a Luna-sized bar
 * drawn the classic way in Luna's colors (flat blue, square corners, a
 * plain square X), not XP's themed caption: uxtheme asks the switch again
 * as it paints.  So the switch stays on for every message such a window
 * handles (rt_proc, its outermost subclass from the first show to its
 * end); our own windows reached from inside one (rt_off_call in fr_proc,
 * mb_proc) still see it off; and once it is gone our framed windows on the
 * thread are told WM_THEMECHANGED again with it off, in case uxtheme took
 * one of them up meanwhile.  The window was made while the switch was off,
 * so WM_THEMECHANGED, now inside rt_proc, still takes it up at first show. */
static BOOL CALLBACK rt_unframe_ours(HWND h, LPARAM l)
{
    (void)l;
    if (w95_prop_get(h, W95_FRAME_PROP)) SendMessageA(h, 0x031A /* WM_THEMECHANGED */, 0, 0);
    return TRUE;
}

/* (owner, XP SP0 2026-11-29, kits CHK21 / SUB40: the tool's Properties,
 * made with the switch on and re-themed, still drew the flat bar; not the
 * tool's subsystem 3.10 either.)  What setup's Map Network Drive has and
 * Properties had not: it lives inside Choose Directory's message, so the
 * switch is on for its whole life, whatever runs; Properties lives on a
 * thread of the shell's own, with the switch on only inside its own
 * messages.  So a window of Windows' own on a thread where no window of
 * ours is framed (no mn_hook_thread there) keeps the switch on from its
 * re-theming to its end (g_rt_live counts them); our windows still see it
 * off inside their own messages (rt_off_call).  Setup's threads, and the
 * tool's own, keep the per-message switch. */
/* Messages of Windows' own windows running now (rt_proc), on any thread.
 * (owner, XP SP0 2026-12-01, kit CHK53: Map Network Drive's Browse For
 * Folder was Luna at first, flat after a path that does not exist.)  Read,
 * not seen: the connecting dialog lives on a thread of Windows' own with
 * the switch on for its life; its end turned the switch off while setup's
 * thread was still inside Choose Directory's message, so the next Browse
 * For Folder was made with it off.  Now the end leaves it to the outermost
 * rt_proc; and a dialog a re-themed window owns is live itself
 * (rt_owned_by_foreign). */

/* Set by the host (x86redir.c: w95ui_native_cursors_here): called on the
 * thread of a window of Windows' own on a thread with none of ours. */
void (*w95_on_foreign_thread)(void);

static void rt_live_begin(HWND h, const char *why)
{
    if (!g_stap_set || !g_stap_get || !h || w95_prop_get(h, W95_RTLIVE_PROP)) return;
    if (!w95_prop_set(h, W95_RTLIVE_PROP, (void *)1)) return;
    InterlockedIncrement(&g_rt_live);
    g_stap_set(g_stap_get() | 1 /* STAP_ALLOW_NONCLIENT */);
    W95_LOG("RT live window %p (%s): switch on for its life", (void *)h, why);
    if (w95_on_foreign_thread && GetWindowThreadProcessId(h, NULL) == GetCurrentThreadId() &&
        !mn_thread_hooked(GetCurrentThreadId()))          /* a thread of ours: per window */
        w95_on_foreign_thread();                          /* the user's cursors there */
    (void)why;
}

static void rt_live_end(HWND h)
{
    if (!h || !w95_prop_get(h, W95_RTLIVE_PROP)) return;
    w95_prop_del(h, W95_RTLIVE_PROP);
    if (InterlockedDecrement(&g_rt_live) <= 0 && g_stap_set && g_stap_get) {
        g_rt_live = 0;
        if (g_rt_in > 0) return;                    /* rt_proc's way out sees to it */
        g_stap_set(g_stap_get() & ~(DWORD)1);       /* the last one gone: off again */
        W95_LOG("RT live window %p gone: switch off", (void *)h);
    }
}

static LRESULT CALLBACK rt_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    WNDPROC prev = (WNDPROC)(ULONG_PTR)w95_prop_get(h, W95_RETHEME_PROP);
    DWORD f;
    LONG live;
    LRESULT r;
    if (!prev) return DefWindowProcA(h, m, w, l);
    if (m == WM_NCDESTROY) {
        if ((WNDPROC)GetWindowLongPtrA(h, GWLP_WNDPROC) == rt_proc)
            SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)prev);
        w95_prop_del(h, W95_RETHEME_PROP);
        if (w95_prop_get(h, W95_RTLIVE_PROP)) {
            r = CallWindowProcA(prev, h, m, w, l);
            rt_live_end(h);
            return r;
        }
    }
    if (!g_stap_set || !g_stap_get) return CallWindowProcA(prev, h, m, w, l);
    live = g_rt_live;
    InterlockedIncrement(&g_rt_in);
    if ((f = g_stap_get()) & 1) {
        r = CallWindowProcA(prev, h, m, w, l);
        if (InterlockedDecrement(&g_rt_in) <= 0 && g_rt_live <= 0)   /* a live one ended meanwhile */
            g_stap_set(g_stap_get() & ~(DWORD)1);
        return r;
    }
    g_stap_set(f | 1 /* STAP_ALLOW_NONCLIENT */);
    r = CallWindowProcA(prev, h, m, w, l);
    if (InterlockedDecrement(&g_rt_in) > 0 || g_rt_live <= live) g_stap_set(f);
    if (m == WM_NCDESTROY) EnumThreadWindows(GetCurrentThreadId(), rt_unframe_ours, 0);
    return r;
}

/* A package script DLL's own modal dialog (owner 2026-12-02, XP SP0, Let's
 * Start Learning's PRG_REQ.DLL "Program Requirements": the original showed
 * it with XP's themed caption, the port with the flat classic one, since
 * the frame theme is off here for our Windows 95 frames).  The whole
 * DialogBox call runs with the switch on, as Map Network Drive lives inside
 * Choose Directory's re-themed message: the dialog is made, shown and run
 * themed; our framed windows still see it off inside their own messages
 * (rt_off_call), and are told WM_THEMECHANGED with it off afterwards.  Only
 * where w95_untheme_frames turned it off (no compositor: XP, Vista / 7
 * without Aero); elsewhere fn runs as it is. */
INT_PTR w95_rt_themed(w95_rt_fn fn, void *ctx)
{
    DWORD f;
    LONG live;
    INT_PTR r;
    if (!g_stap_set || !g_stap_get) return fn(ctx);
    live = g_rt_live;
    InterlockedIncrement(&g_rt_in);
    if ((f = g_stap_get()) & 1) {                          /* already on (inside one of Windows') */
        r = fn(ctx);
        if (InterlockedDecrement(&g_rt_in) <= 0 && g_rt_live <= 0)
            g_stap_set(g_stap_get() & ~(DWORD)1);
        return r;
    }
    g_stap_set(f | 1 /* STAP_ALLOW_NONCLIENT */);
    W95_LOG("RT themed call: switch on");
    r = fn(ctx);
    if (InterlockedDecrement(&g_rt_in) > 0 || g_rt_live <= live) g_stap_set(f);
    EnumThreadWindows(GetCurrentThreadId(), rt_unframe_ours, 0);
    W95_LOG("RT themed call: done");
    return r;
}

/* Windows' own dialogs on the tool's own thread (owner, XP SP0 2026-11-29:
 * "Apply the same fixes to system dialogs like these" -- Browse...'s Delete
 * opened Confirm File Delete with the flat caption, classic buttons and
 * the Windows 95 arrow).  The tool frames the dialogs its own window owns
 * (Browse..., Folder...); a captioned dialog of a Windows module owned by
 * one of those is Windows' own.  It is marked as it is made (mn_cbt), by a
 * plain window property the tool reads too (picker.c: its controls are
 * themed); message boxes (user32's) keep their Windows 95 look.  Tool only
 * (g_mn_convert_any).  One with no owner is Windows' own too (owner, XP SP0
 * 2026-11-30: Send To's Confirm File Replace came flat): the tool's own
 * dialogs all have the tool's window. */
int w95_window_is_foreign(HWND h)
{
    HWND root = h ? GetAncestor(h, GA_ROOT) : NULL;
    return root && GetPropA(root, W95_FOREIGN_PROP) != NULL;
}

static int foreign_dialog(const CREATESTRUCTA *cs, HWND h)
{
    char cls[16];
    HWND owner;
    if (!cs || (cs->style & WS_CHILD) || (cs->style & WS_CAPTION) != WS_CAPTION ||
        !GetClassNameA(h, cls, sizeof cls) || lstrcmpA(cls, "#32770") ||
        !w95_module_is_windows(cs->hInstance) ||
        cs->hInstance == (HINSTANCE)GetModuleHandleA("user32.dll"))
        return 0;
    if (!cs->hwndParent) return cs->hInstance != (HINSTANCE)GetModuleHandleA("comdlg32.dll");
    owner = GetAncestor(cs->hwndParent, GA_ROOT);
    return owner && w95_module_is_windows((HINSTANCE)GetWindowLongPtrA(owner, GWLP_HINSTANCE));
}

/* A captioned dialog of a Windows module being made, owned by a window of
 * Windows' own (re-themed, not framed by us): Map Network Drive's Browse
 * For Folder.  Not user32's message boxes (mb_catch_system). */
static int rt_owned_by_foreign(const CREATESTRUCTA *cs, HWND h)
{
    char cls[16];
    HWND owner;
    if (!cs || !cs->hwndParent || (cs->style & WS_CHILD) || (cs->style & WS_CAPTION) != WS_CAPTION ||
        !GetClassNameA(h, cls, sizeof cls) || lstrcmpA(cls, "#32770") ||
        cs->hInstance == (HINSTANCE)GetModuleHandleA("user32.dll") || !w95_module_is_windows(cs->hInstance))
        return 0;
    owner = GetAncestor(cs->hwndParent, GA_ROOT);
    return owner && w95_prop_get(owner, W95_RETHEME_PROP) && !w95_prop_get(owner, W95_FRAME_PROP);
}

int w95_window_is_setups(HWND root)
{
    char cls[16];
    if (!root || GetPropA(root, W95_FOREIGN_PROP)) return 0;
    if (w95_prop_get(root, W95_FRAME_PROP)) return 1;              /* framed by us */
    if (GetClassNameA(root, cls, sizeof cls) && !lstrcmpA(cls, "#32768")) return 1;   /* a menu */
    if (w95_prop_get(root, W95_RETHEME_PROP) || w95_prop_get(root, W95_RTLIVE_PROP)) return 0;
    return !w95_module_is_windows((HINSTANCE)GetWindowLongPtrA(root, GWLP_HINSTANCE));
}

/* Over one of Windows' own dialogs in setup (owner 2026-11-30, Windows 7:
 * "When this dialog [Map Network Drive] is up it does not switch to the
 * current user's cursor"): a captioned top-level window of a Windows
 * module that is not framed by us -- on any thread, with the compositor or
 * not; its drop-down lists and tips (no caption of their own) go by the
 * window active on their thread. */
int w95_window_is_windows_own(HWND h)
{
    HWND root = h ? GetAncestor(h, GA_ROOT) : NULL;
    char cls[24];
    if (!root) return 0;
    if ((GetWindowLongA(root, GWL_STYLE) & WS_CAPTION) != WS_CAPTION) {
        if (!GetClassNameA(root, cls, sizeof cls) ||
            (lstrcmpiA(cls, "ComboLBox") && lstrcmpiA(cls, "tooltips_class32") && lstrcmpA(cls, "#32768")) ||
            GetWindowThreadProcessId(root, NULL) != GetCurrentThreadId())
            return 0;
        root = GetActiveWindow();
        if (!root || (GetWindowLongA(root, GWL_STYLE) & WS_CAPTION) != WS_CAPTION) return 0;
    }
    return !w95_prop_get(root, W95_FRAME_PROP) && !w95_prop_get(root, W95_MB_PROP) &&
           w95_module_is_windows((HINSTANCE)GetWindowLongPtrA(root, GWLP_HINSTANCE));
}

void w95_retheme_foreign(HWND h)
{
    LONG st;
    WNDPROC prev;
    if (!g_stap_set || !g_stap_get || !h || !IsWindow(h)) return;
    st = GetWindowLongA(h, GWL_STYLE);
    if ((st & WS_CHILD) || (st & WS_CAPTION) != WS_CAPTION) return;
    if (w95_prop_get(h, W95_FRAME_PROP) || w95_prop_get(h, W95_RETHEME_PROP)) return;
#ifdef TB_DIAG
    {
        char c[64], t[80], mp[MAX_PATH];
        c[0] = t[0] = mp[0] = 0;
        GetClassNameA(h, c, sizeof c);
        GetWindowTextA(h, t, sizeof t);
        GetModuleFileNameA((HMODULE)GetWindowLongPtrA(h, GWLP_HINSTANCE), mp, sizeof mp);
        W95_LOG("RT candidate %p '%s' '%s' vis %d st %lx ex %lx mod '%s' windows %d STAP %lx",
                (void *)h, c, t, IsWindowVisible(h) ? 1 : 0, (unsigned long)st,
                (unsigned long)GetWindowLongA(h, GWL_EXSTYLE), mp,
                w95_module_is_windows((HINSTANCE)GetWindowLongPtrA(h, GWLP_HINSTANCE)),
                (unsigned long)g_stap_get());
    }
#endif
    if (!w95_module_is_windows((HINSTANCE)GetWindowLongPtrA(h, GWLP_HINSTANCE))) return;
    prev = (WNDPROC)GetWindowLongPtrA(h, GWLP_WNDPROC);
    if (!prev || !w95_prop_set(h, W95_RETHEME_PROP, (void *)(ULONG_PTR)prev)) return;
    SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)rt_proc);
    if (!mn_thread_hooked(GetWindowThreadProcessId(h, NULL)))
        rt_live_begin(h, "shown");                              /* its whole life (rt_proc) */
    SendMessageA(h, 0x031A /* WM_THEMECHANGED */, 0, 0);  /* through rt_proc: the switch on */
    if (IsWindowVisible(h))                               /* caught late: the frame again */
        SetWindowPos(h, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                     SWP_NOACTIVATE | SWP_FRAMECHANGED);
    W95_LOG("RT rethemed %p (proc now %p)", (void *)h, (void *)GetWindowLongPtrA(h, GWLP_WNDPROC));
}

void w95_frame_hook(HWND h)
{
    WNDPROC prev;
    RECT wr, cr, nc;
    if (!h || !w95_classic_ok() || w95_prop_get(h, W95_FRAME_PROP) || !fr_owned(h)) return;
    prev = (WNDPROC)GetWindowLongPtrA(h, GWLP_WNDPROC);
    if (!prev || !w95_prop_set(h, W95_FRAME_PROP, (void *)(ULONG_PTR)prev)) return;
    GetClientRect(h, &cr);                               /* the size to keep */
    w95_dwm_set(h, 2 /* DWMWA_NCRENDERING_POLICY */, 1 /* DWMNCRP_DISABLED */);
    w95_dwm_set(h, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, 1 /* DWMWCP_DONOTROUND */);
    /* No compositor min / max animation after Windows 95's caption
     * (an_fly): every framed window, not only those is3x86.dll's thread
     * hook reaches (owner 2026-11-15, harness windows: DWM's maximize and
     * un-maximize played after ours).  Children are skipped there. */
    w95_no_fade(h);
    w95_untheme(h);
    w95_untheme_frames(h);                               /* XP: no Luna caption under ours */
    mn_hook_thread();                                    /* its menu windows */
    SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)fr_proc);
    if (!(GetWindowLongA(h, GWL_STYLE) & WS_CHILD)) {
        w95_default_icon(h);
        w95_class_icon(h);                               /* the thumbnail's placeholder */
    }
    {   /* a window that can minimize: its taskbar button looked up ahead */
        LONG st = GetWindowLongA(h, GWL_STYLE);
        ANIMATIONINFO ai;
        memset(&ai, 0, sizeof ai);
        ai.cbSize = sizeof ai;
        if (!(st & WS_CHILD) && (st & WS_MINIMIZEBOX) && !GetWindow(h, GW_OWNER) && an_composed() &&
            SystemParametersInfoA(SPI_GETANIMATION, sizeof ai, &ai, 0) && ai.iMinAnimate) {
            an_button_warm(h);
            an_keys_start();                             /* Win+M keeps the flight */
        }
    }
    SetWindowPos(h, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                 SWP_NOACTIVATE | SWP_FRAMECHANGED);
    /* A window as large as its monitor (the engine's captioned setup
     * background) keeps that size: grown or shrunk for the new frame it
     * would no longer cover the screen, and the taskbar, which Windows
     * drops behind a window covering the whole monitor, would stay in
     * front of it (owner field round 2026-11-15: "the taskbar is no
     * longer covered by windowed background windows"). */
    if (fr_covers_monitor(h)) return;
    if (!IsZoomed(h) && !IsIconic(h) && GetWindowRect(h, &wr) && GetClientRect(h, &nc) &&
        (nc.right != cr.right || nc.bottom != cr.bottom))
        SetWindowPos(h, NULL, 0, 0, (wr.right - wr.left) + (cr.right - nc.right),
                     (wr.bottom - wr.top) + (cr.bottom - nc.bottom),
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void w95_frame_hook_child(HWND h)
{
    LONG st;
    if (!h || !w95_classic_ok() || w95_prop_get(h, W95_FRAME_PROP)) return;
    st = GetWindowLongA(h, GWL_STYLE);
    if (!(st & WS_CHILD) || (st & WS_CAPTION) != WS_CAPTION) return;
    if (!w95_prop_set(h, W95_FRAME_CHILD, (void *)1)) return;
    w95_frame_hook(h);
    if (!w95_prop_get(h, W95_FRAME_PROP)) w95_prop_del(h, W95_FRAME_CHILD);
}

/* ---- Windows 95 popup menus --------------------------------------------
 * PORT DEVIATION, cosmetic (owner field report 2026-11-15: "reskin the
 * context menus (especially in the Setup title bar) to be in Win95
 * style").  Today's popup menus are drawn by the theme (white, rounded,
 * Segoe UI, a pale blue highlight) whatever the window's own theme is.
 * A menu shown for a window of ours -- the window menu of every framed
 * window (fr_proc), and the menus of windows w95_menu_attach'ed (the
 * engine's edit controls, x86redir.c) -- has its items made owner-drawn
 * for as long as it is open (WM_INITMENUPOPUP .. WM_UNINITMENUPOPUP /
 * WM_EXITMENULOOP; the items get their own type, text, bitmap and data
 * back afterwards) and drawn the Windows 95 way: #C0C0C0, MS Sans Serif
 * 8 (the default item bold), navy highlight with white text, disabled
 * text embossed (#808080 over white), mnemonics always underlined,
 * accelerators in their own column, the check, bullet and submenu arrow
 * from Marlett (the font Windows 95 drew them with).
 * The menu window itself (#32768, caught on creation by a thread CBT
 * hook) gets the Windows 95 raised border (#C0C0C0 / black, white /
 * #808080), square corners, no fade and no drop shadow.  A menu with an
 * item the program draws itself, or a bitmap item, is left alone.
 * Metrics at 96 dpi, traced from Windows 95 USER.EXE (2026-11-15,
 * mn_metrics): text items 17 px high, separators 9 (an etched line),
 * text 21 px in, an average character + a check cell after the text or
 * accelerators, the accelerators 2 + 6 px after the widest text.
 * Nothing under High Contrast. */
#ifndef MN_GETHMENU
#define MN_GETHMENU 0x01E1
#endif
#define W95_MENU_PROP "IS3X86_MenuOwnerProc"
#define W95_MW_PROP   "IS3X86_MenuWndProc"
#define MN_MAX_ITEMS  64
#define MN_MAX_MENUS  8
#define MN_HOOKS      16

typedef struct {
    UINT      type, state, id;
    HBITMAP   bmp;                /* the item's own hbmpItem */
    ULONG_PTR data;               /* the item's own dwItemData */
    HMENU     sub;
    char     *text;               /* its string; NULL: none */
} mn_item;

typedef struct {
    HMENU    menu;
    DWORD    tid;
    int      n;
    mn_item *items;
    HBRUSH   old_back;
    int      textw, accw;         /* widest text and accelerator, px */
} mn_menu;

static mn_menu g_mn[MN_MAX_MENUS];
/* Edit controls send their context menu's owner no WM_INITMENUPOPUP:
 * user32 sends the undocumented WM_UAHINITMENU instead (its lParam
 * points at { HMENU, HDC, DWORD }; measured on Windows 11 2026-11-15),
 * so an attached window's menu is converted there too, checked with
 * IsMenu, and restored when its WM_CONTEXTMENU returns. */
#define MN_WM_UAHINITMENU 0x0093
static struct { DWORD tid; HANDLE th; } g_mn_hooks[MN_HOOKS];
static volatile LONG g_mn_hook_lock;

static int mn_dpi(void)
{
    static int dpi;
    if (!dpi) {
        HDC dc = GetDC(NULL);
        dpi = dc ? GetDeviceCaps(dc, LOGPIXELSY) : 96;
        if (dc) ReleaseDC(NULL, dc);
        if (dpi <= 0) dpi = 96;
    }
    return dpi;
}
#define MN_S(px) MulDiv((px), mn_dpi(), 96)

static HFONT mn_font(int bold)                 /* MS Sans Serif 8, as Windows 95 */
{
    static HFONT f[2];
    bold = !!bold;
    if (!f[bold]) {
        LOGFONTA lf;
        memset(&lf, 0, sizeof lf);
        lf.lfHeight = -MulDiv(8, mn_dpi(), 72);
        lf.lfWeight = bold ? FW_BOLD : FW_NORMAL;
        lf.lfCharSet = DEFAULT_CHARSET;
        lstrcpyA(lf.lfFaceName, "MS Sans Serif");
        f[bold] = CreateFontIndirectA(&lf);
    }
    return f[bold];
}

/* Popup-menu metrics, traced from Windows 95 USER.EXE (re/FINDINGS.md
 * "Windows 95 USER.EXE"), from the menu font (seg 21 0x1575: height,
 * external leading, GetCharDimensions' average width):
 *   check  the check / bullet / arrow cell, (SM_CYBORDER + leading +
 *          height) & ~1, less 1: 13 (seg 21 0x0E5D);
 *   area   the check column, the text's x: ((check + SM_CXBORDER +
 *          SM_CXDLGFRAME + 7) & ~7) - SM_CXDLGFRAME: 21 (seg 7 0x4E9A);
 *   item   a text item's height, SM_CYEDGE + leading + height + 2: 17
 *          (seg 7 0x41A1, 0x41EC). */
typedef struct { int th, lead, avg, check, area, item; } mn_metric;

static const mn_metric *mn_metrics(void)
{
    static mn_metric m;
    if (!m.item) {
        HDC dc = GetDC(NULL);
        TEXTMETRICA tm;
        SIZE az;
        m.th = MN_S(13); m.lead = 0; m.avg = MN_S(6);
        if (dc) {
            HFONT of = (HFONT)SelectObject(dc, mn_font(0));
            if (GetTextMetricsA(dc, &tm)) { m.th = (int)tm.tmHeight; m.lead = (int)tm.tmExternalLeading; }
            if (GetTextExtentPoint32A(dc, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz", 52, &az))
                m.avg = (az.cx / 26 + 1) / 2;
            SelectObject(dc, of);
            ReleaseDC(NULL, dc);
        }
        m.check = ((1 + m.lead + m.th) & ~1) - 1;
        m.area = ((m.check + 1 + 3 + 7) & ~7) - 3;
        m.item = 2 + m.lead + m.th + 2;
    }
    return &m;
}

/* Index of m in g_mn, or -1.  Same thread only: menus are modal. */
static int mn_find(HMENU m)
{
    int k;
    if (!m) return -1;
    for (k = 0; k < MN_MAX_MENUS; k++)
        if (g_mn[k].menu == m) return k;
    return -1;
}

/* The converted item p points at (an item's dwItemData), or NULL. */
static mn_item *mn_item_of(ULONG_PTR p, int *menu_k)
{
    int k;
    for (k = 0; k < MN_MAX_MENUS; k++) {
        mn_menu *e = &g_mn[k];
        if (e->menu && e->items && p >= (ULONG_PTR)e->items &&
            p < (ULONG_PTR)(e->items + e->n) &&
            (p - (ULONG_PTR)e->items) % sizeof(mn_item) == 0) {
            if (menu_k) *menu_k = k;
            return (mn_item *)p;
        }
    }
    return NULL;
}

/* Width of s up to a tab (part 0) or after it (part 1), in font f. */
static int mn_extent(HDC dc, HFONT f, const char *s, int part)
{
    const char *tab = s ? strchr(s, '\t') : NULL;
    const char *p = part ? (tab ? tab + 1 : NULL) : s;
    int len = p ? (part || !tab ? lstrlenA(p) : (int)(tab - s)) : 0;
    RECT r;
    HFONT of;
    if (len <= 0) return 0;
    of = (HFONT)SelectObject(dc, f);
    SetRect(&r, 0, 0, 0, 0);
    DrawTextA(dc, p, len, &r, DT_CALCRECT | DT_SINGLELINE);
    SelectObject(dc, of);
    return r.right - r.left;
}

static void mn_free(mn_menu *e)
{
    int i;
    if (e->items) {
        for (i = 0; i < e->n; i++)
            if (e->items[i].text) HeapFree(GetProcessHeap(), 0, e->items[i].text);
        HeapFree(GetProcessHeap(), 0, e->items);
    }
    memset(e, 0, sizeof *e);
}

/* Makes m's items owner-drawn until mn_restore.  1 if m is converted. */
static int mn_convert(HMENU m)
{
    int n, i, k;
    mn_menu e;
    MENUINFO mi;
    HDC dc;

    if (!m || !w95_classic_ok() || !IsMenu(m)) return 0;
    if (mn_find(m) >= 0) return 1;
    n = GetMenuItemCount(m);
    if (n <= 0 || n > MN_MAX_ITEMS) return 0;
    for (k = 0; k < MN_MAX_MENUS; k++)                /* menus destroyed while converted */
        if (g_mn[k].menu && !IsMenu(g_mn[k].menu)) mn_free(&g_mn[k]);
    for (k = 0; k < MN_MAX_MENUS && g_mn[k].menu; k++) ;
    if (k == MN_MAX_MENUS) return 0;
    for (i = 0; i < n; i++) {                        /* the program's own drawing: leave it */
        MENUITEMINFOA ii;
        memset(&ii, 0, sizeof ii);
        ii.cbSize = sizeof ii;
        ii.fMask = MIIM_FTYPE;
        if (!GetMenuItemInfoA(m, (UINT)i, TRUE, &ii) || (ii.fType & (MFT_OWNERDRAW | MFT_BITMAP)))
            return 0;
    }
    memset(&e, 0, sizeof e);
    e.items = (mn_item *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (SIZE_T)n * sizeof(mn_item));
    if (!e.items) return 0;
    e.menu = m;
    e.n = n;
    e.tid = GetCurrentThreadId();
    dc = GetDC(NULL);
    for (i = 0; i < n; i++) {
        mn_item *it = &e.items[i];
        MENUITEMINFOA ii;
        memset(&ii, 0, sizeof ii);
        ii.cbSize = sizeof ii;
        ii.fMask = MIIM_FTYPE | MIIM_STATE | MIIM_ID | MIIM_BITMAP | MIIM_DATA | MIIM_SUBMENU |
                   MIIM_STRING;
        if (!GetMenuItemInfoA(m, (UINT)i, TRUE, &ii)) { if (dc) ReleaseDC(NULL, dc); mn_free(&e); return 0; }
        it->type = ii.fType;
        it->state = ii.fState;
        it->id = ii.wID;
        it->bmp = ii.hbmpItem;
        it->data = ii.dwItemData;
        it->sub = ii.hSubMenu;
        if (!(ii.fType & MFT_SEPARATOR) && ii.cch > 0 &&
            (it->text = (char *)HeapAlloc(GetProcessHeap(), 0, ii.cch + 1)) != NULL) {
            ii.fMask = MIIM_STRING;
            ii.dwTypeData = it->text;
            ii.cch++;
            if (!GetMenuItemInfoA(m, (UINT)i, TRUE, &ii)) it->text[0] = '\0';
            if (dc) {
                HFONT f = mn_font(it->state & MFS_DEFAULT);
                int tw = mn_extent(dc, f, it->text, 0), aw = mn_extent(dc, f, it->text, 1);
                if (tw > e.textw) e.textw = tw;
                if (aw > e.accw) e.accw = aw;
            }
        }
    }
    if (dc) ReleaseDC(NULL, dc);
    g_mn[k] = e;
    for (i = 0; i < n; i++) {
        MENUITEMINFOA ii;
        memset(&ii, 0, sizeof ii);
        ii.cbSize = sizeof ii;
        ii.fMask = MIIM_FTYPE | MIIM_DATA | MIIM_BITMAP;
        ii.fType = e.items[i].type | MFT_OWNERDRAW;
        ii.dwItemData = (ULONG_PTR)&g_mn[k].items[i];
        ii.hbmpItem = NULL;
        SetMenuItemInfoA(m, (UINT)i, TRUE, &ii);
    }
    memset(&mi, 0, sizeof mi);
    mi.cbSize = sizeof mi;
    mi.fMask = MIM_BACKGROUND;
    if (GetMenuInfo(m, &mi)) g_mn[k].old_back = mi.hbrBack;
    mi.hbrBack = w95_face_brush();
    SetMenuInfo(m, &mi);
    return 1;
}

static void mn_restore(HMENU m)
{
    int k = mn_find(m), i;
    mn_menu *e;
    MENUINFO mi;
    if (k < 0) return;
    e = &g_mn[k];
    if (IsMenu(m) && GetMenuItemCount(m) == e->n) {
        for (i = 0; i < e->n; i++) {
            mn_item *it = &e->items[i];
            MENUITEMINFOA ii;
            memset(&ii, 0, sizeof ii);
            ii.cbSize = sizeof ii;
            ii.fMask = MIIM_FTYPE | MIIM_DATA | MIIM_BITMAP | (it->text ? MIIM_STRING : 0);
            ii.fType = it->type;
            ii.dwItemData = it->data;
            ii.hbmpItem = it->bmp;
            ii.dwTypeData = it->text;
            SetMenuItemInfoA(m, (UINT)i, TRUE, &ii);
        }
        memset(&mi, 0, sizeof mi);
        mi.cbSize = sizeof mi;
        mi.fMask = MIM_BACKGROUND;
        mi.hbrBack = e->old_back;
        SetMenuInfo(m, &mi);
    }
    mn_free(e);
}

static void mn_restore_thread(void)               /* the menu loop is over */
{
    DWORD tid = GetCurrentThreadId();
    int k;
    for (k = 0; k < MN_MAX_MENUS; k++)
        if (g_mn[k].menu && g_mn[k].tid == tid) mn_restore(g_mn[k].menu);
}

static int mn_measure(MEASUREITEMSTRUCT *mi)
{
    mn_item *it;
    int k, w;
    if (!mi || mi->CtlType != ODT_MENU || !(it = mn_item_of(mi->itemData, &k))) return 0;
    if (it->type & MFT_SEPARATOR) {
        mi->itemHeight = (UINT)MN_S(9);
        mi->itemWidth = 0;
        return 1;
    }
    {
        /* USER.EXE seg 7 0x406A / 0x4716: the check area, the widest
         * text, 2; the accelerators one average character after that and
         * one more after them; then a character and a check cell (room
         * for the submenu arrow).  Until 2026-11-15: 18 + text + 12 +
         * accelerators + 18. */
        const mn_metric *mm = mn_metrics();
        w = mm->area + g_mn[k].textw + 2 + (g_mn[k].accw ? 2 * mm->avg + g_mn[k].accw : 0) +
            mm->avg + mm->check;
        w -= GetSystemMetrics(SM_CXMENUCHECK) - 1;   /* user32 adds a check's width */
        mi->itemWidth = (UINT)(w > 0 ? w : 0);
        mi->itemHeight = (UINT)mm->item;
    }
    return 1;
}

static void mn_text(HDC dc, const char *s, int len, RECT *r, UINT how, COLORREF c, int emboss)
{
    if (len <= 0) return;
    if (emboss) {
        OffsetRect(r, 1, 1);
        SetTextColor(dc, W95_WHITE);
        DrawTextA(dc, s, len, r, how);
        OffsetRect(r, -1, -1);
    }
    SetTextColor(dc, c);
    DrawTextA(dc, s, len, r, how);
}

/* Owner 2026-11-28 ("no inconsistencies"): Windows 11's user32 draws an
 * owner-drawn menu's separators itself and sends no WM_DRAWITEM for them
 * (host: none logged, the picker's menus), in today's COLOR_3DSHADOW
 * #A0A0A0 over white, not Windows 95's #808080.  A whole menu paints its
 * items top to bottom, so the item under a separator draws that
 * separator again first, Windows 95's way (the code above for the
 * separator itself, which runs where Windows does send it); an item
 * repainted alone (hover) leaves it as it is.  Position from
 * GetMenuItemRect (popup: no window needed), made the menu window's
 * client coordinates. */
static void w95_menu_sep_above(HDC dc, HMENU m, int pos, const RECT *item)
{
    RECT s;
    HWND mw = WindowFromDC(dc);
    int y;
    if (pos <= 0 || !mw || !GetMenuItemRect(NULL, m, (UINT)(pos - 1), &s)) return;
    MapWindowPoints(NULL, mw, (POINT *)&s, 2);
    if (s.bottom > item->top) s.bottom = item->top;
    if (s.bottom <= s.top) return;
    s.left = item->left;
    s.right = item->right;
    y = s.top + (s.bottom - s.top) / 2 - 1;
    fr_fill(dc, &s, W95_FACE);
    w95_hline(dc, s.left, s.right, y, W95_DARK);
    w95_hline(dc, s.left, s.right, y + 1, W95_WHITE);
}

static int mn_draw(DRAWITEMSTRUCT *d)
{
    mn_item *it;
    int k, sel, off, emboss, x;
    RECT r, g;
    COLORREF fg;
    HFONT of, mf;
    const mn_metric *mm;
    char glyph = 0;

    if (!d || d->CtlType != ODT_MENU || !(it = mn_item_of(d->itemData, &k)) ||
        (HMENU)d->hwndItem != g_mn[k].menu)
        return 0;
    r = d->rcItem;
    mm = mn_metrics();
    if (it->type & MFT_SEPARATOR) {
        /* USER.EXE seg 7 0x5A43: DrawEdge(BDR_SUNKENOUTER, BF_TOP |
         * BF_BOTTOM) on the item's whole width, SM_CYEDGE high, at
         * top + height / 2 - SM_CYBORDER (the port left a pixel at each end
         * until 2026-11-15) */
        int y = r.top + (r.bottom - r.top) / 2 - 1;
        fr_fill(d->hDC, &r, W95_FACE);
        w95_hline(d->hDC, r.left, r.right, y, W95_DARK);
        w95_hline(d->hDC, r.left, r.right, y + 1, W95_WHITE);
        return 1;
    }
    {
        int pos = (int)(it - g_mn[k].items);
        if (pos > 0 && (g_mn[k].items[pos - 1].type & MFT_SEPARATOR))
            w95_menu_sep_above(d->hDC, g_mn[k].menu, pos, &d->rcItem);
    }
    sel = (d->itemState & ODS_SELECTED) != 0;
    off = (d->itemState & (ODS_GRAYED | ODS_DISABLED)) != 0;
    emboss = off && !sel;
    fg = off ? W95_DARK : sel ? W95_WHITE : W95_BLACK;
    fr_fill(d->hDC, &r, sel ? W95_NAVY : W95_FACE);
    SetBkMode(d->hDC, TRANSPARENT);

    /* The check / bullet (seg 7 0x4EAC) and submenu arrow (0x579C): a
     * check-sized Marlett cell -- 'a', 'h', '8' (DrawFrameControl
     * DFC_MENU, seg 6 0x05EA: the character one pixel left in its cell) --
     * centered in the check area, or at the item's right end, the arrow
     * centered on the height less 2.  Windows 95's window menu had no item
     * glyphs (its MENU 1 is text; HBMMENU_POPUP_* came after it, seg 7
     * 0x5452 knows only the menu-bar ones), so the port's Restore /
     * Minimize / Maximize / Close glyphs are gone (2026-11-15). */
    if (d->itemState & ODS_CHECKED) glyph = (it->type & MFT_RADIOCHECK) ? 'h' : 'a';
    mf = w95_marlett(mm->check);
    of = (HFONT)SelectObject(d->hDC, mf ? mf : mn_font(0));
    if (glyph && mf) {
        g.left = r.left + (mm->area - mm->check) / 2 - 1;
        g.top = r.top + (r.bottom - r.top - mm->check) / 2;
        g.right = g.left + mm->check + 1;
        g.bottom = g.top + mm->check;
        mn_text(d->hDC, &glyph, 1, &g, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_NOCLIP, fg, emboss);
    }
    if (it->sub && mf) {
        char a = '8';
        int ay = (r.bottom - r.top - mm->check - 2) / 2;
        g.left = r.right - mm->check - 1;
        g.top = r.top + (ay > 0 ? ay : 0);
        g.right = g.left + mm->check + 1;
        g.bottom = g.top + mm->check;
        mn_text(d->hDC, &a, 1, &g, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_NOCLIP, fg, emboss);
    }
    SelectObject(d->hDC, mn_font(d->itemState & ODS_DEFAULT));
    if (it->text) {
        /* the text (seg 7 0x5658): x = the check area, y = leading +
         * (height - SM_CYBORDER - font height) / 2 -- a pixel higher than
         * DT_VCENTER; the accelerators (0x5763) the widest text + 2 + an
         * average character further.  Until 2026-11-15: text at 18,
         * centered, accelerators 12 px after the widest text. */
        const char *tab = strchr(it->text, '\t');
        int tl = tab ? (int)(tab - it->text) : lstrlenA(it->text);
        int dy = r.bottom - r.top - 1 - mm->th;
        UINT how = DT_LEFT | DT_TOP | DT_SINGLELINE | DT_EXPANDTABS | DT_NOCLIP;
        x = r.left + mm->area;
        g = r;
        g.left = x;
        g.top = r.top + mm->lead + (dy > 0 ? dy / 2 : 0);
        mn_text(d->hDC, it->text, tl, &g, how, fg, emboss);
        if (tab) {
            g.left = x + g_mn[k].textw + 2 + mm->avg;
            mn_text(d->hDC, tab + 1, lstrlenA(tab + 1), &g, how, fg, emboss);
        }
    }
    SelectObject(d->hDC, of);
    return 1;
}

/* A typed key: the item whose mnemonic it is (owner-drawn items get no
 * mnemonic handling from user32). */
static LRESULT mn_char(WPARAM w, LPARAM l)
{
    int k = mn_find((HMENU)l), i;
    char want[2];
    if (k < 0) return 0;
    want[0] = (char)LOWORD(w);
    want[1] = '\0';
    CharUpperA(want);
    for (i = 0; i < g_mn[k].n; i++) {
        const char *s = g_mn[k].items[i].text;
        for (; s && *s; s++) {
            if (*s != '&') continue;
            if (s[1] == '&') { s++; continue; }
            if (s[1]) {
                char c[2];
                c[0] = s[1];
                c[1] = '\0';
                CharUpperA(c);
                if (c[0] == want[0]) return MAKELRESULT(i, MNC_EXECUTE);
            }
            break;
        }
    }
    return 0;
}

static int mn_owner_msg(HWND h, UINT m, WPARAM w, LPARAM l, LRESULT *res)
{
    (void)h;
    switch (m) {
    case WM_MEASUREITEM:
        if (w == 0 && mn_measure((MEASUREITEMSTRUCT *)l)) { *res = TRUE; return 1; }
        break;
    case WM_DRAWITEM:
        if (w == 0 && mn_draw((DRAWITEMSTRUCT *)l)) { *res = TRUE; return 1; }
        break;
    case WM_MENUCHAR: {
        LRESULT c = mn_char(w, l);
        if (c) { *res = c; return 1; }
        break;
    }
    }
    return 0;
}

/* No slide either (owner's RC26 Sandbox, 2026-11-20: a right-click on the
 * title bar showed the menu, then "a scroll in animation follows and
 * plays over"; also for any other context menu).  With "fade or slide
 * menus into view" on and fade off (SPI_GETMENUFADE, the Sandbox's
 * setting), user32 slides a mouse-opened menu in from a picture taken
 * after our Windows 95 drawing, so the menu appeared whole and then slid
 * in again; that slide is not the layered fade mw_proc stops, and the
 * window menu and the edit controls' menus are opened inside user32 /
 * win32k, where no TPM_NOANIMATION can be passed.  So the session's menu
 * animation (SPI_SETMENUANIMATION, not saved, no broadcast) is turned off
 * while a menu of these windows is open -- WM_ENTERMENULOOP comes before
 * user32 decides to animate -- and put back at WM_EXITMENULOOP, only if
 * it was on.  Fade, slide and the drop-down alike: none of them is
 * Windows 95's.  Not seen on the host, whose menus fade (not changed
 * here to test it). */
static volatile LONG g_mn_anim_off;                       /* 1: we turned it off */

static void mn_anim_pause(void)
{
    BOOL on = FALSE;
    if (g_mn_anim_off) return;
    if (SystemParametersInfoA(SPI_GETMENUANIMATION, 0, &on, 0) && on &&
        SystemParametersInfoA(SPI_SETMENUANIMATION, 0, (PVOID)(ULONG_PTR)FALSE, 0))
        InterlockedExchange(&g_mn_anim_off, 1);
}

static void mn_anim_resume(void)
{
    if (InterlockedExchange(&g_mn_anim_off, 0))
        SystemParametersInfoA(SPI_SETMENUANIMATION, 0, (PVOID)(ULONG_PTR)TRUE, 0);
}

/* XP (owner 2026-11-29, XP x64 V2: Choose Directory's Path box opened
 * XP's flat menu).  XP's edit control opens its context menu with no
 * WM_UAHINITMENU and no WM_INITMENUPOPUP to an unthemed program, so the
 * menu window (#32768, subclassed by mn_cbt) converts the menu itself at
 * its first MN_SIZEWINDOW (0x01E2: before it is measured and shown) while
 * an attached control's WM_CONTEXTMENU is running on this thread.  Vista
 * and later have converted it by then (WM_UAHINITMENU); mn_convert does
 * each menu once.  The same road as the tool's (picker.c ed_cbt). */
#define MW_MN_SIZEWINDOW 0x01E2
static volatile DWORD g_mn_ctx_tid;              /* thread in a control's WM_CONTEXTMENU */
/* (owner, XP SP0 2026-11-29: in the setup tool, the menu a file dropped
 * with the right mouse button opens -- "Open With", "Cancel" -- was XP's
 * own: the shell's drag-and-drop code opens it for a window the tool does
 * not relay.)  In the tool (w95_menus_all_ours, from the look DLL in an
 * IS3LookOnly host) a thread of ours watches WM_INITMENUPOPUP (mn_cwp):
 * the owner of a popup menu that is neither framed nor attached, nor the
 * tool's own shell view (which relays its menus already), is attached
 * (w95_menu_attach) before it handles the message, so the menu is
 * converted and its owner-drawn items measured and drawn the Windows 95
 * way (mn_owner_msg).  (CHK31 converted it at the menu window's
 * MN_SIZEWINDOW instead: its items went to the shell's window to draw,
 * which drew nothing -- owner, CHK32: an empty menu.) */
static int g_mn_convert_any;
void w95_menus_all_ours(void) { g_mn_convert_any = 1; }

static LRESULT CALLBACK mn_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    WNDPROC prev = (WNDPROC)(ULONG_PTR)w95_prop_get(h, W95_MENU_PROP);
    LRESULT r;
    if (!prev) return DefWindowProcA(h, m, w, l);
    if (m == WM_NCDESTROY) {
        r = CallWindowProcA(prev, h, m, w, l);
        w95_prop_del(h, W95_MENU_PROP);
        return r;
    }
    if (mn_owner_msg(h, m, w, l, &r)) return r;
    if (m == WM_ENTERMENULOOP) mn_anim_pause();
    if (m == WM_UNINITMENUPOPUP) mn_restore((HMENU)w);
    if (m == MN_WM_UAHINITMENU && l && !IsBadReadPtr((const void *)l, sizeof(HMENU))) {
        HMENU hm = *(const HMENU *)(const void *)l;
        if (IsMenu(hm)) mn_convert(hm);
    }
    if (m == WM_CONTEXTMENU) {
        DWORD was = g_mn_ctx_tid;
        g_mn_ctx_tid = GetCurrentThreadId();
        r = CallWindowProcA(prev, h, m, w, l);
        g_mn_ctx_tid = was;
        mn_restore_thread();                          /* its menu is over */
        mn_anim_resume();
        return r;
    }
    r = CallWindowProcA(prev, h, m, w, l);
    if (m == WM_INITMENUPOPUP) mn_convert((HMENU)w);
    else if (m == WM_EXITMENULOOP) { mn_restore_thread(); mn_anim_resume(); }
    return r;
}

void w95_menu_attach(HWND h)
{
    WNDPROC prev;
    if (!h || !w95_classic_ok() || w95_prop_get(h, W95_MENU_PROP) || w95_prop_get(h, W95_FRAME_PROP))
        return;
    prev = (WNDPROC)GetWindowLongPtrA(h, GWLP_WNDPROC);
    if (prev && w95_prop_set(h, W95_MENU_PROP, (void *)(ULONG_PTR)prev)) {
        SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)mn_proc);
        mn_hook_thread();
    }
}

/* -- the menu window (#32768) -- */
static int mw_ours(HWND h)
{
    return mn_find((HMENU)SendMessageA(h, MN_GETHMENU, 0, 0)) >= 0;
}

static void mw_border(HWND h, HDC dc)
{
    RECT wr, cr, e;
    POINT o = { 0, 0 };
    GetWindowRect(h, &wr);
    GetClientRect(h, &cr);
    ClientToScreen(h, &o);
    OffsetRect(&cr, o.x - wr.left, o.y - wr.top);
    SetRect(&e, 0, 0, wr.right - wr.left, wr.bottom - wr.top);
    SaveDC(dc);
    ExcludeClipRect(dc, cr.left, cr.top, cr.right, cr.bottom);
    fr_fill(dc, &e, W95_FACE);
    w95_frame1(dc, &e, W95_FACE, W95_BLACK);
    w95_frame1(dc, &e, W95_WHITE, W95_DARK);
    RestoreDC(dc, -1);
}

/* Menus open at once (owner 2026-11-15: "remove fade in when opening
 * context menus").  PORT DEVIATION, cosmetic.  Windows 95 animated no
 * menu: its USER.EXE knows only MinAnimate, MenuShowDelay and
 * MenuDropAlignment.  Today, with "fade or slide menus into view" on,
 * user32 fades a menu opened by the mouse: the menu window turns
 * WS_EX_LAYERED (set by the kernel, no WM_STYLECHANGING), is sent
 * WM_PRINT for the picture, and is faded in by UpdateLayeredWindow over
 * ~160 ms (Windows 11 probe, 2026-11-15; no SysFader window and no DWM
 * transition, so DWMWA_TRANSITIONS_FORCEDISABLED does not stop it).  At
 * that WM_PRINT the layered style is taken off again and the menu shows
 * whole at once (probe: one color change instead of six). */

/* Menus close at once when an item is clicked (owner 2026-11-16: "remove
 * the fade out upon clicking a context menu item, to be faithful to
 * Win95").  PORT DEVIATION, cosmetic.  With "fade out menu items after
 * clicking" on (SPI_GETSELECTIONFADE), user32 copies a clicked item and
 * fades the copy out over ~300 ms after the menu has gone.  Windows 11
 * probe (2026-11-16, scratch, 18-20 steps): no window does it (no
 * SysFader, nothing over the item), the copy is the menu window's own
 * picture (hidden first: a black copy still fades), and neither
 * DWMWA_TRANSITIONS_FORCEDISABLED, cloaking, TPM_NOANIMATION nor a layered
 * alpha of 0 stops it; MN_DBLCLK and a posted or sent WM_KEYDOWN fade
 * too.  Only an item chosen from the KEYBOARD does not fade.  So a click
 * on a command item (MN_BUTTONUP, wParam = its position) becomes: the
 * button-up passed on for no item (MFMWFP_NOITEM: ends the button-down
 * state, the menu stays open), the item selected (MN_SELECTITEM), and a
 * real Enter (SendInput) -- user32 then chooses it the keyboard way and
 * delivers it as it always does (TPM_RETURNCMD, WM_COMMAND,
 * WM_SYSCOMMAND).  Only while this thread is the foreground (the Enter
 * goes to it); if the Enter cannot be sent, MN_DBLCLK chooses the item
 * (with the fade).  Submenu, separator and disabled items keep the
 * click.  On Windows 2000 .. 10 the fade is the SysFader window, which
 * mn_cbt refuses to create (not tested here: Windows 11 has none). */
#define MW_MN_SELECTITEM 0x01E5
#define MW_MN_BUTTONUP   0x01EF
#define MW_MN_DBLCLK     0x01F1

static int mw_click_by_key(HWND h, WNDPROC prev, WPARAM w, LPARAM l)
{
    HMENU hm;
    MENUITEMINFOA ii;
    INPUT k[2];
    BOOL fade = FALSE;
    HWND fg;
    UINT sent;
    int n;
    if (!SystemParametersInfoA(SPI_GETSELECTIONFADE, 0, &fade, 0) || !fade) return 0;
    hm = (HMENU)CallWindowProcA(prev, h, MN_GETHMENU, 0, 0);
    if (!hm || !IsMenu(hm) || (n = GetMenuItemCount(hm)) <= 0 || (int)w < 0 || (int)w >= n) return 0;
    memset(&ii, 0, sizeof ii);
    ii.cbSize = sizeof ii;
    ii.fMask = MIIM_FTYPE | MIIM_STATE | MIIM_SUBMENU;
    if (!GetMenuItemInfoA(hm, (UINT)w, TRUE, &ii) || (ii.fType & MFT_SEPARATOR) ||
        (ii.fState & (MFS_DISABLED | MFS_GRAYED)) || ii.hSubMenu)
        return 0;
    fg = GetForegroundWindow();
    if (!fg || GetWindowThreadProcessId(fg, NULL) != GetCurrentThreadId()) return 0;
    CallWindowProcA(prev, h, MW_MN_BUTTONUP, (WPARAM)-1, l);
    CallWindowProcA(prev, h, MW_MN_SELECTITEM, w, 0);
    memset(k, 0, sizeof k);
    k[0].type = k[1].type = INPUT_KEYBOARD;
    k[0].ki.wVk = k[1].ki.wVk = VK_RETURN;
    k[1].ki.dwFlags = KEYEVENTF_KEYUP;
    sent = SendInput(2, k, sizeof k[0]);
    if (sent == 1) SendInput(1, &k[1], sizeof k[1]);   /* never leave Enter down */
    else if (sent == 0) CallWindowProcA(prev, h, MW_MN_DBLCLK, w, 0);
    return 1;
}

static LRESULT CALLBACK mw_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    WNDPROC prev = (WNDPROC)(ULONG_PTR)w95_prop_get(h, W95_MW_PROP);
    LRESULT r;
    if (!prev) return DefWindowProcA(h, m, w, l);
    if (m == MW_MN_BUTTONUP && mw_click_by_key(h, prev, w, l)) return 0;
    if (m == MW_MN_SIZEWINDOW && g_mn_ctx_tid == GetCurrentThreadId()) {
        HMENU hm = (HMENU)CallWindowProcA(prev, h, MN_GETHMENU, 0, 0);
        if (hm && IsMenu(hm) && mn_find(hm) < 0) mn_convert(hm);   /* XP: an edit's menu */
    }
    if (m == WM_PRINT) {
        LONG ex = GetWindowLongA(h, GWL_EXSTYLE);
        if (ex & WS_EX_LAYERED) {                         /* user32's fade is starting */
            SetWindowLongA(h, GWL_EXSTYLE, ex & ~WS_EX_LAYERED);
            RedrawWindow(h, NULL, NULL, RDW_INVALIDATE | RDW_FRAME | RDW_ERASE | RDW_ALLCHILDREN);
        }
    }
    switch (m) {
    case WM_NCDESTROY:
        r = CallWindowProcA(prev, h, m, w, l);
        w95_prop_del(h, W95_MW_PROP);
        return r;
    case WM_CREATE:
        r = CallWindowProcA(prev, h, m, w, l);
        w95_dwm_set(h, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, 1 /* DWMWCP_DONOTROUND */);
        w95_no_fade(h);
        return r;
    case WM_NCPAINT:
        if (mw_ours(h)) {
            HDC dc = GetWindowDC(h);
            if (dc) { mw_border(h, dc); ReleaseDC(h, dc); }
            return 0;
        }
        break;
    case WM_PRINT:
        r = CallWindowProcA(prev, h, m, w, l);
        if ((l & PRF_NONCLIENT) && w && mw_ours(h)) mw_border(h, (HDC)w);
        return r;
    }
    return CallWindowProcA(prev, h, m, w, l);
}

static int is_menu_class(LPCSTR cls)
{
    if (!cls) return 0;
    if (IS_INTRESOURCE(cls)) return LOWORD((ULONG_PTR)cls) == 0x8000;
    return !lstrcmpiA(cls, "#32768");
}

static void mb_catch_system(HWND h, const CBT_CREATEWNDA *c);
static int is_dialog_class(LPCSTR cls);

/* Windows' own file dialogs' messages from Vista on (owner 2026-11-30,
 * Vista x64: Choose Directory's "Windows can't read drive a:" in Windows'
 * own look; XP's is a plain box, taken by mb_catch_system).  comdlg32
 * asks the shell's ShellMessageBoxW (shlwapi ordinal 388; host: the
 * string 388 / 408 cases, 0x1001B82C), which shows a task dialog and only
 * when that cannot be made the plain MessageBoxW with the same text and
 * buttons (shlwapi 0x1001E085 .. 0x1001E0D8).  So comdlg32's import of it
 * (found by its value, whatever its name or ordinal) goes to sm_box: for
 * that call, on a thread whose boxes are ours, the task dialog's window is
 * refused, and the plain box that follows is taken as every other.  If
 * none follows, the message is shown again, Windows' own way. */
typedef int (WINAPIV *sm_fn)(HINSTANCE, HWND, const void *, const void *, UINT, DWORD_PTR, DWORD_PTR,
                             DWORD_PTR, DWORD_PTR);
static sm_fn g_sm_real;
static volatile LONG g_sm_tid;                 /* the thread in sm_box, its task dialog refused */
static int g_sm_refused, g_sm_plain;
static UINT g_sm_style;

/* The message's own arguments are passed on as the four slots after the
 * style, more than any of comdlg32's messages take: the caller cleans up
 * (WINAPIV), so a shorter call only hands on what lies there. */
static int WINAPIV sm_box(HINSTANCE inst, HWND owner, const void *text, const void *title, UINT style,
                          DWORD_PTR a0, DWORD_PTR a1, DWORD_PTR a2, DWORD_PTR a3)
{
    int r;
    if (!w95_classic_ok() ||
        InterlockedCompareExchange(&g_sm_tid, (LONG)GetCurrentThreadId(), 0) != 0)
        return g_sm_real(inst, owner, text, title, style, a0, a1, a2, a3);
    g_sm_refused = g_sm_plain = 0;
    g_sm_style = style;
    r = g_sm_real(inst, owner, text, title, style, a0, a1, a2, a3);
    InterlockedExchange(&g_sm_tid, 0);
    W95_LOG("SM message: task dialog refused %d, plain box %d, answer %d", g_sm_refused, g_sm_plain, r);
    if (g_sm_refused && !g_sm_plain)
        r = g_sm_real(inst, owner, text, title, style, a0, a1, a2, a3);
    return r;
}

/* 1: this window is the task dialog of sm_box's call -- not made. */
static int sm_refuse(HWND h, const CBT_CREATEWNDA *c)
{
    if ((DWORD)g_sm_tid != GetCurrentThreadId() || !c || !c->lpcs || !is_dialog_class(c->lpcs->lpszClass) ||
        (c->lpcs->style & WS_CHILD))
        return 0;
    if ((HMODULE)c->lpcs->hInstance == GetModuleHandleA("user32.dll")) {
        g_sm_plain = 1;                                  /* the plain box: its icon known */
        w95_prop_set(h, W95_MB_ICON_PROP, (HANDLE)(ULONG_PTR)((g_sm_style & MB_ICONMASK) + 1));
        return 0;
    }
    if (g_sm_plain) return 0;
    g_sm_refused = 1;
    return 1;
}

/* Module m's imports of ShellMessageBoxW -> sm_box.  Returns how many. */
static int sm_patch_module(HMODULE m)
{
    const BYTE *b = (const BYTE *)m;
    const IMAGE_NT_HEADERS32 *nt;
    const IMAGE_IMPORT_DESCRIPTOR *d;
    HMODULE shl = GetModuleHandleA("shlwapi.dll"), sh = GetModuleHandleA("shell32.dll");
    ULONG_PTR want[4];
    int n = 0, k, hits = 0;
    if (!b || ((const IMAGE_DOS_HEADER *)b)->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    nt = (const IMAGE_NT_HEADERS32 *)(b + ((const IMAGE_DOS_HEADER *)b)->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
        !nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress)
        return 0;
    if (shl) {
        want[n++] = (ULONG_PTR)GetProcAddress(shl, (LPCSTR)388);
        want[n++] = (ULONG_PTR)GetProcAddress(shl, "ShellMessageBoxW");
    }
    if (sh) want[n++] = (ULONG_PTR)GetProcAddress(sh, "ShellMessageBoxW");
    d = (const IMAGE_IMPORT_DESCRIPTOR *)(b +
        nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for (; d->Name && d->FirstThunk; d++) {
        IMAGE_THUNK_DATA32 *t = (IMAGE_THUNK_DATA32 *)(b + d->FirstThunk);
        for (; t->u1.Function; t++) {
            for (k = 0; k < n; k++)
                if (want[k] && t->u1.Function == want[k]) break;
            if (k < n) {
                DWORD old;
                if (VirtualProtect(&t->u1.Function, sizeof t->u1.Function, PAGE_READWRITE, &old)) {
                    if (!g_sm_real) g_sm_real = (sm_fn)(ULONG_PTR)want[k];
                    t->u1.Function = (DWORD)(ULONG_PTR)sm_box;
                    VirtualProtect(&t->u1.Function, sizeof t->u1.Function, old, &old);
                    hits++;
                }
            }
        }
    }
    return hits;
}

/* comdlg32 as it is loaded now (again when loaded anew); Vista and later. */
static void sm_patch(void)
{
    static HMODULE done;
    HMODULE m = GetModuleHandleA("comdlg32.dll");
    if (!m || m == done || !GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetTickCount64")) return;
    done = m;
    {
        int n = sm_patch_module(m);
        W95_LOG("SM comdlg32 %p: %d import(s) patched", (void *)m, n);
        (void)n;
    }
}

/* (owner, host, Full Tilt 2026-12-03: a right-click in Map Network Drive's
 * Folder box opened its menu with no fade.)  Map Network Drive runs on a
 * thread of its own that carries this hook too, and its menus were made
 * setup's (mw_proc: no fade).  A menu (or its click fade) for one of
 * Windows' own windows -- the thread's active window -- is left as Windows
 * makes it, as the rest of Windows' own dialogs are.  The setup tool keeps
 * converting every menu on its thread (w95_menus_all_ours). */
static int mn_for_windows_own(void)
{
    HWND a = GetActiveWindow();
    return !g_mn_convert_any && a && w95_window_is_windows_own(a);
}

static LRESULT CALLBACK mn_cbt(int code, WPARAM w, LPARAM l)
{
    if (code == HCBT_CREATEWND && w95_classic_ok()) {
        const CBT_CREATEWNDA *c = (const CBT_CREATEWNDA *)l;
        HWND h = (HWND)w;
        char fc[16];
        int theirs = -1;                                 /* mn_for_windows_own, asked once */
        /* Windows 2000 .. 10 fade a clicked item (and, before Vista, an
         * opening menu) in a SysFader window: refused, so nothing fades
         * (mw_click_by_key).  Untested: Windows 11 creates none. */
        if (GetClassNameA(h, fc, sizeof fc) && !lstrcmpA(fc, "SysFader") && !(theirs = mn_for_windows_own()))
            return 1;
        if (sm_refuse(h, c)) return 1;                      /* sm_box: the plain box instead */
        mb_catch_system(h, c);                           /* Windows' own message boxes */
        if (g_mn_convert_any && c && foreign_dialog(c->lpcs, h)) {
            SetPropA(h, W95_FOREIGN_PROP, (HANDLE)1);
            W95_LOG("RT foreign dialog %p on our thread", (void *)h);
            if (g_stap_set) {                            /* no compositor: its frame themed */
                rt_hook_thread();                        /* rt_cwpret ends it */
                rt_live_begin(h, "ours to make");
            }
        } else if (g_stap_set && c && rt_owned_by_foreign(c->lpcs, h)) {
            rt_hook_thread();
            rt_live_begin(h, "owned by Windows' own");
        }
        if (c && c->lpcs && is_menu_class(c->lpcs->lpszClass) && !w95_prop_get(h, W95_MW_PROP) &&
            !(theirs < 0 ? mn_for_windows_own() : theirs)) {
            WNDPROC prev = (WNDPROC)GetWindowLongPtrA(h, GWLP_WNDPROC);
            ULONG_PTR cs = GetClassLongPtrA(h, GCL_STYLE);
            if (cs & CS_DROPSHADOW)                      /* Windows 95 menus had none */
                SetClassLongPtrA(h, GCL_STYLE, (LONG_PTR)(cs & ~(ULONG_PTR)CS_DROPSHADOW));
            if (prev && w95_prop_set(h, W95_MW_PROP, (void *)(ULONG_PTR)prev))
                SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)mw_proc);
        }
    }
    return CallNextHookEx(NULL, code, w, l);
}

/* The shell's copy dialogs in the tool (owner, XP SP0 2026-11-30: "make copy
 * dialogs tied to the open dialog/tool instead of operating like a separate
 * app"): Send To gives them no owner, so each has a taskbar button and
 * Browse... stays live behind it.  Confirm File Replace, Insert disk (on
 * the tool's thread): the tool's front window owns it from its first show,
 * disabled while it is up.  Copying... (the shell's own thread, the tool's
 * busy copying meanwhile: an owner there could hold its activation until the
 * end): a hidden window of that thread, so no taskbar button.  No
 * compositor only (XP): elsewhere the shell shows other windows. */
#define W95_TIED_PROP "IS3X86_Tied"
static BOOL CALLBACK tie_find(HWND h, LPARAM l)
{
    if (!IsWindowVisible(h) || !IsWindowEnabled(h) || !w95_prop_get(h, W95_FRAME_PROP) ||
        w95_prop_get(h, W95_MB_PROP))
        return TRUE;
    *(HWND *)l = h;
    return FALSE;
}

static void tie_show(HWND h)
{
    HWND o = NULL;
    if (!g_stap_set || GetWindow(h, GW_OWNER)) return;
    EnumThreadWindows(GetCurrentThreadId(), tie_find, (LPARAM)&o);
    if (!o || o == h || !SetPropA(h, W95_TIED_PROP, (HANDLE)o)) return;
    SetWindowLongPtrA(h, GWLP_HWNDPARENT, (LONG_PTR)o);
    EnableWindow(o, FALSE);
    W95_LOG("TIE %p to %p", (void *)h, (void *)o);
}

static void tie_end(HWND h)                        /* before it goes: the front returns there */
{
    HWND o = (HWND)RemovePropA(h, W95_TIED_PROP);
    if (o && IsWindow(o)) EnableWindow(o, TRUE);
}

static void tie_copying(HWND h)
{
    HWND o;
    if (!g_mn_convert_any || !g_stap_set || GetWindow(h, GW_OWNER) || mn_thread_hooked(GetCurrentThreadId()) ||
        !w95_module_is_windows((HINSTANCE)GetWindowLongPtrA(h, GWLP_HINSTANCE)) ||
        !FindWindowExA(h, NULL, "SysAnimate32", NULL))
        return;
    o = CreateWindowExA(WS_EX_TOOLWINDOW, "STATIC", "", WS_POPUP, 0, 0, 0, 0, NULL, NULL, NULL, NULL);
    if (o) SetWindowLongPtrA(h, GWLP_HWNDPARENT, (LONG_PTR)o);   /* goes with its thread */
    W95_LOG("TIE copying %p to hidden %p", (void *)h, (void *)o);
}

/* With frames unthemed (w95_untheme_frames, no compositor), Windows' own
 * windows on the thread get theirs back as they show (w95_retheme_foreign). */
static LRESULT CALLBACK rt_cwp(int code, WPARAM w, LPARAM l)
{
    const CWPSTRUCT *p = (const CWPSTRUCT *)l;
    if (code == HC_ACTION && p && p->message == WM_SHOWWINDOW && p->wParam && !p->lParam) {
        w95_retheme_foreign(p->hwnd);
        if (!(GetWindowLongA(p->hwnd, GWL_STYLE) & WS_CHILD)) tie_copying(p->hwnd);
    }
    return CallNextHookEx(NULL, code, w, l);
}

/* (owner's XP SP0 DIAG log, kit CHK20: the tool's Properties was taken
 * at its WM_SHOWWINDOW and still drew the flat bar.)  XP's uxtheme decides
 * whether a window's frame is themed as the window is made: Map Network
 * Drive passes because setup makes it from inside Choose Directory, itself
 * re-themed, so the switch is on then; the shell makes Properties on a
 * thread of its own with the switch off.  So on such a thread the switch
 * is turned on from the CBT hook's HCBT_CREATEWND (before WM_NCCREATE) for
 * a captioned top-level window of a Windows module, and back once its
 * WM_CREATE has returned (or the window is gone, if creation failed). */
/* (owner, XP SP0 2026-11-29, kit CHK23: (1) the tool's own Browse... showed
 * a Luna bar for a moment before its Windows 95 frame: CHK21's switch at
 * creation also took windows of Windows' modules the tool frames, on its own
 * thread; (2) Properties' pages did not match each other: the General page,
 * made while the sheet starts, after its creation and before it shows, had
 * the switch off (no white page, classic edits), pages opened later had it
 * on.)  So rt_cbt acts only on a thread where no window of ours is framed
 * (mn_thread_hooked), and there it starts the window's whole-life switch at
 * creation (rt_live_begin); rt_cwpret ends it at WM_NCDESTROY for a window
 * that was never re-themed (rt_proc ends the others). */
/* (The thick fields of the tool's Properties > Summary were its subsystem
 * 3.10, not a missing Common Controls 6: picker/makefile, kit CHK32.  The
 * page activation CHK26 .. CHK34 had here never ran on XP -- every page
 * there has its own context -- and is gone, kit CHK35.) */
static LRESULT CALLBACK rt_cbt(int code, WPARAM w, LPARAM l)
{
    if (code == HCBT_CREATEWND && l && g_stap_set && g_stap_get) {
        const CBT_CREATEWNDA *c = (const CBT_CREATEWNDA *)l;
        const CREATESTRUCTA *cs = c->lpcs;
        if (cs && !(cs->style & WS_CHILD) && (cs->style & WS_CAPTION) == WS_CAPTION &&
            w95_module_is_windows(cs->hInstance) && !mn_thread_hooked(GetCurrentThreadId()))
            rt_live_begin((HWND)w, "made");
    }
    return CallNextHookEx(NULL, code, w, l);
}

static LRESULT CALLBACK rt_cwpret(int code, WPARAM w, LPARAM l)
{
    const CWPRETSTRUCT *p = (const CWPRETSTRUCT *)l;
    if (code == HC_ACTION && p && p->message == WM_NCDESTROY) rt_live_end(p->hwnd);
    return CallNextHookEx(NULL, code, w, l);
}

/* rt_cwp alone on the calling thread, once (rt_show_event: a thread of
 * Windows' own, such as the one the shell opens Properties on), with
 * rt_cbt / rt_cwpret for the windows it makes after. */
#define RT_HOOKS 16
static struct { DWORD tid; HANDLE th; } g_rt_hooks[RT_HOOKS];
static volatile LONG g_rt_hook_lock;
static void rt_hook_thread(void)
{
    DWORD tid = GetCurrentThreadId();
    int k, free_slot = -1;
    if (!g_stap_set) return;
    while (InterlockedExchange(&g_rt_hook_lock, 1)) Sleep(0);
    for (k = 0; k < RT_HOOKS; k++) {
        if (g_rt_hooks[k].tid && WaitForSingleObject(g_rt_hooks[k].th, 0) != WAIT_TIMEOUT) {
            CloseHandle(g_rt_hooks[k].th);               /* that thread has ended */
            g_rt_hooks[k].tid = 0;
            g_rt_hooks[k].th = NULL;
        }
        if (g_rt_hooks[k].tid == tid) { free_slot = -2; break; }
        if (!g_rt_hooks[k].tid && free_slot == -1) free_slot = k;
    }
    if (free_slot >= 0) {
        HANDLE th = OpenThread(SYNCHRONIZE, FALSE, tid);
        if (th && SetWindowsHookExA(WH_CALLWNDPROC, rt_cwp, NULL, tid)) {
            g_rt_hooks[free_slot].tid = tid;
            g_rt_hooks[free_slot].th = th;
            SetWindowsHookExA(WH_CBT, rt_cbt, NULL, tid);
            SetWindowsHookExA(WH_CALLWNDPROCRET, rt_cwpret, NULL, tid);
            W95_LOG("RT cwp / cbt hooks on thread %lu", tid);
        } else if (th) {
            CloseHandle(th);
        }
    }
    InterlockedExchange(&g_rt_hook_lock, 0);
}

/* 1 when tid hooked its menus (a thread where windows of ours are framed). */
static int mn_thread_hooked(DWORD tid)
{
    int k, hit = 0;
    while (InterlockedExchange(&g_mn_hook_lock, 1)) Sleep(0);
    for (k = 0; k < MN_HOOKS; k++)
        if (g_mn_hooks[k].tid == tid) { hit = 1; break; }
    InterlockedExchange(&g_mn_hook_lock, 0);
    return hit;
}

/* A thread CBT hook, once per thread, for the menu windows it creates. */
static LRESULT CALLBACK mn_cwp(int code, WPARAM w, LPARAM l)
{
    const CWPSTRUCT *p = (const CWPSTRUCT *)l;
    if (code == HC_ACTION && p && g_mn_convert_any) {       /* the tool only: never in setup */
        if (p->message == WM_SHOWWINDOW && p->wParam && !p->lParam && GetPropA(p->hwnd, W95_FOREIGN_PROP))
            tie_show(p->hwnd);
        else if (p->message == WM_DESTROY || (p->message == WM_SHOWWINDOW && !p->wParam && !p->lParam) ||
                 (p->message == WM_WINDOWPOSCHANGING && p->lParam &&
                  (((const WINDOWPOS *)p->lParam)->flags & SWP_HIDEWINDOW)))
            tie_end(p->hwnd);
    }
    if (code == HC_ACTION && p && p->message == WM_NCDESTROY) RemovePropA(p->hwnd, W95_FOREIGN_PROP);
    if (code == HC_ACTION && p && p->message == WM_INITMENUPOPUP && !HIWORD(p->lParam) &&
        g_mn_convert_any && IsMenu((HMENU)p->wParam) && mn_find((HMENU)p->wParam) < 0 &&
        !w95_prop_get(p->hwnd, W95_FRAME_PROP) && !w95_prop_get(p->hwnd, W95_MENU_PROP) &&
        !GetPropA(p->hwnd, "IS3PickDvProc")) {           /* picker.c dv_proc relays its own */
        W95_LOG("MN owner %p attached for its menu %p", (void *)p->hwnd, (void *)p->wParam);
        w95_menu_attach(p->hwnd);
    }
    return CallNextHookEx(NULL, code, w, l);
}

static void mn_hook_thread(void)
{
    DWORD tid = GetCurrentThreadId();
    int k, free_slot = -1;
    sm_patch();
    while (InterlockedExchange(&g_mn_hook_lock, 1)) Sleep(0);
    for (k = 0; k < MN_HOOKS; k++) {
        if (g_mn_hooks[k].tid && WaitForSingleObject(g_mn_hooks[k].th, 0) != WAIT_TIMEOUT) {
            CloseHandle(g_mn_hooks[k].th);               /* that thread has ended */
            g_mn_hooks[k].tid = 0;
            g_mn_hooks[k].th = NULL;
        }
        if (g_mn_hooks[k].tid == tid) { free_slot = -2; break; }
        if (!g_mn_hooks[k].tid && free_slot == -1) free_slot = k;
    }
    if (free_slot >= 0) {
        HANDLE th = OpenThread(SYNCHRONIZE, FALSE, tid);
        if (th && SetWindowsHookExA(WH_CBT, mn_cbt, NULL, tid)) {
            g_mn_hooks[free_slot].tid = tid;
            g_mn_hooks[free_slot].th = th;
            if (g_stap_set) SetWindowsHookExA(WH_CALLWNDPROC, rt_cwp, NULL, tid);
            if (g_mn_convert_any) SetWindowsHookExA(WH_CALLWNDPROC, mn_cwp, NULL, tid);
        } else if (th) {
            CloseHandle(th);
        }
    }
    InterlockedExchange(&g_mn_hook_lock, 0);
}

/* The Windows 95 flag (owner field report 2026-11-15: the About box's
 * blank title-bar icon): drawn where a window has no icon at all, as
 * Windows 95 drew its logo there.  The owner's copy when built in
 * (w95icons.rc), else today's default icon. */
static HICON fr_winlogo(int sz)
{
    HMODULE self = mb_self();
    if (self && FindResourceA(self, MAKEINTRESOURCEA(W95_ICO_WINLOGO), (LPCSTR)RT_GROUP_ICON))
        return (HICON)LoadImageA(self, MAKEINTRESOURCEA(W95_ICO_WINLOGO), IMAGE_ICON, sz, sz, LR_SHARED);
    return (HICON)LoadImageA(NULL, (LPCSTR)IDI_WINLOGO, IMAGE_ICON, sz, sz, LR_SHARED);
}

/* ---- message boxes ------------------------------------------------------ */

typedef struct {
    HHOOK  hook;         /* NULL once the box has been caught */
    LPCSTR caption;      /* the box's title; NULL: user32's "Error" */
    UINT   flags;        /* the MessageBox flags: its MB_ICON* kind */
} mb_state;

static DWORD g_mb_tls = TLS_OUT_OF_INDEXES;

/* TlsAlloc, once, race-free (no implicit TLS: is3x86.dll is loaded with
 * LoadLibrary, where XP does not set up __declspec(thread) data). */
static int mb_tls(void)
{
    static volatile LONG once;
    if (g_mb_tls != TLS_OUT_OF_INDEXES) return 1;
    if (InterlockedCompareExchange(&once, 1, 0) == 0) {
        DWORD i = TlsAlloc();
        if (i != TLS_OUT_OF_INDEXES) g_mb_tls = i;
        InterlockedExchange(&once, 2);
    } else {
        while (once == 1) Sleep(0);
    }
    return g_mb_tls != TLS_OUT_OF_INDEXES;
}

static BOOL CALLBACK mb_child(HWND c, LPARAM l)
{
    char cls[16];
    (void)l;
    if (GetClassNameA(c, cls, sizeof cls) && !lstrcmpiA(cls, "Button")) w95_btn_hook(c);
    return TRUE;
}

static void mb_fill(HWND h, HDC dc)
{
    RECT r;
    GetClientRect(h, &r);
    FillRect(dc, &r, w95_face_brush());
}

/* Windows 95 layout (owner decision 2026-11-14; traced from Windows 95
 * USER.EXE's MessageBox, seg 2 0x082E, 2026-11-15): user32 lays today's
 * box out as a white text panel above a button strip, with the buttons at
 * the bottom right.  After user32's own WM_INITDIALOG, before the box is
 * first shown, the controls are placed as USER.EXE built its template, in
 * dialog units of the message font (MS Sans Serif 8: 6 x 13 px): see
 * mb_relayout.  The width follows the text, the caption and the buttons;
 * the height the text or icon; the box keeps its center.  A box without
 * the static text 0xFFFF or without a button keeps user32's layout. */
#define MB_ICON_ID 0x14
#define MB_TEXT_ID 0xFFFF
#define MB_MAX_BTN 16

typedef struct { HWND b[MB_MAX_BTN]; int n; } mb_buttons;

static BOOL CALLBACK mb_find_button(HWND c, LPARAM l)
{
    mb_buttons *bs = (mb_buttons *)l;
    char cls[16];
    if ((GetWindowLongA(c, GWL_STYLE) & WS_VISIBLE) && GetClassNameA(c, cls, sizeof cls) && !lstrcmpiA(cls, "Button") &&
        ((GetWindowLongA(c, GWL_STYLE) & BS_TYPEMASK) == BS_PUSHBUTTON ||
         (GetWindowLongA(c, GWL_STYLE) & BS_TYPEMASK) == BS_DEFPUSHBUTTON) &&
        bs->n < MB_MAX_BTN)
        bs->b[bs->n++] = c;
    return TRUE;
}

static int mb_cmp_x(HWND a, HWND b)
{
    RECT ra, rb;
    GetWindowRect(a, &ra);
    GetWindowRect(b, &rb);
    return ra.left - rb.left;
}

static void mb_child_rect(HWND h, HWND c, RECT *r)
{
    GetWindowRect(c, r);
    MapWindowPoints(NULL, h, (POINT *)r, 2);
}

/* Windows 95's message font, MS Sans Serif 8 (owner 2026-11-14, against
 * XP references: their Tahoma 8 is its successor; today's box uses
 * Segoe UI 9).  One per dpi, kept for the process. */
static HFONT mb_font(int dpi)
{
    static HFONT f;
    static int f_dpi;
    if (!f || f_dpi != dpi) {
        LOGFONTA lf;
        memset(&lf, 0, sizeof lf);
        lf.lfHeight = -MulDiv(8, dpi, 72);
        lf.lfWeight = FW_NORMAL;
        lf.lfCharSet = DEFAULT_CHARSET;
        lstrcpyA(lf.lfFaceName, "MS Sans Serif");
        f = CreateFontIndirectA(&lf);
        f_dpi = dpi;
    }
    return f;
}

static BOOL CALLBACK mb_set_font(HWND c, LPARAM l)
{
    SendMessageA(c, WM_SETFONT, (WPARAM)l, FALSE);
    return TRUE;
}

/* Windows 95 icons (owner decision 2026-11-14, the owner's own copies of
 * the originals).  The box's MB_ICON* kind was noted when it was caught;
 * its icon static (id 20) gets the matching icon from this module's
 * resources (w95icons.rc).  A build without them (the public repo: the
 * icons are Microsoft's) finds none and keeps Windows' own. */
static HMODULE mb_self(void)
{
    MEMORY_BASIC_INFORMATION mbi;
    if (VirtualQuery((LPCVOID)(ULONG_PTR)mb_self, &mbi, sizeof mbi) && mbi.AllocationBase)
        return (HMODULE)mbi.AllocationBase;
    return NULL;
}

/* Two icons drawn at w x h on the same background: how many pixels differ. */
static int mb_icon_diff(HICON a, HICON b, int w, int h)
{
    BITMAPINFO bi;
    DWORD *pa = NULL, *pb = NULL;
    HDC sdc = GetDC(NULL), dc = sdc ? CreateCompatibleDC(sdc) : NULL;
    HBITMAP ba = NULL, bb = NULL, old;
    RECT r;
    int i, n = w * h, diff = n;
    if (dc) {
        memset(&bi, 0, sizeof bi);
        bi.bmiHeader.biSize = sizeof bi.bmiHeader;
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        ba = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&pa, NULL, 0);
        bb = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&pb, NULL, 0);
    }
    if (ba && bb && pa && pb) {
        SetRect(&r, 0, 0, w, h);
        old = (HBITMAP)SelectObject(dc, ba);
        FillRect(dc, &r, (HBRUSH)GetStockObject(GRAY_BRUSH));
        DrawIconEx(dc, 0, 0, a, w, h, 0, NULL, DI_NORMAL);
        SelectObject(dc, bb);
        FillRect(dc, &r, (HBRUSH)GetStockObject(GRAY_BRUSH));
        DrawIconEx(dc, 0, 0, b, w, h, 0, NULL, DI_NORMAL);
        SelectObject(dc, old);
        GdiFlush();
        for (diff = 0, i = 0; i < n; i++)
            if ((pa[i] & 0xFFFFFF) != (pb[i] & 0xFFFFFF)) diff++;
    }
    if (ba) DeleteObject(ba);
    if (bb) DeleteObject(bb);
    if (dc) DeleteDC(dc);
    if (sdc) ReleaseDC(NULL, sdc);
    return diff;
}

/* A box made without our call (mb_catch_system): its kind told by the
 * picture user32 put in it.  First by handle (Windows' shared stock icons:
 * LoadIcon(NULL, IDI_*) hands out the same handle each time, host
 * Windows 11), then (owner 2026-11-29: "make sure they all use Win95
 * icons"; a Windows that loads its box icons another way, at another
 * size) by the picture itself: each stock icon drawn at the box's icon
 * size next to the box's own, the one within 2 % of its pixels taken.
 * 0: none matched (the box keeps its picture). */
static UINT mb_guess_icon(HWND h)
{
    static const struct { LPCSTR id; UINT kind; } k[] = {
        { IDI_HAND, MB_ICONHAND }, { IDI_EXCLAMATION, MB_ICONEXCLAMATION },
        { IDI_QUESTION, MB_ICONQUESTION }, { IDI_ASTERISK, MB_ICONASTERISK },
    };
    HWND st = GetDlgItem(h, MB_ICON_ID);
    HICON cur = st ? (HICON)SendMessageA(st, STM_GETICON, 0, 0) : NULL, c;
    RECT r;
    int i, w, ht, d, best = -1, bestd = 0;
    if (!cur) return 0;
    for (i = 0; i < 4; i++)
        if (LoadIconA(NULL, k[i].id) == cur) return k[i].kind + 1;
    GetClientRect(st, &r);
    w = r.right > 0 ? r.right : 32;
    ht = r.bottom > 0 ? r.bottom : 32;
    if (w > 256 || ht > 256) return 0;
    for (i = 0; i < 4; i++) {
        c = (HICON)LoadImageA(NULL, k[i].id, IMAGE_ICON, w, ht, LR_SHARED);
        if (!c) continue;
        d = mb_icon_diff(cur, c, w, ht);
        if (best < 0 || d < bestd) { best = i; bestd = d; }
    }
    return best >= 0 && bestd * 50 <= w * ht ? k[best].kind + 1 : 0;
}

static void mb_swap_icon(HWND h)
{
    HWND st = GetDlgItem(h, MB_ICON_ID);
    UINT kind = (UINT)(ULONG_PTR)w95_prop_get(h, W95_MB_ICON_PROP);
    HMODULE self;
    HICON ic;
    RECT r;
    int id;

    if (!st || !kind) return;
    switch (kind - 1) {
    case MB_ICONHAND:        id = W95_ICO_ERROR; break;
    case MB_ICONASTERISK:    id = W95_ICO_INFORMATION; break;
    case MB_ICONQUESTION:    id = W95_ICO_QUESTION; break;
    case MB_ICONEXCLAMATION: id = W95_ICO_WARNING; break;
    default: return;                                   /* no icon, or MB_USERICON */
    }
    if (!(self = mb_self()) || !FindResourceA(self, MAKEINTRESOURCEA(id), (LPCSTR)RT_GROUP_ICON))
        return;
    GetClientRect(st, &r);
    ic = (HICON)LoadImageA(self, MAKEINTRESOURCEA(id), IMAGE_ICON,
                           r.right > 0 ? r.right : 32, r.bottom > 0 ? r.bottom : 32, LR_SHARED);
    if (ic) SendMessageA(st, STM_SETICON, (WPARAM)ic, 0);
}

static void mb_relayout(HWND h)
{
    HWND text = GetDlgItem(h, MB_TEXT_ID), icon = GetDlgItem(h, MB_ICON_ID);
    mb_buttons bs;
    RECT cr, wr, ir, br, tr;
    HDC dc;
    HFONT font;
    char *msg = NULL;
    int dpi = 96, i, j, iw = 0, ih = 0, tw, th, mx, my, iconx, content, by, bx, total,
        newh, neww, frame_w, frame_h, len, bux = 6, buy = 13, bw = 0, bh = 0, gap, maxc, step,
        capneed = 0, workh;

    if (!text || !(GetWindowLongA(text, GWL_STYLE) & WS_VISIBLE)) return;
    bs.n = 0;
    EnumChildWindows(h, mb_find_button, (LPARAM)&bs);
    if (!bs.n) return;
    for (i = 1; i < bs.n; i++)                           /* left to right, as user32 placed them */
        for (j = i; j > 0 && mb_cmp_x(bs.b[j - 1], bs.b[j]) > 0; j--) {
            HWND t = bs.b[j]; bs.b[j] = bs.b[j - 1]; bs.b[j - 1] = t;
        }
    if (!(dc = GetDC(h))) return;
    dpi = GetDeviceCaps(dc, LOGPIXELSY);
    if (dpi <= 0) dpi = 96;
#define S(px) MulDiv((px), dpi, 96)
    GetClientRect(h, &cr);
    GetWindowRect(h, &wr);
    frame_w = (wr.right - wr.left) - cr.right;
    frame_h = (wr.bottom - wr.top) - cr.bottom;
    if (icon && (GetWindowLongA(icon, GWL_STYLE) & WS_VISIBLE)) {
        mb_child_rect(h, icon, &ir);
        iw = ir.right - ir.left;
        ih = ir.bottom - ir.top;
    }

    /* the message font's dialog base units, as USER.EXE keeps them (seg 21
     * 0x1688, GetCharDimensions seg 6 0x3F3E): x = (extent of the 52
     * letters / 26 + 1) / 2, y = the font height */
    font = mb_font(dpi);
    if (font) {
        TEXTMETRICA tm;
        SIZE az;
        HFONT of = (HFONT)SelectObject(dc, font);
        if (GetTextMetricsA(dc, &tm) &&
            GetTextExtentPoint32A(dc, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz", 52, &az)) {
            bux = (az.cx / 26 + 1) / 2;
            buy = (int)tm.tmHeight;
        }
        SelectObject(dc, of);
    }
    mx = MulDiv(7, bux, 4);                              /* 7 DLU: left, right */
    my = MulDiv(7, buy, 8);                              /* 7 DLU: top, bottom */
    iconx = iw ? MulDiv(10, bux, 4) + iw : 0;            /* icon and the 10 DLU after it */
    gap = MulDiv(4, bux, 4);                             /* between buttons */

    /* Buttons (seg 2 0x0EE2, 0x04D6): 50 x 14 DLU -- 75 x 23 at 96 dpi --
     * all one width, wider only for a longer caption (user32 sizes them
     * from Segoe UI 9, 88 x 26; owner field report 2026-11-15, Reading
     * Blaster's shortcut question). */
    if (font) {
        HFONT of = (HFONT)SelectObject(dc, font);
        bw = MulDiv(50, bux, 4);
        bh = MulDiv(14, buy, 8);
        for (i = 0; i < bs.n; i++) {
            char cap[64];
            int cl = GetWindowTextA(bs.b[i], cap, sizeof cap);
            if (cl > 0) {
                RECT cr2;
                SetRect(&cr2, 0, 0, 0, 0);
                DrawTextA(dc, cap, cl, &cr2, DT_CALCRECT | DT_SINGLELINE);
                if (cr2.right + 2 * bux > bw) bw = cr2.right + 2 * bux;
            }
        }
        SelectObject(dc, of);
        for (i = 0; i < bs.n; i++)
            SetWindowPos(bs.b[i], NULL, 0, 0, bw, bh, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    total = 0;
    for (i = 0; i < bs.n; i++) {
        mb_child_rect(h, bs.b[i], &br);
        total += (br.right - br.left) + (i ? gap : 0);
        if (br.bottom - br.top > bh) bh = br.bottom - br.top;
    }

    /* the caption's room (seg 2 0x0A1A): its extent in the Windows 95
     * caption font plus two SM_CXSIZE (18) */
    {
        char cap[256];
        int cl = GetWindowTextA(h, cap, sizeof cap);
        HFONT cf = w95_caption_font(), of;
        SIZE sz;
        if (cl > 0 && cf) {
            of = (HFONT)SelectObject(dc, cf);
            if (GetTextExtentPoint32A(dc, cap, cl, &sz)) capneed = sz.cx + 2 * S(18);
            SelectObject(dc, of);
        }
    }
    {
        MONITORINFO mi;
        HMONITOR mon = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
        memset(&mi, 0, sizeof mi);
        mi.cbSize = sizeof mi;
        workh = mon && GetMonitorInfoA(mon, &mi) ? mi.rcWork.bottom - mi.rcWork.top : S(572);
    }

    /* The text in the Windows 95 font, wrapped for a box at most 5/8 of the
     * screen wide (seg 2 0x0A51) -- of an 800 px screen (owner: as Windows
     * 95 / XP sized it there, the Error 112 reference, ~496 px) -- then 6/8
     * and 7/8 while the box would not fit the work area's height (0x0B72). */
    len = GetWindowTextLengthA(text);
    if (len > 0) msg = (char *)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)len + 1);
    if (msg && GetWindowTextA(text, msg, len + 1) <= 0) { HeapFree(GetProcessHeap(), 0, msg); msg = NULL; }
    tw = 0; th = 0; neww = 0;
    for (step = 5; step <= 7; step++) {
        maxc = MulDiv(S(800), step, 8) - frame_w;        /* client width at most */
        if (font && msg) {
            HFONT of = (HFONT)SelectObject(dc, font);
            /* seg 2 0x0ACA: DT_WORDBREAK | DT_EXPANDTABS | DT_EXTERNALLEADING |
             * DT_NOPREFIX | DT_EDITCONTROL, measured */
            SetRect(&tr, 0, 0, maxc - 2 * mx - iconx, 0);
            DrawTextA(dc, msg, -1, &tr, DT_CALCRECT | DT_WORDBREAK | DT_EXPANDTABS |
                      DT_EXTERNALLEADING | DT_NOPREFIX | DT_EDITCONTROL);
            neww = tr.right + 2 * mx + iconx;
            if (neww < capneed) neww = capneed;
            if (neww > maxc) neww = maxc;
            if (neww < total + 2 * mx) neww = total + 2 * mx;
            tw = neww - 2 * mx - iconx;                  /* the text gets all of it */
            SetRect(&tr, 0, 0, tw, 0);
            DrawTextA(dc, msg, -1, &tr, DT_CALCRECT | DT_WORDBREAK | DT_EXPANDTABS |
                      DT_EXTERNALLEADING | DT_NOPREFIX | DT_EDITCONTROL);
            th = tr.bottom;
            SelectObject(dc, of);
        } else {
            mb_child_rect(h, text, &tr);                 /* user32's own */
            tw = tr.right - tr.left;
            th = tr.bottom - tr.top;
            neww = tw + 2 * mx + iconx;
            if (neww < total + 2 * mx) neww = total + 2 * mx;
        }
        if (MulDiv(38, buy, 8) + (th > ih ? th : ih) + frame_h <= workh) break;
    }
    if (step > 7) step = 7;
    if (font && msg) EnumChildWindows(h, mb_set_font, (LPARAM)font);   /* text and buttons */
    if (msg) HeapFree(GetProcessHeap(), 0, msg);
    ReleaseDC(h, dc);

    /* Placement (seg 2 0x0D1A .. 0x0E10): the icon at (7, 7) DLU; the text
     * 10 DLU right of it, at the top, or centered on the icon when shorter;
     * the client 38 DLU taller than the taller of the two; the buttons
     * 14 DLU high, 4 DLU apart, centered, 7 DLU above the bottom.  At 96 dpi:
     * margins 11, icon 32 + 15, buttons 17 under the text.  The port's
     * first layout (2026-11-14, from a mock-up: 16 / 12 px, the icon
     * centered on the text) is gone. */
    content = th > ih ? th : ih;
    if (iw) SetWindowPos(icon, NULL, mx, my, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowPos(text, NULL, mx + iconx, my + (ih > th ? (ih - th) / 2 : 0), tw, th,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    newh = MulDiv(38, buy, 8) + content;
    by = newh - my - bh;
    bx = (neww - total) / 2;
    for (i = 0; i < bs.n; i++) {
        int w1;
        mb_child_rect(h, bs.b[i], &br);
        w1 = br.right - br.left;
        SetWindowPos(bs.b[i], NULL, bx, by, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        bx += w1 + gap;
    }
#undef S
    {   /* the window for that client size, about its old center */
        int oldw = wr.right - wr.left, oldh = wr.bottom - wr.top;
        int winw = neww + frame_w, winh = newh + frame_h;
        SetWindowPos(h, NULL, wr.left + (oldw - winw) / 2, wr.top + (oldh - winh) / 2, winw, winh,
                     SWP_NOZORDER | SWP_NOACTIVATE);
    }
    InvalidateRect(h, NULL, TRUE);
}

static w95_box_active_fn g_box_active;
void w95_on_box_active(w95_box_active_fn fn) { g_box_active = fn; }

static LRESULT mb_proc_main(HWND h, UINT m, WPARAM w, LPARAM l);
static LRESULT CALLBACK mb_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    return rt_off_call(mb_proc_main, h, m, w, l);   /* a box from inside Windows' own window */
}

static LRESULT mb_proc_main(HWND h, UINT m, WPARAM w, LPARAM l)
{
    WNDPROC prev = (WNDPROC)(ULONG_PTR)w95_prop_get(h, W95_MB_PROP);
    LRESULT r;
    PAINTSTRUCT ps;

    if (!prev) return DefWindowProcA(h, m, w, l);
    /* WM_NCACTIVATE too: a box that opened behind another program (its
     * button flashing) is already its thread's active window, so when it
     * is brought to the front it gets no WM_ACTIVATE, only this (harness
     * `boxup` A); the callback checks that it really has the front */
    if (((m == WM_ACTIVATE && LOWORD(w) != WA_INACTIVE) || (m == WM_NCACTIVATE && w)) &&
        g_box_active) {
        r = CallWindowProcA(prev, h, m, w, l);
        g_box_active(h);                                 /* after: it is active now */
        return r;
    }
    if (m == WM_NCDESTROY) {
        r = CallWindowProcA(prev, h, m, w, l);
        w95_prop_del(h, W95_MB_PROP);
        w95_prop_del(h, W95_MB_ICON_PROP);
        return r;
    }
    if (!w95_classic_ok() || !w95_face_brush()) return CallWindowProcA(prev, h, m, w, l);
    switch (m) {
    case WM_CHANGEUISTATE:
        if (w95_cues_hide(w)) return 0;                  /* declined */
        break;
    case WM_INITDIALOG:
        r = CallWindowProcA(prev, h, m, w, l);
        EnumChildWindows(h, mb_child, 0);
        w95_frame_hook(h);                               /* Windows 95 title bar and frame */
        if (!w95_prop_get(h, W95_MB_ICON_PROP)) {        /* one of Windows' own (mb_catch_system) */
            UINT kind = mb_guess_icon(h);
            if (kind) w95_prop_set(h, W95_MB_ICON_PROP, (HANDLE)(ULONG_PTR)kind);
        }
        mb_swap_icon(h);                                 /* Windows 95 icon, if built in */
        mb_relayout(h);                                  /* Windows 95 layout */
        w95_no_fade(h);                                  /* before it is first shown */
        return r;
    case WM_CTLCOLORDLG:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
        CallWindowProcA(prev, h, m, w, l);               /* its text color etc. */
        SetBkColor((HDC)w, W95_FACE);
        if (m == WM_CTLCOLORBTN) w95_btn_hook((HWND)l);
        return (LRESULT)w95_face_brush();
    case WM_ERASEBKGND:
        mb_fill(h, (HDC)w);
        return 1;
    case WM_PRINTCLIENT:
        mb_fill(h, (HDC)w);
        return 0;
    case WM_PAINT:                                       /* the white text panel */
        if (w) { mb_fill(h, (HDC)w); return 0; }
        if (BeginPaint(h, &ps)) { mb_fill(h, ps.hdc); EndPaint(h, &ps); }
        return 0;
    }
    return CallWindowProcA(prev, h, m, w, l);
}

static int is_dialog_class(LPCSTR cls)
{
    if (!cls) return 0;
    if (IS_INTRESOURCE(cls)) return LOWORD((ULONG_PTR)cls) == 32770;
    return !lstrcmpiA(cls, "#32770");
}

static LRESULT CALLBACK mb_cbt(int code, WPARAM w, LPARAM l)
{
    mb_state *s = g_mb_tls != TLS_OUT_OF_INDEXES ? (mb_state *)TlsGetValue(g_mb_tls) : NULL;
    if (code == HCBT_CREATEWND && s && s->hook) {
        HHOOK hk = s->hook;
        const CBT_CREATEWNDA *c = (const CBT_CREATEWNDA *)l;
        HWND h = (HWND)w;
        /* the box itself: a top-level #32770 with the caller's caption
         * (another dialog made on this thread meanwhile is let through) */
        if (c && c->lpcs && is_dialog_class(c->lpcs->lpszClass) &&
            !(c->lpcs->style & WS_CHILD) &&
            (!s->caption || (c->lpcs->lpszName && !IS_INTRESOURCE(c->lpcs->lpszName) &&
                             !lstrcmpA(c->lpcs->lpszName, s->caption)))) {
            WNDPROC prev = (WNDPROC)GetWindowLongPtrA(h, GWLP_WNDPROC);
            LRESULT r = CallNextHookEx(hk, code, w, l);
            s->hook = NULL;                              /* this call's box only */
            UnhookWindowsHookEx(hk);
            if (!r)
                w95_prop_set(h, W95_MB_ICON_PROP, (HANDLE)(ULONG_PTR)((s->flags & MB_ICONMASK) + 1));
            if (!r && prev && w95_prop_set(h, W95_MB_PROP, (HANDLE)(ULONG_PTR)prev))
                SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)mb_proc);
            return r;
        }
        return CallNextHookEx(hk, code, w, l);
    }
    return CallNextHookEx(NULL, code, w, l);
}

/* Windows' own message boxes (owner 2026-11-29, XP SP0, V1: Choose
 * Directory's "Windows is unable to read drive a:" came up half done --
 * XP's Luna title bar, a beige face, a gray text strip).  Only the boxes
 * a patched module asks for through MessageBoxA pass w95_message_box;
 * one a Windows module raises itself (comdlg32 here, through user32's
 * MessageBoxW) got only what the window-wide wraps give, and CHK10's
 * w95_retheme_foreign then gave its frame XP's theme back.  On a thread
 * that has the menu hook (mn_hook_thread: one of our framed windows lives
 * there), a top-level #32770 that user32 itself creates -- user32's
 * MessageBox makes its dialog with its own module handle -- is taken as a
 * box too: the same Windows 95 frame, face, layout and buttons (mb_proc;
 * its frame hook marks it, so w95_retheme_foreign leaves it alone).  A
 * box w95_message_box is already waiting for is left to it.  Its icon is
 * told by the picture user32 put in it (mb_guess_icon). */
static void mb_catch_system(HWND h, const CBT_CREATEWNDA *c)
{
    mb_state *s = g_mb_tls != TLS_OUT_OF_INDEXES ? (mb_state *)TlsGetValue(g_mb_tls) : NULL;
    HMODULE u = GetModuleHandleA("user32.dll");
    WNDPROC prev;
    if (!c || !c->lpcs || !u || (s && s->hook)) return;
    if (!is_dialog_class(c->lpcs->lpszClass) || (c->lpcs->style & WS_CHILD)) return;
    if ((HMODULE)c->lpcs->hInstance != u || w95_prop_get(h, W95_MB_PROP)) return;
    prev = (WNDPROC)GetWindowLongPtrA(h, GWLP_WNDPROC);
    if (prev && w95_prop_set(h, W95_MB_PROP, (HANDLE)(ULONG_PTR)prev))
        SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)mb_proc);
}

int w95_message_box(w95_msgbox_fn real, HWND owner, LPCSTR text, LPCSTR caption, UINT flags)
{
    mb_state s;
    void *outer;
    int r;

    if (!real) return 0;
    if (!w95_classic_ok() || !w95_face_brush() || !mb_tls())
        return real(owner, text, caption, flags);
    s.caption = caption;
    s.flags = flags;
    s.hook = SetWindowsHookExA(WH_CBT, mb_cbt, NULL, GetCurrentThreadId());
    if (!s.hook) return real(owner, text, caption, flags);
    outer = TlsGetValue(g_mb_tls);                       /* a box inside a box */
    TlsSetValue(g_mb_tls, &s);
    r = real(owner, text, caption, flags);
    TlsSetValue(g_mb_tls, outer);
    if (s.hook) UnhookWindowsHookEx(s.hook);             /* no box was made */
    return r;
}
