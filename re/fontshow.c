/* fontshow.c -- static and button text in setup's fonts, ON SCREEN.
 *
 * Field aid (owner report 2026-11-16): after Rugrats Print Shop's install,
 * every package run through the port shows blank message-box and status
 * text, while re/fontprobe.c (drawing into memory bitmaps) finds nothing
 * wrong.  GDI scaling only acts on window drawing, so this shows real
 * controls in a real window.  Run fontshow.exe and fontshow_gs.exe (the
 * same file, beside fontshow_gs.exe.manifest = the launcher's gdiScaling
 * manifest) and compare by eye: every row should show its text twice
 * (static, then button).  Esc or the close box quits.
 *
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -O2 -m32 -march=i586
 *        -mwindows -o fontshow.exe fontshow.c -lgdi32
 */
#include <windows.h>
#include <string.h>

#define ROWS 7

static HFONT g_font[ROWS];
static const char *const g_name[ROWS] = { "MS Sans Serif 8", "MS Sans Serif 8 bold", "Helv 8",
                                          "MS Shell Dlg 8", "Arial 8", "DEFAULT_GUI_FONT",
                                          "(no WM_SETFONT)" };

static HFONT make_font(const char *face, int weight)
{
    LOGFONTA lf;
    HDC dc = GetDC(NULL);
    memset(&lf, 0, sizeof lf);
    lf.lfHeight = -MulDiv(8, GetDeviceCaps(dc, LOGPIXELSY), 72);
    lf.lfWeight = weight;
    lf.lfCharSet = DEFAULT_CHARSET;
    lstrcpyA(lf.lfFaceName, face);
    ReleaseDC(NULL, dc);
    return CreateFontIndirectA(&lf);
}

static LRESULT CALLBACK wnd_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_CREATE: {
        HINSTANCE hi = ((CREATESTRUCTA *)l)->hInstance;
        int i;
        g_font[0] = make_font("MS Sans Serif", FW_NORMAL);
        g_font[1] = make_font("MS Sans Serif", FW_BOLD);
        g_font[2] = make_font("Helv", FW_NORMAL);
        g_font[3] = make_font("MS Shell Dlg", FW_NORMAL);
        g_font[4] = make_font("Arial", FW_NORMAL);
        g_font[5] = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        g_font[6] = NULL;
        for (i = 0; i < ROWS; i++) {
            char t[160];
            HWND s, b;
            wsprintfA(t, "%s: Setup is copying files to your computer. Please wait.",
                      g_name[i]);
            s = CreateWindowExA(0, "STATIC", t, WS_CHILD | WS_VISIBLE | SS_LEFT,
                                10, 10 + i * 44, 330, 36, h, NULL, hi, NULL);
            b = CreateWindowExA(0, "BUTTON", "Cancel", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                350, 14 + i * 44, 80, 24, h, NULL, hi, NULL);
            if (g_font[i]) {
                SendMessageA(s, WM_SETFONT, (WPARAM)g_font[i], FALSE);
                SendMessageA(b, WM_SETFONT, (WPARAM)g_font[i], FALSE);
            }
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (w == VK_ESCAPE) DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

int WINAPI WinMain(HINSTANCE hi, HINSTANCE hp, LPSTR cl, int show)
{
    WNDCLASSA wc;
    MSG msg;
    char title[MAX_PATH + 32], me[MAX_PATH], *slash;
    HWND h;
    (void)hp; (void)cl;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = hi;
    wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = "fontshow";
    if (!RegisterClassA(&wc)) return 1;
    if (!GetModuleFileNameA(NULL, me, sizeof me)) lstrcpyA(me, "fontshow.exe");
    slash = strrchr(me, '\\');
    wsprintfA(title, "%s -- every row: text twice", slash ? slash + 1 : me);
    h = CreateWindowExA(0, "fontshow", title, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                        460, 360, NULL, NULL, hi, NULL);
    if (!h) return 1;
    ShowWindow(h, show);
    UpdateWindow(h);
    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) DestroyWindow(h);
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return 0;
}
