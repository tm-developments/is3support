/* privtree.c -- the private folder's pin for a deletion, and the engine's
 * own _ISTMP<n>.DIR inside it.  Shared by setup32.exe (isdel.c, the sweep
 * of stale folders) and _isdel.exe (isdelagent.c).  See privtree.h.
 *
 * 2026-11-30 (owner, XP x64 C3: four old _is3 folders, each with an
 * _ISTMP0.DIR): the engine makes its support folder beside itself and
 * removes it when it ends.  A setup that is cut off (Task Manager, a
 * power-off, a shut down) leaves it; the deleter then found its folder
 * not empty, and the next setup's sweep took no folder with a subfolder
 * in it, so they stayed for good.
 */
#include "privtree.h"
#include "is3util.h"

#include <string.h>

#define TREE_DEPTH 8
#define TREE_MAX   4096

/* _ISTMP + digits + .DIR: the engine's names, nothing else. */
int is3_istmp_name(const char *s)
{
    int i = 6;
    if (_strnicmp(s, "_ISTMP", 6) != 0) return 0;
    while (s[i] >= '0' && s[i] <= '9') i++;
    return i > 6 && i < 12 && lstrcmpiA(s + i, ".DIR") == 0;
}

/* 1 if this process runs elevated (Vista on, UAC on), else 0. */
static int elevated(void)
{
    HANDLE tok;
    DWORD elev = 0, got = 0;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return 0;
    if (!GetTokenInformation(tok, (TOKEN_INFORMATION_CLASS)20 /* TokenElevation */,
                             &elev, sizeof elev, &got))
        elev = 0;
    CloseHandle(tok);
    return elev != 0;
}

/* 1 if the object behind h is owned by Administrators or SYSTEM (what an
 * elevated launcher's make_private_dir creates).  A folder an unelevated
 * program made under the same name is the user's own: never swept by an
 * elevated launcher.  Unelevated (XP, UAC off), there is no boundary to
 * keep: every private-named folder, as before. */
static int admin_owned(HANDLE h)
{
    typedef DWORD (WINAPI *gsi_t)(HANDLE, int, SECURITY_INFORMATION, PSID *,
                                  PSID *, PACL *, PACL *, PSECURITY_DESCRIPTOR *);
    static SID_IDENTIFIER_AUTHORITY nt = { SECURITY_NT_AUTHORITY };
    HMODULE adv = GetModuleHandleA("advapi32.dll");
    gsi_t gsi = adv ? (gsi_t)(void (*)(void))GetProcAddress(adv, "GetSecurityInfo") : NULL;
    PSID owner = NULL, admins = NULL, system = NULL;
    PSECURITY_DESCRIPTOR sd = NULL;
    int ok = 0;

    if (!gsi || gsi(h, 1 /* SE_FILE_OBJECT */, OWNER_SECURITY_INFORMATION,
                    &owner, NULL, NULL, NULL, &sd) != ERROR_SUCCESS || !owner)
        return 0;
    if (AllocateAndInitializeSid(&nt, 2, SECURITY_BUILTIN_DOMAIN_RID,
                                 DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &admins) &&
        EqualSid(owner, admins))
        ok = 1;
    if (!ok && AllocateAndInitializeSid(&nt, 1, SECURITY_LOCAL_SYSTEM_RID,
                                        0, 0, 0, 0, 0, 0, 0, &system) &&
        EqualSid(owner, system))
        ok = 1;
    if (admins) FreeSid(admins);
    if (system) FreeSid(system);
    LocalFree(sd);
    return ok;
}

/* SECURITY (review 2026-11-27): the folder is pinned by a handle that
 * does not share delete, opened on the folder itself (no junction
 * followed), so neither it nor any folder above it can be renamed or
 * replaced while the deletion works; it must be a real folder, owned by
 * Administrators or SYSTEM when this process is elevated.
 *
 * del 1: also to be removed through this handle (DELETE access).  A
 * listing that does not share delete (FindFirstFile's own open) is then
 * refused, so where the pinned folder must be listed is3_priv_list pins
 * it (owner, XP SP0 2026-11-30: the sweep left two old folders). */
HANDLE is3_priv_pin(const char *dir, int del)
{
    BY_HANDLE_FILE_INFORMATION bi;
    HANDLE pin = CreateFileA(dir, FILE_LIST_DIRECTORY | READ_CONTROL | SYNCHRONIZE | (del ? DELETE : 0),
                      FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                      FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (pin == INVALID_HANDLE_VALUE) return pin;
    if (!GetFileInformationByHandle(pin, &bi) ||
        !(bi.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
        (bi.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
        (elevated() && !admin_owned(pin))) {
        DWORD e = GetLastError();
        CloseHandle(pin);
        SetLastError(e == ERROR_SHARING_VIOLATION ? ERROR_ACCESS_DENIED : e);
        return INVALID_HANDLE_VALUE;
    }
    return pin;
}

/* The folder pinned and its listing begun; *del: 1 wanted the pin to
 * remove it through, set to 0 when only the plain pin allows a listing
 * (then RemoveDirectory once the pin is closed).  INVALID_HANDLE_VALUE:
 * refused; *find is open on success. */
HANDLE is3_priv_list(const char *dir, const char *pat, int *del, HANDLE *find, WIN32_FIND_DATAA *fd)
{
    HANDLE pin;
    for (;;) {
        pin = is3_priv_pin(dir, *del);
        if (pin == INVALID_HANDLE_VALUE) return pin;
        *find = FindFirstFileA(pat, fd);
        if (*find != INVALID_HANDLE_VALUE) return pin;
        CloseHandle(pin);
        if (!*del) return INVALID_HANDLE_VALUE;
        *del = 0;
    }
}

/* 1 if the file opens for exclusive read / write / delete (none uses it).
 * A read-only file (copied off a CD) is made writable first; put back if
 * it is in use. */
static int file_free(const char *path, DWORD attrs)
{
    HANDLE h;
    if (attrs & FILE_ATTRIBUTE_READONLY)
        SetFileAttributesA(path, attrs & ~(DWORD)FILE_ATTRIBUTE_READONLY);
    h = CreateFileA(path, GENERIC_READ | GENERIC_WRITE | DELETE, 0,
                    NULL, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        if (attrs & FILE_ATTRIBUTE_READONLY) SetFileAttributesA(path, attrs);
        return 0;
    }
    CloseHandle(h);
    return 1;
}

/* One folder of the tree.  del 0: every file free and no reparse point
 * anywhere (*n counts entries); del 1: deleted.  Each folder is held open
 * without delete sharing while it is walked. */
static int walk(const char *dir, int del, int depth, int *n)
{
    char p[MAX_PATH];
    WIN32_FIND_DATAA fd;
    HANDLE pin, f;
    int ok = 1;

    if (depth > TREE_DEPTH || !is3_path_join(p, sizeof p, dir, "*")) return 0;
    {
        int plain = 0;
        pin = is3_priv_list(dir, p, &plain, &f, &fd);
    }
    if (pin == INVALID_HANDLE_VALUE) return 0;
    do {
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
        if (++*n > TREE_MAX || (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
            !is3_path_join(p, sizeof p, dir, fd.cFileName))
            ok = 0;
        else if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            ok = walk(p, del, depth + 1, n);
        else
            ok = del ? DeleteFileA(p) != 0 : file_free(p, fd.dwFileAttributes);
    } while (ok && FindNextFileA(f, &fd));
    FindClose(f);
    CloseHandle(pin);
    if (ok && del) {
        SetFileAttributesA(dir, FILE_ATTRIBUTE_NORMAL);
        ok = RemoveDirectoryA(dir) != 0;
    }
    return ok;
}

int is3_istmp_free(const char *dir)
{
    int n = 0;
    return walk(dir, 0, 1, &n);
}

int is3_istmp_remove(const char *dir)
{
    int n = 0;
    return walk(dir, 1, 1, &n);
}

int is3_istmp_clear(const char *priv)
{
    char p[MAX_PATH];
    WIN32_FIND_DATAA fd;
    HANDLE pin, f;
    int left = 0;

    if (!is3_path_join(p, sizeof p, priv, "_ISTMP*.DIR")) return 0;
    f = FindFirstFileA(p, &fd);
    if (f == INVALID_HANDLE_VALUE) return 0;          /* none: nothing to do */
    FindClose(f);
    pin = is3_priv_pin(priv, 0);
    if (pin == INVALID_HANDLE_VALUE)
        return GetLastError() == ERROR_SHARING_VIOLATION;   /* the launcher's own pin */
    f = FindFirstFileA(p, &fd);
    if (f != INVALID_HANDLE_VALUE) {
        do {
            char d[MAX_PATH];
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
                (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
                !is3_istmp_name(fd.cFileName) ||
                !is3_path_join(d, sizeof d, priv, fd.cFileName))
                continue;
            if (!is3_istmp_free(d) || !is3_istmp_remove(d)) left = 1;
        } while (FindNextFileA(f, &fd));
        FindClose(f);
    }
    CloseHandle(pin);
    return left;
}
