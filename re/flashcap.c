/* flashcap: catches what a screen recorder misses.  Waits for a top-level
 * window with the given caption (default "Choose Directory"), then grabs it
 * from the screen as fast as it can for 1.5 s and keeps every picture that
 * differs from the one before.  Writes them to Desktop\flashcap\ as
 * NNN_<ms>.bmp, plus flashcap.txt: per picture, the time after the window
 * appeared and how much of its right-hand column (the buttons) is white.
 * (Owner, 10 x64 at 150 %, 2026-12-03: white on Choose Directory's right-hand
 * buttons at its first opening, shorter than a recorded frame.)
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -O2 -o flashcap.exe flashcap.c -lgdi32
 * usage: flashcap ["caption"]   (start it, then open the window) */
#include <windows.h>
#include <stdio.h>
#include <string.h>

#define MAXPICS 400
static BYTE *g_pic[MAXPICS];
static DWORD g_ms[MAXPICS];
static int g_n, g_w, g_h;

static int white_pct(const BYTE *p, int w, int h, int x0)
{
    int x, y, n = 0, wh = 0;
    for (y = 0; y < h; y += 2)
        for (x = x0; x < w; x += 2) {
            const BYTE *q = p + ((size_t)y * w + x) * 4;
            n++;
            if (q[0] > 245 && q[1] > 245 && q[2] > 245) wh++;
        }
    return n ? 100 * wh / n : 0;
}

static void save_bmp(const char *path, const BYTE *p, int w, int h)
{
    BITMAPFILEHEADER fh;
    BITMAPINFOHEADER ih;
    FILE *f = fopen(path, "wb");
    int y;
    if (!f) return;
    memset(&fh, 0, sizeof fh); memset(&ih, 0, sizeof ih);
    fh.bfType = 0x4D42;
    fh.bfOffBits = sizeof fh + sizeof ih;
    fh.bfSize = fh.bfOffBits + (DWORD)w * h * 4;
    ih.biSize = sizeof ih; ih.biWidth = w; ih.biHeight = h; ih.biPlanes = 1; ih.biBitCount = 32;
    fwrite(&fh, sizeof fh, 1, f); fwrite(&ih, sizeof ih, 1, f);
    for (y = h - 1; y >= 0; y--) fwrite(p + (size_t)y * w * 4, (size_t)w * 4, 1, f);   /* bottom-up */
    fclose(f);
}

int main(int argc, char **argv)
{
    const char *cap = argc > 1 ? argv[1] : "Choose Directory";
    char dir[MAX_PATH], path[MAX_PATH + 40];
    HWND h = NULL;
    RECT r;
    HDC sdc, mdc;
    HBITMAP bm;
    BITMAPINFO bi;
    BYTE *bits;
    DWORD t0, now;
    FILE *log;
    int i;

    {   /* real pixels at 150 % (Vista and later) */
        BOOL (WINAPI *aware)(void) = (BOOL (WINAPI *)(void))(void (*)(void))GetProcAddress(GetModuleHandleA("user32.dll"), "SetProcessDPIAware");
        if (aware) aware();
    }
    printf("flashcap: waiting for \"%s\" -- open it now (Ctrl+C to stop)\n", cap);
    while (!(h = FindWindowA(NULL, cap))) Sleep(1);
    t0 = GetTickCount();
    if (!GetWindowRect(h, &r)) return 1;
    g_w = r.right - r.left; g_h = r.bottom - r.top;
    if (g_w <= 0 || g_h <= 0 || g_w > 4000 || g_h > 4000) return 1;
    sdc = GetDC(NULL);
    mdc = CreateCompatibleDC(sdc);
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = g_w; bi.bmiHeader.biHeight = -g_h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    bm = CreateDIBSection(mdc, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    if (!bm) return 1;
    SelectObject(mdc, bm);
    while ((now = GetTickCount()) - t0 < 1500 && g_n < MAXPICS) {
        BitBlt(mdc, 0, 0, g_w, g_h, sdc, r.left, r.top, SRCCOPY | CAPTUREBLT);
        GdiFlush();
        if (!g_n || memcmp(bits, g_pic[g_n - 1], (size_t)g_w * g_h * 4)) {
            g_pic[g_n] = (BYTE *)malloc((size_t)g_w * g_h * 4);
            if (!g_pic[g_n]) break;
            memcpy(g_pic[g_n], bits, (size_t)g_w * g_h * 4);
            g_ms[g_n++] = now - t0;
        }
    }
    ReleaseDC(NULL, sdc);
    if (!GetEnvironmentVariableA("USERPROFILE", dir, sizeof dir)) lstrcpyA(dir, ".");
    lstrcatA(dir, "\\Desktop\\flashcap");
    CreateDirectoryA(dir, NULL);
    wsprintfA(path, "%s\\flashcap.txt", dir);
    log = fopen(path, "w");
    if (log) fprintf(log, "\"%s\" %d x %d at %ld,%ld; %d distinct pictures in 1.5 s\n", cap, g_w, g_h,
                     r.left, r.top, g_n);
    for (i = 0; i < g_n; i++) {
        int all = white_pct(g_pic[i], g_w, g_h, 0), right = white_pct(g_pic[i], g_w, g_h, g_w * 3 / 4);
        wsprintfA(path, "%s\\%03d_%04lums.bmp", dir, i, g_ms[i]);
        save_bmp(path, g_pic[i], g_w, g_h);
        if (log) fprintf(log, "%03d  %4lu ms  white: whole %3d%%  right-hand quarter %3d%%\n", i, g_ms[i], all, right);
    }
    if (log) fclose(log);
    printf("flashcap: %d pictures written to %s\n", g_n, dir);
    printf("Press Enter to close.\n");
    getchar();
    return 0;
}
