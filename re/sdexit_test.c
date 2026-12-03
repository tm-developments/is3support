/* Harness: the script's own restart lifts the shutdown block, through the
 * real is3x86.dll (RC49 step 4 d; sdblock_test.c S5 calls tbar_sd_lift
 * directly, so the hook that calls it had never run: x86redir.c
 * hook_ExitWindowsEx, the engine image's IAT entry).
 * This exe plays the engine image: is3x86.dll patches its IAT at load and
 * starts the watcher.  An "engine" thread holds a visible unowned main
 * window of class InstallShield_Win and a copy dialog with a visible
 * ISBarCls gauge, so the watcher puts the block on by itself.
 *  E1  the block is on: the main window answers WM_QUERYENDSESSION FALSE
 *      (sent from another thread, as Windows asks)
 *  E2  ExitWindowsEx(EWX_REBOOT) called through this image's IAT: it fails
 *      (the restart privilege is REMOVED from this process's token first,
 *      and checked gone; without that check the call is never made)
 *  E3  after it: the main window and the copy dialog answer TRUE
 *  E4  still TRUE after 2 s more with the gauge up (lifted for good)
 * With "none" instead of the DLL nothing blocks: E1 fails (control).
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o sdexit.exe sdexit_test.c
 * usage: sdexit <is3x86.dll | none>   (Vista or later; nothing restarts) */
#include <windows.h>
#include <stdio.h>
#include <string.h>

static int fails, runs;
static void check(int ok, const char *what)
{
    runs++;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

#define UI_QUIT (WM_APP + 3)
static HWND g_main, g_copy;
static HANDLE g_ready;

static DWORD WINAPI ui_thread(LPVOID p)
{
    WNDCLASSA wc;
    MSG m;
    HWND gauge;
    (void)p;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = "InstallShield_Win";
    RegisterClassA(&wc);
    wc.lpszClassName = "IS3SdxPage";
    RegisterClassA(&wc);
    wc.lpszClassName = "ISBarCls";
    wc.cbWndExtra = 16;
    RegisterClassA(&wc);
    g_main = CreateWindowExA(0, "InstallShield_Win", "Installing IS3 Sdx Test",
                             WS_OVERLAPPEDWINDOW | WS_VISIBLE, 80, 80, 520, 360,
                             NULL, NULL, wc.hInstance, NULL);
    g_copy = CreateWindowExA(0, "IS3SdxPage", "IS3 Sdx Copy", WS_POPUP | WS_CAPTION | WS_VISIBLE,
                             160, 300, 300, 100, g_main, NULL, wc.hInstance, NULL);
    gauge = CreateWindowExA(0, "ISBarCls", "", WS_CHILD | WS_VISIBLE, 10, 10, 200, 20,
                            g_copy, NULL, wc.hInstance, NULL);
    SetWindowLongA(gauge, 8, 40);
    PeekMessageA(&m, NULL, 0, 0, PM_NOREMOVE);
    SetEvent(g_ready);
    while (GetMessageA(&m, NULL, 0, 0) > 0) {
        if (!m.hwnd && m.message == UI_QUIT) { DestroyWindow(g_main); PostQuitMessage(0); continue; }
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    return 0;
}

static int asks(HWND w)
{
    DWORD_PTR r = 99;
    if (!SendMessageTimeoutA(w, WM_QUERYENDSESSION, 0, 0, SMTO_NORMAL, 2000, &r)) return -1;
    return r ? 1 : 0;
}

/* Wait up to ms for the main window to answer want. */
static int wait_answer(int want, DWORD ms)
{
    DWORD t0 = GetTickCount();
    int a;
    do {
        a = asks(g_main);
        if (a == want) return a;
        Sleep(100);
    } while (GetTickCount() - t0 < ms);
    return a;
}

/* SeShutdownPrivilege removed from this process's token, then checked
 * absent.  1 = gone for sure. */
static int remove_shutdown_priv(void)
{
    HANDLE tok;
    TOKEN_PRIVILEGES tp;
    BYTE buf[4096];
    TOKEN_PRIVILEGES *have = (TOKEN_PRIVILEGES *)buf;
    DWORD n = 0, i;
    LUID luid;
    int present = 0;

    if (!LookupPrivilegeValueA(NULL, SE_SHUTDOWN_NAME, &luid)) return 0;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &tok)) return 0;
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Luid = luid;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_REMOVED;
    AdjustTokenPrivileges(tok, FALSE, &tp, 0, NULL, NULL);   /* ERROR_NOT_ALL_ASSIGNED = it was not there */
    if (!GetTokenInformation(tok, TokenPrivileges, buf, sizeof buf, &n)) { CloseHandle(tok); return 0; }
    for (i = 0; i < have->PrivilegeCount; i++)
        if (have->Privileges[i].Luid.LowPart == luid.LowPart &&
            have->Privileges[i].Luid.HighPart == luid.HighPart) present = 1;
    CloseHandle(tok);
    return !present;
}

int main(int argc, char **argv)
{
    char what[300];
    int a, b;
    BOOL r;
    DWORD err;

    if (argc != 2) { printf("usage: sdexit <is3x86.dll | none>\n"); return 2; }
    if (!GetProcAddress(GetModuleHandleA("user32.dll"), "ShutdownBlockReasonCreate")) {
        printf("SKIP no shutdown reason API (before Vista)\n");
        return 2;
    }
    /* The privilege first, before anything else can call ExitWindowsEx. */
    if (!remove_shutdown_priv()) {
        printf("SKIP could not remove SeShutdownPrivilege: ExitWindowsEx not called\n");
        return 2;
    }
    if (lstrcmpiA(argv[1], "none") && !LoadLibraryA(argv[1])) {
        printf("FAIL could not load %s (%lu)\n", argv[1], GetLastError());
        return 1;
    }
    g_ready = CreateEventA(NULL, TRUE, FALSE, NULL);
    CloseHandle(CreateThread(NULL, 0, ui_thread, NULL, 0, NULL));
    WaitForSingleObject(g_ready, 5000);

    a = wait_answer(0, 4000);              /* the watcher ticks about every 250 ms */
    sprintf(what, "E1 the gauge up: the block is on (main answers %d, want 0)", a);
    check(a == 0, what);

    SetLastError(0);
    r = ExitWindowsEx(EWX_REBOOT, SHTDN_REASON_MAJOR_APPLICATION | SHTDN_REASON_FLAG_PLANNED);
    err = GetLastError();
    sprintf(what, "E2 ExitWindowsEx through the IAT failed as it must without the privilege (ret %d, error %lu)",
            (int)r, err);
    check(!r, what);

    a = wait_answer(1, 1000);
    b = asks(g_copy);
    sprintf(what, "E3 after the script's restart: main %d, copy dialog %d (want 1, 1)", a, b);
    check(a == 1 && b == 1, what);

    Sleep(2000);
    a = asks(g_main);
    b = asks(g_copy);
    sprintf(what, "E4 2 s later, the gauge still up: main %d, copy dialog %d (want 1, 1)", a, b);
    check(a == 1 && b == 1, what);

    PostThreadMessageA(GetWindowThreadProcessId(g_main, NULL), UI_QUIT, 0, 0);
    Sleep(300);
    printf(fails ? "FAILED (%d of %d checks failed)\n" : "PASSED (%d of %d checks failed)\n", fails, runs);
    return fails ? 1 : 0;
}
