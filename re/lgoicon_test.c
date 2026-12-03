/* Harness for the bootstrap dialog's animated icon (src32 bgbitmap.c
 * is3_lgoicon_*, statusdlg.c create_icon / advance): setup.exe v116
 * sub_3DC4 / sub_4250 / sub_42E0 / sub_4B4E.  2026-11-15.
 * Drives is3_status_show() and is3_status_step() the way main.c does and
 * reads the 7201 window, its placement and its pixels back (PrintWindow
 * of the dialog, so a covering window does not matter).
 * Build (from src32/, after `make win`):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -m32 -D_WIN32_WINNT=0x0501
 *     -I. -o ../re/lgoicon.exe ../re/lgoicon_test.c statusdlg.c setupres.c
 *     ne2pe.c gauge.c tbar.c bgbitmap.c w95box.c is3util.c launcher.res
 *     -mwindows -lcomctl32
 * usage: lgoicon <scratch dir inside the project> <two-frame _SETUP.DLL>
 *                <no-7001 _SETUP.DLL>
 *   e.g. C:\Ports\FULL_TILT_port\WIN95\_SETUP.DLL (7001 + 7002: the
 *   frames differ in three pixels, (23..25, 21)) and the repo root's
 *   _setup.dll (SETUP_ICON1/2: SETUP.EXE's own 7001, one frame).
 * Writes lgoicon.txt there: ok/FAIL lines. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "statusdlg.h"

static int fails;
static FILE *out;
#define CHECK(c, msg) do { if (c) fprintf(out, "ok   %s\n", msg); \
    else { fprintf(out, "FAIL %s\n", msg); fails++; } fflush(out); } while (0)

static HWND g_found;
static BOOL CALLBACK enum_dlg(HWND h, LPARAM lp)
{
    char c[64];
    DWORD pid = 0;
    (void)lp;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId()) return TRUE;
    GetClassNameA(h, c, sizeof c);
    if (!strcmp(c, "#32770") && GetDlgItem(h, 7250)) { g_found = h; return FALSE; }
    return TRUE;
}
static HWND find_dlg(void)
{
    g_found = NULL;
    EnumWindows(enum_dlg, 0);
    return g_found;
}

static void pump(int ms)
{
    DWORD t0 = GetTickCount();
    do { is3_status_pump(); Sleep(10); } while (GetTickCount() - t0 < (DWORD)ms);
}

/* Pixel (x, y) of child c, read from a PrintWindow copy of dialog d. */
static COLORREF child_pixel(HWND d, HWND c, int x, int y)
{
    RECT rd, rc;
    HDC sdc = GetDC(NULL), mdc = CreateCompatibleDC(sdc);
    HBITMAP bm;
    COLORREF col;
    GetWindowRect(d, &rd);
    GetWindowRect(c, &rc);
    bm = CreateCompatibleBitmap(sdc, rd.right - rd.left, rd.bottom - rd.top);
    SelectObject(mdc, bm);
    PrintWindow(d, mdc, 2 /* PW_RENDERFULLCONTENT */);
    col = GetPixel(mdc, rc.left - rd.left + x, rc.top - rd.top + y);
    DeleteDC(mdc); DeleteObject(bm); ReleaseDC(NULL, sdc);
    return col;
}

static void mkcase(char *dir, const char *root, const char *name, const char *dll)
{
    char p[MAX_PATH];
    sprintf(dir, "%s\\%s", root, name);
    CreateDirectoryA(dir, NULL);
    sprintf(p, "%s\\setup.bmp", dir);   DeleteFileA(p);
    sprintf(p, "%s\\SETUP16.BMP", dir); DeleteFileA(p);
    sprintf(p, "%s\\_SETUP.DLL", dir);
    if (!CopyFileA(dll, p, FALSE))
        fprintf(out, "note: could not copy %s (%lu)\n", dll, GetLastError());
}

/* Common placement checks; returns the 7201 window. */
static HWND check_window(HWND d, const char *tag)
{
    HWND w = d ? GetDlgItem(d, 7201) : NULL, s = d ? GetDlgItem(d, 7001) : NULL;
    char m[200], cls[64] = "", title[64] = "";
    RECT rw, rs;
    LONG st;

    sprintf(m, "%s dialog and window 7201 exist", tag);
    CHECK(d && w, m);
    if (!w) return NULL;
    GetClassNameA(w, cls, sizeof cls);
    GetWindowTextA(w, title, sizeof title);
    sprintf(m, "%s 7201 class %s title %s", tag, cls, title);
    CHECK(!strcmp(cls, "LgoBitmapCls") && !strcmp(title, "LgoBitmapWin"), m);
    st = GetWindowLongA(w, GWL_STYLE);
    sprintf(m, "%s 7201 style %08lX (WS_CHILD|WS_VISIBLE)", tag, (unsigned long)st);
    CHECK(st == (LONG)(WS_CHILD | WS_VISIBLE), m);
    GetWindowRect(w, &rw);
    sprintf(m, "%s 7201 size %ldx%ld = SM_CXICON x SM_CYICON %dx%d", tag,
            rw.right - rw.left, rw.bottom - rw.top,
            GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON));
    CHECK(rw.right - rw.left == GetSystemMetrics(SM_CXICON) &&
          rw.bottom - rw.top == GetSystemMetrics(SM_CYICON), m);
    if (s) {
        GetWindowRect(s, &rs);
        sprintf(m, "%s 7201 at 7001's top-left (%ld,%ld vs %ld,%ld), 7001 hidden",
                tag, rw.left, rw.top, rs.left, rs.top);
        CHECK(rw.left == rs.left && rw.top == rs.top && !IsWindowVisible(s), m);
    }
    sprintf(m, "%s gauge 7301 still created after the icon", tag);
    CHECK(GetDlgItem(d, 7301) != NULL, m);
    return w;
}

int main(int argc, char **argv)
{
    char dir[MAX_PATH], p[MAX_PATH], m[200];
    const char *root;
    HWND d, w;
    COLORREF f0, f0o, a, ao, b, c;

    if (argc < 4) return 2;
    root = argv[1];
    sprintf(p, "%s\\lgoicon.txt", root);
    out = fopen(p, "w");
    if (!out) return 2;
    fprintf(out, "two-frame: %s\none-frame: %s\nSM_CXICON %d\n", argv[2], argv[3],
            GetSystemMetrics(SM_CXICON));

    /* 1. Two frames (7001 + 7002 in the package's _SETUP.DLL). */
    mkcase(dir, root, "two", argv[2]);
    is3_status_show(1, 1, "Test", dir, 0);
    is3_status_set_total(1000000);
    pump(200);
    d = find_dlg();
    w = check_window(d, "1");
    if (w) {
        f0  = child_pixel(d, w, 24, 21);           /* in the patch, differs */
        f0o = child_pixel(d, w, 10, 10);           /* outside the patch */
        is3_status_step(1);                        /* >90 ms: next frame */
        pump(30);
        a  = child_pixel(d, w, 24, 21);
        ao = child_pixel(d, w, 10, 10);
        sprintf(m, "1 after >90 ms a step shows 7002: (24,21) %06lX -> %06lX",
                (unsigned long)f0, (unsigned long)a);
        CHECK(a != f0, m);
        sprintf(m, "1 outside the patch unchanged: (10,10) %06lX -> %06lX",
                (unsigned long)f0o, (unsigned long)ao);
        CHECK(ao == f0o, m);
        is3_status_step(1);                        /* <90 ms: no change */
        b = child_pixel(d, w, 24, 21);
        sprintf(m, "1 a step within 90 ms keeps the frame: %06lX", (unsigned long)b);
        CHECK(b == a, m);
        pump(150);
        is3_status_step(1);                        /* wraps to 7001 */
        pump(30);
        c = child_pixel(d, w, 24, 21);
        sprintf(m, "1 next step wraps back to 7001: %06lX (want %06lX)",
                (unsigned long)c, (unsigned long)f0);
        CHECK(c == f0, m);
        /* A full repaint shows the current frame whole. */
        InvalidateRect(w, NULL, FALSE);
        pump(50);
        c = child_pixel(d, w, 24, 21);
        sprintf(m, "1 full repaint keeps frame 7001: %06lX", (unsigned long)c);
        CHECK(c == f0, m);
    }
    is3_status_hide();
    pump(50);
    CHECK(!find_dlg(), "1 dialog gone after hide");

    /* 2. No 7001 in the DLL: SETUP.EXE's own 7001, one frame. */
    mkcase(dir, root, "one", argv[3]);
    is3_status_show(1, 1, "Test", dir, 0);
    pump(200);
    d = find_dlg();
    w = check_window(d, "2");
    if (w) {
        f0 = child_pixel(d, w, 24, 21);
        is3_status_step(1);
        pump(30);
        a = child_pixel(d, w, 24, 21);
        sprintf(m, "2 one frame: a step changes nothing (%06lX -> %06lX)",
                (unsigned long)f0, (unsigned long)a);
        CHECK(a == f0, m);
        {
            COLORREF face = child_pixel(d, w, -4, -4);
            int x, y, n = 0;
            for (y = 0; y < 32; y += 2)
                for (x = 0; x < 32; x += 2)
                    if (child_pixel(d, w, x, y) != face) n++;
            sprintf(m, "2 the icon is drawn: %d of 256 sampled pixels differ "
                    "from the face %06lX", n, (unsigned long)face);
            CHECK(n > 40, m);
        }
    }
    is3_status_hide();
    pump(50);

    fprintf(out, "%s: %d failure(s)\n", fails ? "FAILED" : "PASSED", fails);
    fclose(out);
    return fails ? 1 : 0;
}
