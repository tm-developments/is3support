/* fontprobe.c -- what does setup's text drawing do with "MS Sans Serif"?
 *
 * Field aid (owner report 2026-11-16, Psrugratsuk): after Rugrats Print
 * Shop's install (45 TrueType fonts), a reinstall through the port shows
 * blank body text in the message boxes and the progress window, while
 * captions, buttons and the gauge text draw; under OTVDM (no port) the
 * same reinstall draws its text.  This probe:
 *  - creates the faces by name and prints what GDI resolved them to,
 *    with the ink of a TextOut sample;
 *  - draws them the ways the setup windows do: TextOut, single-line
 *    DrawText, word-wrapped DrawText, and a real STATIC (SS_LEFT) and
 *    BUTTON child printed through WM_PRINT (ink inside each control);
 *  - lists the installed "MS Sans Serif" / "Microsoft Sans Serif" faces,
 *    the related Fonts values (both views) and the whole FontSubstitutes
 *    key.
 * Run it twice: fontprobe.exe as is, and fontprobe_gs.exe (the same file)
 * beside fontprobe_gs.exe.manifest, which turns on GDI scaling exactly as
 * the launcher's _INS0432._MP.manifest does for the engine.  Each writes
 * <its name>.txt in the current folder.
 *
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -O2 -m32 -march=i586
 *        -mwindows -o fontprobe.exe fontprobe.c -lgdi32 -ladvapi32
 *        (no embedded manifest, so the external one is read)
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

static FILE *g_out;

static void out(const char *fmt, ...)
{
    va_list a;
    if (!g_out) return;
    va_start(a, fmt);
    vfprintf(g_out, fmt, a);
    va_end(a);
}

/* 32-bpp white bitmap in a memory DC; returns the DC, bitmap pixels. */
typedef struct { HDC dc; HBITMAP bm; HGDIOBJ old; DWORD *px; int w, h; } canvas;

static int canvas_open(canvas *c, int w, int h)
{
    HDC sdc = GetDC(NULL);
    BITMAPINFO bi;
    RECT r;
    memset(c, 0, sizeof *c);
    c->w = w;
    c->h = h;
    c->dc = CreateCompatibleDC(sdc);
    ReleaseDC(NULL, sdc);
    if (!c->dc) return 0;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    c->bm = CreateDIBSection(c->dc, &bi, DIB_RGB_COLORS, (void **)&c->px, NULL, 0);
    if (!c->bm || !c->px) return 0;
    c->old = SelectObject(c->dc, c->bm);
    SetRect(&r, 0, 0, w, h);
    FillRect(c->dc, &r, (HBRUSH)GetStockObject(WHITE_BRUSH));
    SetTextColor(c->dc, RGB(0, 0, 0));
    SetBkMode(c->dc, TRANSPARENT);
    return 1;
}

static int canvas_ink(canvas *c, const RECT *r, DWORD bg)
{
    int x, y, n = 0;
    GdiFlush();
    for (y = r->top; y < r->bottom && y < c->h; y++)
        for (x = r->left; x < r->right && x < c->w; x++)
            if (y >= 0 && x >= 0 && (c->px[y * c->w + x] & 0xFFFFFF) != bg) n++;
    return n;
}

static void canvas_close(canvas *c)
{
    if (c->old) SelectObject(c->dc, c->old);
    if (c->bm) DeleteObject(c->bm);
    if (c->dc) DeleteDC(c->dc);
}

static int ink_textout(HFONT f, const char *text)
{
    canvas c;
    RECT all = { 0, 0, 300, 60 };
    int n = -1;
    if (canvas_open(&c, 300, 60)) {
        HGDIOBJ of = SelectObject(c.dc, f);
        TextOutA(c.dc, 2, 2, text, (int)strlen(text));
        n = canvas_ink(&c, &all, 0xFFFFFF);
        SelectObject(c.dc, of);
    }
    canvas_close(&c);
    return n;
}

static int ink_drawtext(HFONT f, const char *text, UINT fmt)
{
    canvas c;
    RECT all = { 0, 0, 300, 60 }, t = { 2, 2, 298, 58 };
    int n = -1;
    if (canvas_open(&c, 300, 60)) {
        HGDIOBJ of = SelectObject(c.dc, f);
        DrawTextA(c.dc, text, -1, &t, fmt);
        n = canvas_ink(&c, &all, 0xFFFFFF);
        SelectObject(c.dc, of);
    }
    canvas_close(&c);
    return n;
}

static void probe(const char *face, int pt, int weight, BYTE cs)
{
    LOGFONTA lf;
    HFONT f;
    HDC dc = GetDC(NULL);
    char got[LF_FACESIZE] = "";
    TEXTMETRICA tm;
    SIZE sz = { 0, 0 };
    memset(&lf, 0, sizeof lf);
    lf.lfHeight = -MulDiv(pt, GetDeviceCaps(dc, LOGPIXELSY), 72);
    lf.lfWeight = weight;
    lf.lfCharSet = cs;
    lstrcpyA(lf.lfFaceName, face);
    f = CreateFontIndirectA(&lf);
    if (!f) {
        out("%-20s %2dpt w%d cs%3d: CreateFontIndirect FAILED (%lu)\n", face, pt, weight, cs,
            GetLastError());
        ReleaseDC(NULL, dc);
        return;
    }
    {
        HGDIOBJ of = SelectObject(dc, f);
        GetTextFaceA(dc, sizeof got, got);
        memset(&tm, 0, sizeof tm);
        GetTextMetricsA(dc, &tm);
        GetTextExtentPoint32A(dc, "Setup", 5, &sz);
        SelectObject(dc, of);
    }
    out("%-20s %2dpt w%d cs%3d -> face \"%s\" h%ld asc%ld cs%u pitch/family 0x%02X "
        "\"Setup\" %ldx%ld, ink %d px\n",
        face, pt, weight, cs, got, tm.tmHeight, tm.tmAscent, tm.tmCharSet,
        tm.tmPitchAndFamily, sz.cx, sz.cy, ink_textout(f, "Setup is copying files"));
    DeleteObject(f);
    ReleaseDC(NULL, dc);
}

static HFONT make_font(const char *face, int pt, int weight)
{
    LOGFONTA lf;
    HDC dc = GetDC(NULL);
    memset(&lf, 0, sizeof lf);
    lf.lfHeight = -MulDiv(pt, GetDeviceCaps(dc, LOGPIXELSY), 72);
    lf.lfWeight = weight;
    lf.lfCharSet = DEFAULT_CHARSET;
    lstrcpyA(lf.lfFaceName, face);
    ReleaseDC(NULL, dc);
    return CreateFontIndirectA(&lf);
}

/* A real popup with a STATIC (SS_LEFT, wraps) and a BUTTON, both with the
 * given font, printed through WM_PRINT: ink inside each control. */
static void ink_controls(HFONT f, const char *label)
{
    HINSTANCE hi = GetModuleHandleA(NULL);
    HWND top, st, bt;
    canvas c;
    RECT rs, rb, in;
    int ns = -1, nb = -1;
    top = CreateWindowExA(WS_EX_TOOLWINDOW, "STATIC", "", WS_POPUP, -2000, -2000, 320, 120,
                          NULL, NULL, hi, NULL);
    if (!top) {
        out("  %-20s controls: no window (%lu)\n", label, GetLastError());
        return;
    }
    st = CreateWindowExA(0, "STATIC", "Setup is copying files to your computer. Please wait.",
                         WS_CHILD | WS_VISIBLE | SS_LEFT, 10, 10, 300, 40, top, NULL, hi, NULL);
    bt = CreateWindowExA(0, "BUTTON", "Cancel", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                         120, 70, 80, 24, top, NULL, hi, NULL);
    if (f) {
        SendMessageA(st, WM_SETFONT, (WPARAM)f, FALSE);
        SendMessageA(bt, WM_SETFONT, (WPARAM)f, FALSE);
    }
    ShowWindow(top, SW_SHOWNOACTIVATE);
    if (canvas_open(&c, 320, 120)) {
        SendMessageA(top, WM_PRINT, (WPARAM)c.dc, PRF_CLIENT | PRF_CHILDREN | PRF_ERASEBKGND);
        GetWindowRect(st, &rs);
        MapWindowPoints(NULL, top, (POINT *)&rs, 2);
        GetWindowRect(bt, &rb);
        MapWindowPoints(NULL, top, (POINT *)&rb, 2);
        GdiFlush();
        ns = canvas_ink(&c, &rs, c.px[(rs.bottom - 2) * c.w + rs.right - 2] & 0xFFFFFF);
        SetRect(&in, rb.left + 4, rb.top + 4, rb.right - 4, rb.bottom - 4);
        nb = canvas_ink(&c, &in, c.px[(rb.top + 4) * c.w + rb.left + 4] & 0xFFFFFF);
    }
    canvas_close(&c);
    out("  %-20s STATIC text ink %d px, BUTTON text ink %d px\n", label, ns, nb);
    DestroyWindow(top);
}

static void draw_tests(void)
{
    static const char *const faces[] = { "MS Sans Serif", "Helv", "MS Shell Dlg", "Arial" };
    size_t i;
    out("Drawing paths (as the setup windows paint):\n");
    for (i = 0; i < sizeof faces / sizeof faces[0]; i++) {
        HFONT f = make_font(faces[i], 8, FW_NORMAL);
        if (!f) continue;
        out("  %-20s TextOut %d px, DrawText 1-line %d px, DrawText wordbreak %d px\n",
            faces[i], ink_textout(f, "Setup is copying files"),
            ink_drawtext(f, "Setup is copying files", DT_SINGLELINE | DT_NOPREFIX),
            ink_drawtext(f, "Setup is copying files to your computer. Please wait while it finishes.",
                         DT_WORDBREAK | DT_EXPANDTABS | DT_NOPREFIX));
        ink_controls(f, faces[i]);
        DeleteObject(f);
    }
    ink_controls((HFONT)GetStockObject(DEFAULT_GUI_FONT), "DEFAULT_GUI_FONT");
    ink_controls(NULL, "(no WM_SETFONT)");
}

static int CALLBACK enum_cb(const LOGFONTA *lf, const TEXTMETRICA *tm, DWORD type, LPARAM lp)
{
    const ENUMLOGFONTEXA *e = (const ENUMLOGFONTEXA *)lf;
    (void)lp;
    out("  enum: \"%s\" full \"%s\" style \"%s\" cs%u h%ld type %s%s%s\n",
        lf->lfFaceName, (const char *)e->elfFullName, (const char *)e->elfStyle, lf->lfCharSet,
        tm->tmHeight, (type & TRUETYPE_FONTTYPE) ? "TT" : "",
        (type & RASTER_FONTTYPE) ? "raster" : "", (type & DEVICE_FONTTYPE) ? "device" : "");
    return 1;
}

static void list_faces(const char *face)
{
    LOGFONTA lf;
    HDC dc = GetDC(NULL);
    memset(&lf, 0, sizeof lf);
    lf.lfCharSet = DEFAULT_CHARSET;
    lstrcpyA(lf.lfFaceName, face);
    out("Installed \"%s\":\n", face);
    EnumFontFamiliesExA(dc, &lf, enum_cb, 0, 0);
    ReleaseDC(NULL, dc);
}

static void lower(char *d, const char *s, size_t cap)
{
    size_t j;
    for (j = 0; s[j] && j < cap - 1; j++)
        d[j] = (char)((s[j] >= 'A' && s[j] <= 'Z') ? s[j] + 32 : s[j]);
    d[j] = 0;
}

/* filt NULL: every value. */
static void reg_values(const char *key, REGSAM view, const char *filt1, const char *filt2)
{
    HKEY k;
    DWORD i, nl, dl, t;
    char name[512], low[512];
    BYTE data[1024];
    out("HKLM\\%s (%s):\n", key, view == KEY_WOW64_64KEY ? "64-bit view" : "32-bit view");
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, key, 0, KEY_READ | view, &k) != ERROR_SUCCESS) {
        out("  (cannot open)\n");
        return;
    }
    for (i = 0;; i++) {
        nl = sizeof name;
        dl = sizeof data - 1;
        if (RegEnumValueA(k, i, name, &nl, NULL, &t, data, &dl) != ERROR_SUCCESS) break;
        data[dl] = 0;
        lower(low, name, sizeof low);
        if (!filt1 || strstr(low, filt1) || (filt2 && strstr(low, filt2)))
            out("  %s = %s\n", name,
                t == REG_SZ || t == REG_EXPAND_SZ ? (char *)data : "(non-string)");
    }
    out("  (%lu values in all)\n", i);
    RegCloseKey(k);
}

int WINAPI WinMain(HINSTANCE hi, HINSTANCE hp, LPSTR cl, int show)
{
    static const char *const faces[] = { "MS Sans Serif", "Helv", "MS Shell Dlg", "System",
                                         "Microsoft Sans Serif" };
    char me[MAX_PATH], outname[MAX_PATH], *dot, *slash;
    DWORD n;
    size_t i;
    (void)hi; (void)hp; (void)cl; (void)show;

    n = GetModuleFileNameA(NULL, me, sizeof me);
    if (!n || n >= sizeof me) lstrcpyA(me, "fontprobe.exe");
    slash = strrchr(me, '\\');
    lstrcpynA(outname, slash ? slash + 1 : me, sizeof outname);
    dot = strrchr(outname, '.');
    if (dot) lstrcpyA(dot, ".txt");
    g_out = fopen(outname, "w");
    if (!g_out) return 1;

    out("fontprobe -- %s\n", me);
    {
        HDC dc = GetDC(NULL);
        out("Screen dpi seen by this process: %d (desktop %d x %d)\n\n",
            GetDeviceCaps(dc, LOGPIXELSY), GetSystemMetrics(SM_CXSCREEN),
            GetSystemMetrics(SM_CYSCREEN));
        ReleaseDC(NULL, dc);
    }
    for (i = 0; i < sizeof faces / sizeof faces[0]; i++) {
        probe(faces[i], 8, FW_NORMAL, DEFAULT_CHARSET);
        probe(faces[i], 8, FW_BOLD, DEFAULT_CHARSET);
    }
    out("\n");
    draw_tests();
    out("\n");
    list_faces("MS Sans Serif");
    list_faces("Microsoft Sans Serif");
    out("\n");
    reg_values("SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts", KEY_WOW64_64KEY,
               "sans serif", "rugrats");
    reg_values("SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts", KEY_WOW64_32KEY,
               "sans serif", "rugrats");
    reg_values("SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\FontSubstitutes",
               KEY_WOW64_64KEY, NULL, NULL);
    {
        char p[MAX_PATH];
        UINT w = GetWindowsDirectoryA(p, sizeof p);
        if (w && w + 20 < sizeof p) {
            lstrcatA(p, "\\Fonts\\sserife.fon");
            out("\n%s: %s\n", p,
                GetFileAttributesA(p) == INVALID_FILE_ATTRIBUTES ? "MISSING" : "present");
        }
    }
    fclose(g_out);
    return 0;
}
