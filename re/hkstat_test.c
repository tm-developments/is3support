/* Harness for is3x86.dll's Windows 95 dialog look (2026-11-13): the
 * "Setup" status windows and, since the same day, the wizard dialogs
 * (classic controls + #C0C0C0; custom-class dialogs and procedures
 * that color themselves left alone; since 2026-11-14 the engine-image
 * About box is gray too, and nothing is themed: theme.manifest dropped).
 * This exe plays the engine image (is3x86.dll patches its IAT at load,
 * including the CreateDialogIndirectParamA wrapper) and creates
 * dialogs shaped like _ISRES.DLL DIALOG 10303 (child, caption "Setup",
 * statics 1400 / 1450 / 1500, Cancel) and two that must stay untouched.
 * Build: i686-w64-mingw32-gcc -std=c99 -o hkstat.exe hkstat_test.c -lgdi32
 * usage: hkstat <is3x86.dll> [_isres.dll]   (run on the desktop) */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#ifndef BCM_GETIDEALSIZE
#define BCM_GETIDEALSIZE 0x1601   /* commctrl.h: BCM_FIRST + 1 */
#endif

/* today's highlight color: this exe plays the engine image, whose
 * GetSysColor (and GetProcAddress) is3x86.dll patches */
static COLORREF g_real_hl;       /* read in main() before is3x86.dll loads */
static COLORREF real_hl(void) { return g_real_hl; }

static int fails;
/* A screen point the harness samples is on one of its own windows (not
 * under another program's: owner's desktop during harness runs, a dark
 * #0F0F0F / #1F1F1F window over the test area read as failures). */
static int ours(POINT p)
{
    DWORD pid = 0;
    HWND w = WindowFromPoint(p);
    if (w) GetWindowThreadProcessId(w, &pid);
    if (pid != GetCurrentProcessId() && getenv("HKSTAT_FADE")) {
        char cls[64] = "", t[64] = "";
        GetClassNameA(w, cls, sizeof cls);
        GetWindowTextA(GetAncestor(w, GA_ROOT), t, sizeof t);
        printf("     (%ld,%ld) is under [%s] \"%s\", pid %lu\n", (long)p.x, (long)p.y, cls, t,
               (unsigned long)pid);
    }
    return pid == GetCurrentProcessId();
}
static int g_skips;
static void skip(const char *what)
{
    printf("skip %s (covered by another program's window)\n", what);
    g_skips++;
}

static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static INT_PTR CALLBACK dproc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)h; (void)w; (void)l;
    return m == WM_INITDIALOG;
}

static HBRUSH g_red;
static INT_PTR CALLBACK ownproc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)h; (void)w; (void)l;
    if (m == WM_CTLCOLORDLG) return (INT_PTR)g_red;     /* colors itself */
    return m == WM_INITDIALOG;
}

static int is_classic(HWND b);
static int brush_is_c0(HBRUSH b);
static int g_modal_grey, g_modal_classic;
static INT_PTR CALLBACK modalproc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)w; (void)l;
    if (m == WM_INITDIALOG) {
        g_modal_grey = brush_is_c0((HBRUSH)SendMessageA(h, WM_CTLCOLORDLG, 0, (LPARAM)h));
        g_modal_classic = is_classic(GetDlgItem(h, 2));
        EndDialog(h, 7);
        return TRUE;
    }
    return FALSE;
}

static const char *g_class;        /* dialog class for make(), NULL = default */

/* In-memory DLGTEMPLATE: style, caption, controls (id list; 2 = button). */
static WORD *put_str(WORD *p, const char *s)
{
    while (*s) *p++ = (WORD)(unsigned char)*s++;
    *p++ = 0;
    return p;
}

static LPCDLGTEMPLATEA make(DWORD style, const char *caption, const WORD *ids, int n)
{
    static WORD buf[1024];
    WORD *p = buf;
    DLGTEMPLATE *t = (DLGTEMPLATE *)buf;
    int i;
    memset(buf, 0, sizeof buf);
    t->style = style;
    t->cdit = (WORD)n;
    t->x = 10; t->y = 10; t->cx = 210; t->cy = 67;
    p = (WORD *)(t + 1);
    *p++ = 0;                      /* menu */
    if (g_class) p = put_str(p, g_class); else *p++ = 0;   /* class */
    p = put_str(p, caption);       /* title */
    for (i = 0; i < n; i++) {
        DLGITEMTEMPLATE *it;
        p = (WORD *)(((ULONG_PTR)p + 3) & ~(ULONG_PTR)3);
        it = (DLGITEMTEMPLATE *)p;
        it->style = WS_CHILD | WS_VISIBLE | (ids[i] == 2 ? BS_PUSHBUTTON : SS_LEFT);
        it->x = 8; it->y = (short)(8 + 12 * i); it->cx = 150; it->cy = 10;
        it->id = ids[i];
        p = (WORD *)(it + 1);
        *p++ = 0xFFFF; *p++ = (WORD)(ids[i] == 2 ? 0x0080 : 0x0082);
        p = put_str(p, ids[i] == 2 ? "Cancel" : "");
        *p++ = 0;
    }
    return (LPCDLGTEMPLATEA)buf;
}

/* BCM_GETIDEALSIZE exists only in the Common Controls 6 button */
static int is_classic(HWND b)
{
    SIZE sz = { 0, 0 };
    return b && !SendMessageA(b, BCM_GETIDEALSIZE, 0, (LPARAM)&sz);
}

/* Render a button through WM_PRINTCLIENT and sample face and edges. */
static int btn_win95(HWND b)
{
    RECT r;
    HDC sdc = GetDC(NULL), dc = CreateCompatibleDC(sdc);
    HBITMAP bm, old;
    int ok;
    GetClientRect(b, &r);
    bm = CreateCompatibleBitmap(sdc, r.right, r.bottom);
    old = (HBITMAP)SelectObject(dc, bm);
    SendMessageA(b, WM_PRINTCLIENT, (WPARAM)dc, PRF_CLIENT);
    ok = GetPixel(dc, 4, 4) == RGB(0xC0, 0xC0, 0xC0) &&
         GetPixel(dc, r.right - 1, r.bottom - 1) == RGB(0, 0, 0) &&
         GetPixel(dc, r.right - 2, r.bottom - 2) == RGB(0x80, 0x80, 0x80);
    SelectObject(dc, old);
    DeleteObject(bm);
    DeleteDC(dc);
    ReleaseDC(NULL, sdc);
    return ok;
}

static int brush_is_c0(HBRUSH b)
{
    LOGBRUSH lb;
    return b && GetObjectA(b, sizeof lb, &lb) == sizeof lb &&
           lb.lbStyle == BS_SOLID && lb.lbColor == RGB(0xC0, 0xC0, 0xC0);
}

/* debugging: HKSTAT_SHOT=<folder> saves the list box test dialogs as BMP */
/* One screen pixel watched from another thread: how many distinct colors
 * it shows while a window appears or disappears.  The compositor's fade
 * steps through several blends; no fade jumps straight from the
 * background to the window's color (owner field recording 2026-11-13). */
static volatile LONG g_pw_on;
static POINT g_pw_pt;
static COLORREF g_pw_seen[64];
static volatile LONG g_pw_n;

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

static HANDLE pw_start(POINT pt)
{
    g_pw_pt = pt;
    g_pw_n = 0;
    g_pw_on = 1;
    return CreateThread(NULL, 0, pixel_watch, NULL, 0, NULL);
}

static int pw_stop(HANDLE th)
{
    g_pw_on = 0;
    WaitForSingleObject(th, 2000);
    CloseHandle(th);
    return (int)g_pw_n;
}

static void shot(HWND w, const char *name)
{
    const char *dir = getenv("HKSTAT_SHOT");
    char path[MAX_PATH];
    RECT r;
    HDC sdc, dc;
    HBITMAP bm;
    BITMAPINFOHEADER bi;
    BITMAPFILEHEADER bf;
    void *bits;
    FILE *f;
    int cx, cy;
    if (!dir || !w) return;
    GetWindowRect(w, &r);
    cx = r.right - r.left; cy = r.bottom - r.top;
    sdc = GetDC(NULL);
    dc = CreateCompatibleDC(sdc);
    memset(&bi, 0, sizeof bi);
    bi.biSize = sizeof bi; bi.biWidth = cx; bi.biHeight = cy; bi.biPlanes = 1; bi.biBitCount = 24;
    bm = CreateDIBSection(dc, (BITMAPINFO *)&bi, DIB_RGB_COLORS, &bits, NULL, 0);
    SelectObject(dc, bm);
    BitBlt(dc, 0, 0, cx, cy, sdc, r.left, r.top, SRCCOPY);
    GdiFlush();
    bi.biSizeImage = (DWORD)(((cx * 3 + 3) & ~3) * cy);
    memset(&bf, 0, sizeof bf);
    bf.bfType = 0x4D42; bf.bfOffBits = sizeof bf + sizeof bi; bf.bfSize = bf.bfOffBits + bi.biSizeImage;
    snprintf(path, sizeof path, "%s/%s", dir, name);
    if ((f = fopen(path, "wb")) != NULL) {
        fwrite(&bf, sizeof bf, 1, f); fwrite(&bi, sizeof bi, 1, f); fwrite(bits, bi.biSizeImage, 1, f);
        fclose(f);
    }
    DeleteObject(bm);
    DeleteDC(dc);
    ReleaseDC(NULL, sdc);
}

static void pump(void)
{
    MSG msg;
    int i;
    for (i = 0; i < 20; i++) {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        Sleep(20);
    }
}

int main(int argc, char **argv)
{
    static const WORD full[]   = { 1400, 1450, 1500, 2 };
    static const WORD nobar[]  = { 1400, 2 };
    HWND parent, st, other, top;
    HDC mdc;
    HBRUSH b;
    WNDCLASSA wc;
    RECT wr;
    POINT o = { 0, 0 };

    if (argc < 2) return 2;
    g_real_hl = GetSysColor(COLOR_HIGHLIGHT);
    if (!LoadLibraryA(argv[1])) { printf("load failed %lu\n", GetLastError()); return 2; }

    ZeroMemory(&wc, sizeof wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hbrBackground = (HBRUSH)(COLOR_DESKTOP + 1);
    wc.lpszClassName = "HkStatParent";
    RegisterClassA(&wc);
    parent = CreateWindowExA(0, "HkStatParent", "hkstat", WS_POPUP | WS_VISIBLE,
                             50, 50, 700, 400, NULL, NULL, wc.hInstance, NULL);

    st = CreateDialogIndirectParamA(GetModuleHandleA(NULL),
            make(WS_CHILD | WS_CAPTION | DS_MODALFRAME | WS_VISIBLE, "Setup", full, 4),
            parent, dproc, 0);
    check(st != NULL, "status-shaped dialog created");
    check(GetPropA(st, "IS3X86_StatusProc") != NULL, "status window recognized (subclassed)");

    b = (HBRUSH)SendMessageA(st, WM_CTLCOLORDLG, (WPARAM)GetDC(st), (LPARAM)st);
    check(brush_is_c0(b), "WM_CTLCOLORDLG -> #C0C0C0 brush");

    mdc = CreateCompatibleDC(NULL);
    b = (HBRUSH)SendMessageA(st, WM_CTLCOLORSTATIC, (WPARAM)mdc, (LPARAM)GetDlgItem(st, 1400));
    check(brush_is_c0(b) && GetBkColor(mdc) == RGB(0xC0, 0xC0, 0xC0),
          "WM_CTLCOLORSTATIC -> #C0C0C0 brush and background");
    DeleteDC(mdc);

    {   /* BCM_GETIDEALSIZE exists only in the Common Controls 6 button */
        SIZE sz = { 0, 0 };
        HWND other6;
        check(!SendMessageA(GetDlgItem(st, 2), BCM_GETIDEALSIZE, 0, (LPARAM)&sz),
              "status dialog's Cancel is the classic (unthemed) button");
        other6 = CreateDialogIndirectParamA(GetModuleHandleA(NULL),
                make(WS_CHILD | WS_CAPTION | DS_MODALFRAME, "Setup", nobar, 2), parent, dproc, 0);
        sz.cx = sz.cy = 0;
        check(other6 && !SendMessageA(GetDlgItem(other6, 2), BCM_GETIDEALSIZE, 0, (LPARAM)&sz),
              "other dialog's Cancel classic too (no visual styles since 2026-11-14)");
        DestroyWindow(other6);
    }

    mdc = CreateCompatibleDC(NULL);
    b = (HBRUSH)SendMessageA(st, WM_CTLCOLORBTN, (WPARAM)mdc, (LPARAM)GetDlgItem(st, 2));
    check(brush_is_c0(b), "WM_CTLCOLORBTN (Cancel corners) -> #C0C0C0 brush");
    DeleteDC(mdc);

    check(GetPropA(GetDlgItem(st, 2), "IS3X86_BtnProc") && btn_win95(GetDlgItem(st, 2)),
          "status Cancel drawn Windows 95");
    check(GetSysColor(COLOR_BTNFACE) == RGB(0xC0, 0xC0, 0xC0),
          "engine image's GetSysColor(COLOR_BTNFACE) -> #C0C0C0 (bitmap frames)");
    check(GetSysColor(COLOR_BTNSHADOW) == RGB(0x80, 0x80, 0x80) &&
          GetSysColor(COLOR_3DLIGHT) == RGB(0xDF, 0xDF, 0xDF) &&
          GetSysColor(COLOR_3DDKSHADOW) == RGB(0, 0, 0) &&
          GetSysColor(COLOR_BTNHIGHLIGHT) == RGB(0xFF, 0xFF, 0xFF),
          "engine image's 3D edge colors -> Windows 95 (ISBarCls gauge edge)");
    {
        typedef DWORD (WINAPI *gsc_t)(int);
        gsc_t real = (gsc_t)(void (*)(void))GetProcAddress(GetModuleHandleA("user32.dll"), "GetSysColor");
        check(GetSysColor(COLOR_WINDOW) == real(COLOR_WINDOW), "other system colors untouched");
    }

    other = CreateDialogIndirectParamA(GetModuleHandleA(NULL),
            make(WS_CHILD | WS_CAPTION | DS_MODALFRAME, "Setup", nobar, 2), parent, dproc, 0);
    check(other && !GetPropA(other, "IS3X86_StatusProc"), "dialog without 1450/1500 untouched");

    /* Captionless variant (10301 / 10302 / 10311 / 10312: WS_CHILD | DS_SETFONT). */
    {
        HWND nc = CreateDialogIndirectParamA(GetModuleHandleA(NULL),
                make(WS_CHILD | WS_VISIBLE, "", full, 4), parent, dproc, 0);  /* no font block */
        check(nc && GetPropA(nc, "IS3X86_StatusProc"), "captionless status dialog recognized");
        b = nc ? (HBRUSH)SendMessageA(nc, WM_CTLCOLORDLG, 0, (LPARAM)nc) : NULL;
        check(brush_is_c0(b), "captionless: WM_CTLCOLORDLG -> #C0C0C0 brush");
        check(nc && (GetWindowLongA(nc, GWL_STYLE) & WS_CAPTION) == 0,
              "captionless: style keeps no caption");
        DestroyWindow(nc);
    }

    top = CreateDialogIndirectParamA(GetModuleHandleA(NULL),
            make(WS_POPUP | WS_CAPTION | DS_MODALFRAME, "Setup", full, 4), NULL, dproc, 0);
    check(top && !GetPropA(top, "IS3X86_StatusProc"), "top-level (non-child) dialog untouched");

    /* Caption pixel: redraw the frame, then sample the caption strip. */
    RedrawWindow(st, NULL, NULL, RDW_FRAME | RDW_INVALIDATE | RDW_UPDATENOW);
    pump();
    if (GetWindowRect(st, &wr) && ClientToScreen(st, &o)) {
        HDC wdc = GetWindowDC(st);
        int bx = o.x - wr.left, cy = (o.y - wr.top + bx) / 2;
        COLORREF c = GetPixel(wdc, (wr.right - wr.left) - bx - 4, cy);
        ReleaseDC(st, wdc);
        if (c == CLR_INVALID) printf("skip caption pixel: not readable here\n");
        else check(c == RGB(0x00, 0x00, 0x80), "caption strip painted #000080");
        {   /* the status window: 3 px dialog frame, 19 navy rows + separator
             * (owner's Windows 95 Netscape Gold setup screenshot) */
            HDC sdc = GetDC(NULL);
            int dpi = sdc ? GetDeviceCaps(sdc, LOGPIXELSY) : 96;
            if (sdc) ReleaseDC(NULL, sdc);
            printf("  status frame %d, frame + caption %d (dpi %d)\n", bx, (int)(o.y - wr.top), dpi);
            check(bx == MulDiv(3, dpi, 96) && o.y - wr.top == MulDiv(3, dpi, 96) + MulDiv(20, dpi, 96),
                  "status window: Windows 95 border and caption height");
        }
    }

    /* Wizard dialogs: top-level, default class, from a module other than
     * the engine image (the is3x86.dll handle stands in for _ISRES.DLL). */
    {
        static const WORD btn[] = { 1400, 2 };
        HINSTANCE res = GetModuleHandleA(argv[1]);
        HWND d;
        INT_PTR rv;
        WNDCLASSA cc;

        d = CreateDialogIndirectParamA(res,
                make(WS_POPUP | WS_CAPTION | DS_MODALFRAME, "Welcome", btn, 2), parent, dproc, 0);
        check(d && brush_is_c0((HBRUSH)SendMessageA(d, WM_CTLCOLORDLG, 0, (LPARAM)d)),
              "wizard dialog: WM_CTLCOLORDLG -> #C0C0C0");
        mdc = CreateCompatibleDC(NULL);
        check(d && brush_is_c0((HBRUSH)SendMessageA(d, WM_CTLCOLORSTATIC, (WPARAM)mdc,
                                                    (LPARAM)GetDlgItem(d, 1400))) &&
              GetBkColor(mdc) == RGB(0xC0, 0xC0, 0xC0),
              "wizard dialog: WM_CTLCOLORSTATIC -> #C0C0C0 brush and background");
        DeleteDC(mdc);
        check(d && is_classic(GetDlgItem(d, 2)), "wizard dialog: classic (unthemed) button");
        check(d && GetPropA(GetDlgItem(d, 2), "IS3X86_BtnProc") && btn_win95(GetDlgItem(d, 2)),
              "wizard dialog: push button drawn Windows 95 (#C0C0C0 face, black/#808080 edge)");
        check(d && !GetPropA(d, "IS3X86_StatusProc"), "wizard dialog: not treated as status");
        DestroyWindow(d);

        d = CreateDialogIndirectParamA(GetModuleHandleA(NULL),
                make(WS_POPUP | WS_CAPTION | DS_MODALFRAME, "About InstallShield", btn, 2),
                parent, dproc, 0);
        check(d && is_classic(GetDlgItem(d, 2)) &&
              brush_is_c0((HBRUSH)SendMessageA(d, WM_CTLCOLORDLG, 0, (LPARAM)d)) &&
              GetPropA(GetDlgItem(d, 2), "IS3X86_BtnProc") && btn_win95(GetDlgItem(d, 2)),
              "engine-image dialog (About): gray, Windows 95 button (2026-11-14)");
        DestroyWindow(d);

        g_red = CreateSolidBrush(RGB(0xFF, 0, 0));
        d = CreateDialogIndirectParamA(res,
                make(WS_POPUP | WS_CAPTION | DS_MODALFRAME, "Own colors", btn, 2), parent, ownproc, 0);
        check(d && (HBRUSH)SendMessageA(d, WM_CTLCOLORDLG, 0, (LPARAM)d) == g_red,
              "procedure that colors itself keeps its brush");
        DestroyWindow(d);

        ZeroMemory(&cc, sizeof cc);
        cc.lpfnWndProc = DefDlgProcA;
        cc.style = CS_GLOBALCLASS;          /* found from any module, as BWCC's is */
        cc.cbWndExtra = DLGWINDOWEXTRA;
        cc.hInstance = GetModuleHandleA(NULL);
        cc.lpszClassName = "HkCustomDlg";
        RegisterClassA(&cc);
        g_class = "HkCustomDlg";
        d = CreateDialogIndirectParamA(res,
                make(WS_POPUP | WS_CAPTION | DS_MODALFRAME, "BWCC-like", btn, 2), parent, dproc, 0);
        g_class = NULL;
        check(d && !brush_is_c0((HBRUSH)SendMessageA(d, WM_CTLCOLORDLG, 0, (LPARAM)d)) &&
              !GetPropA(GetDlgItem(d, 2), "IS3X86_BtnProc"),
              "custom-class dialog (BorDlg-like) left alone, not gray");
        DestroyWindow(d);

        rv = DialogBoxIndirectParamA(res,
                make(WS_POPUP | WS_CAPTION | DS_MODALFRAME, "Exit Setup", btn, 2), parent, modalproc, 0);
        check(rv == 7 && g_modal_grey && g_modal_classic,
              "modal DialogBoxIndirectParamA: gray and classic, result passed through");
    }

    /* Captioned child windows from CreateWindowExA (ISTWinCls's style,
     * 3.00.117 0x46E958): Windows 95 title bar; others untouched. */
    {
        WNDCLASSA tw;
        HWND cw, plain, toplvl, host;
        ZeroMemory(&tw, sizeof tw);
        tw.lpfnWndProc = DefWindowProcA;
        tw.hInstance = GetModuleHandleA(NULL);
        tw.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        tw.lpszClassName = "ISTWinCls";
        RegisterClassA(&tw);
        host = CreateWindowExA(0, "HkStatParent", "host", WS_POPUP | WS_VISIBLE,
                               60, 60, 400, 260, NULL, NULL, tw.hInstance, NULL);
        cw = CreateWindowExA(0, "ISTWinCls", "Read Me", 0x40000000 | 0x04FD0000 | WS_VISIBLE,
                             20, 20, 320, 180, host, NULL, tw.hInstance, NULL);
        plain = CreateWindowExA(0, "ISTWinCls", "", WS_CHILD | WS_BORDER | WS_VISIBLE,
                                20, 220, 100, 50, parent, NULL, tw.hInstance, NULL);
        toplvl = CreateWindowExA(0, "ISTWinCls", "Top", WS_OVERLAPPEDWINDOW,
                                 0, 0, 200, 100, NULL, NULL, tw.hInstance, NULL);
        RedrawWindow(cw, NULL, NULL, RDW_FRAME | RDW_INVALIDATE | RDW_UPDATENOW);
        pump();
        check(cw && GetPropA(cw, "IS3X86_CapProc"), "captioned child window (ISTWinCls style) hooked");
        if (cw) {
            RECT cr;
            POINT co = { 0, 0 };
            HDC wdc = GetWindowDC(cw);
            int bx, top2;
            GetWindowRect(cw, &cr);
            ClientToScreen(cw, &co);
            bx = co.x - cr.left;
            top2 = co.y - cr.top;
            check(GetPixel(wdc, 180, (bx + top2) / 2) == RGB(0, 0, 0x80) &&
                  GetPixel(wdc, 1, (cr.bottom - cr.top) / 2) == RGB(0xFF, 0xFF, 0xFF) &&
                  GetPixel(wdc, bx - 2, (cr.bottom - cr.top) / 2) == RGB(0xC0, 0xC0, 0xC0) &&
                  GetPixel(wdc, cr.right - cr.left - 1, cr.bottom - cr.top - 1) == RGB(0, 0, 0),
                  "captioned child: navy title bar and Windows 95 frame");
            ReleaseDC(cw, wdc);
            /* This shape (3.00.117's text viewer) has window scroll bars, which
             * w95box's own frame leaves to user32: today's caption height stays,
             * overpainted navy as before (2026-11-15). */
            printf("  child frame %d, frame + caption %d\n", bx, top2);
            check(!GetPropA(cw, "IS3X86_FrameProc"),
                  "captioned child with scroll bars: frame left to user32");
        }
        {   /* the same child without scroll bars: Windows 95 geometry,
             * 4 px thick frame + 19 navy rows + separator at this dpi */
            HWND c2 = CreateWindowExA(0, "ISTWinCls", "Child", 0x40000000 | 0x04CD0000 | WS_VISIBLE,
                                      20, 20, 320, 180, host, NULL, tw.hInstance, NULL);
            RECT r2;
            POINT o2 = { 0, 0 };
            HDC sdc = GetDC(NULL);
            int dpi = sdc ? GetDeviceCaps(sdc, LOGPIXELSY) : 96;
            if (sdc) ReleaseDC(NULL, sdc);
            pump();
            if (c2 && GetWindowRect(c2, &r2) && ClientToScreen(c2, &o2)) {
                printf("  child (no scroll bars) frame %ld, frame + caption %ld (dpi %d)\n",
                       (long)(o2.x - r2.left), (long)(o2.y - r2.top), dpi);
                check(o2.x - r2.left == MulDiv(4, dpi, 96) &&
                      o2.y - r2.top == MulDiv(4, dpi, 96) + MulDiv(20, dpi, 96),
                      "captioned child: Windows 95 border and caption height");
            } else {
                check(0, "captioned child (no scroll bars) created");
            }
            if (c2) DestroyWindow(c2);
        }
        check(plain && !GetPropA(plain, "IS3X86_CapProc"), "child without caption untouched");
        check(toplvl && !GetPropA(toplvl, "IS3X86_CapProc"), "top-level captioned window (DWM) untouched");
        DestroyWindow(toplvl);
        DestroyWindow(plain);
        DestroyWindow(cw);
        DestroyWindow(host);
    }

    /* Optional: the real _isres.dll status dialogs via CreateDialogParamA
     * (template parsed from the resource, DS_SETFONT included). */
    if (argc > 2) {
        static const int ids[] = { 10300, 10301, 10302, 10303, 10311, 10312, 10313,
                                   10103, 10205, 12029 };
        HMODULE res = LoadLibraryExA(argv[2], NULL, LOAD_LIBRARY_AS_DATAFILE);
        unsigned k;
        check(res != NULL, "_isres.dll loaded as data");
        for (k = 0; res && k < sizeof ids / sizeof ids[0]; k++) {
            char what[96];
            SIZE sz = { 0, 0 };
            HWND d = CreateDialogParamA(res, MAKEINTRESOURCEA(ids[k]), parent, dproc, 0);
            int want = ids[k] >= 10301 && ids[k] <= 10313;   /* status windows */
            HWND c = d ? GetDlgItem(d, 2) : NULL;
            if (!d) { printf("skip DIALOG %d: not created (%lu)\n", ids[k], GetLastError()); continue; }
            /* 10302 / 10312 have no Cancel (statics 1400/1450/1500/1501 only) */
            sprintf(what, "DIALOG %d %s", ids[k], !want ? "wizard: gray, classic Cancel" :
                    c ? "grayed, classic Cancel" : "grayed (no Cancel)");
            if (want)
                check(GetPropA(d, "IS3X86_StatusProc") &&
                      (!c || !SendMessageA(c, BCM_GETIDEALSIZE, 0, (LPARAM)&sz)), what);
            else
                check(!GetPropA(d, "IS3X86_StatusProc") &&
                      brush_is_c0((HBRUSH)SendMessageA(d, WM_CTLCOLORDLG, 0, (LPARAM)d)) &&
                      (!c || is_classic(c)), what);
            DestroyWindow(d);
        }

        /* 12012 (captionless WS_DLGFRAME message box): Windows 95 frame. */
        if (res) {
            HWND d = CreateDialogParamA(res, MAKEINTRESOURCEA(12012), NULL, dproc, 0);
            if (d) {
                RECT wr;
                HDC wdc;
                ShowWindow(d, SW_SHOWNA);
                RedrawWindow(d, NULL, NULL, RDW_FRAME | RDW_INVALIDATE | RDW_UPDATENOW);
                pump();
                GetWindowRect(d, &wr);
                wdc = GetWindowDC(d);
                check(GetPropA(d, "IS3X86_DlgWnd") &&
                      GetPixel(wdc, 1, 1) == RGB(0xFF, 0xFF, 0xFF) &&
                      GetPixel(wdc, 2, 2) == RGB(0xC0, 0xC0, 0xC0) &&
                      GetPixel(wdc, wr.right - wr.left - 1, wr.bottom - wr.top - 1) == RGB(0, 0, 0) &&
                      GetPixel(wdc, wr.right - wr.left - 2, wr.bottom - wr.top - 2) == RGB(0x80, 0x80, 0x80),
                      "DIALOG 12012: Windows 95 dialog frame (no near-white band)");
                ReleaseDC(d, wdc);
                DestroyWindow(d);
            }
        }

        /* 12029 (license): the multi-line edit's scroll bar. */
        if (res) {
            HWND d = CreateDialogParamA(res, MAKEINTRESOURCEA(12029), NULL, dproc, 0);
            HWND e = NULL, c;
            static char big[4000];
            int n;
            for (n = 0; n < 60; n++) strcat(big, "Line of license text for the scroll bar test.\r\n");
            for (c = d ? GetWindow(d, GW_CHILD) : NULL; c; c = GetWindow(c, GW_HWNDNEXT)) {
                char cls[16];
                if (GetClassNameA(c, cls, sizeof cls) && !lstrcmpiA(cls, "Edit") &&
                    (GetWindowLongA(c, GWL_STYLE) & WS_VSCROLL)) e = c;
            }
            if (e) {
                SCROLLBARINFO s;
                RECT wr;
                HDC wdc;
                SetWindowTextA(e, big);
                ShowWindow(d, SW_SHOWNA);
                RedrawWindow(d, NULL, NULL, RDW_FRAME | RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
                pump();
                memset(&s, 0, sizeof s);
                s.cbSize = sizeof s;
                GetScrollBarInfo(e, OBJID_VSCROLL, &s);
                GetWindowRect(e, &wr);
                wdc = GetWindowDC(e);
                {
                    int x = s.rcScrollBar.left - wr.left, y = s.rcScrollBar.top - wr.top;
                    COLORREF t1 = GetPixel(wdc, x + 3, y + s.dxyLineButton + s.xyThumbBottom - s.xyThumbTop + 20);
                    COLORREF t2 = GetPixel(wdc, x + 4, y + s.dxyLineButton + s.xyThumbBottom - s.xyThumbTop + 20);
                    check(GetPropA(e, "IS3X86_CtlProc") &&
                          GetPixel(wdc, x + 2, y + 2) == RGB(0xC0, 0xC0, 0xC0) &&
                          GetPixel(wdc, x + 1, y + 1) == RGB(0xFF, 0xFF, 0xFF) &&
                          t1 != t2 &&
                          (t1 == RGB(0xFF, 0xFF, 0xFF) || t1 == RGB(0xC0, 0xC0, 0xC0)) &&
                          (t2 == RGB(0xFF, 0xFF, 0xFF) || t2 == RGB(0xC0, 0xC0, 0xC0)),
                          "DIALOG 12029: license scroll bar Windows 95 (gray arrow, white/gray track dither)");
                }
                ReleaseDC(e, wdc);
                {   /* is3x86.dll's own tracking loop (2026-11-13): the edit
                     * follows a thumb drag and a held down arrow */
                    int cx = s.rcScrollBar.left + (s.rcScrollBar.right - s.rcScrollBar.left) / 2;
                    int ty = s.rcScrollBar.top + s.xyThumbTop + 2;
                    POINT c = { cx, ty + 30 };
                    LRESULT first;
                    ScreenToClient(e, &c);
                    SendMessageA(e, EM_LINESCROLL, 0, -1000);
                    PostMessageA(e, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(c.x, c.y));
                    PostMessageA(e, WM_LBUTTONUP, 0, MAKELPARAM(c.x, c.y));
                    SendMessageA(e, WM_NCLBUTTONDOWN, HTVSCROLL, MAKELPARAM(cx, ty));
                    first = SendMessageA(e, EM_GETFIRSTVISIBLELINE, 0, 0);
                    check(first > 0 && GetCapture() != e, "DIALOG 12029: license text follows a thumb drag");
                    SendMessageA(e, EM_LINESCROLL, 0, -1000);
                    PostMessageA(e, WM_LBUTTONUP, 0, 0);
                    SendMessageA(e, WM_NCLBUTTONDOWN, HTVSCROLL,
                                 MAKELPARAM(cx, s.rcScrollBar.bottom - s.dxyLineButton / 2));
                    check(SendMessageA(e, EM_GETFIRSTVISIBLELINE, 0, 0) == 1,
                          "DIALOG 12029: down arrow click scrolls one line");
                }
                {   /* selected text: Windows 95 navy (owner 2026-11-13) */
                    RECT cr;
                    HDC edc;
                    int x, y, navy = 0, now = 0;
                    COLORREF cur = real_hl();   /* this exe's own GetSysColor is patched */
                    SendMessageA(e, EM_LINESCROLL, 0, -1000);
                    SetFocus(e);
                    SendMessageA(e, EM_SETSEL, 0, -1);
                    RedrawWindow(e, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
                    GetClientRect(e, &cr);
                    edc = GetDC(e);
                    for (y = 0; y < cr.bottom && y < 40; y++)
                        for (x = 0; x < cr.right; x++) {
                            COLORREF px = GetPixel(edc, x, y);
                            if (px == RGB(0, 0, 0x80)) navy++;
                            else if (px == cur) now++;
                        }
                    ReleaseDC(e, edc);
                    check(navy > 0 && now == 0, "DIALOG 12029: selected license text Windows 95 navy");
                }
                {   /* fast drag-select, then the focus moves to a newly
                     * opened window and back (owner field report: a brief
                     * flicker of today's highlight in both cases) */
                    HWND other_w;
                    int k;
                    SetFocus(e);
                    SendMessageA(e, EM_SETSEL, 0, 0);
                    PostMessageA(e, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(4, 4));
                    for (k = 1; k <= 12; k++)
                        PostMessageA(e, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(4 + 15 * k, 4 + 3 * k));
                    PostMessageA(e, WM_LBUTTONUP, 0, MAKELPARAM(184, 40));
                    pump();
                    other_w = CreateWindowExA(0, "STATIC", "other dialog", WS_POPUP | WS_VISIBLE | WS_CAPTION,
                                              40, 40, 200, 80, NULL, NULL, NULL, NULL);
                    SetForegroundWindow(other_w);
                    SetFocus(other_w);
                    pump();
                    SetForegroundWindow(d);
                    SetFocus(e);
                    pump();
                    DestroyWindow(other_w);
                    pump();
                }
            } else {
                printf("skip DIALOG 12029: no scrolling edit\n");
            }
            if (d) DestroyWindow(d);
        }

        /* 12030 / 12007 (Start Copying Files, Information): both scroll
         * bars, so also the size box corner. */
        if (res) {
            static const int tx[] = { 12030, 12007 };
            unsigned q;
            for (q = 0; q < 2; q++) {
                HWND d = CreateDialogParamA(res, MAKEINTRESOURCEA(tx[q]), NULL, dproc, 0);
                HWND e = d ? GetDlgItem(d, 301) : NULL;
                char what[96];
                if (!e) { printf("skip DIALOG %d: no text box\n", tx[q]); if (d) DestroyWindow(d); continue; }
                SetWindowTextA(e, "Line one\r\nLine two\r\nLine three\r\nLine four\r\nLine five\r\n"
                                  "Line six\r\nLine seven\r\nLine eight\r\nLine nine\r\nLine ten\r\n"
                                  "Line eleven\r\nLine twelve\r\nLine thirteen\r\nLine fourteen\r\n"
                                  "Line fifteen\r\nLine sixteen\r\nLine seventeen\r\nLine eighteen\r\n");
                ShowWindow(d, SW_SHOWNA);
                RedrawWindow(d, NULL, NULL, RDW_FRAME | RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
                pump();
                {
                    SCROLLBARINFO v, hz;
                    RECT wr;
                    HDC wdc = GetWindowDC(e);
                    memset(&v, 0, sizeof v);  v.cbSize = sizeof v;
                    memset(&hz, 0, sizeof hz); hz.cbSize = sizeof hz;
                    GetScrollBarInfo(e, OBJID_VSCROLL, &v);
                    GetScrollBarInfo(e, OBJID_HSCROLL, &hz);
                    GetWindowRect(e, &wr);
                    sprintf(what, "DIALOG %d: text box scroll bars and corner Windows 95", tx[q]);
                    check(GetPropA(e, "IS3X86_CtlProc") &&
                          GetPixel(wdc, v.rcScrollBar.left - wr.left + 2, v.rcScrollBar.top - wr.top + 2) == RGB(0xC0, 0xC0, 0xC0) &&
                          GetPixel(wdc, hz.rcScrollBar.left - wr.left + 2, hz.rcScrollBar.top - wr.top + 2) == RGB(0xC0, 0xC0, 0xC0) &&
                          GetPixel(wdc, v.rcScrollBar.left - wr.left + 3, hz.rcScrollBar.top - wr.top + 3) == RGB(0xC0, 0xC0, 0xC0),
                          what);
                    ReleaseDC(e, wdc);
                }
                DestroyWindow(d);
            }
        }
    }

    {   /* plain user32 list box in a gray wizard dialog: selection navy
         * (owner 2026-11-13); the list comes from the template, as the
         * wizard's component lists do */
        static WORD lb[256];
        WORD *p;
        DLGTEMPLATE *t = (DLGTEMPLATE *)lb;
        DLGITEMTEMPLATE *it;
        HWND d, l;
        int q, fade_in = 0, fade_cov = 0;
        POINT fade_pt = { 0, 0 };
        HWND backdrop = NULL;
        /* q = 0: another module's instance, a gray wizard dialog; q = 1:
         * a custom-class dialog (BorDlg-like), which is left alone -- its
         * selection must keep today's color (the engine's About box
         * played this part until it went gray, 2026-11-14) */
        for (q = 0; q < 2; q++) {
            memset(lb, 0, sizeof lb);
            t->style = WS_POPUP | WS_CAPTION | DS_MODALFRAME | DS_SETFONT;
            t->cdit = 2;
            t->x = 10; t->y = 10; t->cx = 160; t->cy = 90;
            p = (WORD *)(t + 1);
            *p++ = 0;                                           /* menu */
            if (q) p = put_str(p, "HkCustomDlg"); else *p++ = 0;  /* class */
            p = put_str(p, q ? "Custom class (left alone)" : "Select Components");
            *p++ = 8;
            p = put_str(p, "MS Sans Serif");
            p = (WORD *)(((ULONG_PTR)p + 3) & ~(ULONG_PTR)3);
            it = (DLGITEMTEMPLATE *)p;
            it->style = WS_CHILD | WS_VISIBLE | WS_BORDER | WS_VSCROLL | WS_TABSTOP | LBS_NOTIFY;
            it->x = 8; it->y = 8; it->cx = 140; it->cy = 60;
            it->id = 401;
            p = (WORD *)(it + 1);
            *p++ = 0xFFFF; *p++ = 0x0083;
            *p++ = 0; *p++ = 0;
            /* a plain WS_BORDER edit (no client edge, no scroll bars), as
             * converted 16-bit templates have */
            p = (WORD *)(((ULONG_PTR)p + 3) & ~(ULONG_PTR)3);
            it = (DLGITEMTEMPLATE *)p;
            it->style = WS_CHILD | WS_VISIBLE | WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL;
            it->x = 8; it->y = 72; it->cx = 140; it->cy = 12;
            it->id = 402;
            p = (WORD *)(it + 1);
            *p++ = 0xFFFF; *p++ = 0x0081;
            *p++ = 0; *p++ = 0;
            d = CreateDialogIndirectParamA(GetModuleHandleA("user32.dll"),
                                           (LPCDLGTEMPLATEA)lb, NULL, dproc, 0);
            l = d ? GetDlgItem(d, 401) : NULL;
            if (l) {
                RECT r;
                HDC ldc;
                int x, y, navy = 0, now = 0, k;
                COLORREF cur = real_hl();
                for (k = 0; k < 12; k++) SendMessageA(l, LB_ADDSTRING, 0, (LPARAM)"Program Files");
                SendMessageA(l, LB_SETCURSEL, 1, 0);
                {   /* appearing: watch a navy point of the selected row, over a
                     * plain white backdrop window so the change is visible */
                    HANDLE th;
                    MSG pm;
                    DWORD t0;
                    RECT dr;
                    GetWindowRect(d, &dr);
                    SetWindowPos(d, NULL, 400, 300, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                    if (!backdrop)
                        backdrop = CreateWindowExA(WS_EX_TOOLWINDOW, "STATIC", "", WS_POPUP | WS_VISIBLE | SS_WHITERECT,
                                                   380, 280, dr.right - dr.left + 40, dr.bottom - dr.top + 40,
                                                   NULL, NULL, NULL, NULL);
                    SetWindowPos(backdrop, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
                    UpdateWindow(backdrop);
                    SendMessageA(l, LB_GETITEMRECT, 1, (LPARAM)&r);
                    fade_pt.x = r.right - 4; fade_pt.y = (r.top + r.bottom) / 2;   /* navy, past the text */
                    ClientToScreen(l, &fade_pt);
                    th = pw_start(fade_pt);
                    Sleep(40);
                    ShowWindow(d, SW_SHOW);
                    for (t0 = GetTickCount(); GetTickCount() - t0 < 400; Sleep(5))
                        while (PeekMessageA(&pm, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&pm);
                    fade_in = pw_stop(th);
                    fade_cov = !ours(fade_pt);
                }
                SetForegroundWindow(d);
                SetFocus(l);
                {   /* focus / shortcut cues: always shown in the gray dialog */
                    LRESULT ud = SendMessageA(d, WM_QUERYUISTATE, 0, 0), ul = SendMessageA(l, WM_QUERYUISTATE, 0, 0);
                    if (getenv("HKSTAT_FADE")) printf("     %s ui state: dialog %lx, list %lx\n", q ? "custom" : "gray", (long)ud, (long)ul);
                    if (!q) check(!(ud & (UISF_HIDEFOCUS | UISF_HIDEACCEL)) && !(ul & (UISF_HIDEFOCUS | UISF_HIDEACCEL)),
                                  "gray dialog: focus rectangles and shortcut underlines not hidden");
                }
                RedrawWindow(d, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
                pump();
                SendMessageA(l, LB_GETITEMRECT, 1, (LPARAM)&r);
                ldc = GetDC(l);
                for (y = r.top; y < r.bottom; y++)
                    for (x = r.left; x < r.right; x++) {
                        COLORREF px = GetPixel(ldc, x, y);
                        if (px == RGB(0, 0, 0x80)) navy++;
                        else if (px == cur) now++;
                    }
                ReleaseDC(l, ldc);
                shot(d, q ? "lb_custom.bmp" : "lb_grey.bmp");
                if (!q)
                    check(GetPropA(d, "IS3X86_GreyDlgProc") && navy > 0 && now == 0,
                          "plain list box in a gray dialog: selection Windows 95 navy");
                if (!q) {   /* painted into a memory DC, as during fast scrolling */
                    RECT cr;
                    HDC wdc = GetDC(l), mdc = CreateCompatibleDC(wdc);
                    HBITMAP bm, ob;
                    int mnavy = 0, mnow = 0;
                    GetClientRect(l, &cr);
                    bm = CreateCompatibleBitmap(wdc, cr.right, cr.bottom);
                    ob = (HBITMAP)SelectObject(mdc, bm);
                    SendMessageA(l, WM_PRINTCLIENT, (WPARAM)mdc, PRF_CLIENT | PRF_ERASEBKGND);
                    for (y = r.top; y < r.bottom; y++)
                        for (x = r.left; x < r.right; x++) {
                            COLORREF px = GetPixel(mdc, x, y);
                            if (px == RGB(0, 0, 0x80)) mnavy++;
                            else if (px == cur) mnow++;
                        }
                    SelectObject(mdc, ob);
                    DeleteObject(bm);
                    DeleteDC(mdc);
                    ReleaseDC(l, wdc);
                    check(mnavy > 0 && mnow == 0,
                          "plain list box painted off-screen (fast scrolling): selection navy");
                }
                else
                    check(!GetPropA(d, "IS3X86_GreyDlgProc") && navy == 0 && now > 0,
                          "list box in a non-gray dialog (custom class): today's highlight kept");
                {   /* the WS_BORDER edit's selection */
                    HWND ed = GetDlgItem(d, 402);
                    RECT er;
                    HDC edc;
                    int en = 0, et = 0;
                    if (ed) {
                        SetWindowTextA(ed, "C:\\Program Files\\Setup");
                        SetFocus(ed);
                        SendMessageA(ed, EM_SETSEL, 0, -1);
                        RedrawWindow(ed, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
                        pump();
                        GetClientRect(ed, &er);
                        edc = GetDC(ed);
                        for (y = 0; y < er.bottom; y++)
                            for (x = 0; x < er.right; x++) {
                                COLORREF px = GetPixel(edc, x, y);
                                if (px == RGB(0, 0, 0x80)) en++;
                                else if (px == cur) et++;
                            }
                        ReleaseDC(ed, edc);
                        if (!q) check(en > 0 && et == 0, "WS_BORDER edit in a gray dialog: selection Windows 95 navy");
                        else    check(en == 0 && et > 0, "edit in a non-gray dialog: today's highlight kept");
                    }
                }
            } else {
                check(0, "list box test dialog created");
            }
            if (d) {   /* disappearing: the same pixel */
                HANDLE th = pw_start(fade_pt);
                MSG pm;
                DWORD t0;
                int fade_out;
                Sleep(40);
                DestroyWindow(d);
                for (t0 = GetTickCount(); GetTickCount() - t0 < 400; Sleep(5))
                    while (PeekMessageA(&pm, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&pm);
                fade_out = pw_stop(th);
                if (getenv("HKSTAT_FADE"))
                    printf("     %s dialog: %d colors appearing, %d disappearing\n", q ? "custom" : "gray",
                           fade_in, fade_out);
                if (!q) {   /* 2..3 colors: white, then navy (no blends between) */
                    if (fade_cov) skip("gray dialog fade checks");
                    else {
                        check(fade_in >= 2 && fade_in <= 3, "gray dialog appears without the compositor fade");
                        check(fade_out >= 2 && fade_out <= 3, "gray dialog disappears without the compositor fade");
                    }
                }
            }
        }
        if (backdrop) DestroyWindow(backdrop);
    }

    /* Choose Destination Location (owner field report 2026-11-14, Nick
     * Tunes: the push buttons were missing until hovered).  The real
     * _isres.dll dialogs, shown as gray wizard dialogs; every visible
     * push button must be on screen, Windows 95 drawn: white top-left
     * edge (at 0,0, or 1,1 inside a default button's black frame). */
    if (argc > 2) {
        HMODULE res = LoadLibraryExA(argv[2], NULL, LOAD_LIBRARY_AS_DATAFILE);
        static const int dest_ids[] = { 12005, 10201 };
        unsigned q;
        for (q = 0; q < sizeof dest_ids / sizeof dest_ids[0]; q++) {
            HWND d = CreateDialogParamA(res, MAKEINTRESOURCEA(dest_ids[q]), NULL, dproc, 0);
            HWND c;
            int seen = 0, drawn = 0, covered = 0;
            char what[128];
            MSG pm;
            DWORD t0;
            HDC sdc;
            if (!d) { printf("skip DIALOG %d: not created\n", dest_ids[q]); continue; }
            SetWindowPos(d, HWND_TOP, 60, 60, 0, 0, SWP_NOSIZE | SWP_SHOWWINDOW);
            SetForegroundWindow(d);
            for (t0 = GetTickCount(); GetTickCount() - t0 < 300; Sleep(5))
                while (PeekMessageA(&pm, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&pm);
            sdc = GetDC(NULL);
            for (c = GetWindow(d, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
                char cls[16];
                RECT br;
                LONG bs;
                if (!IsWindowVisible(c) || !GetClassNameA(c, cls, sizeof cls) || lstrcmpiA(cls, "Button")) continue;
                bs = GetWindowLongA(c, GWL_STYLE) & BS_TYPEMASK;
                if (bs != BS_PUSHBUTTON && bs != BS_DEFPUSHBUTTON) continue;
                GetWindowRect(c, &br);
                seen++;
                { POINT cp; cp.x = br.left + 1; cp.y = br.top + 1; if (!ours(cp)) covered++; }
                if (GetPixel(sdc, br.left, br.top) == RGB(0xFF, 0xFF, 0xFF) ||
                    GetPixel(sdc, br.left + 1, br.top + 1) == RGB(0xFF, 0xFF, 0xFF))
                    drawn++;
                else if (getenv("HKSTAT_FADE")) {
                    char t[32] = "";
                    GetWindowTextA(c, t, sizeof t);
                    printf("     DIALOG %d button [%s] not drawn: %06lx %06lx\n", dest_ids[q], t,
                           (unsigned long)GetPixel(sdc, br.left, br.top), (unsigned long)GetPixel(sdc, br.left + 1, br.top + 1));
                }
            }
            ReleaseDC(NULL, sdc);
            sprintf(what, "DIALOG %d (Choose Destination Location): all %d push buttons drawn", dest_ids[q], seen);
            if (covered) skip(what); else check(seen > 0 && drawn == seen, what);
            DestroyWindow(d);
        }
    }

    DestroyWindow(top);
    DestroyWindow(other);
    DestroyWindow(st);
    DestroyWindow(parent);
    if (g_skips) printf("(%d check group(s) skipped: covered by another program)\n", g_skips);
    printf("%s (%d failure%s)\n", fails ? "FAILED" : "PASSED", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
