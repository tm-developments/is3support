/* Harness: the jump list's "Close window" over a monitor-sized background
 * (owner, host, 2026-11-21: "if you click Close window from the jump list
 * to trigger the exit setup dialog the taskbar doesn't get overridden by
 * the background window").  src32/tbar.c main_proc's SC_CLOSE branch.
 * A main window covering the primary monitor (class IS3JlMain, taken as
 * the engine's background; a popup like Rugrats'), whose SC_CLOSE opens an
 * unowned dialog ("IS3 Jl Exit", the engine's Exit Setup) on its thread.
 * As a person reaches it: the Windows key opens Start (the taskbar comes
 * up over the background), a right-click on the background's taskbar
 * button opens its jump list, a click on its bottom item is "Close window"
 * (the shell sends SC_CLOSE; scratch jlprobe.c: the Start / Search window
 * keeps the front, the dialog is never activated).
 *  L1  the dialog opened
 *  L2  the dialog has the front within 2 s
 *  L3  the taskbar is behind the background (not over it) within 2 s
 *  L4  the dialog's Cancel closes it and nothing reopens it
 * HEAD's tbar.c: L2 and L3 FAIL un-elevated, L2 elevated.  Run it elevated too
 * (setup is): there the SC_CLOSE arrives not sent in.  Uses the real Start, taskbar, jump list,
 * keyboard and mouse: leave them alone for about 15 s.
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I../src32 -o jlclose.exe
 *     jlclose_test.c ../src32/tbar.c ../src32/w95box.c -lgdi32
 * usage: jlclose   (desktop, Windows 11; the primary monitor) */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "tbar.h"
#include "w95box.h"

static int fails;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static void pump(DWORD ms)
{
    DWORD t = GetTickCount();
    MSG m;
    while (GetTickCount() - t < ms) {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        Sleep(1);
    }
}

#define UI_EXIT (WM_APP + 1)
static DWORD g_ui_tid;
static HWND g_main, g_exit;
static HANDLE g_ready;
static volatile LONG g_closes;

static INT_PTR CALLBACK exit_dlg(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)l;
    if (m == WM_INITDIALOG) return TRUE;
    if (m == WM_COMMAND && LOWORD(w) == IDCANCEL) { DestroyWindow(h); g_exit = NULL; return TRUE; }
    return FALSE;
}

static HWND make_exit(void)
{
    struct { DLGTEMPLATE t; WORD menu, cls; WCHAR title[16]; } tpl;
    HWND p;
    memset(&tpl, 0, sizeof tpl);
    tpl.t.style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME;
    tpl.t.cx = 160; tpl.t.cy = 70;
    lstrcpyW(tpl.title, L"IS3 Jl Exit");
    p = CreateDialogIndirectParamA(GetModuleHandleA(NULL), &tpl.t, NULL, exit_dlg, 0);
    if (p) {
        SetWindowPos(p, NULL, 400, 300, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        ShowWindow(p, SW_SHOW);
    }
    return p;
}

static LRESULT CALLBACK main_wp(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_SYSCOMMAND && (w & 0xFFF0) == SC_CLOSE) {
        char cls[64] = "";
        HWND fg = GetForegroundWindow();
        if (fg) GetClassNameA(fg, cls, sizeof cls);
        printf("     SC_CLOSE reached the window: front %s%s, tbar's reason %d (0 held, 1 setup in front, 2 hold, 3 repost)\n",
               cls, fg == h ? " (the background)" : "", tbar_test_probe()->jl_pass);
        InterlockedIncrement(&g_closes);
        if (!g_exit) PostThreadMessageA(g_ui_tid, UI_EXIT, 0, 0);   /* as the engine: its dialog */
        return 0;
    }
    if (m == WM_CLOSE) return 0;
    if (m == WM_ERASEBKGND) {
        RECT r;
        HBRUSH b = CreateSolidBrush(RGB(0, 0, 128));
        GetClientRect(h, &r);
        FillRect((HDC)w, &r, b);
        DeleteObject(b);
        return 1;
    }
    return DefWindowProcA(h, m, w, l);
}

static DWORD WINAPI ui_thread(LPVOID p)
{
    WNDCLASSA wc;
    MONITORINFO mi;
    MSG m;
    (void)p;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = main_wp;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wc.lpszClassName = "IS3JlMain";
    RegisterClassA(&wc);
    mi.cbSize = sizeof mi;
    GetMonitorInfoA(MonitorFromPoint((POINT){0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
    g_main = CreateWindowA("IS3JlMain", "IS3 Jl Main", WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX,
                           mi.rcMonitor.left, mi.rcMonitor.top,
                           mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
                           NULL, NULL, wc.hInstance, NULL);
    ShowWindow(g_main, SW_SHOW);
    w95_frame_hook(g_main);                    /* as setup's own background */
    PeekMessageA(&m, NULL, 0, 0, PM_NOREMOVE);
    SetEvent(g_ready);
    while (GetMessageA(&m, NULL, 0, 0) > 0) {
        if (!m.hwnd && m.message == UI_EXIT) { if (!g_exit) g_exit = make_exit(); continue; }
        if (g_exit && IsDialogMessageA(g_exit, &m)) continue;
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    return 0;
}

static void key(WORD vk, int up)
{
    INPUT i;
    memset(&i, 0, sizeof i);
    i.type = INPUT_KEYBOARD;
    i.ki.wVk = vk;
    i.ki.dwFlags = (up ? KEYEVENTF_KEYUP : 0) | (vk == VK_LWIN ? KEYEVENTF_EXTENDEDKEY : 0);
    SendInput(1, &i, sizeof i);
}

static void click(int x, int y, int right)
{
    INPUT i[2];
    SetCursorPos(x, y);
    pump(120);
    memset(i, 0, sizeof i);
    i[0].type = i[1].type = INPUT_MOUSE;
    i[0].mi.dwFlags = right ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_LEFTDOWN;
    i[1].mi.dwFlags = right ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_LEFTUP;
    SendInput(1, &i[0], sizeof i[0]);
    pump(60);
    SendInput(1, &i[1], sizeof i[1]);
}

/* the taskbar over the background, as seen: its screen area not the
 * background's navy (z-order alone is not enough: with Start's window
 * holding the front the taskbar is drawn over a background it is
 * z-ordered behind; HEAD's run) */
static int tray_over(HWND bg)
{
    HWND tray = FindWindowA("Shell_TrayWnd", NULL);
    RECT r;
    HDC s;
    int i, navy = 0;
    (void)bg;
    if (!tray || !GetWindowRect(tray, &r)) return 0;
    s = GetDC(NULL);
    for (i = 1; i <= 5; i++) {                       /* five points along it, clear of the buttons' middle */
        COLORREF c = GetPixel(s, r.left + (r.right - r.left) * i / 6, r.bottom - 3);
        if (c == RGB(0, 0, 128)) navy++;
    }
    ReleaseDC(NULL, s);
    return navy < 5;
}

/* the background's taskbar button: jlclose_btn.ps1 beside this exe */
static int button_center(POINT *pt)
{
    char exe[MAX_PATH], cmd[MAX_PATH * 2], out[64], *s;
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    HANDLE rd, wr;
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD n = 0;
    GetModuleFileNameA(NULL, exe, sizeof exe);
    if ((s = strrchr(exe, '\\')) != NULL) s[1] = 0;
    wsprintfA(cmd, "powershell.exe -NoProfile -ExecutionPolicy Bypass -File \"%sjlclose_btn.ps1\" jlclose", exe);
    if (!CreatePipe(&rd, &wr, &sa, 0)) return 0;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = wr;
    si.hStdError = wr;
    if (!CreateProcessA(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        CloseHandle(rd);
        CloseHandle(wr);
        return 0;
    }
    CloseHandle(wr);
    WaitForSingleObject(pi.hProcess, 20000);
    memset(out, 0, sizeof out);
    ReadFile(rd, out, sizeof out - 1, &n, NULL);
    CloseHandle(rd);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return sscanf(out, "%ld %ld", &pt->x, &pt->y) == 2;
}

static HWND jump_list(void)
{
    char t[64];
    HWND fg = GetForegroundWindow();
    if (fg && GetWindowTextA(fg, t, sizeof t) && !strncmp(t, "Jump List", 9)) return fg;
    return NULL;
}

int main(void)
{
    RECT jr;
    POINT bc;
    DWORD t;
    HWND jl = NULL, cursor_back;
    POINT old;
    int i, front = 0, behind = 0;
    char what[160];

    GetCursorPos(&old);
    tbar_test_class("IS3JlMain");
    g_ready = CreateEventA(NULL, TRUE, FALSE, NULL);
    CloseHandle(CreateThread(NULL, 0, ui_thread, NULL, 0, &g_ui_tid));
    WaitForSingleObject(g_ready, 5000);
    tbar_init(NULL);
    SetForegroundWindow(g_main);
    pump(1500);
    if (!button_center(&bc)) {
        printf("SKIP no taskbar button found for the background (jlclose_btn.ps1)\n");
        return 2;
    }
    key(VK_LWIN, 0); key(VK_LWIN, 1);                   /* Start: the taskbar comes up */
    pump(1000);
    click(bc.x, bc.y, 1);
    for (i = 0; i < 30 && !(jl = jump_list()); i++) pump(100);
    if (!jl) {
        printf("SKIP the jump list did not open\n");
        key(VK_ESCAPE, 0); key(VK_ESCAPE, 1);
        return 2;
    }
    pump(500);
    GetWindowRect(jl, &jr);
    click((jr.left + jr.right) / 2, jr.bottom - 28, 0);   /* "Close window", its bottom item */
    for (i = 0; i < 30 && !g_exit; i++) pump(100);
    check(g_exit != NULL, "L1 the jump list's Close window opened the dialog");
    t = GetTickCount();
    while (g_exit && GetTickCount() - t < 2000) {
        if (!front && GetForegroundWindow() == g_exit) front = 1;
        if (!behind && !tray_over(g_main)) behind = 1;
        if (front && behind) break;
        pump(20);
    }
    {
        char cls[64] = "";
        HWND fg = GetForegroundWindow();
        if (fg) GetClassNameA(fg, cls, sizeof cls);
        sprintf(what, "L2 the dialog has the front (front at the end: %s)", cls);
        check(front, what);
    }
    sprintf(what, "L3 the taskbar behind the background (over it at the end: %d)", tray_over(g_main));
    check(behind && !tray_over(g_main), what);
    if (g_exit) PostMessageA(g_exit, WM_COMMAND, IDCANCEL, 0);
    pump(2500);
    sprintf(what, "L4 closed, nothing reopened it (SC_CLOSE seen %ld time(s), probe jl_closes %d)",
            (long)g_closes, tbar_test_probe()->jl_closes);
    check(g_exit == NULL, what);
    cursor_back = NULL;
    (void)cursor_back;
    SetCursorPos(old.x, old.y);
    PostMessageA(g_main, WM_NULL, 0, 0);
    printf(fails ? "FAILED (%d failures)\n" : "PASSED (0 failures)\n", fails);
    return fails ? 1 : 0;
}
