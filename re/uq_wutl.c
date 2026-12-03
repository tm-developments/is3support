/* Stand-in _WUTL95.DLL for uquote_test.c case 9 (RC43): Wgrp95AddItemEx
 * only writes the command line it was handed to <its folder>\cmd.txt,
 * as the real one (WUTL95i 0x100013A3) would split into target and
 * arguments, and (RC46, case 11) its icon file to icon.txt.  Build (from re/):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -shared -Wl,--kill-at
 *     -o _wutl95.dll uq_wutl.c */
#include <windows.h>
#include <stdio.h>
#include <string.h>

static HMODULE g_me;

BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID r)
{
    (void)r;
    if (why == DLL_PROCESS_ATTACH) g_me = h;
    return TRUE;
}

__declspec(dllexport) INT WINAPI Wgrp95AddItemEx(DWORD hwnd, LPCSTR grp, LPCSTR name,
    LPCSTR cmd, LPCSTR wdir, LPCSTR icon, DWORD ix, LPCSTR hotkey, DWORD show, DWORD a9)
{
    char p[MAX_PATH];
    FILE *f;
    (void)hwnd; (void)grp; (void)name; (void)wdir; (void)ix;
    (void)hotkey; (void)show; (void)a9;
    GetModuleFileNameA(g_me, p, sizeof p);
    strcpy(strrchr(p, '\\') + 1, "cmd.txt");
    f = fopen(p, "wb");
    if (f) { fputs(cmd ? cmd : "", f); fclose(f); }
    strcpy(strrchr(p, '\\') + 1, "icon.txt");
    f = fopen(p, "wb");
    if (f) { fputs(icon ? icon : "", f); fclose(f); }
    return 1;
}

/* RC44, case 10 (Mr. Photo's folder windows): Wgrp95Show as WUTL95i does
 * it (0x100017B7): FindWindowA("CabinetWClass", <the folder's name>),
 * else WinExec("explorer.exe <folder>").  Appends "found" or "exec <r>"
 * to <its folder>\show.txt. */
__declspec(dllexport) INT WINAPI Wgrp95Show(DWORD hwnd, LPCSTR folder, DWORD cmd)
{
    char p[MAX_PATH], c[MAX_PATH + 16];
    const char *name = strrchr(folder, '\\');
    HWND w;
    FILE *f;
    UINT r = 0;
    (void)hwnd; (void)cmd;
    name = name ? name + 1 : folder;
    w = FindWindowA("CabinetWClass", name);
    if (!w) {
        lstrcpyA(c, "explorer.exe ");
        lstrcatA(c, folder);
        r = WinExec(c, SW_SHOWNORMAL);
    }
    GetModuleFileNameA(g_me, p, sizeof p);
    strcpy(strrchr(p, '\\') + 1, "show.txt");
    f = fopen(p, "ab");
    if (f) { if (w) fputs("found\n", f); else fprintf(f, "exec %u\n", r); fclose(f); }
    return 1;
}

/* wdfree_test.c case 11 (FR8, 2026-11-27): a WinExec made from WUTL95's
 * own import slot, as its Wgrp95Show does. */
__declspec(dllexport) UINT WINAPI UqWinExec(LPCSTR cmd, UINT show)
{
    return WinExec(cmd, show);
}
