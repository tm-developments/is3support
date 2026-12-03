/* grpfix.c -- Start menu folder fix for engine-run uninstall scripts.
 * PORT ADDITION; see grpfix.h for what and why.
 *
 * Shortcuts are read with IShellLinkA + IPersistFile::Load; Load takes
 * only a wide path, the one wide string here.  ole32 and shell32 are
 * loaded on first use, so injecting is3x86.dll maps nothing new. */
#define COBJMACROS
#include "grpfix.h"

#include <objbase.h>
#include <shlobj.h>
#include <string.h>

#define SECTION   "Groups"
#define MAX_ROOTS 48
#define MAX_CAND  8

static char g_base[GRPFIX_BASES][MAX_PATH];   /* All Users, user Programs */
static char g_ini[MAX_PATH];
static char g_pkg[MAX_PATH];
static char g_roots[MAX_ROOTS][MAX_PATH];
static int  g_nroots;

/* Folders that are never a package's own (exact or as a parent), and
 * trees no root may sit in. */
#define MAX_GUARD 24
static char g_guard[MAX_GUARD][MAX_PATH];
static int  g_nguard;
static char g_tree[8][MAX_PATH];
static int  g_ntree;

static const GUID g_clsid_link =
    { 0x00021401, 0, 0, { 0xC0, 0, 0, 0, 0, 0, 0, 0x46 } };
static const GUID g_iid_linka =
    { 0x000214EE, 0, 0, { 0xC0, 0, 0, 0, 0, 0, 0, 0x46 } };
static const GUID g_iid_pfile =
    { 0x0000010B, 0, 0, { 0xC0, 0, 0, 0, 0, 0, 0, 0x46 } };

typedef void (*anyfn)(void);
typedef HRESULT (WINAPI *CoInitialize_t)(LPVOID);
typedef void    (WINAPI *CoUninitialize_t)(void);
typedef HRESULT (WINAPI *CoCreateInstance_t)(REFCLSID, LPUNKNOWN, DWORD,
                                             REFIID, LPVOID *);
typedef BOOL    (WINAPI *SHGetSpecialFolderPathA_t)(HWND, LPSTR, int, BOOL);

static CoInitialize_t     p_CoInitialize;
static CoUninitialize_t   p_CoUninitialize;
static CoCreateInstance_t p_CoCreateInstance;

/* ---- path helpers --------------------------------------------------- */

static int ieq(const char *a, const char *b) { return !lstrcmpiA(a, b); }

static int sep(char c) { return c == '\\' || c == '/'; }

/* s starts with the folder pre (case-insensitive, whole components). */
static int under(const char *s, const char *pre)
{
    int n = lstrlenA(pre);
    if (n == 0 || lstrlenA(s) < n) return 0;
    if (CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, s, n, pre, n) != CSTR_EQUAL)
        return 0;
    return s[n] == '\0' || sep(s[n]) || sep(pre[n - 1]);
}

static void trim(char *p)
{
    size_t n = strlen(p);
    while (n > 3 && sep(p[n - 1])) p[--n] = '\0';
}

static int is_dir(const char *p)
{
    DWORD a = GetFileAttributesA(p);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static int join(char *out, const char *a, const char *b)
{
    size_t la = strlen(a), lb = strlen(b);
    int slash = la && !sep(a[la - 1]);
    if (la + (size_t)slash + lb + 1 > MAX_PATH) return 0;
    memcpy(out, a, la);
    if (slash) out[la++] = '\\';
    memcpy(out + la, b, lb + 1);
    return 1;
}

static const char *leaf(const char *p)
{
    const char *l = p;
    for (; *p; p++) if (sep(*p) && p[1]) l = p + 1;
    return l;
}

static void parent_of(char *p)
{
    char *s = p, *last = NULL;
    for (; *s; s++) if (sep(*s)) last = s;
    if (last && last > p) *last = '\0';
}

/* A group name as _WUTL95 takes it: ".\Vendor\Title", "Title", or a
 * full path.  Relative names hang off the Programs folder base. */
static int resolve(const char *group, const char *base, char *out)
{
    const char *g = group;
    if (!g || !*g) return 0;
    if (strchr(g, ':') || (sep(g[0]) && sep(g[1]))) {
        if (strlen(g) >= MAX_PATH) return 0;
        lstrcpynA(out, g, MAX_PATH);
    } else {
        while (g[0] == '.' && sep(g[1])) g += 2;
        while (sep(*g)) g++;
        if (!*g || !base[0] || !join(out, base, g)) return 0;
    }
    trim(out);
    return 1;
}

/* ---- roots: folders that are this package's ------------------------- */

static void guard(const char *p, int tree)
{
    char b[MAX_PATH];
    if (!p || !p[0]) return;
    lstrcpynA(b, p, MAX_PATH);
    trim(b);
    if (tree) { if (g_ntree < 8) lstrcpynA(g_tree[g_ntree++], b, MAX_PATH); }
    else if (g_nguard < MAX_GUARD) lstrcpynA(g_guard[g_nguard++], b, MAX_PATH);
}

static void guard_env(const char *name)
{
    char b[MAX_PATH];
    DWORD n = GetEnvironmentVariableA(name, b, sizeof b);
    if (n && n < sizeof b) guard(b, 0);
}

/* A root may not be a drive root (unless allowed: a CD package), a
 * guarded folder or one of its parents, or inside a guarded tree. */
static int unsafe(const char *d, int allow_drive)
{
    int i;
    if (strlen(d) <= 3) {
        char w[MAX_PATH];
        if (!allow_drive) return 1;
        if (GetWindowsDirectoryA(w, sizeof w) && (w[0] | 0x20) == (d[0] | 0x20))
            return 1;               /* the system drive's root */
    }
    for (i = 0; i < g_nguard; i++)
        if (under(g_guard[i], d)) return 1;
    for (i = 0; i < g_ntree; i++)
        if (under(d, g_tree[i])) return 1;
    return 0;
}

static void add_one(const char *d)
{
    int i;
    for (i = 0; i < g_nroots; i++) if (ieq(g_roots[i], d)) return;
    if (g_nroots < MAX_ROOTS) lstrcpynA(g_roots[g_nroots++], d, MAX_PATH);
}

/* The folder, its long form and its 8.3 form (scripts and shortcuts use
 * either), while it still exists. */
static void add_root(const char *dir, int allow_drive)
{
    char d[MAX_PATH], alt[MAX_PATH];
    DWORD n;
    if (!dir || !dir[0] || strlen(dir) >= MAX_PATH) return;
    lstrcpynA(d, dir, MAX_PATH);
    trim(d);
    n = GetLongPathNameA(d, alt, sizeof alt);
    if (n && n < sizeof alt && unsafe(alt, allow_drive)) return;
    if (unsafe(d, allow_drive)) return;
    add_one(d);
    if (n && n < sizeof alt) { trim(alt); add_one(alt); }
    n = GetShortPathNameA(d, alt, sizeof alt);
    if (n && n < sizeof alt) { trim(alt); add_one(alt); }
}

static int owned_path(const char *p)
{
    char b[MAX_PATH], l[MAX_PATH];
    size_t n;
    int i;
    DWORD k;
    if (!p || !*p) return 0;
    if (*p == '"') p++;
    lstrcpynA(b, p, MAX_PATH);
    n = strlen(b);
    if (n && b[n - 1] == '"') b[n - 1] = '\0';
    k = GetLongPathNameA(b, l, sizeof l);
    if (!k || k >= sizeof l) l[0] = '\0';
    for (i = 0; i < g_nroots; i++)
        if (under(b, g_roots[i]) || (l[0] && under(l, g_roots[i]))) return 1;
    return 0;
}

/* A root named anywhere in the arguments ("notepad <dir>\README.TXT"). */
static int owned_args(const char *a)
{
    int i;
    for (i = 0; i < g_nroots; i++) {
        const char *r = g_roots[i];
        int n = lstrlenA(r);
        const char *s;
        for (s = a; lstrlenA(s) >= n; s++) {
            char c;
            if (CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, s, n, r, n) != CSTR_EQUAL)
                continue;
            c = s[n];
            if (s > a && s[-1] != ' ' && s[-1] != '"' && s[-1] != '\'') continue;
            if (c == '\0' || sep(c) || c == '"' || c == ' ' || c == '\'') return 1;
        }
    }
    return 0;
}

/* ---- shortcuts ------------------------------------------------------ */

static int com_ready(void)
{
    HMODULE ole;
    if (p_CoCreateInstance) return 1;
    ole = LoadLibraryA("ole32.dll");
    if (!ole) return 0;
    p_CoInitialize     = (CoInitialize_t)(anyfn)GetProcAddress(ole, "CoInitialize");
    p_CoUninitialize   = (CoUninitialize_t)(anyfn)GetProcAddress(ole, "CoUninitialize");
    p_CoCreateInstance = (CoCreateInstance_t)(anyfn)GetProcAddress(ole, "CoCreateInstance");
    return p_CoInitialize && p_CoUninitialize && p_CoCreateInstance;
}

static int link_owned(const char *file)
{
    IShellLinkA *sl = NULL;
    IPersistFile *pf = NULL;
    WCHAR w[MAX_PATH];
    char t[MAX_PATH], wd[MAX_PATH], args[1024];
    int ok = 0;

    if (!MultiByteToWideChar(CP_ACP, 0, file, -1, w, MAX_PATH)) return 0;
    if (FAILED(p_CoCreateInstance(&g_clsid_link, NULL, CLSCTX_INPROC_SERVER,
                                  &g_iid_linka, (void **)&sl)) || !sl)
        return 0;
    if (SUCCEEDED(IShellLinkA_QueryInterface(sl, &g_iid_pfile, (void **)&pf)) && pf &&
        SUCCEEDED(IPersistFile_Load(pf, w, STGM_READ))) {
        t[0] = wd[0] = args[0] = '\0';
        if (FAILED(IShellLinkA_GetPath(sl, t, MAX_PATH, NULL, SLGP_RAWPATH))) t[0] = '\0';
        if (FAILED(IShellLinkA_GetWorkingDirectory(sl, wd, MAX_PATH))) wd[0] = '\0';
        if (FAILED(IShellLinkA_GetArguments(sl, args, sizeof args))) args[0] = '\0';
        ok = owned_path(t) || owned_path(wd) || owned_args(args);
    }
    if (pf) IPersistFile_Release(pf);
    IShellLinkA_Release(sl);
    return ok;
}

/* Every entry a shortcut of this package, at least one, no subfolder. */
static int folder_owned(const char *dir)
{
    char pat[MAX_PATH], f[MAX_PATH];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    int n = 0, ok = 1;
    HRESULT hr;

    if (!com_ready() || !join(pat, dir, "*")) return 0;
    hr = p_CoInitialize(NULL);
    h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) ok = 0;
    else {
        do {
            const char *e;
            if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { ok = 0; break; }
            if (ieq(fd.cFileName, "desktop.ini")) continue;
            e = strrchr(fd.cFileName, '.');
            if (!e || !ieq(e, ".lnk") || !join(f, dir, fd.cFileName) || !link_owned(f)) {
                ok = 0;
                break;
            }
            n++;
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    if (SUCCEEDED(hr)) p_CoUninitialize();
    return ok && n > 0;
}

/* ---- deleting ------------------------------------------------------- */

static int is_empty(const char *dir)
{
    char pat[MAX_PATH];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    int empty = 1;
    if (!join(pat, dir, "*")) return 0;
    h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 1;
    do {
        if (strcmp(fd.cFileName, ".") && strcmp(fd.cFileName, "..")) { empty = 0; break; }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return empty;
}

/* SECURITY (review 2026-11-27).  The folders deleted here are in the
 * user's own Start menu, which an unelevated program of the same user can
 * change while the elevated engine works: a folder checked, then swapped
 * for a junction (or a folder above it renamed and replaced) before it is
 * deleted, would point the delete at any folder on the disk.  So each
 * folder is pinned first by a handle that does not share delete -- it,
 * and every folder above it, can then not be renamed or replaced -- opened
 * on the folder itself (no junction followed at the last step), and on
 * Vista on its real path (GetFinalPathNameByHandle) must be the one
 * named (no junction anywhere above it).  Everything after, checks and
 * deletes, works through that frozen path, and the folder itself is
 * removed through the handle.  XP has no unelevated program below the
 * engine: the path alone there. */
typedef BOOL  (WINAPI *sfibh_t)(HANDLE, int, LPVOID, DWORD);
typedef DWORD (WINAPI *gfpnbh_t)(HANDLE, LPSTR, DWORD, DWORD);

/* Vista on: the pinned folder is removed through its handle.  XP: the pin
 * has no DELETE access (a listing there may not share delete, and the
 * folder could not be read: privtree.c, 2026-11-30). */
static int by_handle(void)
{
    return GetProcAddress(GetModuleHandleA("kernel32.dll"), "SetFileInformationByHandle") != NULL;
}

static HANDLE pin_dir(const char *dir)
{
    char full[MAX_PATH], lng[MAX_PATH], fin[MAX_PATH + 16];
    BY_HANDLE_FILE_INFORMATION bi;
    gfpnbh_t gf;
    const char *f;
    HANDLE h;
    DWORD n;

    n = GetFullPathNameA(dir, sizeof full, full, NULL);
    if (!n || n >= sizeof full) return INVALID_HANDLE_VALUE;
    trim(full);
    h = CreateFileA(full, FILE_LIST_DIRECTORY | SYNCHRONIZE | (by_handle() ? DELETE : 0),
                    FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                    FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (h == INVALID_HANDLE_VALUE) return h;
    if (!GetFileInformationByHandle(h, &bi) ||
        !(bi.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
        (bi.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
        goto bad;
    gf = (gfpnbh_t)(anyfn)GetProcAddress(GetModuleHandleA("kernel32.dll"),
                                         "GetFinalPathNameByHandleA");
    if (gf) {
        n = gf(h, fin, sizeof fin, 0 /* normalized, DOS drive letter */);
        if (!n || n >= sizeof fin) goto bad;
        f = fin;
        if (!strncmp(f, "\\\\?\\UNC\\", 8)) { f += 6; fin[6] = '\\'; }   /* \\server\share */
        else if (!strncmp(f, "\\\\?\\", 4)) f += 4;
        n = GetLongPathNameA(full, lng, sizeof lng);     /* 8.3 parts as the real path spells them */
        if (!n || n >= sizeof lng) lstrcpynA(lng, full, sizeof lng);
        trim(lng);
        if (lstrcmpiA(f, lng)) goto bad;
    }
    return h;
bad:
    CloseHandle(h);
    return INVALID_HANDLE_VALUE;
}

/* The pinned folder removed (it must be empty by now); the handle closed. */
static int rm_pinned(HANDLE h, const char *dir)
{
    sfibh_t sf = (sfibh_t)(anyfn)GetProcAddress(GetModuleHandleA("kernel32.dll"),
                                                "SetFileInformationByHandle");
    int ok;
    if (sf) {
        BOOLEAN del = TRUE;                     /* FILE_DISPOSITION_INFO */
        ok = sf(h, 4 /* FileDispositionInfo */, &del, sizeof del) != 0;
        CloseHandle(h);
        return ok;
    }
    CloseHandle(h);
    return RemoveDirectoryA(dir) != 0;
}

/* dir removed if it is empty (pinned as above). */
int grpfix_rm_empty(const char *dir)
{
    HANDLE h = pin_dir(dir);
    if (h == INVALID_HANDLE_VALUE) return 0;
    if (!is_empty(dir)) { CloseHandle(h); return 0; }
    return rm_pinned(h, dir);
}

/* The files directly in dir, then dir; a subfolder stops it.  owned: the
 * folder must still hold only this package's shortcuts once pinned. */
static int remove_folder(const char *dir, int owned)
{
    char pat[MAX_PATH], f[MAX_PATH];
    WIN32_FIND_DATAA fd;
    HANDLE h, pin;
    if (!join(pat, dir, "*")) return 0;
    pin = pin_dir(dir);
    if (pin == INVALID_HANDLE_VALUE) return 0;
    if (owned && !folder_owned(dir)) { CloseHandle(pin); return 0; }
    h = FindFirstFileA(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                FindClose(h);
                CloseHandle(pin);
                return 0;
            }
            if (join(f, dir, fd.cFileName)) {
                SetFileAttributesA(f, FILE_ATTRIBUTE_NORMAL);
                DeleteFileA(f);
            }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    return rm_pinned(pin, dir);
}

static int base_of(const char *p)
{
    int i;
    for (i = 0; i < GRPFIX_BASES; i++)
        if (g_base[i][0] && ieq(p, g_base[i])) return 1;
    return 0;
}

/* Empty parents of dir, while they are within stop and not a base. */
static void prune(const char *dir, const char *stop)
{
    char p[MAX_PATH];
    lstrcpynA(p, dir, MAX_PATH);
    for (;;) {
        parent_of(p);
        if (!stop[0] || !under(p, stop) || base_of(p) || !is_empty(p)) return;
        if (!grpfix_rm_empty(p)) return;
    }
}

/* ---- the record ----------------------------------------------------- */

static void record_drop(const char *key)
{
    if (g_ini[0]) WritePrivateProfileStringA(SECTION, key, NULL, g_ini);
}

/* 1 = handled (or ambiguous: stop), 0 = no usable record. */
static int try_record(const char *lf)
{
    static char keys[32768];
    char cand[MAX_CAND][MAX_PATH], top[MAX_CAND][MAX_PATH];
    int pm[MAX_CAND], n = 0, npm = 0, i, pick = -1;
    const char *k;

    if (!g_ini[0]) return 0;
    keys[0] = keys[1] = '\0';
    GetPrivateProfileStringA(SECTION, NULL, "", keys, sizeof keys, g_ini);
    for (k = keys; *k; k += strlen(k) + 1) {
        char v[MAX_PATH * 2 + 2], *bar;
        if (!ieq(leaf(k), lf)) continue;
        if (!is_dir(k)) { record_drop(k); continue; }      /* stale */
        if (n == MAX_CAND) break;
        GetPrivateProfileStringA(SECTION, k, "", v, sizeof v, g_ini);
        bar = strchr(v, '|');
        if (bar) *bar++ = '\0';
        lstrcpynA(cand[n], k, MAX_PATH);
        lstrcpynA(top[n], v, MAX_PATH);
        pm[n] = bar && g_pkg[0] && ieq(bar, g_pkg);
        npm += pm[n];
        n++;
    }
    if (n == 0) return 0;
    for (i = 0; i < n; i++) {
        if (npm && !pm[i]) continue;
        if (pick >= 0) return 1;            /* several: left alone */
        pick = i;
    }
    if (remove_folder(cand[pick], 0)) {
        record_drop(cand[pick]);
        prune(cand[pick], top[pick]);
    }
    return 1;
}

/* ---- the search ----------------------------------------------------- */

static void try_search(const char *lf)
{
    char found[MAX_PATH], pat[MAX_PATH], c[MAX_PATH], sub[MAX_PATH];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    int n = 0, i;

    found[0] = '\0';
    for (i = 0; i < GRPFIX_BASES; i++) {
        if (!g_base[i][0] || !join(pat, g_base[i], "*")) continue;
        h = FindFirstFileA(pat, &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
                (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
                !strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, ".."))
                continue;
            if (!join(sub, g_base[i], fd.cFileName) || !join(c, sub, lf) || !is_dir(c))
                continue;
            if (!folder_owned(c)) continue;
            if (++n == 1) lstrcpynA(found, c, MAX_PATH);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    if (n != 1) return;                     /* none, or several: left alone */
    if (remove_folder(found, 1)) {
        lstrcpynA(c, found, MAX_PATH);
        parent_of(c);
        if (!base_of(c) && is_empty(c)) grpfix_rm_empty(c);
    }
}

/* ---- API ------------------------------------------------------------ */

static void package_from_cmdline(void)
{
    const char *p = GetCommandLineA();
    char b[MAX_PATH];
    size_t n = 0;
    if (!p) return;
    for (; *p; p++) {
        if ((*p == '-' || *p == '/') && (p[1] == 'f' || p[1] == 'F') &&
            (p == GetCommandLineA() || p[-1] == ' ' || p[-1] == '\t'))
            break;
    }
    if (!*p) return;
    p += 2;
    if (*p == '"') {
        for (p++; *p && *p != '"' && n + 1 < sizeof b; p++) b[n++] = *p;
    } else {
        for (; *p && *p != ' ' && *p != '\t' && n + 1 < sizeof b; p++) b[n++] = *p;
    }
    b[n] = '\0';
    if (!strchr(b, '\\')) return;
    parent_of(b);
    if (strlen(b) == 2 && b[1] == ':') { b[2] = '\\'; b[3] = '\0'; }
    lstrcpynA(g_pkg, b, MAX_PATH);
}

void grpfix_init(void)
{
    HMODULE sh;
    SHGetSpecialFolderPathA_t sp = NULL;
    char b[MAX_PATH];
    static const int guarded[] = { 0x10 /*DESKTOPDIRECTORY*/, 0x19 /*COMMON_*/ };
    int i;

    sh = LoadLibraryA("shell32.dll");
    if (sh) sp = (SHGetSpecialFolderPathA_t)(anyfn)GetProcAddress(sh, "SHGetSpecialFolderPathA");
    if (sp) {
        if (sp(NULL, g_base[0], 0x17 /*CSIDL_COMMON_PROGRAMS*/, FALSE)) trim(g_base[0]);
        else g_base[0][0] = '\0';
        if (sp(NULL, g_base[1], 0x02 /*CSIDL_PROGRAMS*/, FALSE)) trim(g_base[1]);
        else g_base[1][0] = '\0';
        for (i = 0; i < 2; i++)
            if (sp(NULL, b, guarded[i], FALSE)) guard(b, 1);
    }
    for (i = 0; i < GRPFIX_BASES; i++) guard(g_base[i], 1);
    if (GetWindowsDirectoryA(b, sizeof b)) {
        guard(b, 1);
        if (join(g_ini, b, "_is3grp.ini") == 0) g_ini[0] = '\0';
    }
    if (GetTempPathA(sizeof b, b)) guard(b, 1);
    guard_env("ProgramFiles");       guard_env("ProgramFiles(x86)");
    guard_env("ProgramW6432");       guard_env("CommonProgramFiles");
    guard_env("CommonProgramFiles(x86)"); guard_env("CommonProgramW6432");
    guard_env("ProgramData");        guard_env("ALLUSERSPROFILE");
    guard_env("PUBLIC");             guard_env("USERPROFILE");
    guard_env("APPDATA");            guard_env("LOCALAPPDATA");

    package_from_cmdline();
    if (g_pkg[0]) add_root(g_pkg, 1);
}

void grpfix_set_paths(const char *common_programs, const char *user_programs,
                      const char *record_ini, const char *package_dir)
{
    if (common_programs) { lstrcpynA(g_base[0], common_programs, MAX_PATH); trim(g_base[0]); guard(g_base[0], 1); }
    if (user_programs)   { lstrcpynA(g_base[1], user_programs, MAX_PATH);   trim(g_base[1]); guard(g_base[1], 1); }
    if (record_ini)      lstrcpynA(g_ini, record_ini, MAX_PATH);
    if (package_dir) {
        lstrcpynA(g_pkg, package_dir, MAX_PATH);
        trim(g_pkg);
        g_nroots = 0;
        add_root(g_pkg, 1);
    }
}

void grpfix_note_delete(const char *path, int is_dir_)
{
    char d[MAX_PATH];
    if (!path || IsBadStringPtrA(path, MAX_PATH) || strlen(path) >= MAX_PATH) return;
    lstrcpynA(d, path, MAX_PATH);
    if (!is_dir_) {
        if (!strchr(d, '\\')) return;
        parent_of(d);
    }
    add_root(d, 0);
}

/* The first component under base that does not exist yet. */
static void first_missing(const char *path, const char *base, char *top)
{
    char p[MAX_PATH];
    size_t n = strlen(base), i;
    top[0] = '\0';
    if (!under(path, base)) return;
    lstrcpynA(p, path, MAX_PATH);
    for (i = n + 1; ; i++) {
        if (p[i] == '\0' || sep(p[i])) {
            char c = p[i];
            p[i] = '\0';
            if (!is_dir(p)) { lstrcpynA(top, p, MAX_PATH); return; }
            if (c == '\0') return;
            p[i] = c;
        }
    }
}

void grpfix_create_before(const char *group, grpfix_create *st)
{
    int i, bad = !group || IsBadStringPtrA(group, MAX_PATH);
    for (i = 0; i < GRPFIX_BASES; i++) {
        st->path[i][0] = st->top[i][0] = '\0';
        if (bad || !g_base[i][0] || !resolve(group, g_base[i], st->path[i])) continue;
        if (!is_dir(st->path[i])) first_missing(st->path[i], g_base[i], st->top[i]);
    }
}

void grpfix_create_after(const grpfix_create *st)
{
    int i;
    for (i = 0; i < GRPFIX_BASES; i++) {
        char v[MAX_PATH * 2 + 2];
        if (!st->path[i][0] || !st->top[i][0] || !is_dir(st->path[i])) continue;
        if (!g_ini[0] || strlen(st->top[i]) + 1 + strlen(g_pkg) + 1 > sizeof v) continue;
        lstrcpyA(v, st->top[i]);
        lstrcatA(v, "|");
        lstrcatA(v, g_pkg);
        WritePrivateProfileStringA(SECTION, st->path[i], v, g_ini);
    }
}

int grpfix_delete_before(const char *group)
{
    char p[MAX_PATH];
    int i;
    if (!group || IsBadStringPtrA(group, MAX_PATH)) return 0;
    for (i = 0; i < GRPFIX_BASES; i++)
        if (g_base[i][0] && resolve(group, g_base[i], p) && is_dir(p)) return 1;
    return 0;
}

void grpfix_delete_after(const char *group, int existed)
{
    char p[MAX_PATH];
    const char *lf;
    int i;

    if (!group || IsBadStringPtrA(group, MAX_PATH)) return;
    if (existed) {
        /* The script found its folder: just forget a record of it. */
        for (i = 0; i < GRPFIX_BASES; i++)
            if (g_base[i][0] && resolve(group, g_base[i], p) && !is_dir(p))
                record_drop(p);
        return;
    }
    if (!resolve(group, g_base[0][0] ? g_base[0] : g_base[1], p)) return;
    lf = leaf(p);
    if (!*lf || sep(*lf)) return;
    if (try_record(lf)) return;
    try_search(lf);
}
