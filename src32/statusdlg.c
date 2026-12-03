#include "statusdlg.h"
#include "gauge.h"
#include "bgbitmap.h"
#include "setupres.h"
#include "w95box.h"
#include "tbar.h"
#include "fgtrace.h"

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Lifetime of DIALOG 7500, as the original runs it (seg1 0x389A-0x4458):
 *
 *  sub_389A  [0xDD2] = EnableStatusDlg (bit 0); loads the package's
 *            setup.bmp / setup16.bmp (bgbitmap.c, sub_4458) -> bit 1; with
 *            neither bit there is no dialog at all.  Otherwise it creates
 *            the dialog -- hidden when only the bitmap is wanted, so -cx,
 *            LOGOCLOSE and the bitmap's lifetime still follow it -- then
 *            the bitmap window (sub_475C), places both (sub_3AB8: bitmap
 *            centered and the dialog in the bottom-right corner, sub_45A6;
 *            no bitmap: dialog centered) and shows the bitmap, then the
 *            dialog (sub_3AEC).  The dialog's WM_DESTROY (0x3D12) hides and
 *            destroys the bitmap window.
 *  sub_389A  creates the dialog, registers LOGO_MSG_LOGOCLOSE_30 ->
 *            [0xDC0] and LOGO_MSG_LOGOSTATUS_30 -> [0xDC2], and (via
 *            sub_3B4E) records three deadlines from GetTickCount:
 *              [0xDC6] now + min(atol(STRING 7111 "2000"), 30000)
 *              [0xDCA] now + 120000                      fail-safe
 *              [0xDCE] now + 30000                       cancel grace
 *            then SetTimer(hDlg, 1001, 1000ms).
 *  dlgproc   0x3BD6:
 *    LOGO_MSG_LOGOCLOSE_30  [0xDD8] = 1; sub_43FE(h, 0, 1): busy-wait to
 *                           [0xDC6], then DestroyWindow
 *    LOGO_MSG_LOGOSTATUS_30 sub_42E0(h, wParam, lParam): adds lParam to
 *                           the progress count and moves gauge 7301.
 *                           (CORRECTION 2026-11-12: this note used to
 *                           say "no-op, neither control exists in
 *                           DIALOG 7500".  Both are created at run time
 *                           by sub_3DC4 at WM_INITDIALOG.)
 *    WM_INITDIALOG          sub_3DC4: an ISBarCls gauge (gauge.c),
 *                           "LgoStatusWin" id 7301, laid exactly over the
 *                           SS_BLACKFRAME 7250, which is then hidden;
 *                           font = 7250's, text on, navy bar, white text.
 *                           Also replaces icon 7001 with an animated
 *                           LgoBitmapCls window 7201 (icons 7001.. while
 *                           LoadIcon succeeds, next frame every >90 ms on
 *                           progress, redrawing only the (22,20)-(30,25)
 *                           patch: sub_4250 / sub_42E0 / sub_4B4E, in
 *                           bgbitmap.c is3_lgoicon_*; ported 2026-11-15).
 *
 * Progress (sub_3A62 / sub_3A86 / sub_42E0):
 *    total  [0xDE4] = 2 * size(_SETUP*.LIB) + sum of every container
 *                     member's compressed size (sub_25EC, sub_3032)
 *    done   [0xDE8] += delta, from the container decompressor's callback
 *                     (0x1E44, compressed bytes) and from the engine's
 *                     LOGOSTATUS broadcasts (its own decompression, then
 *                     1000000 to finish)
 *    gauge  SendMessage(7301, 0x491, (WORD)(done*100/total), 0), long
 *           signed arithmetic; nothing is counted while the gauge does
 *           not exist.
 *    WM_TIMER               past [0xDCA] -> destroy; [0xDD8] and past
 *                           [0xDC6] -> destroy
 *    IDCANCEL / SC_CLOSE    sub_43FE(h, 1, 0): destroy only once past
 *                           [0xDCE] or once the engine has been started
 *                           ([0xDDC], set by sub_3A46(1) after sub_196C)
 *
 * The engine (INSTALL.EXE 0x4049BF, 0x4019A9, 0x420E2E) sends
 * SendMessageA((HWND)-1, LOGO_MSG_LOGOCLOSE_30, 0, 0) -- a broadcast --
 * once its own window is up.  That is what keeps the dialog on screen
 * "until fully handed off", and it is why the launcher passes -cx only
 * when the dialog exists.
 *
 * Deviations, each deliberate:
 *  - The busy-wait inside the LOGOCLOSE handler holds the engine's
 *    SendMessage until the dialog is gone: the engine's first window
 *    comes after it (the engine sends LOGOCLOSE as its script starts,
 *    v116 0x420DFA, before the script shows anything).  The port holds
 *    the reply the same way but keeps pumping messages (hold_minshow);
 *    is3x86.dll sends LOGOCLOSE to this process's windows synchronously
 *    (x86redir.c logo_broadcast).  Delivered without a waiting sender, a
 *    one-shot timer closes the dialog at the same deadline instead.
 *  - The original has no process handle (WinExec), so a dead engine left
 *    the dialog up until the 120 s fail-safe.  The port closes it when
 *    the engine process exits (is3_status_wait_engine).
 *  - The launcher's own progress is credited per extracted member (its
 *    whole compressed size) rather than per decompressor chunk: blast.c
 *    explodes a member in one call.  Same total, coarser steps.
 *
 * Resources: DIALOG 7500, ICON 7001 and STRING 7111 come from the
 * package's own _SETUP.DLL, as in the original (setupres.c; owner
 * decision 2026-11-12).  Only ICON 7001 has a fallback, SETUP.EXE's own
 * (the original's too).  The launchers carry no DIALOG 7500 or STRING
 * 7111 (owner decision 2026-11-13: the original has none and builds the
 * dialog from _SETUP.DLL alone): an unparsable _SETUP.DLL, or one
 * without DIALOG 7500, gives no dialog, as the original's
 * CreateDialogParam failing would; a missing one is Error 103 (main.c). */

#define LOGO_TIMER_ID     1001    /* SetTimer at 0x3BCC */
#define LOGO_TIMER_MS     1000
#define LOGO_MINSHOW_ID   1002    /* port: replaces the busy-wait */
#define LOGO_FAILSAFE_MS  120000UL /* 0x1D4C0 */
#define LOGO_GRACE_MS     30000UL  /* 0x7530 */
#define LOGO_MINSHOW_STR  7111     /* "2000" */

static HWND  g_dlg;
static int   g_cancel;
static int   g_enabled;
static int   g_started;            /* [0xDDC] */
static int   g_close_req;          /* [0xDD8] */
static UINT  g_msg_close;          /* [0xDC0] */
static UINT  g_msg_status;         /* [0xDC2] */
static DWORD g_t0;
static DWORD g_minshow;
static long  g_total;              /* [0xDE4] */
static long  g_done;               /* [0xDE8] */
static char  g_name[0x94];         /* dialog param block + 0xA: AppName */
static int   g_flags;              /* [0xDD2]: 1 dialog visible, 2 bitmap */
static HWND  g_bmp;                /* [0xDE0], the LgoBitmapWin popup */
static int   g_tray;               /* [0x134A] == 1 || [0x12E0] */
static const DLGTEMPLATE *g_tmpl;  /* the template DIALOG 7500 came from */
static int   g_pkgres;             /* resources from the package's DLL */
static HICON g_icon;               /* ours to destroy (package icon) */
static HBRUSH g_face;              /* Windows 95 face brush (port deviation) */
static COLORREF g_face_c;

/* PORT DEVIATION (owner field report 2026-11-13, Full Tilt): text with
 * "%s" instead of "%P".  Full Tilt's and RDL1's _SETUP.DLL (1995-06-11,
 * 9728 bytes) say "Setup is preparing the %s Wizard ..."; they pair with
 * InstallSHIELD Launcher SE v2.1, whose sub_3FAE fills that %s with
 * "InstallShield" (FINDINGS "%s in control 101").  v116 never runs its
 * own copy of that routine ([0x133C] is always 0), so under v116 the %s
 * would show literally.  The port fills it as the package's own
 * launcher did.  sub_3FAE wsprintfs the whole text; here only text whose
 * every '%' is the one "%s" is filled, so a stray directive cannot read
 * a missing argument. */
static void fill_product_name(HWND t, const char *text)
{
    char out[0x200 + 16];
    const char *p;
    int n = 0;

    for (p = text; *p; p = CharNextA(p))
        if (*p == '%') {
            if (p[1] != 's' || ++n > 1) return;
            p++;
        }
    if (n != 1) return;
    wsprintfA(out, text, "InstallShield");
    SetWindowTextA(t, out);
}

/* sub_4BA2: the first "%P" / "%p" in control 101's text becomes "%s",
 * filled with [Startup] AppName plus a space (the space only when the
 * name is non-empty).  Without %P the text is left alone.  Buffers 0x200
 * as in the original.  Note the scan: after a '%' that is not followed
 * by P/p it resumes from the character after the '%'. */
static void apply_publisher(HWND h)
{
    HWND t = GetDlgItem(h, 101);
    char buf[0x200], out[0x200 + 0x94];
    char *p;
    int found = 0;

    if (!t) return;
    GetWindowTextA(t, buf, (int)sizeof buf);
    p = buf;
    while (*p) {
        if (*p == '%') {
            p++;
            if (*p == 'P' || *p == 'p') {
                *p = 's';
                found = 1;
                break;
            }
            if (!*p) break;
        }
        p = CharNextA(p);
    }
    if (!found) {
        fill_product_name(t, buf);
        return;
    }
    if (g_name[0]) lstrcatA(g_name, " ");           /* ds:0x0EE6 */
    /* Security deviation (2026-11-14): the original wsprintfs the whole
     * text with the name as the one argument.  The text is the package's
     * own (DIALOG 7500 in _SETUP.DLL), so any other directive in it would
     * read a missing argument, or pad past the end of out[].  Here the
     * one %s gets the name and "%%" becomes "%"; everything else is
     * copied as it stands.  Same result for any well-formed text. */
    {
        const char *q = buf;
        size_t n = 0;
        int used = 0;
        while (*q && n + 1 < sizeof out) {
            if (q[0] == '%' && q[1] == '%') { out[n++] = '%'; q += 2; continue; }
            if (!used && q[0] == '%' && q[1] == 's') {
                const char *v = g_name;
                while (*v && n + 1 < sizeof out) out[n++] = *v++;
                used = 1;
                q += 2;
                continue;
            }
            out[n++] = *q++;
        }
        out[n] = '\0';
    }
    SetWindowTextA(t, out);
}

/* 16-bit dialog units.
 *
 * PORT DEVIATION (owner request, 2026-11-12): match the 16-bit original
 * as it renders under OTVDM.  Glyphs are identical, but a 16-bit dialog
 * is laid out with a wider horizontal unit: 7 px per 4 DLU at 96 dpi
 * against Win32's 6 (Win32 averages the dialog font's alphabet: MS Sans
 * Serif 8 gives 6.21).  Measured on the owner's screenshot: window 198
 * DLU -> 347 px client (353 with frame), gauge frame 146 DLU -> 256 px at
 * x 38 DLU -> 67 px; the vertical unit (13 px per 8 DLU) is the same in
 * both.  The rule that reproduces every measurement is: horizontal unit
 * = the System font's tmAveCharWidth, vertical = the dialog font's
 * tmHeight.  Empirical, not traced in Win16 USER.
 *
 * Re-lays-out the dialog and every control from the template's own DLU
 * values (g_tmpl: DIALOG 7500, Win32 DLGTEMPLATE format, from the
 * package's _SETUP.DLL or this module). */
static const BYTE *skip_sz_or_ord(const BYTE *p)
{
    const WORD *w = (const WORD *)(const void *)p;
    if (*w == 0xFFFF) return p + 4;
    while (*w) w++;
    return (const BYTE *)(w + 1);
}

static void win16_layout(HWND h)
{
    const BYTE *p = (const BYTE *)(const void *)g_tmpl;
    const DLGTEMPLATE *dt = g_tmpl;
    TEXTMETRICA tm;
    HDC dc;
    HFONT f, old;
    int bx, by, k;
    RECT r;

    /* DLGTEMPLATEEX (only possible in a 32-bit _SETUP.DLL): leave it. */
    if (!p || *(const DWORD *)(const void *)p == 0xFFFF0001UL) return;

    dc = GetDC(h);
    if (!dc) return;
    old = (HFONT)SelectObject(dc, GetStockObject(SYSTEM_FONT));
    GetTextMetricsA(dc, &tm);
    bx = tm.tmAveCharWidth;
    f = (HFONT)SendMessageA(h, WM_GETFONT, 0, 0);
    if (f) SelectObject(dc, f);
    GetTextMetricsA(dc, &tm);
    by = tm.tmHeight;
    SelectObject(dc, old);
    ReleaseDC(h, dc);
    if (bx <= 0 || by <= 0) return;

    /* Dialog: client = cx, cy in 16-bit units, framed by its own style. */
    r.left = 0; r.top = 0;
    r.right  = MulDiv(dt->cx, bx, 4);
    r.bottom = MulDiv(dt->cy, by, 8);
    AdjustWindowRectEx(&r, (DWORD)GetWindowLongA(h, GWL_STYLE), FALSE,
                       (DWORD)GetWindowLongA(h, GWL_EXSTYLE));
    SetWindowPos(h, NULL, 0, 0, r.right - r.left, r.bottom - r.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

    /* Items: header, then menu, class, title, [font], DWORD-aligned. */
    p += sizeof(DLGTEMPLATE);
    p = skip_sz_or_ord(p);
    p = skip_sz_or_ord(p);
    p = skip_sz_or_ord(p);
    if (dt->style & DS_SETFONT) {
        p += 2;
        p = skip_sz_or_ord(p);
    }
    for (k = 0; k < dt->cdit; k++) {
        const DLGITEMTEMPLATE *it;
        HWND c;
        p = (const BYTE *)(((ULONG_PTR)p + 3) & ~(ULONG_PTR)3);
        it = (const DLGITEMTEMPLATE *)(const void *)p;
        c = GetDlgItem(h, it->id);
        if (c)
            SetWindowPos(c, NULL, MulDiv(it->x, bx, 4), MulDiv(it->y, by, 8),
                         MulDiv(it->cx, bx, 4), MulDiv(it->cy, by, 8),
                         SWP_NOZORDER | SWP_NOACTIVATE);
        p += sizeof(DLGITEMTEMPLATE);
        p = skip_sz_or_ord(p);                       /* class */
        p = skip_sz_or_ord(p);                       /* title */
        {   /* creation data: a size WORD that includes itself, or 0 */
            WORD cd = *(const WORD *)(const void *)p;
            p += cd ? cd : 2;
        }
    }
}

/* sub_3DC4, the gauge half (0x3EB6-0x3FA8). */
static void create_gauge(HWND h)
{
    HWND frame = GetDlgItem(h, IS3_ID_STATUS), g;
    RECT r;
    POINT p;
    HFONT f;

    if (!IsWindow(frame)) return;
    GetWindowRect(frame, &r);
    p.x = r.left;
    p.y = r.top;
    ScreenToClient(h, &p);
    g = CreateWindowA(IS3_GAUGE_CLASS, IS3_GAUGE_TITLE, WS_CHILD,
                      p.x, p.y, r.right - r.left, r.bottom - r.top,
                      h, (HMENU)(ULONG_PTR)IS3_ID_GAUGE,
                      GetModuleHandleA(NULL), NULL);
    if (!g) return;
    /* The SS_BLACKFRAME answers NULL, so the gauge paints in the DC's
     * default System font.  That is what the original shows too: its
     * "72 %" under OTVDM is pixel-identical to SYSTEM_FONT. */
    f = (HFONT)SendMessageA(frame, WM_GETFONT, 0, 0);
    SendMessageA(g, WM_SETFONT, (WPARAM)f, 0);
    SendMessageA(g, IS3_GM_SHOWTEXT,   0, 1);
    SendMessageA(g, IS3_GM_SETBARCLR,  0, 0x00800000L);
    SendMessageA(g, IS3_GM_SETTEXTCLR, 0, 0x00FFFFFFL);
    ShowWindow(frame, SW_HIDE);
    ShowWindow(g, SW_SHOW);
    UpdateWindow(g);
}

/* sub_42E0, the gauge half (0x42E0-0x434E). */
static void advance(HWND h, long delta)
{
    HWND g = GetDlgItem(h, IS3_ID_GAUGE);
    WORD pct = 0;

    if (g && IsWindow(g)) {
        g_done = (long)((unsigned long)g_done + (unsigned long)delta);
        if (g_total) {
            /* 0x7028 / 0x7066: 32-bit signed multiply (wrapping) and
             * divide; only the low word of the quotient is sent. */
            long prod = (long)((unsigned long)g_done * 100UL);
            pct = (WORD)((unsigned long)(prod / g_total) & 0xFFFFUL);
        }
        SendMessageA(g, IS3_GM_SETPOS, (WPARAM)pct, 0);
        /* PORT ADDITION (owner 2026-11-17): the same step on the
         * dialog's taskbar button, Windows 7 on (tbar.c). */
        tbar_direct(h, pct > 100 ? 100 : (int)pct);
    }
    /* 0x434E: the animated icon steps whether or not the gauge exists. */
    is3_lgoicon_step(GetDlgItem(h, IS3_ID_LGOICON));
}

/* sub_4250: icons 7001.. (at most 20) while LoadIcon succeeds, each
 * looked up as sub_5158 does: the package's _SETUP.DLL first, else
 * SETUP.EXE's own -- the package's stub (Magaya's carries a later icon;
 * owner field round 3, 2026-11-16), else this module's, which has the
 * original's 7001 only.  Returns the count; owned[i] marks the package's
 * icons (ours to destroy). */
static int load_icons(HICON *icons, unsigned char *owned)
{
    int n = 0;

    while (n < IS3_LGO_MAXICONS) {
        unsigned id = IS3_ID_ICON + (unsigned)n;
        HICON ic = NULL;
        owned[n] = 0;
        if (g_pkgres) {
            ic = is3_setupres_icon(id, GetSystemMetrics(SM_CXICON),
                                   GetSystemMetrics(SM_CYICON));
            if (ic) owned[n] = 1;
        }
        if (!ic) {
            ic = is3_setupres_stub_icon(id, GetSystemMetrics(SM_CXICON),
                                        GetSystemMetrics(SM_CYICON));
            if (ic) owned[n] = 1;
        }
        if (!ic)
            ic = LoadIconA(GetModuleHandleA(NULL), (LPCSTR)(ULONG_PTR)id);
        if (!ic) break;
        icons[n++] = ic;
    }
    return n;
}

/* sub_3DC4 0x3DF9..0x3EB6: the animated icon over 7001.  Returns 0 only
 * when CreateWindow failed, in which case the original returns from
 * sub_3DC4 before the gauge (0x3E89 -> 0x3DE6); kept. */
static int create_icon(HWND h)
{
    HICON icons[IS3_LGO_MAXICONS];
    unsigned char owned[IS3_LGO_MAXICONS];
    HWND s = GetDlgItem(h, IS3_ID_ICON), w;
    RECT r;
    POINT p;
    int n, i;

    if (!s || !IsWindow(s)) return 1;           /* 0x3E11: on to the gauge */
    GetWindowRect(s, &r);
    p.x = r.left;
    p.y = r.top;
    ScreenToClient(h, &p);
    n = load_icons(icons, owned);
    if (!n) return 1;                           /* 0x3E48 */

    /* The first frame is also the dialog's title-bar icon (the port did
     * this before the animation was ported; unchanged). */
    SendMessageA(h, WM_SETICON, ICON_SMALL, (LPARAM)icons[0]);
    SendMessageA(h, WM_SETICON, ICON_BIG,   (LPARAM)icons[0]);

    w = is3_lgoicon_create(GetModuleHandleA(NULL), h, p.x, p.y,
                           icons, owned, n);
    if (!w) {
        /* The original leaks them; the port keeps the first for the
         * title bar until WM_NCDESTROY and frees the rest. */
        for (i = 1; i < n; i++) if (owned[i]) DestroyIcon(icons[i]);
        if (owned[0]) g_icon = icons[0];
        return 0;
    }
    ShowWindow(s, SW_HIDE);
    ShowWindow(w, SW_SHOW);
    UpdateWindow(w);
    return 1;
}

static DWORD elapsed(void) { return GetTickCount() - g_t0; }

static void logo_close(HWND h)
{
    FT_NOTE("DIALOG 7500 closing");
    if (IsWindow(h)) DestroyWindow(h);
    FT_NOTE("DIALOG 7500 destroyed");
}

/* sub_4554: center on the primary monitor, the way the original does it
 * at 0x4565: GetSystemMetrics(SM_CXSCREEN) / (SM_CYSCREEN) then
 * SetWindowPos with SWP_NOSIZE | SWP_NOZORDER (flags 0x5).  Used for the
 * dialog when there is no background bitmap, and for the bitmap.
 *
 * The dialog template's own 72,53 origin is a 1996 absolute position
 * for a 640x480 screen; left alone it lands near the top-left of a
 * modern display.  The original never relied on it either -- it
 * repositioned in code, which is why DS_CENTER is absent from the
 * template style (0x80C000C0). */
static void centre_on_screen(HWND h)
{
    RECT r;
    int sw, sh, w, d;

    if (!GetWindowRect(h, &r)) return;
    w  = r.right - r.left;
    d  = r.bottom - r.top;
    sw = GetSystemMetrics(SM_CXSCREEN);
    sh = GetSystemMetrics(SM_CYSCREEN);
    if (sw <= 0 || sh <= 0) return;

    SetWindowPos(h, NULL, (sw - w) / 2, (sh - d) / 2, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER);
}

/* sub_45A6: the dialog's place when a background bitmap is up -- the
 * bottom-right corner, inset by 1/30 of the screen, or, when the shell
 * has a taskbar (Win95, or system.ini's shell is EXPLORER.EXE, and
 * Shell_TrayWnd exists), by 1/70 of the screen less the taskbar. */
static void bottom_right(HWND h)
{
    RECT r, s, t, i, tmp;
    int w, d, div = 30, sw, sh, x, y;
    HWND tray;

    if (!GetWindowRect(h, &r)) return;
    w = r.right - r.left;
    d = r.bottom - r.top;
    SetRect(&s, 0, 0, GetSystemMetrics(SM_CXSCREEN),
            GetSystemMetrics(SM_CYSCREEN));
    if (g_tray) {
        tray = FindWindowA("Shell_TrayWnd", NULL);    /* ds:0x0EB1 */
        if (IsWindow(tray)) {
            div = 70;
            GetWindowRect(tray, &t);
            IntersectRect(&i, &t, &s);
            tmp = s;
            SubtractRect(&s, &tmp, &i);
        }
    }
    sw = s.right - s.left;
    sh = s.bottom - s.top;
    x = sw - sw / div - w + s.left;
    y = sh - sh / div - d + s.top;
    SetWindowPos(h, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
}

/* IDCANCEL / SC_CLOSE.  Before the engine starts the port keeps its
 * existing behavior (abort the extraction).  After, it follows sub_43FE
 * with a=1: [0xDDC] is set, so the dialog is simply dismissed. */
static void user_close(HWND h)
{
    if (g_started) logo_close(h);
    else           g_cancel = 1;
}

/* sub_43FE(h, 0, 1) under LOGOCLOSE: hold the reply until the minimum
 * display time is up, so the engine, blocked in its SendMessage, shows
 * nothing of its own until the dialog is gone (owner field round 2,
 * SimCity 2000 demo: its background came up over the dialog).  The
 * original spins on GetTickCount; this keeps the dialog painted and its
 * icon animated meanwhile.  Returns once the time is up, the dialog is
 * gone (Cancel, the fail-safe) or a WM_QUIT came by (reposted). */
static void hold_minshow(HWND h)
{
    static int busy;
    if (busy) return;
    busy = 1;
    while (IsWindow(h) && elapsed() < g_minshow) {
        MSG m;
        (void)MsgWaitForMultipleObjects(0, NULL, FALSE, g_minshow - elapsed(), QS_ALLINPUT);
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT) {
                PostQuitMessage((int)m.wParam);
                busy = 0;
                return;
            }
            if (!IsWindow(h) || !IsDialogMessageA(h, &m)) {
                TranslateMessage(&m);
                DispatchMessageA(&m);
            }
        }
    }
    busy = 0;
}

static INT_PTR CALLBACK dlgproc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (g_msg_close && msg == g_msg_close) {
        FT_NOTE(InSendMessage() ? "LOGOCLOSE received (sent)" : "LOGOCLOSE received (posted)");
        g_close_req = 1;
        if (elapsed() < g_minshow) {
            if (InSendMessage()) {
                hold_minshow(h);             /* the engine waits for this */
            } else {
                /* Posted or notified (no engine waiting): the 2026-11-12
                 * timer, so the launcher's loop is not held. */
                SetTimer(h, LOGO_MINSHOW_ID, g_minshow - elapsed(), NULL);
                return TRUE;
            }
        }
        if (IsWindow(h)) logo_close(h);
        return TRUE;
    }
    if (g_msg_status && msg == g_msg_status) {
        advance(h, (long)lp);         /* sub_42E0(h, wParam, lParam) */
        return TRUE;
    }

    switch (msg) {
    case WM_INITDIALOG:
        /* Placement is sub_3AB8's, after CreateDialog (is3_status_show). */
        win16_layout(h);
        /* sub_3DC4, in its order: control 101's text (sub_4BA2), the
         * animated icon over 7001 (icons 7001.. from the package's
         * _SETUP.DLL, else SETUP.EXE's own 7001 -- the package's stub's,
         * else ours; copies that name their
         * icons SETUP_ICON1/2 show SETUP.EXE's, one frame), the gauge. */
        apply_publisher(h);
        if (create_icon(h))
            create_gauge(h);
        return TRUE;

    case WM_TIMER:
        if (wp == LOGO_MINSHOW_ID) {
            KillTimer(h, LOGO_MINSHOW_ID);
            logo_close(h);
        } else if (wp == LOGO_TIMER_ID) {
            if (elapsed() > LOGO_FAILSAFE_MS)
                logo_close(h);
            else if (g_close_req && elapsed() > g_minshow)
                logo_close(h);
        }
        return TRUE;

    /* PORT DEVIATION (owner request 2026-11-13), cosmetic: the Windows 95
     * face behind the dialog and its text and icon, as on the engine's
     * dialogs (the original left this to today's near-white default).
     * The title bar is DWM's and stays; High Contrast keeps the system
     * colors (is3_w95_face). */
    case WM_CTLCOLORDLG:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN: {
        COLORREF c = is3_w95_face();
        if (c != GetSysColor(COLOR_BTNFACE) || g_face) {
            if (g_face && g_face_c != c) { DeleteObject(g_face); g_face = NULL; }
            if (!g_face) { g_face = CreateSolidBrush(c); g_face_c = c; }
            if (g_face) {
                if (msg != WM_CTLCOLORDLG) SetBkColor((HDC)wp, c);
                return (INT_PTR)g_face;
            }
        }
        return FALSE;
    }

    case WM_COMMAND:
        if (LOWORD(wp) == IDCANCEL) { user_close(h); return TRUE; }
        return FALSE;

    case WM_CLOSE:
        user_close(h);
        return TRUE;

    case WM_DESTROY:
        /* 0x3D12: the background bitmap goes with the dialog. */
        if (g_bmp && IsWindow(g_bmp)) {
            ShowWindow(g_bmp, SW_HIDE);
            DestroyWindow(g_bmp);
        }
        g_bmp = NULL;
        KillTimer(h, LOGO_TIMER_ID);
        KillTimer(h, LOGO_MINSHOW_ID);
        if (h == g_dlg) g_dlg = NULL;
        return FALSE;

    case WM_NCDESTROY:
        /* The controls are gone; the package icon can go too. */
        if (g_icon) { DestroyIcon(g_icon); g_icon = NULL; }
        if (g_face) { DeleteObject(g_face); g_face = NULL; }
        return FALSE;
    }
    return FALSE;
}

void is3_status_show(int create, int show, const char *app_name,
                     const char *pkg_dir, int tray_aware)
{
    HINSTANCE inst = GetModuleHandleA(NULL);
    HBITMAP hbm = NULL;
    HPALETTE hpal = NULL;
    char buf[16], used[MAX_PATH];
    long ms;
    int rc;

    /* sub_389A 0x38D6: lstrcpy(block + 0xA, AppName). */
    lstrcpynA(g_name, app_name ? app_name : "", 0x92);

    g_enabled = 0;
    g_cancel = 0;
    g_started = 0;
    g_close_req = 0;
    g_done = 0;
    g_bmp = NULL;
    g_tray = tray_aware;
    if (!create) return;                      /* "-s": sub_389A not called */

    /* sub_389A: [0xDD2] bit 0 is EnableStatusDlg. */
    g_flags = show ? 1 : 0;

    /* sub_389A 0x392E / 0x3931: ISBarCls, then LgoBitmapCls. */
    is3_gauge_register(inst);
    is3_bgbmp_register(inst);

    /* sub_389A 0x3956: the background bitmap, before the dialog. */
    rc = is3_bgbmp_load(pkg_dir ? pkg_dir : "", &hbm, &hpal,
                        used, sizeof used);
    if (rc == 0 && hbm) g_flags |= 2;
    if (!g_flags) return;                     /* neither: no dialog at all */

    /* sub_389A registers both messages before creating the dialog. */
    g_msg_close  = RegisterWindowMessageA("LOGO_MSG_LOGOCLOSE_30");
    g_msg_status = RegisterWindowMessageA("LOGO_MSG_LOGOSTATUS_30");

    /* The package's _SETUP.DLL holds the dialog's resources. */
    {
        char why[128];
        int bits = is3_setupres_open(pkg_dir ? pkg_dir : "", why, sizeof why);
        g_pkgres = bits != 0;
        g_tmpl = g_pkgres ? is3_setupres_dialog(IS3_DLG_BOOTSTRAP) : NULL;
    }

    /* sub_3B4E: minimum display time from STRING 7111, capped at 30 s. */
    ms = 2000;
    if (g_pkgres && is3_setupres_string(LOGO_MINSHOW_STR, buf, sizeof buf) > 0)
        ms = atol(buf);
    if (ms < 0 || (unsigned long)ms > LOGO_GRACE_MS) ms = (long)LOGO_GRACE_MS;
    g_minshow = (DWORD)ms;

    g_dlg = g_tmpl ? CreateDialogIndirectParamA(inst, g_tmpl, NULL,
                                                dlgproc, 0)
                   : NULL;
    if (!g_dlg) {                             /* degrade silently */
        if (hbm)  DeleteObject(hbm);
        if (hpal) DeleteObject(hpal);
        return;
    }
    w95_no_fade(g_dlg);                       /* closes with the bitmap, at once */
    w95_frame_hook(g_dlg);                    /* Windows 95 title bar */
    g_enabled = 1;                            /* [0x12F0] != 0, even hidden */

    /* sub_475C: the bitmap window owns hbm / hpal from here on. */
    if (g_flags & 2) {
        g_bmp = is3_bgbmp_create(inst, hbm, hpal, g_dlg);
        if (!g_bmp) {
            g_flags ^= 2;
            DeleteObject(hbm);
            if (hpal) DeleteObject(hpal);
        }
    }

    /* sub_3AB8: placement. */
    if (g_flags & 2) {
        centre_on_screen(g_bmp);
        if (g_flags & 1) bottom_right(g_dlg);
    } else if (g_flags & 1) {
        centre_on_screen(g_dlg);
    }

    g_t0  = GetTickCount();
    SetTimer(g_dlg, LOGO_TIMER_ID, LOGO_TIMER_MS, NULL);

    /* sub_3AEC: bitmap first, then the dialog (or hide it). */
    if ((g_flags & 2) && IsWindow(g_bmp)) {
        ShowWindow(g_bmp, SW_SHOW);
        UpdateWindow(g_bmp);
    }
    if (g_flags & 1) {
        ShowWindow(g_dlg, SW_SHOW);
        UpdateWindow(g_dlg);
    } else {
        ShowWindow(g_dlg, SW_HIDE);
    }
#ifdef TB_DIAG
    is3_fgtrace_start(0);                     /* the engine's pid comes later (main.c) */
#endif
    /* RC53 (owner, Vista x64 RTM, 2026-11-23: started by a double-click on
     * the package's 16-bit stub, setup came up behind / minimized every
     * time, its background washed out (a 256-color screen gives the
     * palette to the program in front only); from cmd it came up in
     * front).  Started through NtVdm64 and the UAC relaunch, the launcher
     * can lose the right to the front that a double-click gives a
     * program; the original, never started that way, always came up in
     * front.  So once, as its first window shows, the launcher takes the
     * front if it does not have it (restored first if minimized), as the
     * uninstaller's prompts do (tbar_force_front, RC46). */
    {
        HWND first = (g_flags & 1) ? g_dlg : ((g_flags & 2) && IsWindow(g_bmp) ? g_bmp : NULL);
        HWND fg = GetForegroundWindow();
        DWORD fpid = 0;
        if (fg) GetWindowThreadProcessId(fg, &fpid);
        if (first && (IsIconic(first) || fpid != GetCurrentProcessId()))
            (void)tbar_force_front(first);
        FT_NOTE("launcher start-up front claim done");
        /* RC52z15 (owner, 10 x64 P5, WorldNet's SETUP.BMP): the bitmap
         * window is a window of its own (unowned, as the original's
         * LgoBitmapWin), and it showed first, so it took the start's
         * minimized / not-activated show and stayed behind while only the
         * dialog was brought up.  It comes up with the dialog, right
         * under it, as the original's did (both shown in front). */
        if (first == g_dlg && (g_flags & 2) && IsWindow(g_bmp)) {
            if (IsIconic(g_bmp)) ShowWindow(g_bmp, SW_SHOWNOACTIVATE);
            SetWindowPos(g_bmp, g_dlg, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
    }
    is3_status_pump();
}

int is3_status_active(void) { return g_enabled && g_dlg != NULL; }

/* sub_3A62 */
void is3_status_set_total(unsigned long total)
{
    g_total = (long)total;
}

/* sub_3A86: only while the dialog exists. */
void is3_status_step(unsigned long delta)
{
    if (!g_dlg || !IsWindow(g_dlg)) return;
    advance(g_dlg, (long)delta);
}

/* Pumps the whole thread's queue, dialog or not: the launcher's hidden
 * main window (mainwnd.c) is served from here too. */
int is3_status_pump(void)
{
    MSG m;
    while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) {
        if (g_dlg && IsDialogMessageA(g_dlg, &m)) continue;
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    return g_cancel;
}

int is3_status_cancelled(void) { return g_cancel; }

void is3_status_engine_started(void) { g_started = 1; }   /* sub_3A46(1) */

int is3_status_wait_engine(HANDLE proc, DWORD timeout_ms)
{
    DWORD t0 = GetTickCount();

    for (;;) {
        DWORD left = INFINITE, r;

        /* Sent messages (the engine's broadcast) are dispatched by the
         * PeekMessage inside the pump. */
        is3_status_pump();
        if (!g_dlg) return IS3_WAIT_CLOSED;

        if (timeout_ms != INFINITE) {
            DWORD el = GetTickCount() - t0;
            if (el >= timeout_ms) return IS3_WAIT_TIMEOUT;
            left = timeout_ms - el;
        }
        r = MsgWaitForMultipleObjects(1, &proc, FALSE, left, QS_ALLINPUT);
        if (r == WAIT_OBJECT_0)       return IS3_WAIT_EXITED;
        if (r == WAIT_OBJECT_0 + 1)   continue;
        if (r == WAIT_TIMEOUT)        return IS3_WAIT_TIMEOUT;
        return IS3_WAIT_EXITED;       /* WAIT_FAILED: do not spin */
    }
}

void is3_status_hide(void)
{
    if (g_dlg) { tbar_direct(g_dlg, -1); DestroyWindow(g_dlg); g_dlg = NULL; }
    g_enabled = 0;
}
