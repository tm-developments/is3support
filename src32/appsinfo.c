/* appsinfo.c -- Apps / Programs and Features details for IS3 installs.
 * PORT ADDITION (owner request 2026-11-15).  See appsinfo.h. */
#include <windows.h>
#include <string.h>
#include "appsinfo.h"

#define MAX_UNINST 8

static HKEY s_app_root = HKEY_LOCAL_MACHINE;
static char s_soft[128]     = "Software\\";
static char s_uninst[160]   = "Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\";
static volatile LONG s_aborted;     /* RC52q: Windows ends the engine during its copy */
static int  s_removed;              /* RC52q: entries removed (could not uninstall) */
static int  s_logs_gone;            /* RC52r: their logs deleted at once */
static int  s_logs_later;           /* RC52r: ... or when Windows next starts */
static char s_apppaths[160] = "Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\";

/* Folders the size count never takes (whole folder, not below it). */
#define MAX_ROOTS 8
static char s_windir[MAX_PATH];
static char s_roots[MAX_ROOTS][MAX_PATH];
static int  s_nroots;

static int  s_have_app;
static char s_company[MAX_PATH], s_version[MAX_PATH];

static int  s_have_ap;
static HKEY s_ap_root;
static char s_ap_name[MAX_PATH];

static struct { HKEY root; char name[MAX_PATH]; } s_un[MAX_UNINST];
static int  s_nun;

static char s_shortcut[MAX_PATH];
/* Every shortcut's target, icon and whether it passes arguments (owner
 * 2026-11-15: "if the main exe shortcut has a dedicated ico, use that").
 * Only the main program's own shortcut counts for its icon: AT&T WorldNet
 * (owner field round 3, 2026-11-16) points six shortcuts at netscape.exe;
 * the first, plain one uses the EXE's icon, and "Guest" (-guest) its own
 * roam_gst.ico, which used to win as the first with an icon file. */
#define AI_ICONS 32
static struct { char exe[MAX_PATH], icon[MAX_PATH], name[MAX_PATH]; int index, args; } s_icons[AI_ICONS];
static int s_nicons;
static LONG s_done;

/* ---- small string helpers (ASCII case folding, like the engine's keys) */

static char lower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }

static int prefix_i(const char *s, const char *p)
{
    for (; *p; s++, p++)
        if (lower(*s) != lower(*p)) return 0;
    return 1;
}

static int eq_i(const char *a, const char *b)
{
    for (; *a && *b; a++, b++)
        if (lower(*a) != lower(*b)) return 0;
    return *a == *b;
}

static int ends_i(const char *s, const char *tail)
{
    size_t n = strlen(s), t = strlen(tail);
    return n >= t && eq_i(s + n - t, tail);
}

static void copy(char *dst, const char *src, size_t n)
{
    size_t k;
    if (!n) return;
    for (k = 0; k + 1 < n && src[k]; k++) dst[k] = src[k];
    dst[k] = '\0';
}

static void strip_slash(char *p)
{
    size_t n = strlen(p);
    while (n > 3 && (p[n - 1] == '\\' || p[n - 1] == '/')) p[--n] = '\0';
}

static int is_file(const char *p)
{
    DWORD a = GetFileAttributesA(p);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static int is_dir(const char *p)
{
    DWORD a = GetFileAttributesA(p);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static int absolute(const char *p)
{
    return (((p[0] | 0x20) >= 'a' && (p[0] | 0x20) <= 'z') && p[1] == ':' && p[2] == '\\') ||
           (p[0] == '\\' && p[1] == '\\');
}

/* dir equals root or lies below it. */
static int under(const char *dir, const char *root)
{
    size_t n = strlen(root);
    if (!n || !prefix_i(dir, root)) return 0;
    return dir[n] == '\0' || dir[n] == '\\' || root[n - 1] == '\\';
}

/* ---- init ------------------------------------------------------------ */

static void add_root(const char *p)
{
    if (s_nroots >= MAX_ROOTS || !p || !p[0]) return;
    copy(s_roots[s_nroots], p, MAX_PATH);
    strip_slash(s_roots[s_nroots]);
    s_nroots++;
}

static void add_env_root(const char *var)
{
    char b[MAX_PATH];
    DWORD n = GetEnvironmentVariableA(var, b, sizeof b);
    if (n > 0 && n < sizeof b) add_root(b);
}

void appsinfo_init(void)
{
    UINT n = GetWindowsDirectoryA(s_windir, sizeof s_windir);
    if (n == 0 || n >= sizeof s_windir) s_windir[0] = '\0';
    strip_slash(s_windir);
    s_nroots = 0;
    add_env_root("ProgramFiles");
    add_env_root("ProgramFiles(x86)");
    add_env_root("ProgramW6432");
    add_env_root("CommonProgramFiles");
    add_env_root("ProgramData");
    add_env_root("ALLUSERSPROFILE");
    add_env_root("USERPROFILE");
}

/* ---- what the engine does --------------------------------------------- */

static int predefined(HKEY k)
{
    return k == HKEY_LOCAL_MACHINE || k == HKEY_CURRENT_USER;
}

/* A single key name: non-empty, no backslash, fits. */
static int leaf_name(const char *s)
{
    size_t n = strlen(s);
    return n > 0 && n < MAX_PATH && !strchr(s, '\\');
}

/* <company>\<product>\<version>, each non-empty; a trailing backslash is
 * allowed.  Well-known shared trees are not an application's key. */
static int app_key(const char *rest)
{
    static const char *const shared[] = { "Microsoft", "Classes", "Policies",
        "Wow6432Node", "Clients", "ODBC", "RegisteredApplications" };
    const char *a = rest, *b, *c, *e;
    size_t k;
    b = strchr(a, '\\');
    if (!b || b == a) return 0;
    c = strchr(b + 1, '\\');
    if (!c || c == b + 1) return 0;
    e = strchr(c + 1, '\\');
    if (e && e[1]) return 0;                    /* a fourth level */
    if (!e) e = c + 1 + strlen(c + 1);
    if (e == c + 1) return 0;
    if ((size_t)(b - a) >= MAX_PATH || (size_t)(e - (c + 1)) >= MAX_PATH) return 0;
    for (k = 0; k < sizeof shared / sizeof shared[0]; k++) {
        size_t n = strlen(shared[k]);
        if ((size_t)(b - a) == n && prefix_i(a, shared[k])) return 0;
    }
    memcpy(s_company, a, (size_t)(b - a));
    s_company[b - a] = '\0';
    memcpy(s_version, c + 1, (size_t)(e - (c + 1)));
    s_version[e - (c + 1)] = '\0';
    return 1;
}

void appsinfo_note_key(HKEY root, const char *sub)
{
    if (!sub) return;
    if (*sub == '\\') sub++;
    if (predefined(root) && prefix_i(sub, s_uninst)) {
        const char *name = sub + strlen(s_uninst);
        int i;
        if (!leaf_name(name)) return;
        for (i = 0; i < s_nun; i++)
            if (s_un[i].root == root && eq_i(s_un[i].name, name)) return;
        if (s_nun < MAX_UNINST) {
            s_un[s_nun].root = root;
            copy(s_un[s_nun].name, name, MAX_PATH);
            s_nun++;
        }
        return;
    }
    if (predefined(root) && prefix_i(sub, s_apppaths)) {
        const char *name = sub + strlen(s_apppaths);
        if (!s_have_ap && leaf_name(name)) {
            s_ap_root = root;
            copy(s_ap_name, name, MAX_PATH);
            s_have_ap = 1;
        }
        return;
    }
    /* InstallationInfo creates its key first thing; a script's own keys
     * come later, so the first one of this shape is taken. */
    if (!s_have_app && root == s_app_root && prefix_i(sub, s_soft))
        s_have_app = app_key(sub + strlen(s_soft));
}

/* Not a package's own program: uninstallers and setup programs. */
static int helper_exe(const char *path)
{
    static const char *const names[] = { "uninst", "isuninst", "unwise",
        "setup", "_isdel", "install" };
    const char *b = path, *s;
    size_t k;
    for (s = path; *s; s++) if (*s == '\\' || *s == '/') b = s + 1;
    for (k = 0; k < sizeof names / sizeof names[0]; k++)
        if (prefix_i(b, names[k])) return 1;
    return 0;
}

const char *appsinfo_exe_of(const char *cmd, char *out, size_t n)
{
    const char *s, *e;
    size_t len;
    if (!cmd || !out || n < 2) return NULL;
    while (*cmd == ' ' || *cmd == '\t') cmd++;
    if (*cmd == '"') {
        s = cmd + 1;
        e = strchr(s, '"');
        if (!e) e = s + strlen(s);
    } else {
        /* An unquoted path may hold spaces: up to the first ".exe" that
         * ends a word, else the first word. */
        s = cmd;
        for (e = s; *e; e++)
            if (prefix_i(e, ".exe") && (e[4] == '\0' || e[4] == ' ' || e[4] == '\t')) {
                e += 4;
                break;
            }
        if (!*e && !ends_i(s, ".exe")) {
            e = s;
            while (*e && *e != ' ' && *e != '\t') e++;
        }
    }
    len = (size_t)(e - s);
    if (len == 0 || len >= n) return NULL;
    memcpy(out, s, len);
    out[len] = '\0';
    return ends_i(out, ".exe") ? out : NULL;
}

static int package_program(const char *p)
{
    return absolute(p) && is_file(p) && !helper_exe(p) &&
           !(s_windir[0] && under(p, s_windir));
}

/* Whether cmd passes anything after its program (as appsinfo_exe_of
 * splits it; exe is what that returned). */
static int has_args(const char *cmd, const char *exe)
{
    const char *p;
    while (*cmd == ' ' || *cmd == '\t') cmd++;
    if (*cmd == '"') {
        p = strchr(cmd + 1, '"');
        p = p ? p + 1 : cmd + strlen(cmd);
    } else {
        p = cmd + strlen(exe);
    }
    while (*p == ' ' || *p == '\t') p++;
    return *p != '\0';
}

void appsinfo_note_shortcut(const char *cmd, const char *icon, int index,
                            const char *name)
{
    char exe[MAX_PATH];
    if (!appsinfo_exe_of(cmd, exe, sizeof exe)) return;
    if (!s_shortcut[0] && package_program(exe))
        copy(s_shortcut, exe, sizeof s_shortcut);
    if (s_nicons < AI_ICONS) {
        copy(s_icons[s_nicons].exe, exe, MAX_PATH);
        /* A configured icon other than the target's default: another
         * file, or another icon of the target itself (owner 2026-11-17:
         * "if it has a different configured icon, use that"). */
        if (icon && icon[0] && (lstrcmpiA(icon, exe) || index != 0) &&
            absolute(icon) && strlen(icon) < MAX_PATH)
            copy(s_icons[s_nicons].icon, icon, MAX_PATH);
        else
            s_icons[s_nicons].icon[0] = '\0';           /* the program's own icon */
        s_icons[s_nicons].index = index;
        s_icons[s_nicons].args = has_args(cmd, exe);
        if (name && strlen(name) < MAX_PATH) copy(s_icons[s_nicons].name, name, MAX_PATH);
        else s_icons[s_nicons].name[0] = '\0';
        s_nicons++;
    }
}

/* An icon file Apps can show: an ICO header (reserved 0, type 1, at least
 * one image) whatever the name says.  Reading Blaster 9-12 (owner field
 * round, 2026-11-17) ships GUIDE.ICO, a 211 KB Windows program renamed:
 * as DisplayIcon it gave the entry no icon at all. */
static int real_ico(const char *p)
{
    unsigned char h[6];
    DWORD got = 0;
    HANDLE f = CreateFileA(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    if (!ReadFile(f, h, sizeof h, &got, NULL)) got = 0;
    CloseHandle(f);
    return got == sizeof h && h[0] == 0 && h[1] == 0 && h[2] == 1 && h[3] == 0 &&
           (h[4] | h[5]) != 0;
}

/* An icon inside a program or DLL (".exe" / ".dll", a 32-bit image that
 * loads as data): index >= 0 is the position among its icon groups and
 * must exist; index < 0 is the group's resource id, as in a shortcut's
 * icon location. */
static BOOL CALLBACK count_group(HMODULE m, LPCSTR type, LPSTR name, LONG_PTR lp)
{
    (void)m; (void)type; (void)name;
    ++*(int *)lp;
    return TRUE;
}

static int module_icon(const char *p, int index)
{
    HMODULE m;
    int ok = 0;
    if (!ends_i(p, ".exe") && !ends_i(p, ".dll")) return 0;
    m = LoadLibraryExA(p, NULL, LOAD_LIBRARY_AS_DATAFILE);
    if (!m) return 0;
    if (index < 0) {
        ok = FindResourceA(m, MAKEINTRESOURCEA(-index), (LPCSTR)RT_GROUP_ICON) != NULL;
    } else {
        int count = 0;
        EnumResourceNamesA(m, (LPCSTR)RT_GROUP_ICON, count_group, (LONG_PTR)&count);
        ok = index < count;
    }
    FreeLibrary(m);
    return ok;
}

static int icon_value(int i, char *out, size_t n)
{
    char v[MAX_PATH + 16];
    if (!s_icons[i].icon[0] || !is_file(s_icons[i].icon) ||
        !(real_ico(s_icons[i].icon) || module_icon(s_icons[i].icon, s_icons[i].index)))
        return 0;
    if (s_icons[i].index) wsprintfA(v, "%s,%d", s_icons[i].icon, s_icons[i].index);
    else lstrcpyA(v, s_icons[i].icon);
    copy(out, v, n);
    return 1;
}

/* DisplayIcon, in the owner's order (2026-11-17: "prioritize the defined
 * main EXE, followed by the app icon"):
 *  1. main's own shortcut -- the first one to main with no arguments,
 *     else the first one to main; other shortcuts to main (other modes
 *     of the program) do not count: the icon configured in it when that
 *     differs from main's default and exists -- a real .ico file, or an
 *     icon in a program / DLL, "file" or "file,index" (owner 2026-11-17)
 *     -- or main itself when the shortcut uses the program's own icon
 *     (AT&T WorldNet, round 3);
 *  2. else (main has no shortcut, or its icon file is missing or not an
 *     icon) the app's icon: the shortcut named like the entry's
 *     DisplayName, when its configured icon is usable (Reading Blaster
 *     9-12: App Paths names rbm.exe, whose only shortcut, "Parent Tips",
 *     has GUIDE.ICO, a renamed program; "Reading Blaster Ages 9-12"
 *     starts welcome.exe with rbm.ico);
 *  3. else main itself. */
static void display_icon(const char *main_exe, const char *dname, char *out, size_t n)
{
    int i, pick = -1;
    for (i = 0; i < s_nicons; i++)
        if (!lstrcmpiA(s_icons[i].exe, main_exe)) {
            if (pick < 0) pick = i;
            if (!s_icons[i].args) { pick = i; break; }
        }
    if (pick >= 0) {
        if (!s_icons[pick].icon[0]) {               /* the program's own icon */
            copy(out, main_exe, n);
            return;
        }
        if (icon_value(pick, out, n)) return;
    }
    if (dname && dname[0])
        for (i = 0; i < s_nicons; i++)
            if (s_icons[i].name[0] && eq_i(s_icons[i].name, dname)) {
                if (icon_value(i, out, n)) return;
                break;
            }
    copy(out, main_exe, n);
}

/* ---- the end of the engine ---------------------------------------------- */

/* The uninstall log a command names (-f<path>.isu), as a full path. */
static int log_file(const char *us, char *out, size_t n)
{
    const char *s, *e, *p;
    size_t len;
    if (!us || !out || !n) return 0;
    for (p = us; *p; p++) {
        if ((p == us || p[-1] == ' ' || p[-1] == '\t') && p[0] == '-' &&
            (p[1] == 'f' || p[1] == 'F'))
            break;
    }
    if (!*p) return 0;
    s = p + 2;
    if (*s == '"') {
        s++;
        e = strchr(s, '"');
        if (!e) e = s + strlen(s);
    } else {
        e = s;
        while (*e && *e != ' ' && *e != '\t') e++;
    }
    len = (size_t)(e - s);
    if (len < 8 || len >= n || len >= MAX_PATH) return 0;
    memcpy(out, s, len);
    out[len] = '\0';
    return absolute(out) && ends_i(out, ".isu");
}

int appsinfo_log_dir(const char *us, char *out, size_t n)
{
    if (!log_file(us, out, n)) return 0;
    {
        char *b = strrchr(out, '\\');
        if (!b) return 0;
        if (b == out + 2) b[1] = '\0';         /* "C:\x.isu" -> "C:\" */
        else *b = '\0';
    }
    return 1;
}

int appsinfo_dir_ok(const char *dir)
{
    int i;
    if (!dir || !absolute(dir) || strlen(dir) <= 3) return 0;
    if (dir[0] == '\\') {                       /* \\server\share: not its root */
        const char *s = strchr(dir + 2, '\\');
        if (!s || !strchr(s + 1, '\\')) return 0;
    }
    if (s_windir[0] && under(dir, s_windir)) return 0;
    for (i = 0; i < s_nroots; i++) {
        char d[MAX_PATH];
        copy(d, dir, sizeof d);
        strip_slash(d);
        if (eq_i(d, s_roots[i])) return 0;
    }
    return is_dir(dir);
}

typedef struct { unsigned long long bytes; unsigned files; } tally;

static void count(const char *dir, int depth, tally *t)
{
    char pat[MAX_PATH];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    size_t n = strlen(dir);
    if (depth > 32 || n + 3 >= sizeof pat || t->files > 200000u) return;
    memcpy(pat, dir, n);
    if (n && dir[n - 1] != '\\') pat[n++] = '\\';
    pat[n] = '*';
    pat[n + 1] = '\0';
    h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            char sub[MAX_PATH];
            size_t k = strlen(fd.cFileName);
            if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
            if (n + k + 1 > sizeof sub) continue;
            memcpy(sub, pat, n);
            memcpy(sub + n, fd.cFileName, k + 1);
            count(sub, depth + 1, t);
        } else {
            t->bytes += ((unsigned long long)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
            t->files++;
        }
    } while (t->files <= 200000u && FindNextFileA(h, &fd));
    FindClose(h);
}

DWORD appsinfo_dir_kb(const char *dir)
{
    tally t = { 0, 0 };
    unsigned long long kb;
    count(dir, 0, &t);
    kb = (t.bytes + 1023u) / 1024u;
    return kb > 0xFFFFFFFFull ? 0xFFFFFFFFu : (DWORD)kb;
}

/* -- the main program's version resource (version.dll, loaded on demand) */

typedef DWORD (WINAPI *GFVISize_t)(LPCSTR, LPDWORD);
typedef BOOL  (WINAPI *GFVI_t)(LPCSTR, DWORD, DWORD, LPVOID);
typedef BOOL  (WINAPI *VQV_t)(LPCVOID, LPCSTR, LPVOID *, PUINT);

static HMODULE version_dll(void)
{
    char p[MAX_PATH + 16];
    HMODULE m = GetModuleHandleA("version.dll");
    UINT n;
    if (m) return m;
    n = GetSystemDirectoryA(p, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return NULL;
    lstrcpyA(p + n, "\\version.dll");
    return LoadLibraryA(p);
}

static void trim(char *s)
{
    size_t n = strlen(s), k = 0;
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t')) s[--n] = '\0';
    while (s[k] == ' ' || s[k] == '\t') k++;
    if (k) memmove(s, s + k, n - k + 1);
}

/* "1, 0, 0, 1" -> "1.0.0.1"; anything else is left as written. */
static void dotted(char *s)
{
    const char *p;
    char *w;
    for (p = s; *p; p++)
        if (!((*p >= '0' && *p <= '9') || *p == ',' || *p == '.' || *p == ' ')) return;
    for (p = w = s; *p; p++) {
        if (*p == ',') *w++ = '.';
        else if (*p != ' ') *w++ = *p;
    }
    *w = '\0';
}

typedef struct { char company[MAX_PATH]; char version[MAX_PATH]; int read; } exe_info;

static void query_str(VQV_t vqv, void *data, const char *lang, const char *what,
                      char *out, size_t n)
{
    char q[96];
    void *v = NULL;
    UINT len = 0;
    if (out[0] || strlen(lang) + strlen(what) + 20 > sizeof q) return;
    lstrcpyA(q, "\\StringFileInfo\\");
    lstrcatA(q, lang);
    lstrcatA(q, "\\");
    lstrcatA(q, what);
    if (vqv(data, q, &v, &len) && v && len) {
        copy(out, (const char *)v, n);
        trim(out);
    }
}

static void read_exe(const char *exe, exe_info *x)
{
    HMODULE m;
    GFVISize_t gsize;
    GFVI_t gget;
    VQV_t vqv;
    DWORD h = 0, sz;
    void *data;
    if (x->read) return;
    x->read = 1;
    if (!exe[0] || !(m = version_dll())) return;
    gsize = (GFVISize_t)(void (*)(void))GetProcAddress(m, "GetFileVersionInfoSizeA");
    gget  = (GFVI_t)(void (*)(void))GetProcAddress(m, "GetFileVersionInfoA");
    vqv   = (VQV_t)(void (*)(void))GetProcAddress(m, "VerQueryValueA");
    if (!gsize || !gget || !vqv) return;
    sz = gsize(exe, &h);
    if (!sz || sz > 0x100000u) return;
    data = HeapAlloc(GetProcessHeap(), 0, sz);
    if (!data) return;
    if (gget(exe, 0, sz, data)) {
        static const char *const fallback[] = { "040904B0", "040904E4", "04090000" };
        WORD *tr = NULL;
        UINT trlen = 0;
        char lang[16];
        size_t k;
        if (vqv(data, "\\VarFileInfo\\Translation", (void **)&tr, &trlen) && tr && trlen >= 4) {
            wsprintfA(lang, "%04x%04x", tr[0], tr[1]);
            query_str(vqv, data, lang, "CompanyName", x->company, sizeof x->company);
            query_str(vqv, data, lang, "ProductVersion", x->version, sizeof x->version);
            query_str(vqv, data, lang, "FileVersion", x->version, sizeof x->version);
        }
        for (k = 0; k < sizeof fallback / sizeof fallback[0]; k++) {
            query_str(vqv, data, fallback[k], "CompanyName", x->company, sizeof x->company);
            query_str(vqv, data, fallback[k], "ProductVersion", x->version, sizeof x->version);
            query_str(vqv, data, fallback[k], "FileVersion", x->version, sizeof x->version);
        }
        if (!x->version[0]) {
            VS_FIXEDFILEINFO *fi = NULL;
            UINT fl = 0;
            if (vqv(data, "\\", (void **)&fi, &fl) && fi && fl >= sizeof *fi &&
                fi->dwSignature == 0xFEEF04BDu)
                wsprintfA(x->version, "%u.%u.%u.%u",
                          (unsigned)HIWORD(fi->dwProductVersionMS), (unsigned)LOWORD(fi->dwProductVersionMS),
                          (unsigned)HIWORD(fi->dwProductVersionLS), (unsigned)LOWORD(fi->dwProductVersionLS));
        }
        dotted(x->version);
    }
    HeapFree(GetProcessHeap(), 0, data);
}

/* -- registry helpers */

static int get_sz(HKEY k, const char *name, char *out, DWORD n)
{
    DWORD type = 0, len = n;
    if (n < 2) return 0;
    if (RegQueryValueExA(k, name, NULL, &type, (BYTE *)out, &len) != ERROR_SUCCESS ||
        (type != REG_SZ && type != REG_EXPAND_SZ)) {
        out[0] = '\0';
        return 0;
    }
    if (len >= n) len = n - 1;
    out[len] = '\0';
    if (type == REG_EXPAND_SZ) {
        char x[MAX_PATH];
        DWORD r = ExpandEnvironmentStringsA(out, x, sizeof x);
        if (r > 0 && r <= sizeof x) copy(out, x, n);
    }
    return out[0] != '\0';
}

static int absent(HKEY k, const char *name)
{
    return RegQueryValueExA(k, name, NULL, NULL, NULL, NULL) == ERROR_FILE_NOT_FOUND;
}

static void set_sz(HKEY k, const char *name, const char *v)
{
    if (v && v[0] && absent(k, name))
        RegSetValueExA(k, name, 0, REG_SZ, (const BYTE *)v, (DWORD)(strlen(v) + 1));
}

static void set_dw_one(HKEY k, const char *name)
{
    DWORD one = 1;
    if (absent(k, name)) RegSetValueExA(k, name, 0, REG_DWORD, (const BYTE *)&one, sizeof one);
}

static void unquote(char *s)
{
    size_t n = strlen(s);
    if (n >= 2 && s[0] == '"' && s[n - 1] == '"') {
        memmove(s, s + 1, n - 2);
        s[n - 2] = '\0';
    }
}

static HKEY open_sub(HKEY root, const char *prefix, const char *name, REGSAM sam)
{
    char path[sizeof s_uninst + MAX_PATH];
    HKEY k;
    if (strlen(prefix) + strlen(name) + 1 > sizeof path) return NULL;
    lstrcpyA(path, prefix);
    lstrcatA(path, name);
    return RegOpenKeyExA(root, path, 0, sam, &k) == ERROR_SUCCESS ? k : NULL;
}

void appsinfo_set_aborted(void)
{
    s_aborted = 1;
}

int appsinfo_removed(void)
{
    return s_removed;
}

int appsinfo_logs_removed(int later)
{
    return later ? s_logs_later : s_logs_gone;
}

void appsinfo_finish(void)
{
    char main_exe[MAX_PATH] = "", ap_path[MAX_PATH] = "";
    exe_info x;
    int i;

    if (InterlockedExchange(&s_done, 1)) return;
    if (!s_nun) return;
    memset(&x, 0, sizeof x);

    /* The main program: App Paths\<product key>, then the first shortcut. */
    if (s_have_ap) {
        HKEY k = open_sub(s_ap_root, s_apppaths, s_ap_name, KEY_QUERY_VALUE);
        if (k) {
            char v[MAX_PATH];
            if (get_sz(k, NULL, v, sizeof v)) {
                unquote(v);
                if (package_program(v)) copy(main_exe, v, sizeof main_exe);
            }
            if (get_sz(k, "Path", ap_path, sizeof ap_path)) {
                char *semi = strchr(ap_path, ';');
                if (semi) *semi = '\0';
                strip_slash(ap_path);
            }
            RegCloseKey(k);
        }
        if (!main_exe[0] && ap_path[0] &&
            strlen(ap_path) + strlen(s_ap_name) + 2 <= sizeof main_exe) {
            char v[MAX_PATH];
            lstrcpyA(v, ap_path);
            if (v[strlen(v) - 1] != '\\') lstrcatA(v, "\\");
            lstrcatA(v, s_ap_name);
            if (package_program(v)) copy(main_exe, v, sizeof main_exe);
        }
    }
    if (!main_exe[0] && s_shortcut[0] && is_file(s_shortcut))
        copy(main_exe, s_shortcut, sizeof main_exe);

    for (i = 0; i < s_nun; i++) {
        char us[1024], dir[MAX_PATH] = "";
        HKEY k = open_sub(s_un[i].root, s_uninst, s_un[i].name,
                          KEY_QUERY_VALUE | KEY_SET_VALUE);
        if (!k) continue;                       /* removed (abort, uninstall) */
        if (!get_sz(k, "UninstallString", us, sizeof us)) {
            RegCloseKey(k);
            continue;
        }
        /* RC52q (owner's 8.1 SD7 / SD8, 2026-11-24): Windows ending setup
         * during its copy ("Shut down anyway") leaves a log the uninstaller
         * rejects ("not valid or ... corrupted") and an entry that stays
         * after that error: one nobody could remove.  Such an entry (one
         * this engine created, naming a -f .isu log) is removed.  Exit
         * Setup is left alone: it deletes the log itself, and the
         * uninstaller then removes the entry after its own error (the
         * original's clean-up).
         * RC52r (owner: "as long as there are no extra ISUs the mid-setup
         * clean-up is flawless, and we want that for Shut down anyway"):
         * the broken log goes too, as Exit Setup deletes its log; left, it
         * would push the next install to the next DeIsL<n>.isu and break
         * that install's own clean-up (SD8).  The engine may still hold it
         * open: then it is deleted when Windows next starts. */
        {
            char lf[MAX_PATH];
            if (s_aborted && log_file(us, lf, sizeof lf)) {
                char sub[400];
                RegCloseKey(k);
                if (strlen(s_uninst) + strlen(s_un[i].name) < sizeof sub) {
                    lstrcpyA(sub, s_uninst);
                    lstrcatA(sub, s_un[i].name);
                    if (RegDeleteKeyA(s_un[i].root, sub) == ERROR_SUCCESS) s_removed++;
                }
                if (is_file(lf)) {
                    if (DeleteFileA(lf)) s_logs_gone++;
                    else if (MoveFileExA(lf, NULL, MOVEFILE_DELAY_UNTIL_REBOOT)) s_logs_later++;
                }
                continue;
            }
        }
        if (absent(k, "Publisher")) {
            if (s_have_app && s_company[0]) set_sz(k, "Publisher", s_company);
            else if (main_exe[0]) { read_exe(main_exe, &x); set_sz(k, "Publisher", x.company); }
        }
        if (absent(k, "DisplayVersion")) {
            if (s_have_app && s_version[0]) set_sz(k, "DisplayVersion", s_version);
            else if (main_exe[0]) { read_exe(main_exe, &x); set_sz(k, "DisplayVersion", x.version); }
        }
        if (main_exe[0]) {
            char di[MAX_PATH + 16], dn[MAX_PATH];
            if (!get_sz(k, "DisplayName", dn, sizeof dn)) dn[0] = '\0';
            display_icon(main_exe, dn, di, sizeof di);
            set_sz(k, "DisplayIcon", di);
        }
        if (absent(k, "EstimatedSize")) {
            if (!(appsinfo_log_dir(us, dir, sizeof dir) && appsinfo_dir_ok(dir))) {
                dir[0] = '\0';
                if (ap_path[0] && appsinfo_dir_ok(ap_path)) copy(dir, ap_path, sizeof dir);
                else if (main_exe[0]) {
                    char *b;
                    copy(dir, main_exe, sizeof dir);
                    b = strrchr(dir, '\\');
                    if (b) *b = '\0';
                    if (!appsinfo_dir_ok(dir)) dir[0] = '\0';
                }
            }
            if (dir[0]) {
                DWORD kb = appsinfo_dir_kb(dir);
                if (kb) RegSetValueExA(k, "EstimatedSize", 0, REG_DWORD,
                                       (const BYTE *)&kb, sizeof kb);
            }
        }
        /* Remove only (owner, 2026-11-20, RC26): an IS3 uninstaller
         * (uninst.exe -f<log>, and WorldNet's cd32.exe) can only remove;
         * IS3 has no maintenance mode to change or repair an install.
         * Without these, Programs and Features offers "Uninstall/Change"
         * (and Settings "Modify") for a command that removes anyway.
         * A value the script set itself is kept. */
        set_dw_one(k, "NoModify");
        set_dw_one(k, "NoRepair");
        RegCloseKey(k);
    }
}

/* ---- harness ---------------------------------------------------------- */

void appsinfo_set_layout(HKEY app_root, const char *soft, const char *uninst,
                         const char *apppaths)
{
    if (app_root) s_app_root = app_root;
    if (soft)     copy(s_soft, soft, sizeof s_soft);
    if (uninst)   copy(s_uninst, uninst, sizeof s_uninst);
    if (apppaths) copy(s_apppaths, apppaths, sizeof s_apppaths);
}

void appsinfo_reset(void)
{
    s_have_app = s_have_ap = 0;
    s_nun = 0;
    s_shortcut[0] = s_company[0] = s_version[0] = s_ap_name[0] = '\0';
    s_nicons = 0;
    s_done = 0;
    s_aborted = 0;
    s_removed = 0;
    s_logs_gone = s_logs_later = 0;
}
