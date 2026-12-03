/* Harness: the Windows 95 look against Windows 95's own USER.EXE
 * (4.00.950, re/USER.EXE, not in the repo; re/FINDINGS.md "Windows 95
 * USER.EXE", traced 2026-11-15).  w95box.c is compiled into this file, so
 * its internal geometry and painters are checked directly, in memory DCs
 * (nothing depends on what is on the screen), except E (a real popup
 * menu) and F (a real message box).
 *   A  title bar: caption 18 + 1 rows, 3 px dialog border; buttons 16x14,
 *      2 px from the top and right, close / 2 px / maximize / minimize;
 *      hit slices 18 px from the right and the system menu's 18 px;
 *      raised buttons BF_SOFT (white outer, #C0C0C0 inner top-left),
 *      pushed sunken; glyphs = Marlett 'r','0','1' at (3, 2) of a 10 px
 *      cell, pushed (4, 3); the small icon at (b + 2, b + 1), the title
 *      from b + 18 + 2; tool window 13 + 1 rows, close only, 11x9;
 *      caption icon on a DLGMODALFRAME window only with its own icon
 *   B  push buttons: default black frame then white / #C0C0C0 bevel;
 *      plain one white outer; pushed plain sunken black / white; pushed
 *      default flat #808080; text top at (t + b - (h + 1)) / 2 of the
 *      client less 2 (3 default); focus 3 px in (4 default)
 *   C  menu metrics: check 13, area 21, item 17 (MS Sans Serif 8)
 *   D  a menu item drawn: text from x = 21, one pixel above DT_VCENTER;
 *      separator full width at top + 3 (#808080) and + 4 (white)
 *   E  a real popup: the first item's left edge 3 px inside the menu
 *      window (so the text is 24 px from its outer edge, as USER.EXE)
 *   F  a real MB_OKCANCEL | MB_ICONINFORMATION box through
 *      w95_message_box: icon at (11, 11), text at x 58, buttons 75x23,
 *      6 apart, centered, 11 above the bottom, 17 under the icon
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -I../src32 -o w95user.exe w95user_test.c [../src32/w95icons.res] -lgdi32
 * usage: w95user   (run on the desktop) */
#include "../src32/w95box.c"
#include <stdio.h>

static int fails;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    fflush(stdout);
    if (!ok) fails++;
}

static HDC g_mdc;
static HBITMAP g_bm, g_obm;
static void mem_begin(int w, int h)
{
    HDC s = GetDC(NULL);
    g_mdc = CreateCompatibleDC(s);
    g_bm = CreateCompatibleBitmap(s, w, h);
    g_obm = (HBITMAP)SelectObject(g_mdc, g_bm);
    ReleaseDC(NULL, s);
}
static void mem_end(void)
{
    SelectObject(g_mdc, g_obm);
    DeleteObject(g_bm);
    DeleteDC(g_mdc);
}
static COLORREF P(int x, int y) { return GetPixel(g_mdc, x, y); }

static LRESULT CALLBACK plain_proc(HWND h, UINT m, WPARAM w, LPARAM l) { return DefWindowProcA(h, m, w, l); }

static HWND mk(DWORD ex, DWORD st, int w, int h, const char *title)
{
    static int reg;
    if (!reg) {
        WNDCLASSA wc;
        memset(&wc, 0, sizeof wc);
        wc.lpfnWndProc = plain_proc;
        wc.hInstance = GetModuleHandleA(NULL);
        wc.lpszClassName = "W95UserT";
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        RegisterClassA(&wc);
        reg = 1;
    }
    return CreateWindowExA(ex, "W95UserT", title, st, 100, 100, w, h, NULL, NULL, GetModuleHandleA(NULL), NULL);
}

/* a 16x16 solid red icon */
static HICON red_icon(void)
{
    BYTE andm[32 * 16], xorm[16 * 16 * 4];
    int i;
    memset(andm, 0, sizeof andm);
    for (i = 0; i < 16 * 16; i++) { xorm[4 * i] = 0; xorm[4 * i + 1] = 0; xorm[4 * i + 2] = 0xFF; xorm[4 * i + 3] = 0; }
    return CreateIcon(GetModuleHandleA(NULL), 16, 16, 1, 32, andm, xorm);
}

/* Is the glyph in button rect r of the memory DC exactly Marlett ch at
 * (x, y) in a cell s high? */
static int glyph_same(const RECT *r, char ch, int x, int y, int s)
{
    int w = r->right - r->left, h = r->bottom - r->top, i, j, same = 1;
    HDC s0 = GetDC(NULL), d = CreateCompatibleDC(s0);
    HBITMAP b = CreateCompatibleBitmap(s0, w, h), ob = (HBITMAP)SelectObject(d, b);
    HFONT f = w95_marlett(s), of;
    RECT a = { 0, 0, w, h };
    ReleaseDC(NULL, s0);
    FillRect(d, &a, w95_face_brush());
    of = (HFONT)SelectObject(d, f);
    SetBkMode(d, TRANSPARENT);
    SetTextColor(d, 0);
    TextOutA(d, x, y, &ch, 1);
    for (j = 3; j < h - 2; j++)                          /* inside the edge */
        for (i = 3; i < w - 2; i++) {
            int gb = GetPixel(d, i, j) == 0, pb = P(r->left + i, r->top + j) == 0;
            if (gb != pb) same = 0;
        }
    SelectObject(d, of);
    SelectObject(d, ob);
    DeleteObject(b);
    DeleteDC(d);
    return same;
}

static void test_frame(void)
{
    HWND h = mk(0, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX, 300, 200, "Wizard");
    fr_geo g;
    char what[160];
    HICON red = red_icon();
    int k, x, firsttext = -1, iconx = -1;

    fr_layout(h, 300, 200, &g);
    check(g.b == 3, "A dialog border 3 px (EDGE_RAISED + 1)");
    check(g.cap.bottom - g.cap.top == 18 && g.ctop == g.b + 19, "A caption 18 rows + 1 separator");
    check(g.btn[FR_CLOSE].right == 300 - 3 - 2 && g.btn[FR_CLOSE].top == 3 + 2 &&
          g.btn[FR_CLOSE].right - g.btn[FR_CLOSE].left == 16 &&
          g.btn[FR_CLOSE].bottom - g.btn[FR_CLOSE].top == 14, "A close 16x14, 2 px from top and right");
    check(g.btn[FR_MAX].right == g.btn[FR_CLOSE].left - 2 && g.btn[FR_MIN].right == g.btn[FR_MAX].left,
          "A maximize 2 px before close, minimize flush");
    check(g.hit[FR_CLOSE].left == 300 - 3 - 18 && g.hit[FR_MAX].left == 300 - 3 - 36 &&
          g.hit[FR_MIN].left == 300 - 3 - 54 && g.hit[FR_CLOSE].top == 3 && g.hit[FR_CLOSE].bottom == 3 + 19,
          "A hit slices 18 px each, full caption height");
    check(g.sysw == 18 && g.icon == 1, "A system-menu slice 18 px, icon shown");

    SendMessageA(h, WM_SETICON, ICON_SMALL, (LPARAM)red);
    mem_begin(300, 200);
    fr_draw(h, g_mdc, &g, 1);
    {
        RECT c = g.btn[FR_CLOSE];
        check(P(c.left, c.top) == W95_WHITE && P(c.left + 1, c.top + 1) == W95_FACE &&
              P(c.right - 1, c.bottom - 1) == W95_BLACK && P(c.right - 2, c.bottom - 2) == W95_DARK,
              "A raised caption button: BF_SOFT (white outer, #C0C0C0 inner)");
        check(!w95_marlett(10) || glyph_same(&g.btn[FR_CLOSE], 'r', 3, 2, 10), "A close glyph = Marlett 'r' at (3,2), 10 px");
        check(!w95_marlett(10) || glyph_same(&g.btn[FR_MAX], '1', 3, 2, 10), "A maximize glyph = Marlett '1'");
        check(!w95_marlett(10) || glyph_same(&g.btn[FR_MIN], '0', 3, 2, 10), "A minimize glyph = Marlett '0'");
    }
    for (x = 3; x < 60; x++) if (P(x, 3 + 9) == RGB(0xFF, 0, 0)) { iconx = x; break; }
    sprintf(what, "A small icon from x = b + 2 (got %d, want 5), y = b + 1 (red at row 4: %d, row 3 navy: %d)",
            iconx, P(iconx, 4) == RGB(0xFF, 0, 0), P(iconx, 3) == W95_NAVY);
    check(iconx == 5 && P(iconx, 4) == RGB(0xFF, 0, 0) && P(iconx, 3) == W95_NAVY, what);
    for (x = 3 + 18; x < 100 && firsttext < 0; x++)
        for (k = 3; k < 21; k++) if (P(x, k) == W95_WHITE) { firsttext = x; break; }
    sprintf(what, "A title from x >= b + 18 + 2 (first white column %d)", firsttext);
    check(firsttext >= 3 + 20 && firsttext <= 3 + 22, what);
    mem_end();

    fr_track.h = h; fr_track.which = FR_CLOSE; fr_track.down = 1;
    mem_begin(300, 200);
    fr_draw(h, g_mdc, &g, 1);
    {
        RECT c = g.btn[FR_CLOSE];
        check(P(c.left, c.top) == W95_BLACK && P(c.left + 1, c.top + 1) == W95_DARK &&
              P(c.right - 1, c.bottom - 1) == W95_WHITE, "A pushed button sunken (black / white, #808080)");
        check(!w95_marlett(10) || glyph_same(&g.btn[FR_CLOSE], 'r', 4, 3, 10), "A pushed glyph one pixel down-right");
    }
    mem_end();
    fr_track.h = NULL;
    DestroyWindow(h);

    h = mk(WS_EX_DLGMODALFRAME, WS_POPUP | WS_CAPTION | WS_SYSMENU, 300, 200, "Box");
    fr_layout(h, 300, 200, &g);
    check(g.icon == 0, "A DLGMODALFRAME without its own icon: no caption icon");
    SendMessageA(h, WM_SETICON, ICON_SMALL, (LPARAM)red);
    fr_layout(h, 300, 200, &g);
    check(g.icon == 1, "A DLGMODALFRAME with its own icon: caption icon");
    DestroyWindow(h);

    h = mk(WS_EX_TOOLWINDOW, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX, 200, 100, "Tool");
    fr_layout(h, 200, 100, &g);
    check(g.ctop - g.b == 14 && g.btn[FR_CLOSE].right - g.btn[FR_CLOSE].left == 11 &&
          g.btn[FR_CLOSE].bottom - g.btn[FR_CLOSE].top == 9 && !g.on[FR_MAX] && !g.on[FR_MIN] && !g.icon,
          "A tool window: 13 + 1 rows, close only, 11x9, no icon");
    DestroyWindow(h);
    DestroyIcon(red);
}

/* first and last rows with a black pixel inside x0..x1 */
static void black_rows(int x0, int x1, int y0, int y1, int *first, int *last)
{
    int x, y;
    *first = *last = -1;
    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++)
            if (P(x, y) == W95_BLACK) { if (*first < 0) *first = y; *last = y; break; }
}

static void test_button(void)
{
    HWND p = mk(0, WS_POPUP, 200, 100, "p");
    HWND b = CreateWindowExA(0, "BUTTON", "OK", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 10, 10, 75, 23, p,
                             (HMENU)1, GetModuleHandleA(NULL), NULL);
    HFONT f = mb_font(96);
    int t0, t1, want;
    TEXTMETRICA tm;
    char what[160];
    SendMessageA(b, WM_SETFONT, (WPARAM)f, 0);
    mem_begin(75, 23);
    SelectObject(g_mdc, f);
    GetTextMetricsA(g_mdc, &tm);
    btn_draw_raw(b, g_mdc);
    check(P(0, 0) == W95_BLACK && P(1, 1) == W95_WHITE && P(2, 2) == W95_FACE && P(73, 21) == W95_BLACK &&
          P(72, 20) == W95_DARK, "B default: black frame, then white / black, #C0C0C0 / #808080");
    black_rows(10, 65, 4, 19, &t0, &t1);
    want = (3 + 20 - ((int)tm.tmHeight + 1)) / 2;
    sprintf(what, "B text cell at y = (t + b - (h + 1)) / 2 = %d (ink rows %d..%d, font %ld high, ascent %ld)",
            want, t0, t1, tm.tmHeight, tm.tmAscent);
    check(t0 >= want && t1 < want + (int)tm.tmHeight && t0 < want + (int)tm.tmAscent, what);
    SetWindowLongA(b, GWL_STYLE, (GetWindowLongA(b, GWL_STYLE) & ~BS_TYPEMASK) | BS_PUSHBUTTON);
    btn_draw_raw(b, g_mdc);
    check(P(0, 0) == W95_WHITE && P(1, 1) == W95_FACE && P(74, 22) == W95_BLACK && P(73, 21) == W95_DARK,
          "B plain: white / black outer (BF_SOFT), #C0C0C0 / #808080 inner");
    SendMessageA(b, BM_SETSTATE, TRUE, 0);
    btn_draw_raw(b, g_mdc);
    check(P(0, 0) == W95_BLACK && P(74, 22) == W95_WHITE && P(1, 1) == W95_DARK,
          "B plain pushed: sunken black / white, #808080 / #C0C0C0");
    SetWindowLongA(b, GWL_STYLE, (GetWindowLongA(b, GWL_STYLE) & ~BS_TYPEMASK) | BS_DEFPUSHBUTTON);
    btn_draw_raw(b, g_mdc);
    check(P(0, 0) == W95_BLACK && P(1, 1) == W95_DARK && P(73, 21) == W95_DARK && P(2, 2) == W95_FACE,
          "B default pushed: black, then flat #808080");
    SendMessageA(b, BM_SETSTATE, FALSE, 0);
    ShowWindow(p, SW_SHOWNOACTIVATE);
    SetForegroundWindow(p);
    SetFocus(b);
    if (GetFocus() == b) {
        int x, first = -1;
        btn_draw_raw(b, g_mdc);
        for (x = 0; x < 10; x++) if (P(x, 11) != W95_FACE && x > 2) { first = x; break; }
        sprintf(what, "B focus rectangle 4 px in on the default button (first dot column %d)", first);
        check(first == 4 || P(4, 4) != W95_FACE || P(4, 5) != W95_FACE, what);
    } else {
        printf("skip B focus (no focus)\n");
    }
    mem_end();
    DestroyWindow(p);
}

static void test_menu(void)
{
    const mn_metric *m = mn_metrics();
    HMENU pm = CreatePopupMenu();
    MEASUREITEMSTRUCT mi;
    DRAWITEMSTRUCT di;
    MENUITEMINFOA ii;
    char what[200];
    int x, y, first = -1, top = -1;
    sprintf(what, "C metrics: font %d (+%d), check %d, area %d, item %d, avg %d (want 13 / 21 / 17)",
            m->th, m->lead, m->check, m->area, m->item, m->avg);
    check(m->check == 13 && m->area == 21 && m->item == 17, what);

    AppendMenuA(pm, MF_STRING, 1, "&Open\tCtrl+O");
    AppendMenuA(pm, MF_SEPARATOR, 0, NULL);
    check(mn_convert(pm), "D menu converted");
    memset(&ii, 0, sizeof ii);
    ii.cbSize = sizeof ii;
    ii.fMask = MIIM_DATA;
    GetMenuItemInfoA(pm, 0, TRUE, &ii);
    memset(&mi, 0, sizeof mi);
    mi.CtlType = ODT_MENU;
    mi.itemData = ii.dwItemData;
    mn_measure(&mi);
    check((int)mi.itemHeight == 17, "D item 17 high");
    mem_begin(200, 40);
    {
        RECT a = { 0, 0, 200, 40 };
        FillRect(g_mdc, &a, (HBRUSH)GetStockObject(WHITE_BRUSH));
    }
    memset(&di, 0, sizeof di);
    di.CtlType = ODT_MENU;
    di.hwndItem = (HWND)pm;
    di.hDC = g_mdc;
    di.itemData = ii.dwItemData;
    SetRect(&di.rcItem, 0, 0, 150, 17);
    mn_draw(&di);
    for (x = 0; x < 60 && first < 0; x++)
        for (y = 0; y < 17; y++) if (P(x, y) == W95_BLACK) { first = x; break; }
    for (y = 0; y < 17 && top < 0; y++)
        for (x = 0; x < 150; x++) if (P(x, y) == W95_BLACK) { top = y; break; }
    sprintf(what, "D text from x = 21 (first ink column %d; 'O' has no side bearing to speak of), top ink row %d",
            first, top);
    check(first >= 21 && first <= 22, what);
    GetMenuItemInfoA(pm, 1, TRUE, &ii);
    di.itemData = ii.dwItemData;
    SetRect(&di.rcItem, 0, 20, 150, 29);
    mn_draw(&di);
    check(P(0, 23) == W95_DARK && P(149, 23) == W95_DARK && P(0, 24) == W95_WHITE && P(149, 24) == W95_WHITE &&
          P(5, 22) == W95_FACE && P(5, 25) == W95_FACE, "D separator: full width, #808080 at +3, white at +4");
    mem_end();
    mn_restore(pm);
    DestroyMenu(pm);
}

/* E: a real popup menu, inspected from a timer while TrackPopupMenu runs */
static HMENU g_pm;
static int g_e_done;
static VOID CALLBACK e_timer(HWND h, UINT m, UINT_PTR id, DWORD t)
{
    HWND mw = FindWindowA("#32768", NULL);
    RECT wr, ir;
    char what[160];
    (void)m; (void)t;
    KillTimer(h, id);
    if (mw && GetWindowRect(mw, &wr) && GetMenuItemRect(NULL, g_pm, 0, &ir)) {
        sprintf(what, "E first item %ld px inside the menu window (want 3: text at 24 from its edge)",
                ir.left - wr.left);
        check(ir.left - wr.left == 3, what);
        g_e_done = 1;
    } else {
        printf("skip E (no menu window)\n");
        g_e_done = 1;
    }
    EndMenu();
}

static void test_popup(void)
{
    HWND h = mk(0, WS_POPUP | WS_VISIBLE, 10, 10, "e");
    g_pm = CreatePopupMenu();
    AppendMenuA(g_pm, MF_STRING, 1, "Item");
    SetForegroundWindow(h);
    SetTimer(h, 1, 300, e_timer);
    TrackPopupMenu(g_pm, TPM_LEFTALIGN, 300, 300, 0, h, NULL);
    if (!g_e_done) printf("skip E (menu loop ended early)\n");
    DestroyMenu(g_pm);
    DestroyWindow(h);
}

/* F: a real message box */
static DWORD WINAPI f_thread(LPVOID p)
{
    HWND box = NULL, ok, cancel, icon, text;
    RECT cr, ri, rt, ro, rc;
    char what[240];
    int i;
    (void)p;
    for (i = 0; i < 100 && !box; i++) { Sleep(50); box = FindWindowA("#32770", "W95User box"); }
    if (!box) { printf("skip F (no box)\n"); return 0; }
    Sleep(300);
    ok = GetDlgItem(box, IDOK);
    cancel = GetDlgItem(box, IDCANCEL);
    icon = GetDlgItem(box, 0x14);
    text = GetDlgItem(box, 0xFFFF);
    GetClientRect(box, &cr);
    mb_child_rect(box, icon, &ri);
    mb_child_rect(box, text, &rt);
    mb_child_rect(box, ok, &ro);
    mb_child_rect(box, cancel, &rc);
    sprintf(what, "F icon at (%ld,%ld) want (11,11); text x %ld want 58, y %ld", ri.left, ri.top, rt.left, rt.top);
    check(ri.left == 11 && ri.top == 11 && rt.left == 58, what);
    sprintf(what, "F buttons %ldx%ld want 75x23, gap %ld want 6", ro.right - ro.left, ro.bottom - ro.top,
            rc.left - ro.right);
    check(ro.right - ro.left == 75 && ro.bottom - ro.top == 23 && rc.left - ro.right == 6, what);
    sprintf(what, "F buttons 11 above the bottom (%ld), 17 under the icon (%ld), centered (%ld | %ld)",
            cr.bottom - ro.bottom, ro.top - ri.bottom, ro.left, cr.right - rc.right);
    check(cr.bottom - ro.bottom == 11 && ro.top - ri.bottom == 17 &&
          (ro.left - (cr.right - rc.right)) * (ro.left - (cr.right - rc.right)) <= 1, what);
    PostMessageA(box, WM_COMMAND, IDCANCEL, 0);
    return 0;
}

int main(void)
{
    HANDLE th;
    test_frame();
    test_button();
    test_menu();
    test_popup();
    th = CreateThread(NULL, 0, f_thread, NULL, 0, NULL);
    w95_message_box(MessageBoxA, NULL, "Copy the files now?", "W95User box",
                    MB_OKCANCEL | MB_ICONINFORMATION);
    if (th) { WaitForSingleObject(th, 10000); CloseHandle(th); }
    printf("%s: %d failure(s)\n", fails ? "FAIL" : "PASS", fails);
    return fails != 0;
}
