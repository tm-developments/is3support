/* Harness: Windows 95 caption buttons under the keyboard menu (Alt), and
 * Windows 95 popup menus (w95box.c, owner field report 2026-11-15,
 * Acrobat 3's About box: "hitting Alt in the About dialog causes the
 * themed X to be overridden by the default X"; "reskin the context
 * menus (especially in the Setup title bar) to be in Win95 style").
 *   A  Alt pressed and released over a framed dialog: its close button
 *      stays the Windows 95 one (white top-left bevel, #C0C0C0 face)
 *   B  Alt+Space: the window menu is drawn Windows 95 style: border
 *      #C0C0C0 / white bevel, black bottom-right, items on #C0C0C0,
 *      the first item highlighted navy after Down, no rounded corner
 *   C  the edit control's context menu, w95_menu_attach'ed (x86redir.c
 *      does that for the engine's controls): same checks
 *   D  Alt+Space then Alt: the close button is still the Windows 95 one
 * Screenshots go to <outdir>/menu_*.bmp for a look.
 * The main thread runs the dialog; a second thread drives it with
 * SendInput and reads the screen.  Run on the desktop, nothing on top.
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -I../src32 -o menu.exe menu_test.c ../src32/w95box.c -lgdi32
 * usage: menu <outdir> [<engine INSTALL.EXE> <is3x86.dll>]
 *   (with both: the engine's About box, DIALOG 10106, through the DLL) */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "w95box.h"

#define NAVY  RGB(0, 0, 0x80)
#define FACE  RGB(0xC0, 0xC0, 0xC0)
#define WHITE RGB(0xFF, 0xFF, 0xFF)
#define BLACK RGB(0, 0, 0)

static int fails;
static HWND g_dlg, g_edit;
static const char *g_out = ".";

static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    fflush(stdout);
    if (!ok) fails++;
}

static COLORREF px(int x, int y)
{
    HDC s = GetDC(NULL);
    COLORREF c = GetPixel(s, x, y);
    ReleaseDC(NULL, s);
    return c;
}

static void shot(const char *name, RECT r)
{
    char path[MAX_PATH];
    HDC s = GetDC(NULL), m = CreateCompatibleDC(s);
    int w = r.right - r.left, h = r.bottom - r.top;
    HBITMAP bm = CreateCompatibleBitmap(s, w, h), ob = (HBITMAP)SelectObject(m, bm);
    BITMAPINFOHEADER bi;
    BITMAPFILEHEADER fh;
    DWORD sz = (DWORD)(w * 4 * h);
    void *bits = HeapAlloc(GetProcessHeap(), 0, sz);
    FILE *f;
    BitBlt(m, 0, 0, w, h, s, r.left, r.top, SRCCOPY);
    SelectObject(m, ob);
    memset(&bi, 0, sizeof bi);
    bi.biSize = sizeof bi; bi.biWidth = w; bi.biHeight = h; bi.biPlanes = 1; bi.biBitCount = 32;
    GetDIBits(s, bm, 0, (UINT)h, bits, (BITMAPINFO *)&bi, DIB_RGB_COLORS);
    memset(&fh, 0, sizeof fh);
    fh.bfType = 0x4D42; fh.bfOffBits = sizeof fh + sizeof bi; fh.bfSize = fh.bfOffBits + sz;
    snprintf(path, sizeof path, "%s\\menu_%s.bmp", g_out, name);
    if ((f = fopen(path, "wb")) != NULL) {
        fwrite(&fh, sizeof fh, 1, f); fwrite(&bi, sizeof bi, 1, f); fwrite(bits, sz, 1, f); fclose(f);
    }
    HeapFree(GetProcessHeap(), 0, bits);
    DeleteObject(bm); DeleteDC(m); ReleaseDC(NULL, s);
}

static void key(WORD vk, int up)
{
    INPUT in;
    memset(&in, 0, sizeof in);
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
    SendInput(1, &in, sizeof in);
}
static void tap(WORD vk) { key(vk, 0); Sleep(30); key(vk, 1); Sleep(150); }

/* The close button of the framed dialog, Windows 95 geometry (w95box.c
 * fr_layout at 96 dpi: 3 px border, 16x14 button 2 px in). */
static RECT close_btn(void)
{
    RECT wr, b;
    GetWindowRect(g_dlg, &wr);
    SetRect(&b, wr.right - 3 - 2 - 16, wr.top + 3 + 2, wr.right - 3 - 2, wr.top + 3 + 2 + 14);
    return b;
}

static void check_close(const char *when)
{
    RECT b = close_btn();
    char what[160];
    /* raised BF_SOFT (Windows 95 USER.EXE seg 6 0x509A): white outer row,
     * #C0C0C0 inside it */
    COLORREF tl = px(b.left, b.top), face = px(b.left + 1, b.top + 1),
             br = px(b.right - 1, b.bottom - 1);
    snprintf(what, sizeof what, "%s: close button (0,0) white %06lX, (1,1) #C0C0C0 %06lX, "
             "bottom-right black %06lX", when, (unsigned long)tl, (unsigned long)face,
             (unsigned long)br);
    check(tl == WHITE && face == FACE && br == BLACK, what);
}

typedef struct { HWND found; } mfind;
static BOOL CALLBACK find_menu(HWND h, LPARAM l)
{
    char cls[16];
    if (GetClassNameA(h, cls, sizeof cls) && !strcmp(cls, "#32768") && IsWindowVisible(h)) {
        ((mfind *)l)->found = h;
        return FALSE;
    }
    return TRUE;
}
static HWND menu_window(void)
{
    mfind f = { NULL };
    EnumThreadWindows(GetWindowThreadProcessId(g_dlg, NULL), find_menu, (LPARAM)&f);
    return f.found;
}

static void check_menu(const char *which)
{
    HWND mw = menu_window();
    RECT r;
    char what[200], nm[32];
    check(mw != NULL, which);
    if (!mw) return;
    GetWindowRect(mw, &r);
    snprintf(nm, sizeof nm, "%s_open", which);
    shot(nm, r);
    snprintf(what, sizeof what, "%s: (0,0) #C0C0C0 %06lX, (1,1) white %06lX, bottom-right black %06lX",
             which, (unsigned long)px(r.left, r.top), (unsigned long)px(r.left + 1, r.top + 1),
             (unsigned long)px(r.right - 1, r.bottom - 1));
    check(px(r.left, r.top) == FACE && px(r.left + 1, r.top + 1) == WHITE &&
          px(r.right - 1, r.bottom - 1) == BLACK, what);
    snprintf(what, sizeof what, "%s: inner ring and last item #C0C0C0 (got %06lX, %06lX)", which,
             (unsigned long)px(r.left + 2, r.bottom - 3), (unsigned long)px(r.right - 6, r.bottom - 6));
    check(px(r.left + 2, r.bottom - 3) == FACE && px(r.right - 6, r.bottom - 6) == FACE, what);
    tap(VK_DOWN);
    Sleep(200);
    snprintf(nm, sizeof nm, "%s_sel", which);
    shot(nm, r);
    {
        int y, navy = 0;
        for (y = r.top + 3; y < r.bottom - 3 && !navy; y++)
            if (px(r.left + 8, y) == NAVY) navy = 1;
        snprintf(what, sizeof what, "%s: a navy highlight after Down", which);
        check(navy, what);
    }
}

static DWORD WINAPI driver(LPVOID p)
{
    RECT wr, er;
    POINT c;
    (void)p;
    Sleep(800);
    GetWindowRect(g_dlg, &wr);
    {   /* a click on the caption makes it the active window */
        INPUT in[2];
        SetCursorPos((wr.left + wr.right) / 2 - 30, wr.top + 10);
        Sleep(50);
        memset(in, 0, sizeof in);
        in[0].type = in[1].type = INPUT_MOUSE;
        in[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        in[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
        SendInput(2, in, sizeof in[0]);
        Sleep(300);
        SetCursorPos(wr.left + 20, wr.bottom + 40);   /* off the window */
    }
    {
        char what[80];
        snprintf(what, sizeof what, "the dialog is the active window (%p)", (void *)GetForegroundWindow());
        check(GetForegroundWindow() == g_dlg, what);
    }
    check_close("A before Alt");
    shot("A_before", wr);
    key(VK_MENU, 0);
    Sleep(300);
    check_close("A while Alt is held");
    shot("A_held", wr);
    key(VK_MENU, 1);
    Sleep(300);
    check_close("A after Alt");
    shot("A_after", wr);
    tap(VK_MENU);                        /* leave menu mode */
    Sleep(200);

    key(VK_MENU, 0); Sleep(30); tap(VK_SPACE); key(VK_MENU, 1);
    Sleep(400);
    check_menu("B_window_menu");
    check_close("D with the window menu open");
    tap(VK_ESCAPE); Sleep(100); tap(VK_ESCAPE);
    Sleep(300);
    check_close("D after the window menu");

    if (!g_edit) goto done;
    GetWindowRect(g_edit, &er);
    c.x = (er.left + er.right) / 2; c.y = (er.top + er.bottom) / 2;
    SetCursorPos(c.x, c.y);
    {
        INPUT in[2];
        memset(in, 0, sizeof in);
        in[0].type = in[1].type = INPUT_MOUSE;
        in[0].mi.dwFlags = MOUSEEVENTF_RIGHTDOWN;
        in[1].mi.dwFlags = MOUSEEVENTF_RIGHTUP;
        SendInput(2, in, sizeof in[0]);
    }
    Sleep(500);
    check_menu("C_edit_menu");
    tap(VK_ESCAPE);
    Sleep(200);
done:
    PostMessageA(g_dlg, WM_CLOSE, 0, 0);
    return 0;
}

static INT_PTR CALLBACK dlgproc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)w; (void)l;
    if (m == WM_CLOSE) { DestroyWindow(h); return TRUE; }
    if (m == WM_DESTROY) { PostQuitMessage(0); return TRUE; }
    return m == WM_INITDIALOG;
}

int main(int argc, char **argv)
{
    static WORD tpl[256];
    WORD *p = tpl;
    DLGTEMPLATE *t = (DLGTEMPLATE *)tpl;
    DLGITEMTEMPLATE *it;
    const char *title = "About InstallShield";
    MSG msg;
    int i;

    if (argc > 1) g_out = argv[1];
    t->style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_SETFONT | WS_VISIBLE;
    t->dwExtendedStyle = WS_EX_DLGMODALFRAME;
    t->cdit = 1;
    t->x = 60; t->y = 60; t->cx = 180; t->cy = 80;
    p = (WORD *)(t + 1);
    *p++ = 0; *p++ = 0;
    for (i = 0; title[i]; i++) *p++ = (WORD)title[i];
    *p++ = 0;
    *p++ = 8;
    for (i = 0; "MS Sans Serif"[i]; i++) *p++ = (WORD)"MS Sans Serif"[i];
    *p++ = 0;
    p = (WORD *)(((ULONG_PTR)p + 3) & ~(ULONG_PTR)3);
    it = (DLGITEMTEMPLATE *)p;
    it->style = WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP;
    it->x = 10; it->y = 10; it->cx = 160; it->cy = 14; it->id = 100;
    p = (WORD *)(it + 1);
    *p++ = 0xFFFF; *p++ = 0x0081;        /* edit */
    *p++ = 0; *p++ = 0;

    if (argc > 3) {            /* the engine's own About box, through is3x86.dll */
        HMODULE eng = LoadLibraryExA(argv[2], NULL, LOAD_LIBRARY_AS_DATAFILE);
        HRSRC r = eng ? FindResourceA(eng, MAKEINTRESOURCEA(10106), (LPCSTR)RT_DIALOG) : NULL;
        HGLOBAL g = r ? LoadResource(eng, r) : NULL;
        const DLGTEMPLATE *et = g ? (const DLGTEMPLATE *)LockResource(g) : NULL;
        if (!et) { printf("FAIL no DIALOG 10106 in %s\n", argv[2]); return 2; }
        printf("DIALOG 10106: style %08lX ex %08lX\n", (unsigned long)et->style,
               (unsigned long)et->dwExtendedStyle);
        if (!LoadLibraryA(argv[3])) { printf("FAIL load %s: %lu\n", argv[3], GetLastError()); return 2; }
        g_dlg = CreateDialogIndirectParamA(GetModuleHandleA(NULL), et, NULL, dlgproc, 0);
        if (!g_dlg) { printf("FAIL no dialog\n"); return 1; }
        ShowWindow(g_dlg, SW_SHOW);
    } else {
        g_dlg = CreateDialogIndirectParamA(GetModuleHandleA(NULL), t, NULL, dlgproc, 0);
        if (!g_dlg) { printf("FAIL no dialog\n"); return 1; }
        g_edit = GetDlgItem(g_dlg, 100);
        SetWindowTextA(g_edit, "C:\\Program Files\\Adobe");
        w95_frame_hook(g_dlg);
        w95_menu_attach(g_edit);
    }
    CloseHandle(CreateThread(NULL, 0, driver, NULL, 0, NULL));
    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        if (!IsDialogMessageA(g_dlg, &msg)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
    }
    printf("%s: %d failure(s)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
