/* Stand-in _WUTL95.DLL for stmenu_test.c (2026-11-24): its own imports
 * (FindFirstFileA, DeleteFileA, MultiByteToWideChar, WinExec) are the ones
 * is3x86.dll's wutl_patch wraps.  Build (from re/, into the scratch dir):
 *   i686-w64-mingw32-gcc -std=c99 -Wall -Wextra -shared -Wl,--kill-at
 *     -o <scratch>\_wutl95.dll sm_wutl.c */
#include <windows.h>

/* 1 when FindFirstFileA finds path. */
__declspec(dllexport) INT WINAPI SmFind(LPCSTR path)
{
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(path, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    FindClose(h);
    return 1;
}

/* path through MultiByteToWideChar with count n (-1, or a length). */
__declspec(dllexport) INT WINAPI SmWide(LPCSTR path, INT n, LPWSTR out, INT cap)
{
    return MultiByteToWideChar(CP_ACP, 0, path, n, out, cap);
}

__declspec(dllexport) UINT WINAPI SmExec(LPCSTR cmd)
{
    return WinExec(cmd, SW_HIDE);
}

/* kernel32's own function: GetProcAddress from this (non-engine) module is
 * not answered with the engine's hooks. */
__declspec(dllexport) FARPROC WINAPI SmProc(LPCSTR name)
{
    return GetProcAddress(GetModuleHandleA("kernel32.dll"), name);
}

__declspec(dllexport) BOOL WINAPI SmDelete(LPCSTR path)
{
    return DeleteFileA(path);
}
