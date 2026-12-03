/* Harness: UNINST.EXE's look DLL (IS3.UninstLook\version.dll, the
 * theme-only build of x86redir.c) tells Explorer the file associations
 * changed -- SHChangeNotify(SHCNE_ASSOCCHANGED) at ExitProcess -- when the
 * program deleted a key or value under the classes root, and only then.
 * Owner field round 5, 2026-11-16 (Rugrats Print Shop: every association
 * key removed by the unInstaller, but Explorer kept the file type).
 *
 * The parent registers for SHCNE_ASSOCCHANGED and runs itself as a child:
 *   child <dll|none> class : creates HKCU\Software\Classes\.is3antest
 *                           (+ a value), deletes value and key
 *   child <dll|none> plain : the same under HKCU\Software\IS3AnTest
 * then counts notices that arrive within 3 s of the child's exit.  The
 * child loads the DLL first (its DllMain patches this exe's imports, as
 * for UNINST.EXE) and leaves with ExitProcess itself (this exe's import;
 * the CRT's exit would call msvcrt's).
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -o assocnote.exe assocnote_test.c -lshell32 -lole32
 * usage: assocnote <IS3.UninstLook\version.dll> [is3x86.dll]   (absolute paths;
 *        with is3x86.dll the child plays the engine image, as in hkstat) */
#include <windows.h>
#include <shlobj.h>
#include <stdio.h>
#include <string.h>

#define WM_NOTE (WM_APP + 1)

static int fails, g_notes;

static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static LRESULT CALLBACK wproc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_NOTE) {
        if ((LONG)l & SHCNE_ASSOCCHANGED) g_notes++;
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

static int child(const char *dll, const char *kind)
{
    HKEY k;
    /* class / write: under Software\Classes; plain / pwrite: elsewhere.
     * write / pwrite create and set only (an install); the others also
     * delete value and key (an uninstall). */
    int writes_only = !strcmp(kind, "write") || !strcmp(kind, "pwrite");
    const char *sub = (!strcmp(kind, "class") || !strcmp(kind, "write"))
                    ? "Software\\Classes\\.is3antest" : "Software\\IS3AnTest";
    DWORD disp;
    if (strcmp(dll, "none") && !LoadLibraryA(dll)) {
        printf("child: load failed %lu\n", GetLastError());
        ExitProcess(3);
    }
    if (RegCreateKeyExA(HKEY_CURRENT_USER, sub, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &k, &disp) ==
        ERROR_SUCCESS) {
        RegSetValueExA(k, "x", 0, REG_SZ, (const BYTE *)"1", 2);
        if (!writes_only) RegDeleteValueA(k, "x");
        RegCloseKey(k);
    }
    if (!writes_only) RegDeleteKeyA(HKEY_CURRENT_USER, sub);
    Sleep(4000);                  /* the closing box still up (owner, 2026-11-16) */
    ExitProcess(0);
    return 0;
}

static int g_before;              /* notices that arrived while the child still ran */

static int run(const char *self, const char *dll, const char *kind)
{
    char cmd[3 * MAX_PATH];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD t0;
    MSG msg;
    g_notes = 0;
    sprintf(cmd, "\"%s\" -child \"%s\" %s", self, dll, kind);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return -1;
    for (t0 = GetTickCount(); GetTickCount() - t0 < 20000;) {
        if (WaitForSingleObject(pi.hProcess, 0) == WAIT_OBJECT_0) break;
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        Sleep(20);
    }
    g_before = g_notes;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    for (t0 = GetTickCount(); GetTickCount() - t0 < 3000;) {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        Sleep(20);
    }
    return g_notes;
}

int main(int argc, char **argv)
{
    char self[MAX_PATH], what[160];
    WNDCLASSA wc;
    HWND h;
    LPITEMIDLIST desk = NULL;
    SHChangeNotifyEntry e;
    ULONG reg;
    int n;

    if (argc >= 4 && !strcmp(argv[1], "-child")) return child(argv[2], argv[3]);
    if (argc < 2) return 2;
    GetModuleFileNameA(NULL, self, sizeof self);

    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = wproc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "AssocNote";
    RegisterClassA(&wc);
    h = CreateWindowExA(0, "AssocNote", "", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, wc.hInstance, NULL);
    SHGetSpecialFolderLocation(NULL, CSIDL_DESKTOP, &desk);
    e.pidl = desk;
    e.fRecursive = TRUE;
    reg = SHChangeNotifyRegister(h, SHCNRF_ShellLevel, SHCNE_ASSOCCHANGED, WM_NOTE, 1, &e);
    check(reg != 0, "registered for SHCNE_ASSOCCHANGED");
    {   /* the harness hears a notice at all */
        DWORD t0;
        MSG msg;
        g_notes = 0;
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
        for (t0 = GetTickCount(); GetTickCount() - t0 < 3000;) {
            while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
            Sleep(20);
        }
        sprintf(what, "harness hears its own SHCNE_ASSOCCHANGED (%d)", g_notes);
        check(g_notes >= 1, what);
    }

    n = run(self, argv[1], "class");
    sprintf(what, "with the look DLL, class key deleted: notice sent (%d)", n);
    check(n >= 1, what);
    sprintf(what, "  ... while the program was still running, before its exit (%d)", g_before);
    check(g_before >= 1, what);
    n = run(self, argv[1], "plain");
    sprintf(what, "with the look DLL, ordinary key deleted: no notice (%d)", n);
    check(n == 0, what);
    n = run(self, "none", "class");
    sprintf(what, "without the DLL, class key deleted: no notice (%d)", n);
    check(n == 0, what);
    n = run(self, argv[1], "write");
    sprintf(what, "with the look DLL, class key only written: no notice (%d)", n);
    check(n == 0, what);
    RegDeleteKeyA(HKEY_CURRENT_USER, "Software\\Classes\\.is3antest");   /* parent: unhooked */

    if (argc >= 3) {   /* is3x86.dll playing the engine image (as hkstat) */
        n = run(self, argv[2], "write");
        sprintf(what, "engine: class key written (install): notice sent (%d)", n);
        check(n >= 1, what);
        sprintf(what, "  ... while the engine was still running, before its exit (%d)", g_before);
        check(g_before >= 1, what);
        RegDeleteKeyA(HKEY_CURRENT_USER, "Software\\Classes\\.is3antest");
        n = run(self, argv[2], "pwrite");
        sprintf(what, "engine: ordinary key written: no notice (%d)", n);
        check(n == 0, what);
        RegDeleteKeyA(HKEY_CURRENT_USER, "Software\\IS3AnTest");
        n = run(self, argv[2], "class");
        sprintf(what, "engine: class key written and deleted (script uninstall): notice (%d)", n);
        check(n >= 1, what);
    }

    if (reg) SHChangeNotifyDeregister(reg);
    printf("%d failure(s)\n", fails);
    return fails ? 1 : 0;
}
