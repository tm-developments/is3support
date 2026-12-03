/* rollback.c -- what this setup run created, undone if Windows ends it
 * during its copy (rollback.h).  PORT ADDITION, owner 2026-11-24. */
#include <windows.h>
#include <string.h>
#include "rollback.h"

#ifdef TB_DIAG
void tb_log(const char *fmt, ...);      /* tbar.c, diagnostic builds only */
#define RB_LOG(...) tb_log(__VA_ARGS__)
#else
#define RB_LOG(...) ((void)0)
#endif

#define RB_MAX 20000

/* SECURITY (review 2026-11-27): each item's identity (volume serial,
 * file index) is taken when it is noted, right after the engine made it,
 * and the rollback deletes only that same object, through a handle opened
 * on it (no junction followed at the last step) -- never whatever the
 * path names by then.  A path that would lead elsewhere (a folder above
 * swapped for a junction by an unelevated program, in an install folder
 * that program can write, such as C:\GAMES) is left alone.  An object
 * whose identity could not be taken is not rolled back.  XP (no handle
 * calls for this, and no unelevated program below the engine): by path,
 * as before. */
typedef struct { char *path; int dir; int id; DWORD vol, hi, lo; } rb_item;

typedef BOOL  (WINAPI *rb_sfibh_t)(HANDLE, int, LPVOID, DWORD);
/* FILE_BASIC_INFO (Vista on; the XP-level headers leave it out) */
typedef struct {
    LARGE_INTEGER CreationTime, LastAccessTime, LastWriteTime, ChangeTime;
    DWORD FileAttributes;
} rb_basic_info;
typedef DWORD (WINAPI *rb_gfpnbh_t)(HANDLE, LPSTR, DWORD, DWORD);
static rb_sfibh_t  rb_sfibh;
static rb_gfpnbh_t rb_gfpnbh;
static LONG        rb_apis;

static void rb_load_apis(void)
{
    HMODULE k;
    if (InterlockedExchange(&rb_apis, 1)) return;
    k = GetModuleHandleA("kernel32.dll");
    rb_sfibh  = (rb_sfibh_t)(void (*)(void))GetProcAddress(k, "SetFileInformationByHandle");
    rb_gfpnbh = (rb_gfpnbh_t)(void (*)(void))GetProcAddress(k, "GetFinalPathNameByHandleA");
}

/* 1 if h is the object named full (no junction or renamed folder on the
 * way), comparing long forms. */
static int rb_same_path(HANDLE h, const char *full)
{
    char fin[MAX_PATH + 16], lng[MAX_PATH];
    const char *f = fin;
    DWORD n = rb_gfpnbh(h, fin, sizeof fin, 0);
    if (!n || n >= sizeof fin) return 0;
    if (!strncmp(f, "\\\\?\\UNC\\", 8)) { f += 6; fin[6] = '\\'; }   /* \\server\share */
    else if (!strncmp(f, "\\\\?\\", 4)) f += 4;
    n = GetLongPathNameA(full, lng, sizeof lng);
    if (!n || n >= sizeof lng) lstrcpynA(lng, full, sizeof lng);
    return !lstrcmpiA(f, lng);
}

/* The identity of the object at full (or of h when given). */
static int rb_identity(const char *full, HANDLE given, int dir, DWORD *vol, DWORD *hi, DWORD *lo)
{
    BY_HANDLE_FILE_INFORMATION bi;
    HANDLE h = given;
    int ok;
    /* the engine's own handle may lack read-attributes access (a file
     * opened write-only): then by path, as for folders */
    if (h != INVALID_HANDLE_VALUE && h && !GetFileInformationByHandle(h, &bi)) h = INVALID_HANDLE_VALUE;
    if (h == INVALID_HANDLE_VALUE || !h) {
        h = CreateFileA(full, FILE_READ_ATTRIBUTES,
                        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                        OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT,
                        NULL);
        if (h == INVALID_HANDLE_VALUE) return 0;
    }
    ok = GetFileInformationByHandle(h, &bi) &&
         !(bi.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
         !!(bi.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == !!dir &&
         rb_same_path(h, full);
    if (ok) { *vol = bi.dwVolumeSerialNumber; *hi = bi.nFileIndexHigh; *lo = bi.nFileIndexLow; }
    if (h != given) CloseHandle(h);
    return ok;
}

/* Under a folder only administrators can change (Windows, Program
 * Files): the only places a delete at the next start, by path, is
 * queued.  Read from the shell (HKLM), not the environment. */
static int rb_admin_root(const char *full)
{
    typedef BOOL (WINAPI *sgsfp_t)(HWND, LPSTR, int, BOOL);
    static const int csidl[4] = { 0x24 /* WINDOWS */, 0x26 /* PROGRAM_FILES */,
                                  0x2A /* PROGRAM_FILESX86 */, 0x2B /* PROGRAM_FILES_COMMON */ };
    HMODULE sh = LoadLibraryA("shell32.dll");               /* a KnownDLL */
    sgsfp_t sp = sh ? (sgsfp_t)(void (*)(void))GetProcAddress(sh, "SHGetSpecialFolderPathA") : NULL;
    char r[MAX_PATH];
    int i, n;
    if (!sp) return 0;
    for (i = 0; i < 4; i++) {
        if (!sp(NULL, r, csidl[i], FALSE)) continue;
        n = lstrlenA(r);
        if (n < 3 || (int)strlen(full) <= n + 1) continue;
        if (CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, full, n, r, n) == CSTR_EQUAL &&
            full[n] == '\\')
            return 1;
    }
    return 0;
}

static rb_item *s_items;
static int s_n, s_cap;
static LONG s_done;
static CRITICAL_SECTION s_cs;
static LONG s_cs_init;

static void lock(void)
{
    if (InterlockedCompareExchange(&s_cs_init, 1, 0) == 0) {
        InitializeCriticalSection(&s_cs);
        InterlockedExchange(&s_cs_init, 2);
    }
    while (s_cs_init != 2) Sleep(0);
    EnterCriticalSection(&s_cs);
}

static void unlock(void)
{
    LeaveCriticalSection(&s_cs);
}

static void add(const char *path, int dir, HANDLE h)
{
    char full[MAX_PATH];
    DWORD n, vol = 0, hi = 0, lo = 0;
    int i, id = 0;
    if (!path || !path[0] || s_done) return;
    n = GetFullPathNameA(path, sizeof full, full, NULL);
    if (!n || n >= sizeof full || strlen(full) <= 3) return;   /* never a drive root */
    rb_load_apis();
    if (rb_sfibh && rb_gfpnbh) {
        id = rb_identity(full, h, dir, &vol, &hi, &lo);
        if (!id) return;                                     /* not ours to roll back */
    }
    lock();
    for (i = s_n - 1; i >= 0 && i >= s_n - 8; i--)             /* the same call twice */
        if (s_items[i].dir == dir && !lstrcmpiA(s_items[i].path, full)) { unlock(); return; }
    if (s_n == s_cap && s_cap < RB_MAX) {
        int cap = s_cap ? s_cap * 2 : 64;
        rb_item *p;
        if (cap > RB_MAX) cap = RB_MAX;
        p = s_items ? (rb_item *)HeapReAlloc(GetProcessHeap(), 0, s_items, sizeof *p * (SIZE_T)cap)
                    : (rb_item *)HeapAlloc(GetProcessHeap(), 0, sizeof *p * (SIZE_T)cap);
        if (p) { s_items = p; s_cap = cap; }
    }
    if (s_n < s_cap) {
        size_t len = strlen(full) + 1;
        char *c = (char *)HeapAlloc(GetProcessHeap(), 0, len);
        if (c) {
            memcpy(c, full, len);
            s_items[s_n].path = c;
            s_items[s_n].dir = dir;
            s_items[s_n].id = id;
            s_items[s_n].vol = vol;
            s_items[s_n].hi = hi;
            s_items[s_n].lo = lo;
            s_n++;
        }
    }
    unlock();
}

void rb_note_file(const char *path, int existed_before)
{
    if (!existed_before) add(path, 0, INVALID_HANDLE_VALUE);
}

void rb_note_file_h(const char *path, HANDLE h)
{
    add(path, 0, h);
}

void rb_note_dir(const char *path)
{
    RB_LOG("RB  noted folder %s", path ? path : "(null)");
    add(path, 1, INVALID_HANDLE_VALUE);
}

/* 1: p is a folder with nothing in it */
static int dir_empty(const char *p)
{
    char pat[MAX_PATH + 4];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    int empty = 1;
    if (strlen(p) + 3 >= sizeof pat) return 0;
    lstrcpyA(pat, p);
    lstrcatA(pat, "\\*");
    h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if (lstrcmpA(fd.cFileName, ".") && lstrcmpA(fd.cFileName, "..")) { empty = 0; break; }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return empty;
}

/* The noted object, if it is still the same one, deleted through a
 * handle.  1 gone, 0 not (in use, a folder not empty), -1 not ours any
 * more (another object at the path, or gone). */
static int rb_delete_same(const rb_item *it)
{
    BY_HANDLE_FILE_INFORMATION bi;
    BOOLEAN del = TRUE;                       /* FILE_DISPOSITION_INFO */
    DWORD e;
    HANDLE h = CreateFileA(it->path, DELETE | FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                           OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT,
                           NULL);
    int r;
    if (h == INVALID_HANDLE_VALUE) {
        e = GetLastError();
        return (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) ? -1 : 0;
    }
    if (!GetFileInformationByHandle(h, &bi) || bi.dwVolumeSerialNumber != it->vol ||
        bi.nFileIndexHigh != it->hi || bi.nFileIndexLow != it->lo ||
        (bi.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
        CloseHandle(h);
        return -1;
    }
    if (!it->dir && (bi.dwFileAttributes & FILE_ATTRIBUTE_READONLY)) {
        rb_basic_info b;                      /* the attribute only (times 0 = unchanged) */
        memset(&b, 0, sizeof b);
        b.FileAttributes = bi.dwFileAttributes & ~(DWORD)FILE_ATTRIBUTE_READONLY;
        if (!b.FileAttributes) b.FileAttributes = FILE_ATTRIBUTE_NORMAL;
        rb_sfibh(h, 0 /* FileBasicInfo */, &b, sizeof b);
    }
    r = rb_sfibh(h, 4 /* FileDispositionInfo */, &del, sizeof del) ? 1 : 0;
    CloseHandle(h);
    return r;
}

int rb_rollback(int *later)
{
    int i, now = 0, after = 0;
    char w[MAX_PATH];
    if (later) *later = 0;
    if (InterlockedExchange(&s_done, 1)) return 0;
    /* RC52t (owner's 8.1 SD7 on RC52s: the install folders stayed, empty):
     * the engine's working folder is the install folder (its
     * SetCurrentDirectoryA), and Windows does not remove a folder that is
     * a process's current one.  So this process leaves it first (this
     * DLL's own import, not the engine's). */
    if (GetWindowsDirectoryA(w, sizeof w)) SetCurrentDirectoryA(w);
    lock();
    RB_LOG("RB  rollback: %d noted", s_n);
    for (i = s_n - 1; i >= 0; i--) {                /* newest first: files before their folders */
        const char *p = s_items[i].path;
        DWORD a;
        if (s_items[i].id) {                        /* Vista on: by identity */
            int r = rb_delete_same(&s_items[i]);
            if (r > 0) { now++; continue; }
            if (r < 0) continue;                    /* gone, or not ours any more */
            /* held (or a folder not yet empty): at the next start of
             * Windows, by path -- only where nobody but administrators can
             * change the path in between */
            if (rb_admin_root(p) && (!s_items[i].dir || dir_empty(p) || after) &&
                MoveFileExA(p, NULL, MOVEFILE_DELAY_UNTIL_REBOOT))
                after++;
            RB_LOG("RB  kept %s", p);
            continue;
        }
        a = GetFileAttributesA(p);
        if (a == INVALID_FILE_ATTRIBUTES) continue; /* gone already (the engine moved / deleted it) */
        if (s_items[i].dir) {
            if (!(a & FILE_ATTRIBUTE_DIRECTORY)) continue;
            if (RemoveDirectoryA(p)) { now++; RB_LOG("RB  folder gone %s", p); }
            /* still there: queued for the next start of Windows when it is
             * empty (something else held it: Explorer showing it) or holds
             * files of ours queued above; a folder holding something not
             * ours is simply left */
            else {
                DWORD e = GetLastError();
                int q = (dir_empty(p) || after) && MoveFileExA(p, NULL, MOVEFILE_DELAY_UNTIL_REBOOT);
                if (q) after++;
                RB_LOG("RB  folder kept %s (error %lu, %s)", p, (unsigned long)e, q ? "at restart" : "left");
                (void)e;
            }
        } else {
            if (a & FILE_ATTRIBUTE_DIRECTORY) continue;
            if (a & FILE_ATTRIBUTE_READONLY) SetFileAttributesA(p, a & ~(DWORD)FILE_ATTRIBUTE_READONLY);
            if (DeleteFileA(p)) now++;
            else {
                DWORD e = GetLastError();
                int q = MoveFileExA(p, NULL, MOVEFILE_DELAY_UNTIL_REBOOT) != 0;
                if (q) after++;
                RB_LOG("RB  file kept %s (error %lu, %s)", p, (unsigned long)e, q ? "at restart" : "left");
                (void)e;
            }
        }
    }
    unlock();
    RB_LOG("RB  rollback done: %d removed, %d at the next start", now, after);
    if (later) *later = after;
    return now;
}

int rb_count(void)
{
    return s_n;
}

void rb_reset(void)
{
    int i;
    lock();
    for (i = 0; i < s_n; i++) HeapFree(GetProcessHeap(), 0, s_items[i].path);
    s_n = 0;
    s_done = 0;
    unlock();
}
