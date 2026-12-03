/* Harness for is3x86.dll's Path B helpers (2026-11-12): the MYWAV.DLL
 * stand-in, BWCC handling (real bwcc32.dll preferred, built-in BorBtn
 * fallback).  This exe plays the engine:
 * is3x86.dll patches its IAT, so its LoadLibraryA / GetProcAddress /
 * CreateDirectoryA / CreateFileA go through the hooks.  Loads follow the
 * script's order (MYWAV.DLL, then BWCC.DLL, then BC402RTL.DLL).
 * Build: gcc -std=c99 -m32 -o hkwav.exe hkwav_test.c -lgdi32
 * usage: hkwav <is3x86.dll> <MYWAV.WAV> <scratch dir> <converted MYWAV.DLL>
 * Expects the real bwcc32.dll when the DLL search path finds one, else
 * the built-in BorBtn (test that path on a machine without bwcc32.dll). */
#include <windows.h>
#include <stdio.h>
#include <string.h>

typedef INT (WINAPI *s1_t)(LPCSTR);
typedef INT (WINAPI *s0_t)(void);
static int fails;
#define CHECK(c, msg) do { if (c) printf("ok   %s\n", msg); \
    else { printf("FAIL %s\n", msg); fails++; } } while (0)

/* Face of bitmap `id` at (1,1) of button b: count matching samples. */
static int face_matches(HWND b, HMODULE res, int id)
{
    HBITMAP bm = LoadBitmapA(res, MAKEINTRESOURCEA(id));
    HDC wdc, mdc;
    int x, y, ok = 0, n = 0;
    RedrawWindow(b, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
    wdc = GetDC(b); mdc = CreateCompatibleDC(wdc);
    SelectObject(mdc, bm);
    for (y = 0; y < 60; y += 6)
        for (x = 0; x < 64; x += 6) {
            n++;
            if (GetPixel(wdc, x + 1, y + 1) == GetPixel(mdc, x, y)) ok++;
        }
    DeleteDC(mdc); ReleaseDC(b, wdc); DeleteObject(bm);
    return ok == n;
}

int main(int argc, char **argv)
{
    HMODULE hk, cm, bw, rtl;
    s1_t start; s0_t end, clk, eclk;
    char d[MAX_PATH], f[MAX_PATH], bp[MAX_PATH] = "";
    HANDLE h;
    HWND w, dlg;
    int real;

    if (argc < 5) return 2;
    real = SearchPathA(NULL, "bwcc32.dll", NULL, sizeof bp, bp, NULL) != 0;
    printf("     bwcc32.dll %s\n", real ? bp : "not found: built-in BorBtn expected");
    bp[0] = '\0';
    hk = LoadLibraryA(argv[1]);
    CHECK(hk != NULL, "is3x86.dll loaded");
    if (!hk) return 1;

    /* 16-bit MYWAV.DLL -> functions-only stand-in */
    {
        HMODULE m = LoadLibraryA("C:/nowhere/MYWAV.DLL");
        CHECK(m == hk, "absent/16-bit MYWAV.DLL -> stand-in");
    }
    /* converted MYWAV.DLL, then BWCC.DLL (the script's order) */
    cm = LoadLibraryA(argv[4]);
    CHECK(cm != NULL && cm != hk, "converted MYWAV.DLL loads for real");
    bw = LoadLibraryA("C:/x/BWCC.DLL");
    if (bw) GetModuleFileNameA(bw, bp, sizeof bp);
    if (real) CHECK(bw && bw != hk && strstr(_strlwr(bp), "bwcc32.dll"), "BWCC.DLL -> real bwcc32.dll");
    else      CHECK(bw == hk, "BWCC.DLL -> built-in BorBtn");
    rtl = LoadLibraryA("C:/x/bc402rtl.dll");
    CHECK(rtl == hk, "BC402RTL.DLL -> stand-in");

    start = (s1_t)(void (*)(void))GetProcAddress(cm, "StartWav");
    end   = (s0_t)(void (*)(void))GetProcAddress(cm, "EndWav");
    clk   = (s0_t)(void (*)(void))GetProcAddress(cm, "LoadClock");
    eclk  = (s0_t)(void (*)(void))GetProcAddress(cm, "EndClock");
    CHECK(start && end && clk && eclk, "converted MYWAV: all four functions stubbed");
    CHECK(GetProcAddress(cm, "Nope") == NULL, "unknown export NULL");
    CHECK(start && start(argv[2]) != 0, "StartWav plays MYWAV.WAV");
    Sleep(1200);
    CHECK(end && end() != 0, "EndWav stops");
    /* Since 2026-11-17 w95ui.c gives the engine Windows 95's own cursors
     * (user32.dll's "(None)" set) for SetCursor: the wanted cursor is what
     * SetCursor(IDC_WAIT / IDC_ARROW) itself shows here (freeze sweep
     * 2026-11-27: the old handle compare failed by design). */
    {
        HCURSOR want_wait, want_arrow;
        SetCursor(LoadCursorA(NULL, (LPCSTR)IDC_WAIT));  want_wait = GetCursor();
        SetCursor(LoadCursorA(NULL, (LPCSTR)IDC_ARROW)); want_arrow = GetCursor();
        if (clk) clk();
        CHECK(GetCursor() == want_wait, "LoadClock -> wait cursor");
        if (eclk) eclk();
        CHECK(GetCursor() == want_arrow, "EndClock -> arrow");
    }

    /* the script's dialog: MYWAV 12026 with two BorBtn */
    dlg = CreateDialogParamA(cm, MAKEINTRESOURCEA(12026), NULL, NULL, 0);
    CHECK(dlg != NULL, "CreateDialog 12026 from converted MYWAV");
    if (dlg) {
        HWND b = GetDlgItem(dlg, 101), b2 = GetDlgItem(dlg, 102);
        char cls[32] = "";
        RECT cr, wr, t = { 118, 18, 118 + 37, 18 + 36 };
        ShowWindow(dlg, SW_SHOW); UpdateWindow(dlg);
        if (b) GetClassNameA(b, cls, sizeof cls);
        CHECK(b && !lstrcmpA(cls, "BorBtn"), "control 101 is a BorBtn");
        if (b) {
            HDC dc;
            GetClientRect(b, &cr);
            CHECK(cr.right == 66 && cr.bottom == 62, "BorBtn sized to bitmap + 2 (66x62)");
            MapDialogRect(dlg, &t);
            GetWindowRect(b, &wr); MapWindowPoints(NULL, dlg, (POINT *)&wr, 2);
            CHECK(wr.left == t.left && wr.top == t.top, "BorBtn keeps its template top-left");
            SetFocus(GetDlgItem(dlg, 9));
            CHECK(face_matches(b, cm, 1101), "normal face = bitmap 1101 at (1,1)");
            /* The 1 px border is not painted by the BorBtn: it is the dialog
             * behind it.  Compared with the dialog's own background, not
             * GetSysColor: in this exe (the engine image) GetSysColor answers
             * Windows 95's #C0C0C0 while this bare dialog, without the
             * engine's Windows 95 painters, stays today's color (freeze sweep
             * 2026-11-27: a FAIL that was this harness's, bwcc32.dll's own
             * GetSysColor import pointed at the hook changed no pixel). */
            {
                HDC ddc = GetDC(dlg);
                COLORREF bg = GetPixel(ddc, 2, 2);
                ReleaseDC(dlg, ddc);
                dc = GetDC(b);
                CHECK(GetPixel(dc, 0, 0) == bg && GetPixel(dc, 65, 61) == bg,
                      "1 px border = the dialog's background");
            }
            ReleaseDC(b, dc);
            SendMessageA(b, BM_SETSTATE, TRUE, 0);
            CHECK(face_matches(b, cm, 3101), "pressed face = bitmap 3101 at (1,1)");
            SendMessageA(b, BM_SETSTATE, FALSE, 0);
            SetFocus(b);
            CHECK(face_matches(b, cm, 1101), "focused, no 5101: normal face");
        }
        CHECK(b2 && face_matches(b2, cm, 1102), "control 102 face = bitmap 1102");
        DestroyWindow(dlg);
    }

    CHECK(LoadLibraryA("C:/nowhere/absent.dll") == NULL, "absent DLL still fails");
    wsprintfA(d, "%s/tracedir", argv[3]);
    CreateDirectoryA(d, NULL);
    wsprintfA(f, "%s/tracefile.txt", d);
    h = CreateFileA(f, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    CHECK(h != INVALID_HANDLE_VALUE, "CreateFileA through the hooks");
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    w = CreateWindowA("STATIC", "hang probe", WS_POPUP | WS_VISIBLE, 10, 10, 50, 50, NULL, NULL, NULL, NULL);
    EnableWindow(w, FALSE);
    Sleep(4500);
    DestroyWindow(w);
    printf("%d failed\n", fails);
    return fails ? 1 : 0;
}
