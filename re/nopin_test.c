/* Harness: no "Pin to taskbar" on setup's / the uninstaller's jump list
 * (owner, Windows 7, 2026-11-24: UNINST.EXE's right-click jump list offered
 * Pin to taskbar).  src32/tbar.c tbar_no_pin sets the window property
 * System.AppUserModel.PreventPinning; x86redir.c calls it at every
 * top-level WM_SHOWWINDOW (nofade_cwp).  Read back through the window's
 * property store.
 *   D1 tbar_no_pin on a shown top-level window: PreventPinning = TRUE
 *   D2 a child window: left alone
 *   L1 (with is3x86.dll; this exe plays the engine) a window made and
 *      shown through the patched imports gets it with no call of ours
 * "none" in place of the DLL: L1 FAIL (stock: nothing sets it).
 * Windows 7 or later (else: skip).
 * Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -I../src32 -o nopin.exe
 *     nopin_test.c ../src32/tbar.c ../src32/w95box.c -lgdi32
 * usage: nopin <is3x86.dll | none>   (project folder) */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "tbar.h"

static int fails;

static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

typedef struct { GUID fmtid; DWORD pid; } pkey;
typedef struct { WORD vt, r1, r2, r3; union { short b; LONGLONG pad; } u; } pvar;
typedef struct pstore pstore;
typedef struct {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(pstore *, REFIID, void **);
    ULONG   (STDMETHODCALLTYPE *AddRef)(pstore *);
    ULONG   (STDMETHODCALLTYPE *Release)(pstore *);
    HRESULT (STDMETHODCALLTYPE *GetCount)(pstore *, DWORD *);
    HRESULT (STDMETHODCALLTYPE *GetAt)(pstore *, DWORD, pkey *);
    HRESULT (STDMETHODCALLTYPE *GetValue)(pstore *, const pkey *, pvar *);
    HRESULT (STDMETHODCALLTYPE *SetValue)(pstore *, const pkey *, const pvar *);
    HRESULT (STDMETHODCALLTYPE *Commit)(pstore *);
} pstore_vt;
struct pstore { const pstore_vt *lpVtbl; };
typedef HRESULT (WINAPI *get_t)(HWND, REFIID, void **);
static get_t g_get;

/* 1 PreventPinning TRUE, 0 not set / FALSE, -1 could not read. */
static int pinned_off(HWND h)
{
    static const GUID iid = { 0x886d8eeb, 0x8cf2, 0x4446, { 0x8d, 0x02, 0xcd, 0xba, 0x1d, 0xbd, 0xcf, 0x99 } };
    static const pkey k = { { 0x9f4c2855, 0x9f79, 0x4b39, { 0xa8, 0xd0, 0xe1, 0xd4, 0x2d, 0xe1, 0xd5, 0xf3 } }, 9 };
    pstore *ps = NULL;
    pvar v;
    int r = -1;
    if (!g_get || FAILED(g_get(h, &iid, (void **)&ps)) || !ps) return -1;
    memset(&v, 0, sizeof v);
    if (SUCCEEDED(ps->lpVtbl->GetValue(ps, &k, &v))) r = v.vt == 11 && v.u.b != 0;
    ps->lpVtbl->Release(ps);
    return r;
}

static void pump(DWORD ms)
{
    DWORD end = GetTickCount() + ms;
    MSG m;
    while ((LONG)(end - GetTickCount()) > 0) {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        Sleep(10);
    }
}

static HWND make(const char *title, DWORD style, HWND parent)
{
    return CreateWindowExA(0, "STATIC", title, style, 100, 100, 300, 200, parent, NULL,
                           GetModuleHandleA(NULL), NULL);
}

int main(int argc, char **argv)
{
    HWND a, c, l;
    int stock;
    if (argc != 2 && !(argc == 3 && !lstrcmpiA(argv[1], "uninst"))) {
        printf("usage: nopin <is3x86.dll | none>  |  nopin uninst <UNINST.EXE beside its look>\n");
        return 2;
    }
    g_get = (get_t)(void (*)(void))GetProcAddress(LoadLibraryA("shell32.dll"), "SHGetPropertyStoreForWindow");
    if (!g_get) { printf("skip: no SHGetPropertyStoreForWindow (before Windows 7)\n"); return 0; }
    if (argc == 3) {
        /* U1: the real UNINST.EXE with the look; with no log it shows its
         * error box at once: every visible top-level window of it marked */
        STARTUPINFOA si;
        PROCESS_INFORMATION pi;
        char cmd[MAX_PATH + 4];
        int seen = 0, marked = 0;
        HWND w = NULL;
        typedef HRESULT (WINAPI *ci_t)(LPVOID);
        ci_t ci = (ci_t)(void (*)(void))GetProcAddress(LoadLibraryA("ole32.dll"), "CoInitialize");
        if (ci) ci(NULL);
        memset(&si, 0, sizeof si);
        si.cb = sizeof si;
        sprintf(cmd, "\"%s\"", argv[2]);
        if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
            printf("FAIL start %s: %lu\n", argv[2], GetLastError());
            return 2;
        }
        pump(2500);
        while ((w = FindWindowExA(NULL, w, NULL, NULL)) != NULL) {
            DWORD pid = 0;
            GetWindowThreadProcessId(w, &pid);
            if (pid != pi.dwProcessId || !IsWindowVisible(w)) continue;
            seen++;
            if (pinned_off(w) == 1) marked++;
        }
        TerminateProcess(pi.hProcess, 0);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        printf("     UNINST.EXE: %d visible top-level window(s), %d marked\n", seen, marked);
        check(seen > 0 && marked == seen, "U1 the real UNINST.EXE: its windows may not be pinned");
        printf("%s\n", fails ? "FAILED" : "PASSED");
        return fails != 0;
    }
    stock = !lstrcmpiA(argv[1], "none");

    a = make("IS3 NoPin D1", WS_OVERLAPPEDWINDOW, NULL);
    ShowWindow(a, SW_SHOWNOACTIVATE);
    pump(100);
    tbar_no_pin(a);                     /* no COM on this thread yet: it brings its own */
    {
        typedef HRESULT (WINAPI *ci_t)(LPVOID);
        ci_t ci = (ci_t)(void (*)(void))GetProcAddress(LoadLibraryA("ole32.dll"), "CoInitialize");
        if (ci) ci(NULL);               /* reading needs COM; the value must have stayed */
    }
    check(pinned_off(a) == 1, "D1 tbar_no_pin (no COM before): PreventPinning TRUE, kept after its own COM ended");
    {
        HWND b = make("IS3 NoPin D0", WS_OVERLAPPEDWINDOW, NULL);
        ShowWindow(b, SW_SHOWNOACTIVATE);
        check(pinned_off(b) == 0, "D0 a window nobody marked: may be pinned (property unset)");
        DestroyWindow(b);
    }
    c = make("IS3 NoPin child", WS_CHILD | WS_VISIBLE, a);
    tbar_no_pin(c);
    check(!GetPropA(c, "IS3NoPin"), "D2 a child window: left alone");
    DestroyWindow(a);

    if (!stock && !LoadLibraryA(argv[1])) { printf("FAIL load %s: %lu\n", argv[1], GetLastError()); return 2; }
    printf("%s\n", stock ? "stock (no DLL)" : argv[1]);
    l = make("IS3 NoPin L1", WS_OVERLAPPEDWINDOW, NULL);   /* through the patched import */
    ShowWindow(l, SW_SHOWNOACTIVATE);
    pump(200);
    check(pinned_off(l) == 1, "L1 a window made and shown by the engine image: PreventPinning TRUE");
    DestroyWindow(l);
    printf("%s\n", fails ? "FAILED" : "PASSED");
    return fails != 0;
}
