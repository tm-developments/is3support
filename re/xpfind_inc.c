/* Force-included: a FindFirstFileA that lists as NT 4 / 2000 / (supposed)
 * XP do, without FILE_SHARE_DELETE, and no SetFileInformationByHandle.
 *   -include xpfind_inc.c on the sources under test. */
#define COBJMACROS
#include <windows.h>
#include <string.h>
__attribute__((unused)) static HANDLE xp_find(LPCSTR p, WIN32_FIND_DATAA *fd)
{
    char d[MAX_PATH];
    char *s;
    HANDLE h;
    lstrcpynA(d, p, MAX_PATH);
    s = strrchr(d, 92);   /* the last backslash */
    if (s) {
        *s = 0;
        h = CreateFileA(d, FILE_LIST_DIRECTORY | SYNCHRONIZE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                        OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
        if (h == INVALID_HANDLE_VALUE) return h;
        CloseHandle(h);
    }
    return FindFirstFileA(p, fd);
}
__attribute__((unused)) static FARPROC xp_gpa(HMODULE m, LPCSTR n)
{
    if (n && ((ULONG_PTR)n >> 16) && !strcmp(n, "SetFileInformationByHandle")) return NULL;
    return GetProcAddress(m, n);
}
#define FindFirstFileA xp_find
#define GetProcAddress xp_gpa
