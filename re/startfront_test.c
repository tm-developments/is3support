/* Harness for the launcher's start-up front claim (RC53, src32/statusdlg.c
 * is3_status_show; owner, Vista x64 RTM 2026-11-23: started by a
 * double-click on the package's 16-bit stub, through NtVdm64 and the UAC
 * relaunch, DIALOG 7500 and the engine's background came up behind /
 * minimized every time, the background washed out on the 256-color
 * screen; from cmd they came up in front).
 * The parent puts a cover window of its own in front, then starts this exe
 * again in child mode, once with STARTUPINFO asking for a minimized,
 * not-activated start (SW_SHOWMINNOACTIVE: the shape reported) and once
 * plainly.  The child shows the real status dialog (is3_status_show, as
 * main.c does) and writes back whether it is restored and in front.
 *  M  minimized start: the dialog not iconic, and the foreground window
 *     (RC52: still iconic / behind: FAIL)
 *  P  plain start: in front as before (nothing changes)
 *  B  (RC52z15; owner, 10 x64 P5: WorldNet's SETUP.BMP stayed behind)
 *     a package with SETUP.BMP (a %TEMP% folder with the repo root's
 *     _setup.dll and the bitmap in argv[1], default WorldNet's in
 *     dist\vmkit), minimized start and plain: the bitmap window
 *     (LgoBitmapCls) not iconic, right under the dialog and above the
 *     other program's window
 * On a PC whose foreground lock timeout is 0 (the owner's host) Windows
 * grants any front, so M tests the restore and the claim, not the lock.
 * Build (from src32/, after make win):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -m32 -D_WIN32_WINNT=0x0501
 *     -I. -o ../re/startfront.exe ../re/startfront_test.c statusdlg.c
 *     setupres.c ne2pe.c gauge.c tbar.c bgbitmap.c w95box.c is3util.c
 *     launcher.res -lcomctl32 -lgdi32
 * usage: startfront [setup.bmp]   (from re/, desktop; the repo root's _setup.dll) */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "statusdlg.h"

static int fails, runs;
static void check(const char *what, int ok)
{
    runs++;
    if (!ok) fails++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    fflush(stdout);
}

static void pump(DWORD ms)
{
    DWORD t0 = GetTickCount();
    MSG m;
    while (GetTickCount() - t0 < ms) {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
        Sleep(10);
    }
}

static int child(const char *pkg)
{
    char dir[MAX_PATH], *p;
    HWND dlg, fg, bmp;
    int code = 0;
    GetModuleFileNameA(NULL, dir, sizeof dir);
    p = strrchr(dir, '\\');
    if (p) *p = '\0';
    p = strrchr(dir, '\\');                       /* re\ -> the repo root */
    if (p) *p = '\0';
    if (pkg) lstrcpynA(dir, pkg, sizeof dir);
    is3_status_show(1, 1, "", dir, 1);
    {
        DWORD t0 = GetTickCount();
        while (GetTickCount() - t0 < 1500) { is3_status_pump(); Sleep(10); }
    }
    dlg = FindWindowA("#32770", NULL);
    {
        DWORD pid = 0;
        if (dlg) GetWindowThreadProcessId(dlg, &pid);
        if (pid != GetCurrentProcessId()) dlg = NULL;
    }
    fg = GetForegroundWindow();
    if (dlg && !IsIconic(dlg)) code |= 1;
    if (dlg && fg == dlg) code |= 2;
    if (pkg) {                                    /* B: the bitmap window */
        HWND w, cover = FindWindowA("IS3StartFrontCover", NULL);
        DWORD pid = 0;
        bmp = FindWindowA("LgoBitmapCls", NULL);
        if (bmp) GetWindowThreadProcessId(bmp, &pid);
        if (pid != GetCurrentProcessId()) bmp = NULL;
        if (bmp && !IsIconic(bmp) && IsWindowVisible(bmp)) code |= 8;
        if (bmp && dlg && GetWindow(dlg, GW_HWNDNEXT) == bmp) code |= 16;
        for (w = GetTopWindow(NULL); w && bmp && cover; w = GetWindow(w, GW_HWNDNEXT)) {
            if (w == bmp) { code |= 32; break; }
            if (w == cover) break;
        }
    }
    is3_status_hide();
    return dlg ? code : 4;
}

static LRESULT CALLBACK cover_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    return DefWindowProcA(h, m, w, l);
}

static int run_child(HWND cover, WORD show, int use_show, const char *pkg)
{
    char self[MAX_PATH], cl[2 * MAX_PATH + 16];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD code = 99;
    SetForegroundWindow(cover);
    pump(300);
    GetModuleFileNameA(NULL, self, sizeof self);
    if (pkg) wsprintfA(cl, "\"%s\" -child \"%s\"", self, pkg);
    else wsprintfA(cl, "\"%s\" -child", self);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (use_show) {
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = show;
    }
    if (!CreateProcessA(self, cl, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return 99;
    if (pkg) {
        /* B: the child loses the right to the front a start from the
         * front program gives it (as through NtVdm64 and the UAC
         * relaunch): input of the parent's own after the start, and the
         * cover in front again. */
        INPUT in;
        memset(&in, 0, sizeof in);
        in.type = INPUT_MOUSE;
        in.mi.dwFlags = MOUSEEVENTF_MOVE;
        SendInput(1, &in, sizeof in);
        SetForegroundWindow(cover);
    }
    while (WaitForSingleObject(pi.hProcess, 50) == WAIT_TIMEOUT) pump(10);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return (int)code;
}

int main(int argc, char **argv)
{
    WNDCLASSA wc;
    HWND cover;
    int c, k;
    char root[MAX_PATH], pkg[MAX_PATH], src[MAX_PATH], dst[MAX_PATH + 16], *p;
    if (argc > 1 && !strcmp(argv[1], "-child")) return child(argc > 2 ? argv[2] : NULL);

    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = cover_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = "IS3StartFrontCover";
    RegisterClassA(&wc);
    cover = CreateWindowExA(0, wc.lpszClassName, "IS3 StartFront cover",
                            WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 900, 700,
                            NULL, NULL, wc.hInstance, NULL);
    pump(300);

    c = run_child(cover, SW_SHOWMINNOACTIVE, 1, NULL);
    if (c == 4 || c == 99) check("M child ran and showed its dialog", 0);
    check("M minimized start: the dialog restored", (c & 1) != 0);
    check("M ... and in front of the other program", (c & 2) != 0);

    c = run_child(cover, 0, 0, NULL);
    if (c == 4 || c == 99) check("P child ran and showed its dialog", 0);
    check("P plain start: the dialog shown", (c & 1) != 0);
    check("P ... in front", (c & 2) != 0);

    /* B: a package with SETUP.BMP, in a folder of %TEMP% */
    GetModuleFileNameA(NULL, root, sizeof root);
    p = strrchr(root, '\\'); if (p) *p = '\0';
    p = strrchr(root, '\\'); if (p) *p = '\0';          /* re\ -> the repo root */
    GetTempPathA(sizeof pkg, pkg);
    lstrcatA(pkg, "is3startfront_bmp");
    CreateDirectoryA(pkg, NULL);
    wsprintfA(src, "%s\\_setup.dll", root);
    wsprintfA(dst, "%s\\_setup.dll", pkg);
    CopyFileA(src, dst, FALSE);
    if (argc > 1) lstrcpynA(src, argv[1], sizeof src);
    else wsprintfA(src, "%s\\dist\\vmkit\\IS3test\\WORLDNET\\ATT\\NSD3245E\\SETUP.BMP", root);
    wsprintfA(dst, "%s\\SETUP.BMP", pkg);
    if (!CopyFileA(src, dst, FALSE)) {
        printf("skip B: no %s\n", src);
    } else {
        static const WORD shows[2] = { SW_SHOWMINNOACTIVE, 0 };
        static const char *const nm[2] = { "B minimized start", "B plain start" };
        char what[160];
        DWORD lock0 = 0;
        /* Windows' default foreground lock (200000 ms) for these runs, as
         * the VM has it; the owner's host has 0.  Never saved; put back. */
        SystemParametersInfoA(SPI_GETFOREGROUNDLOCKTIMEOUT, 0, &lock0, 0);
        SystemParametersInfoA(SPI_SETFOREGROUNDLOCKTIMEOUT, 0, (PVOID)(UINT_PTR)200000, 0);
        for (k = 0; k < 2; k++) {
            c = run_child(cover, shows[k], k == 0, pkg);
            if (c == 4 || c == 99) { wsprintfA(what, "%s: child ran", nm[k]); check(what, 0); continue; }
            wsprintfA(what, "%s: the dialog restored and in front", nm[k]);
            check(what, (c & 3) == 3);
            wsprintfA(what, "%s: the bitmap shown, not minimized", nm[k]);
            check(what, (c & 8) != 0);
            wsprintfA(what, "%s: the bitmap right under the dialog", nm[k]);
            check(what, (c & 16) != 0);
            wsprintfA(what, "%s: the bitmap above the other program", nm[k]);
            check(what, (c & 32) != 0);
        }
        SystemParametersInfoA(SPI_SETFOREGROUNDLOCKTIMEOUT, 0, (PVOID)(UINT_PTR)lock0, 0);
        DeleteFileA(dst);
    }
    wsprintfA(dst, "%s\\_setup.dll", pkg);
    DeleteFileA(dst);
    RemoveDirectoryA(pkg);

    DestroyWindow(cover);
    printf("%s (%d of %d checks failed)\n", fails ? "FAILED" : "PASSED", fails, runs);
    return fails ? 1 : 0;
}
