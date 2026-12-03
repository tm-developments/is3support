/* statshot.c -- picture of the engine's "Setup" status window as is3x86.dll
 * draws it, for comparing by eye with a Windows 95 screenshot.
 *
 * Loads is3x86.dll (which patches this exe's imports as it does the
 * engine's), opens a navy 640x480 stand-in background, creates the real
 * _ISRES.DLL DIALOG 10303 (or the id given) as its child with sample
 * texts, and saves the dialog plus a 4 px margin as a 24-bpp BMP.
 *
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o statshot.exe statshot.c -lgdi32
 * usage: statshot <is3x86.dll> <_isres.dll> <out.bmp> [dialog id]   (on the desktop) */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

static INT_PTR CALLBACK dproc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)h; (void)w; (void)l;
    return m == WM_INITDIALOG;
}

static void pump(int n)
{
    MSG msg;
    int i;
    for (i = 0; i < n; i++) {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        Sleep(20);
    }
}

static int save(const RECT *r, const char *path)
{
    int w = r->right - r->left, h = r->bottom - r->top, ok = 0;
    HDC scr = GetDC(NULL), mem = CreateCompatibleDC(scr);
    HBITMAP bm = CreateCompatibleBitmap(scr, w, h);
    BITMAPINFOHEADER bi;
    BITMAPFILEHEADER fh;
    DWORD stride = ((DWORD)w * 3 + 3) & ~3u, size = stride * (DWORD)h, n;
    unsigned char *bits = malloc(size);
    HANDLE f;
    SelectObject(mem, bm);
    BitBlt(mem, 0, 0, w, h, scr, r->left, r->top, SRCCOPY);
    ZeroMemory(&bi, sizeof bi);
    bi.biSize = sizeof bi; bi.biWidth = w; bi.biHeight = h;
    bi.biPlanes = 1; bi.biBitCount = 24; bi.biCompression = BI_RGB;
    if (bits && GetDIBits(mem, bm, 0, (UINT)h, bits, (BITMAPINFO *)&bi, DIB_RGB_COLORS)) {
        ZeroMemory(&fh, sizeof fh);
        fh.bfType = 0x4D42;
        fh.bfOffBits = sizeof fh + sizeof bi;
        fh.bfSize = fh.bfOffBits + size;
        f = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            ok = WriteFile(f, &fh, sizeof fh, &n, NULL) && WriteFile(f, &bi, sizeof bi, &n, NULL) &&
                 WriteFile(f, bits, size, &n, NULL);
            CloseHandle(f);
        }
    }
    free(bits);
    DeleteObject(bm);
    DeleteDC(mem);
    ReleaseDC(NULL, scr);
    return ok;
}

int main(int argc, char **argv)
{
    WNDCLASSA wc;
    HWND bg, d;
    HMODULE res;
    RECT wr, cr;
    POINT o = { 0, 0 };
    int id = argc > 4 ? atoi(argv[4]) : 10303;

    if (argc < 4) { printf("usage: statshot <is3x86.dll> <_isres.dll> <out.bmp> [id]\n"); return 2; }
    if (!LoadLibraryA(argv[1])) { printf("load %s failed %lu\n", argv[1], GetLastError()); return 2; }
    res = LoadLibraryExA(argv[2], NULL, LOAD_LIBRARY_AS_DATAFILE);
    if (!res) { printf("load %s failed %lu\n", argv[2], GetLastError()); return 2; }

    ZeroMemory(&wc, sizeof wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hbrBackground = CreateSolidBrush(RGB(0, 0, 0x80));
    wc.lpszClassName = "StatShotBg";
    RegisterClassA(&wc);
    bg = CreateWindowExA(WS_EX_TOPMOST, "StatShotBg", "", WS_POPUP | WS_VISIBLE,
                         40, 40, 640, 480, NULL, NULL, wc.hInstance, NULL);
    d = CreateDialogParamA(res, MAKEINTRESOURCEA(id), bg, dproc, 0);
    if (!d) { printf("DIALOG %d not created (%lu)\n", id, GetLastError()); return 1; }
    SetDlgItemTextA(d, 1400, "Copying program files...");
    SetDlgItemTextA(d, 1450, "netscape.exe");
    SetWindowPos(d, NULL, 160, 182, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
    ShowWindow(d, SW_SHOW);
    pump(30);
    RedrawWindow(bg, NULL, NULL, RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN | RDW_UPDATENOW);
    pump(20);

    GetWindowRect(d, &wr);
    GetClientRect(d, &cr);
    ClientToScreen(d, &o);
    printf("DIALOG %d: window %ldx%ld, client %ldx%ld, frame %ld, frame + caption %ld\n", id,
           (long)(wr.right - wr.left), (long)(wr.bottom - wr.top), (long)cr.right, (long)cr.bottom,
           (long)(o.x - wr.left), (long)(o.y - wr.top));
    InflateRect(&wr, 4, 4);
    if (!save(&wr, argv[3])) { printf("save failed\n"); return 1; }
    printf("saved %s\n", argv[3]);
    DestroyWindow(d);
    DestroyWindow(bg);
    return 0;
}
