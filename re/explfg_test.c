/* Harness: back to the installer after an Explorer folder (x86redir.c
 * hook_WinExec / back_to_installer, owner field round 2026-11-15).  This
 * exe plays the engine image (is3x86.dll patches its IAT): its window is
 * made active (a click on its caption), then it runs
 * WinExec("explorer.exe <scratch>\<unique folder>") as the scripts do.
 *   1  the folder window opened (a window titled with the folder name)
 *   2  2.5 s later the folder window still has the front (owner, RC46,
 *      2026-11-21: "keep the explorer window ..., but auto focus back to
 *      setup when any next dialog appears after"; was: the installer in
 *      front again, the 11-15 rule, which failed from RC46 on)
 *   3  setup's next dialog (a new #32770 of this process) takes the front
 *      back within 1.5 s
 * The folder window and the dialog are closed afterwards.  uquote 10e-10h
 * cover the rule's other cases (the copy dialog, the late folder, the
 * background raised with the dialog).
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o explfg.exe explfg_test.c
 * usage: explfg <is3x86.dll | none> <scratch dir> */
#include <windows.h>
#include <stdio.h>
#include <string.h>

static int fails;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static const char *g_leaf;
static HWND g_found;
static BOOL CALLBACK find_folder(HWND h, LPARAM l)
{
    char t[MAX_PATH];
    (void)l;
    if (IsWindowVisible(h) && GetWindowTextA(h, t, sizeof t) && strstr(t, g_leaf)) {
        g_found = h;
        return FALSE;
    }
    return TRUE;
}

static void pump(DWORD ms)
{
    MSG m;
    DWORD t = GetTickCount();
    while (GetTickCount() - t < ms) {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        Sleep(10);
    }
}

int main(int argc, char **argv)
{
    char dir[MAX_PATH], cmd[MAX_PATH + 32], leaf[64], what[200];
    WNDCLASSA wc;
    HWND w;
    RECT r;
    INPUT in[2];
    UINT x;

    if (argc != 3) { printf("usage: explfg <is3x86.dll | none> <scratch dir>\n"); return 2; }
    if (lstrcmpiA(argv[1], "none") && !LoadLibraryA(argv[1])) { printf("load failed\n"); return 2; }
    snprintf(leaf, sizeof leaf, "IS3 folder %lu", GetTickCount());
    snprintf(dir, sizeof dir, "%s\\%s", argv[2], leaf);
    CreateDirectoryA(dir, NULL);
    g_leaf = leaf;

    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "IS3ExplFgTest";
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    RegisterClassA(&wc);
    w = CreateWindowExA(0, wc.lpszClassName, "Setup Complete", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
                        200, 200, 400, 200, NULL, NULL, wc.hInstance, NULL);
    ShowWindow(w, SW_SHOW);
    pump(300);
    GetWindowRect(w, &r);
    SetCursorPos((r.left + r.right) / 2, r.top + 10);
    memset(in, 0, sizeof in);
    in[0].type = in[1].type = INPUT_MOUSE;
    in[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    in[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput(2, in, sizeof in[0]);
    pump(400);
    if (GetForegroundWindow() != w) { printf("skip: could not make the test window active\n"); return 2; }

    snprintf(cmd, sizeof cmd, "explorer.exe %s", dir);
    x = WinExec(cmd, SW_SHOWNORMAL);
    pump(2500);
    g_found = NULL;
    EnumWindows(find_folder, 0);
    check(x > 31 && g_found != NULL, "1 the folder window opened");
    snprintf(what, sizeof what, "2 the folder window keeps the front (foreground %p, folder %p)",
             (void *)GetForegroundWindow(), (void *)g_found);
    check(g_found && GetAncestor(GetForegroundWindow(), GA_ROOTOWNER) ==
                     GetAncestor(g_found, GA_ROOTOWNER), what);
    {
        HWND d = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "Setup Complete",
                                 WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                                 260, 260, 320, 160, NULL, NULL, wc.hInstance, NULL);
        DWORD t0 = GetTickCount();
        while (d && GetForegroundWindow() != d && GetTickCount() - t0 < 1500) pump(25);
        snprintf(what, sizeof what, "3 setup's next dialog takes the front (%lu ms; foreground %p, dialog %p)",
                 (unsigned long)(GetTickCount() - t0), (void *)GetForegroundWindow(), (void *)d);
        check(d && GetForegroundWindow() == d, what);
        if (d) DestroyWindow(d);
    }
    if (g_found) PostMessageA(g_found, WM_CLOSE, 0, 0);
    pump(500);
    RemoveDirectoryA(dir);
    printf("%s: %d failure(s)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
