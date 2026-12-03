/* Harness: static text in is3x86.dll's gray windows keeps its color when
 * a mapped system color shares the text color's value.
 *
 * Owner field round 5 (2026-11-16): in a Sandbox session whose
 * COLOR_SCROLLBAR had become #000000, message-box and "Setup" status
 * texts were blank while the wizard pages drew: user32 sets a static's
 * default text color (COLOR_WINDOWTEXT, black) through its own GDI32
 * SetTextColor import, which is3x86.dll wraps (hl_SetTextColor ->
 * c95_color); black matched COLOR_SCROLLBAR and became Windows 95 #C0C0C0,
 * gray on the gray face.
 *
 * This exe plays the engine image like hkstat: it loads the DLL, shows a
 * status-shaped dialog (DIALOG 10303: statics 1400 / 1450 / 1500 +
 * Cancel), sets COLOR_SCROLLBAR to the window-text color for the run
 * (SetSysColors: session-wide, restored at exit, never saved), and counts
 * text-colored pixels inside static 1400.  "none" skips the DLL.
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o txtcol.exe txtcol_test.c -lgdi32
 * usage: txtcol <is3x86.dll | none>   (run on the desktop) */
#include <windows.h>
#include <stdio.h>
#include <string.h>

static int fails;
static int g_cover_seen;          /* a cover appeared for a dialog closed with no status window */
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

static WORD *put_str(WORD *p, const char *s)
{
    while (*s) *p++ = (WORD)(unsigned char)*s++;
    *p++ = 0;
    return p;
}

/* hkstat's template: child, caption "Setup", statics + Cancel (id 2). */
static LPCDLGTEMPLATEA make(DWORD style, const char *caption, const WORD *ids, int n)
{
    static WORD buf[1024];
    WORD *p;
    DLGTEMPLATE *t = (DLGTEMPLATE *)buf;
    int i;
    memset(buf, 0, sizeof buf);
    t->style = style;
    t->cdit = (WORD)n;
    t->x = 10; t->y = 10; t->cx = 210; t->cy = 67;
    p = (WORD *)(t + 1);
    *p++ = 0;
    *p++ = 0;
    p = put_str(p, caption);
    for (i = 0; i < n; i++) {
        DLGITEMTEMPLATE *it;
        p = (WORD *)(((ULONG_PTR)p + 3) & ~(ULONG_PTR)3);
        it = (DLGITEMTEMPLATE *)p;
        it->style = WS_CHILD | WS_VISIBLE | (ids[i] == 2 ? BS_PUSHBUTTON : SS_LEFT);
        it->x = 8; it->y = (short)(8 + 12 * i); it->cx = 190; it->cy = 10;
        it->id = ids[i];
        p = (WORD *)(it + 1);
        *p++ = 0xFFFF; *p++ = (WORD)(ids[i] == 2 ? 0x0080 : 0x0082);
        p = put_str(p, ids[i] == 2 ? "Cancel" : ids[i] == 1400 ? "MMMMMMMMMMMMMMMMMMMMMMMM" : "");
        *p++ = 0;
    }
    return (LPCDLGTEMPLATEA)buf;
}

/* A wizard-shaped gray dialog (popup, caption) with one EDIT (WS_BORDER,
 * as _ISRES.DLL's folder edits): the colors of its left border, 4 px. */
static LPCDLGTEMPLATEA make_edit(void)
{
    static WORD buf[512];
    WORD *p;
    DLGTEMPLATE *t = (DLGTEMPLATE *)buf;
    DLGITEMTEMPLATE *it;
    memset(buf, 0, sizeof buf);
    t->style = WS_POPUP | WS_CAPTION | DS_MODALFRAME | WS_VISIBLE;
    t->cdit = 2;
    t->x = 140; t->y = 40; t->cx = 200; t->cy = 60;
    p = (WORD *)(t + 1);
    *p++ = 0;
    *p++ = 0;
    p = put_str(p, "Edit");
    p = (WORD *)(((ULONG_PTR)p + 3) & ~(ULONG_PTR)3);
    it = (DLGITEMTEMPLATE *)p;
    it->style = WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL;
    it->x = 20; it->y = 20; it->cx = 150; it->cy = 12;
    it->id = 100;
    p = (WORD *)(it + 1);
    *p++ = 0xFFFF; *p++ = 0x0081;
    p = put_str(p, "The Learning Company");
    *p++ = 0;
    /* a drop-down list with no scroll bar (ISX 2's "Available Disk Space"
     * drive list, owner field round 5) */
    p = (WORD *)(((ULONG_PTR)p + 3) & ~(ULONG_PTR)3);
    it = (DLGITEMTEMPLATE *)p;
    it->style = WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST;
    it->x = 20; it->y = 36; it->cx = 60; it->cy = 70;
    it->id = 101;
    p = (WORD *)(it + 1);
    *p++ = 0xFFFF; *p++ = 0x0085;
    p = put_str(p, "");
    *p++ = 0;
    return (LPCDLGTEMPLATEA)buf;
}

static void edge(HWND e, COLORREF out[4])
{
    RECT r;
    HDC dc = GetDC(NULL);
    int i;
    GetWindowRect(e, &r);
    for (i = 0; i < 4; i++) out[i] = GetPixel(dc, r.left + i, (r.top + r.bottom) / 2);
    ReleaseDC(NULL, dc);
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

/* Pixels of color c in the on-screen rectangle of window w. */
static int count(HWND w, COLORREF c, int *total)
{
    RECT r;
    HDC dc = GetDC(NULL);
    int x, y, n = 0;
    *total = 0;
    GetWindowRect(w, &r);
    for (y = r.top; y < r.bottom; y++)
        for (x = r.left; x < r.right; x++) {
            POINT p = { x, y };
            HWND at = WindowFromPoint(p);
            DWORD pid = 0;
            if (at) GetWindowThreadProcessId(at, &pid);
            if (pid != GetCurrentProcessId()) continue;    /* someone else's window */
            (*total)++;
            if (GetPixel(dc, x, y) == c) n++;
        }
    ReleaseDC(NULL, dc);
    return n;
}

int main(int argc, char **argv)
{
    static const WORD full[] = { 1400, 1450, 1500, 2 };
    int use_dll, elems[1] = { COLOR_SCROLLBAR }, total, ink;
    COLORREF text, orig, vals[1];
    WNDCLASSA wc;
    HWND parent, st;
    char what[160];

    if (argc < 2) return 2;
    use_dll = lstrcmpiA(argv[1], "none") != 0;
    text = GetSysColor(COLOR_WINDOWTEXT);
    orig = GetSysColor(COLOR_SCROLLBAR);
    if (use_dll && !LoadLibraryA(argv[1])) { printf("load failed %lu\n", GetLastError()); return 2; }

    {   /* the edit's border before the scroll-bar color changes */
        HWND ed = CreateDialogIndirectParamA(GetModuleHandleA(NULL), make_edit(), NULL, dproc, 0);
        COLORREF a[4], b2[4];
        int i, same = 1;
        SetWindowPos(ed, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        pump();
        edge(GetDlgItem(ed, 100), a);
        vals[0] = text;
        SetSysColors(1, elems, vals);
        RedrawWindow(ed, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN | RDW_UPDATENOW);
        pump();
        edge(GetDlgItem(ed, 100), b2);
        for (i = 0; i < 4; i++) {
            printf("     edit border px %d: #%06lX -> #%06lX\n", i, (unsigned long)a[i],
                   (unsigned long)b2[i]);
            if (a[i] != b2[i]) same = 0;
        }
        check(same, "edit border unchanged when COLOR_SCROLLBAR = the text color");
        vals[0] = orig;                           /* stock scroll-bar color again */
        SetSysColors(1, elems, vals);
        {   /* dropped list without a scroll bar: the selected row's color */
            HWND cb = GetDlgItem(ed, 101);
            COMBOBOXINFO ci;
            RECT ir;
            COLORREF px = CLR_INVALID;
            SendMessageA(cb, CB_ADDSTRING, 0, (LPARAM)"C");
            SendMessageA(cb, CB_ADDSTRING, 0, (LPARAM)"P");
            SendMessageA(cb, CB_ADDSTRING, 0, (LPARAM)"Q");
            SendMessageA(cb, CB_ADDSTRING, 0, (LPARAM)"R");
            SendMessageA(cb, CB_SETCURSEL, 1, 0);
            SendMessageA(cb, CB_SHOWDROPDOWN, TRUE, 0);
            pump();
            memset(&ci, 0, sizeof ci);
            ci.cbSize = sizeof ci;
            if (GetComboBoxInfo(cb, &ci) && ci.hwndList &&
                SendMessageA(ci.hwndList, LB_GETITEMRECT, 1, (LPARAM)&ir) != LB_ERR) {
                HDC sdc = GetDC(NULL);
                POINT pt = { ir.right - 3, (ir.top + ir.bottom) / 2 };
                ClientToScreen(ci.hwndList, &pt);
                px = GetPixel(sdc, pt.x, pt.y);
                ReleaseDC(NULL, sdc);
            }
            printf("     dropped list, selected row: #%06lX (WS_VSCROLL %s)\n", (unsigned long)px,
                   ci.hwndList && (GetWindowLongA(ci.hwndList, GWL_STYLE) & WS_VSCROLL) ? "on" : "off");
            if (use_dll)
                check(px == RGB(0, 0, 0x80), "drop-down list's selection Windows 95 navy");
            else
                check(px != CLR_INVALID, "drop-down list sampled");
            SendMessageA(cb, CB_SHOWDROPDOWN, FALSE, 0);
        }
        if (use_dll) {   /* combo boxes created after WM_INITDIALOG (owner: "across the board") */
            HINSTANCE hi = GetModuleHandleA(NULL);
            HWND late = CreateWindowExA(0, "COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
                                        200, 50, 80, 120, ed, (HMENU)102, hi, NULL);
            HWND ced = CreateWindowExA(0, "COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWN,
                                       200, 20, 120, 120, ed, (HMENU)103, hi, NULL);
            COMBOBOXINFO ci;
            RECT ir;
            COLORREF px = CLR_INVALID;
            SendMessageA(late, WM_SETFONT, SendMessageA(ed, WM_GETFONT, 0, 0), TRUE);
            SendMessageA(ced, WM_SETFONT, SendMessageA(ed, WM_GETFONT, 0, 0), TRUE);
            RedrawWindow(late, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
            RedrawWindow(ced, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
            pump();
            SendMessageA(late, CB_ADDSTRING, 0, (LPARAM)"C");
            SendMessageA(late, CB_ADDSTRING, 0, (LPARAM)"P");
            SendMessageA(late, CB_ADDSTRING, 0, (LPARAM)"Q");
            SendMessageA(late, CB_SETCURSEL, 1, 0);
            SendMessageA(late, CB_SHOWDROPDOWN, TRUE, 0);
            pump();
            memset(&ci, 0, sizeof ci);
            ci.cbSize = sizeof ci;
            if (GetComboBoxInfo(late, &ci) && ci.hwndList &&
                SendMessageA(ci.hwndList, LB_GETITEMRECT, 1, (LPARAM)&ir) != LB_ERR) {
                HDC sdc = GetDC(NULL);
                POINT pt = { ir.right - 3, (ir.top + ir.bottom) / 2 };
                ClientToScreen(ci.hwndList, &pt);
                px = GetPixel(sdc, pt.x, pt.y);
                ReleaseDC(NULL, sdc);
            }
            SendMessageA(late, CB_SHOWDROPDOWN, FALSE, 0);
            printf("     late drop-down list, selected row: #%06lX\n", (unsigned long)px);
            check(px == RGB(0, 0, 0x80), "combo created after init: dropped selection navy");

            SetWindowTextA(ced, "WWWWWWWW");
            SetForegroundWindow(ed);
            SetFocus(ced);
            SendMessageA(ced, CB_SETEDITSEL, 0, MAKELPARAM(0, -1));
            pump();
            memset(&ci, 0, sizeof ci);
            ci.cbSize = sizeof ci;
            if (GetComboBoxInfo(ced, &ci) && ci.hwndItem && GetFocus() == ci.hwndItem) {
                HDC sdc = GetDC(NULL);
                RECT er;
                POINT pt;
                int x, navy = 0, today = 0;
                COLORREF hl = GetSysColor(COLOR_HIGHLIGHT);   /* not hooked for this index */
                GetClientRect(ci.hwndItem, &er);
                for (x = 0; x < er.right; x++) {
                    pt.x = x; pt.y = (er.top + er.bottom) / 2;
                    ClientToScreen(ci.hwndItem, &pt);
                    px = GetPixel(sdc, pt.x, pt.y);
                    if (px == RGB(0, 0, 0x80)) navy++;
                    else if (px == hl) today++;
                }
                ReleaseDC(NULL, sdc);
                printf("     combo edit, selection row: %d px navy, %d px today's highlight\n",
                       navy, today);
                if (!navy && !today) printf("skip combo edit selection (no selection drawn)\n");
                else check(navy > 0 && today == 0, "combo's edit: selected text on navy");
            } else {
                printf("skip combo edit selection (no focus for the harness)\n");
            }
            DestroyWindow(late);
            DestroyWindow(ced);
        }
        DestroyWindow(ed);
        {   /* no status window yet: closing a gray dialog leaves a page cover */
            HWND cv = FindWindowA("IS3X86_PageCover", NULL);
            g_cover_seen = cv && IsWindowVisible(cv);
            printf("     gray dialog closed, no status window: cover %s\n",
                   g_cover_seen ? "shown" : "none");
        }
        pump();
        vals[0] = orig;
        SetSysColors(1, elems, vals);
    }

    vals[0] = text;                               /* scroll bar = text color, this session */
    if (!SetSysColors(1, elems, vals)) { printf("SetSysColors failed %lu\n", GetLastError()); return 2; }

    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    wc.lpszClassName = "TxtColParent";
    RegisterClassA(&wc);
    parent = CreateWindowExA(WS_EX_TOPMOST, "TxtColParent", "txtcol", WS_POPUP | WS_VISIBLE,
                             60, 60, 520, 260, NULL, NULL, wc.hInstance, NULL);
    st = CreateDialogIndirectParamA(GetModuleHandleA(NULL),
            make(WS_CHILD | WS_CAPTION | DS_MODALFRAME | WS_VISIBLE, "Setup", full, 4),
            parent, dproc, 0);
    pump();
    InvalidateRect(st, NULL, TRUE);
    UpdateWindow(st);
    pump();

    if (use_dll)
        check(st && GetPropA(st, "IS3X86_StatusProc") != NULL, "status dialog is a gray window");
    ink = count(GetDlgItem(st, 1400), text, &total);
    sprintf(what, "static text drawn in the window-text color #%06lX with COLOR_SCROLLBAR = it "
            "(%d of %d px)", (unsigned long)text, ink, total);
    if (total == 0) printf("skip static (covered by another program's window)\n");
    else check(ink > 20, what);

    if (use_dll) {   /* a prompt closing over the visible status window: no cover */
        HWND pr = CreateDialogIndirectParamA(GetModuleHandleA(NULL), make_edit(), NULL, dproc, 0);
        HWND cv;
        pump();
        DestroyWindow(pr);
        cv = FindWindowA("IS3X86_PageCover", NULL);
        if (!g_cover_seen)
            printf("skip mid-transfer cover check (no cover without a status window either: "
                   "no desktop composition?)\n");
        else
            check(!(cv && IsWindowVisible(cv)),
                  "prompt closed over the visible status window: no page cover (Abrams)");
        pump();
    }

    DestroyWindow(parent);
    vals[0] = orig;
    SetSysColors(1, elems, vals);                 /* back as it was */
    check(GetSysColor(COLOR_SCROLLBAR) == orig, "COLOR_SCROLLBAR restored");
    printf("%s: %d failure(s)\n", use_dll ? "with is3x86.dll" : "stock", fails);
    return fails ? 1 : 0;
}
