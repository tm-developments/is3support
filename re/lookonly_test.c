/* Harness: the shared look DLL's look-only mode (owner 2026-11-27: ONE
 * shared IS3.UninstLook\version.dll; the setup picker, manual ZIP only,
 * marks itself by exporting IS3LookOnly).  src32/x86redir.c init (theme-
 * only branch), tbar.c tbar_look_only.
 * Built twice from this file: lookmark.exe (-DMARKED: exports
 * IS3LookOnly, plays the picker) and lookplain.exe (no export, plays any
 * other host).  Each loads the look DLL by its path, then shows a message
 * box through its own (patched) MessageBoxA and looks at it:
 *   L1 the Windows 95 look is on (IS3X86_MsgBoxProc on the box): both
 *   L2 "Pin to taskbar" removal (IS3NoPin on the box): marked none,
 *      plain set (the behavior every host had before; HEAD sets it on the
 *      marked host too: FAIL there)
 *   L3 the process's shut-down level is Windows' default 0x280 (no
 *      holder's 0x3FF): both
 * Build (from re/, w64devkit):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -DMARKED -o lookmark.exe lookonly_test.c
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o lookplain.exe lookonly_test.c
 * usage: lookmark <IS3.UninstLook\version.dll>   (and lookplain the same) */
#include <windows.h>
#include <stdio.h>
#include <string.h>

#ifdef MARKED
__declspec(dllexport) int IS3LookOnly = 1;
#define WHO "marked"
#else
#define WHO "plain"
#endif

static int fails;
static volatile LONG g_look, g_nopin, g_seen;

static void check(int ok, const char *what)
{
    printf("%s %s %s\n", ok ? "ok  " : "FAIL", WHO, what);
    if (!ok) fails++;
}

static DWORD g_main_tid;

static BOOL CALLBACK find_box(HWND h, LPARAM lp)
{
    char cls[64], txt[64];
    (void)lp;
    if (!GetClassNameA(h, cls, sizeof cls)) cls[0] = 0;
    if (!GetWindowTextA(h, txt, sizeof txt)) txt[0] = 0;
    if (lp == 0) { printf("     window %p class \"%s\" text \"%s\" visible %d\n",
                          (void *)h, cls, txt, IsWindowVisible(h)); return TRUE; }
    if (!IsWindowVisible(h) || lstrcmpA(txt, "lookonly")) return TRUE;
    *(HWND *)lp = h;
    return FALSE;
}

static DWORD WINAPI watcher(LPVOID p)
{
    HWND box = NULL;
    int i;
    (void)p;
    for (i = 0; i < 100 && !box; i++) { Sleep(50); EnumThreadWindows(g_main_tid, find_box, (LPARAM)&box); }
    if (!box) {
        printf("FAIL %s no box after 5 s; the main thread's windows:\n", WHO);
        EnumThreadWindows(g_main_tid, find_box, 0);
        fflush(stdout);
        ExitProcess(3);
    }
    if (box) {
        Sleep(500);                                 /* the show's work done */
        InterlockedExchange(&g_seen, 1);
        InterlockedExchange(&g_look, GetPropA(box, "IS3X86_MsgBoxProc") != NULL);
        InterlockedExchange(&g_nopin, GetPropA(box, "IS3NoPin") != NULL);
        PostMessageA(box, WM_CLOSE, 0, 0);
        PostMessageA(box, WM_COMMAND, IDOK, 0);
    }
    return 0;
}

int main(int argc, char **argv)
{
    HANDLE t;
    DWORD level = 0, flags = 0;
    char what[256];
    if (argc < 2) { printf("usage: %s <IS3.UninstLook\\version.dll>\n", argv[0]); return 2; }
    if (!LoadLibraryA(argv[1])) { printf("FAIL load %s: %lu\n", argv[1], GetLastError()); return 2; }
    g_main_tid = GetCurrentThreadId();
    t = CreateThread(NULL, 0, watcher, NULL, 0, NULL);
    MessageBoxA(NULL, "look-only harness", "lookonly", MB_OK);
    WaitForSingleObject(t, 10000);
    CloseHandle(t);
    check(g_seen != 0, "the box was found");
    check(g_look != 0, "L1 the Windows 95 look on the box");
#ifdef MARKED
    check(g_nopin == 0, "L2 no \"Pin to taskbar\" removal");
#else
    check(g_nopin != 0, "L2 \"Pin to taskbar\" removed as before");
#endif
    GetProcessShutdownParameters(&level, &flags);
    sprintf(what, "L3 shut-down level 0x%lX (want 0x280)", level);
    check(level == 0x280, what);
    fflush(stdout);
    printf(fails ? "FAILED %d\n" : "PASSED\n", fails);
    return fails ? 1 : 0;
}
