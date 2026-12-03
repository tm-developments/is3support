/* Harness: no placeholder class icon on Windows' own dialogs (w95box.c
 * ci_*; owner, Sandbox 2026-12-01: Map Network Drive's Browse For Folder had
 * setup's icon in its title bar).
 *   A  a framed dialog with an icon gives #32770 the placeholder (control);
 *   B  shell32's SHBrowseForFolder over it, new style, on another thread: no
 *      class icon from its first showing on, and none of the dialog's own;
 *   C  a framed dialog opened meanwhile does not bring it back;
 *   D  once Browse For Folder is gone the placeholder is back, but not
 *      during its close fade (owner, 8.1 recording: 500 ms later);
 *   E  again, on the framed dialog's own thread (timer presses Cancel).
 * Writes foreignico.bmp: Browse For Folder's caption, to look at.
 * Build (from re): i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I../src32
 *   -o foreignico.exe foreignico_test.c ../src32/w95box.c -lgdi32 -lole32 -luuid -lshell32
 * Again with -DW95_TEST_NOINCTX (foreignico_ooc.exe): the in-context hook refused as
 * Windows 11 build 26300 refuses it from a DLL, so the out-of-context fallback
 * (w95box.c ci_thread) is what runs (owner, host, 2026-12-03).
 * usage: foreignico   (on the desktop; not under High Contrast) */
#include <windows.h>
#include <shlobj.h>
#include <stdio.h>
#include "w95box.h"

static int fails, oks;
static void ok(int c, const char *s)
{
    printf("%s %s\n", c ? "ok  " : "FAIL", s);
    if (c) oks++; else fails++;
}
static HWND g_main;
static HICON g_seen_first = (HICON)-1;

static void pump(DWORD ms)
{
    DWORD t = GetTickCount();
    MSG m;
    while (GetTickCount() - t < ms) {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        Sleep(5);
    }
}

static BOOL CALLBACK find(HWND h, LPARAM l)
{
    DWORD pid = 0;
    char c[16], t[64];
    GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId() && h != g_main && IsWindowVisible(h) &&
        GetClassNameA(h, c, sizeof c) && !lstrcmpA(c, "#32770") &&
        GetWindowTextA(h, t, sizeof t) && strstr(t, "Browse")) { *(HWND *)l = h; return FALSE; }
    return TRUE;
}

static HWND browse(DWORD ms)
{
    DWORD t = GetTickCount();
    HWND h = NULL;
    while (!h && GetTickCount() - t < ms) {
        EnumWindows(find, (LPARAM)&h);
        if (h && g_seen_first == (HICON)-1) g_seen_first = (HICON)GetClassLongPtrA(h, GCLP_HICON);
        if (!h) pump(1);
    }
    return h;
}

static DWORD WINAPI bff(LPVOID p)
{
    BROWSEINFOA bi;
    char d[MAX_PATH];
    LPITEMIDLIST id;
    (void)p;
    CoInitialize(NULL);
    memset(&bi, 0, sizeof bi);
    bi.pszDisplayName = d;
    bi.lpszTitle = "Select a folder";
    bi.ulFlags = 0x0040 /* BIF_NEWDIALOGSTYLE */;
    id = SHBrowseForFolderA(&bi);
    if (id) CoTaskMemFree(id);
    CoUninitialize();
    return 0;
}

static INT_PTR CALLBACK dp(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)h; (void)m; (void)w; (void)l;
    return 0;
}

static HWND dlg(const char *title, int x)
{
    struct { DLGTEMPLATE t; WORD z[4]; } T;
    HWND h;
    memset(&T, 0, sizeof T);
    T.t.style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    T.t.x = (short)x; T.t.y = 20; T.t.cx = 200; T.t.cy = 100;
    h = CreateDialogIndirectParamA(GetModuleHandleA(NULL), &T.t, NULL, dp, 0);
    SetWindowTextA(h, title);
    SendMessageA(h, WM_SETICON, ICON_SMALL, (LPARAM)LoadIconA(NULL, (LPCSTR)IDI_WARNING));
    SendMessageA(h, WM_SETICON, ICON_BIG, (LPARAM)LoadIconA(NULL, (LPCSTR)IDI_WARNING));
    w95_frame_hook(h);
    ShowWindow(h, SW_SHOWNOACTIVATE);
    return h;
}

static HICON cls(HWND h)
{
    HICON a = (HICON)GetClassLongPtrA(h, GCLP_HICON);
    return a ? a : (HICON)GetClassLongPtrA(h, GCLP_HICONSM);
}

static void shot(HWND h)
{
    HDC s = GetDC(NULL), d = CreateCompatibleDC(s);
    HBITMAP b;
    int w = 400, n = 40;
    BITMAPINFOHEADER bh;
    BITMAPFILEHEADER f;
    BYTE *p;
    FILE *o;
    b = CreateCompatibleBitmap(s, w, n);
    SelectObject(d, b);
    PrintWindow(h, d, 2 /* PW_RENDERFULLCONTENT */);
    memset(&bh, 0, sizeof bh);
    bh.biSize = sizeof bh; bh.biWidth = w; bh.biHeight = n; bh.biPlanes = 1; bh.biBitCount = 24;
    p = malloc(w * 3 * n);
    GetDIBits(d, b, 0, n, p, (BITMAPINFO *)&bh, DIB_RGB_COLORS);
    memset(&f, 0, sizeof f);
    f.bfType = 0x4D42; f.bfOffBits = sizeof f + sizeof bh; f.bfSize = f.bfOffBits + w * 3 * n;
    o = fopen("foreignico.bmp", "wb");
    if (o) { fwrite(&f, sizeof f, 1, o); fwrite(&bh, sizeof bh, 1, o); fwrite(p, 1, w * 3 * n, o); fclose(o); }
    free(p); DeleteDC(d); DeleteObject(b); ReleaseDC(NULL, s);
}

static void CALLBACK press(HWND w, UINT m, UINT_PTR id, DWORD t)
{
    HWND h = NULL;
    (void)w; (void)m; (void)t;
    EnumWindows(find, (LPARAM)&h);
    if (!h) return;
    KillTimer(NULL, id);
    ok(!cls(h), "E no class icon on its own thread either");
    PostMessageA(h, WM_COMMAND, IDCANCEL, 0);
}

int main(void)
{
    HANDLE th;
    HWND h, two;
    int i;
    g_main = dlg("framed", 20);
    pump(200);
    ok(cls(g_main) != NULL, "A the framed dialog's class has the placeholder");
    th = CreateThread(NULL, 0, bff, NULL, 0, NULL);
    h = browse(8000);
    ok(h != NULL, "B Browse For Folder came up");
    if (!h) return 1;
    SetForegroundWindow(h);
    ok(g_seen_first == NULL, "B no class icon when first seen");
    pump(700);
    ok(!cls(h) && !SendMessageA(h, WM_GETICON, ICON_SMALL, 0) && !SendMessageA(h, WM_GETICON, ICON_BIG, 0),
       "B no icon of any kind on it");
    shot(h);
    two = dlg("second", 260);
    pump(200);
    ok(!cls(h), "C a framed dialog opened meanwhile brings none back");
    ok(SendMessageA(two, WM_GETICON, ICON_BIG, 0) != 0, "C that dialog keeps its own");
    PostMessageA(h, WM_COMMAND, IDCANCEL, 0);
    for (i = 0; i < 300 && WaitForSingleObject(th, 0) == WAIT_TIMEOUT; i++) pump(10);
    pump(150);
    ok(cls(g_main) == NULL, "D not back during the close fade (150 ms)");
    pump(600);
    ok(cls(g_main) != NULL, "D the placeholder is back");
    g_seen_first = (HICON)-1;
    SetTimer(NULL, 0, 500, press);
    bff(NULL);
    pump(150);
    ok(cls(g_main) == NULL, "E not back during the close fade (150 ms)");
    pump(600);
    ok(cls(g_main) != NULL, "E the placeholder is back again");
    printf("%d ok, %d FAIL\n", oks, fails);
    return fails != 0;
}
