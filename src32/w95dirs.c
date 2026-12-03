/* w95dirs.c -- Windows 95 shell folders, mapped to their NT homes.
 * PORT ADDITION; see w95dirs.h. */
#include "w95dirs.h"

#include <string.h>

typedef void (*anyfn)(void);
typedef BOOL (WINAPI *SHGetSpecialFolderPathA_t)(HWND, LPSTR, int, BOOL);

static char g_from[W95DIRS_N][MAX_PATH], g_to[W95DIRS_N][MAX_PATH];

static int sep(char c) { return c == '\\' || c == '/'; }

static void trim(char *p)
{
    size_t n = strlen(p);
    while (n > 3 && sep(p[n - 1])) p[--n] = '\0';
}

void w95dirs_set(int i, const char *from, const char *to)
{
    if (i < 0 || i >= W95DIRS_N) return;
    g_from[i][0] = g_to[i][0] = '\0';
    if (!from || !to || !from[0] || !to[0]) return;
    lstrcpynA(g_from[i], from, MAX_PATH);
    lstrcpynA(g_to[i], to, MAX_PATH);
    trim(g_from[i]);
    trim(g_to[i]);
    if (!lstrcmpiA(g_from[i], g_to[i])) g_from[i][0] = '\0';
}

int w95dirs_init(void)
{
    static const char *const leafs[3] = { "Desktop", "Start Menu", "My Documents" };
    static const int csidl[3] = { 0x19, 0x16, 0x2E };
    HMODULE sh;
    SHGetSpecialFolderPathA_t sp = NULL;
    char win[MAX_PATH], from[MAX_PATH], to[MAX_PATH], user[MAX_PATH], shortp[MAX_PATH];
    int i, n = 0;

    for (i = 0; i < W95DIRS_N; i++) g_from[i][0] = g_to[i][0] = '\0';
    if (!GetWindowsDirectoryA(win, sizeof win) || strlen(win) < 3) return 0;
    trim(win);
    sh = LoadLibraryA("shell32.dll");
    if (sh) sp = (SHGetSpecialFolderPathA_t)(anyfn)GetProcAddress(sh, "SHGetSpecialFolderPathA");
    for (i = 0; i < 3; i++) {
        const char *base = win;
        char drive[4];
        if (i == 2) {                   /* Win98's C:\My Documents */
            drive[0] = win[0]; drive[1] = ':'; drive[2] = '\0';
            base = drive;
        }
        if (strlen(base) + 1 + strlen(leafs[i]) + 1 > sizeof from) continue;
        lstrcpyA(from, base);
        lstrcatA(from, "\\");
        lstrcatA(from, leafs[i]);
        if (!sp || !sp(NULL, to, csidl[i], FALSE)) continue;
        w95dirs_set(i, from, to);
        if (g_from[i][0]) n++;
    }
    /* The user's own Start menu (CSIDL_STARTMENU 0x0B), long and 8.3 forms,
     * to the All Users one (owner 2026-11-24): IS3 setups install for every
     * user, so no program folder or shortcut of theirs lands per-user. */
    if (sp && sp(NULL, user, 0x0B, FALSE) && sp(NULL, to, 0x16, FALSE)) {
        DWORD k;
        w95dirs_set(W95DIRS_USER, user, to);
        if (g_from[W95DIRS_USER][0]) n++;
        k = GetShortPathNameA(user, shortp, sizeof shortp);
        if (k && k < sizeof shortp && lstrcmpiA(shortp, user)) {
            w95dirs_set(W95DIRS_USER_SHORT, shortp, to);
            if (g_from[W95DIRS_USER_SHORT][0]) n++;
        }
    }
    return n;
}

/* Entry i's prefix at in: its length, else 0 (the caller checks what follows). */
static int prefix(int i, const char *in)
{
    int n = lstrlenA(g_from[i]);
    if (!n || lstrlenA(in) < n) return 0;
    if (CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, in, n, g_from[i], n) != CSTR_EQUAL)
        return 0;
    return n;
}

/* The same, whole components only (a path on its own). */
static int match(int i, const char *in)
{
    int n = prefix(i, in);
    if (n && in[n] != '\0' && !sep(in[n])) return 0;
    return n;
}

static const char *map_from(const char *in, char *buf, int first)
{
    int i;
    if (!in || IsBadStringPtrA(in, MAX_PATH)) return in;
    for (i = first; i < W95DIRS_N; i++) {
        int n = match(i, in);
        size_t lt, lr;
        if (!n) continue;
        lt = strlen(g_to[i]);
        lr = strlen(in + n);
        if (lt + lr + 1 > MAX_PATH) return in;
        memcpy(buf, g_to[i], lt);
        memcpy(buf + lt, in + n, lr + 1);
        return buf;
    }
    return in;
}

const char *w95dirs_map(const char *in, char *buf)
{
    return map_from(in, buf, 0);
}

const char *w95dirs_map_user(const char *in, char *buf)
{
    return map_from(in, buf, W95DIRS_USER);
}

int w95dirs_map_args(const char *in, char *out, size_t cap)
{
    size_t o = 0;
    int changed = 0;
    const char *p;
    if (!in || !out || !cap) return 0;
    for (p = in; *p; ) {
        int i, n = 0;
        if (p == in || p[-1] == ' ' || p[-1] == '\t' || p[-1] == '"' || p[-1] == ',' ||
            p[-1] == '=') {
            for (i = 0; i < W95DIRS_N && !n; i++) {
                int k = prefix(i, p);
                if (k && (p[k] == '\0' || sep(p[k]) || p[k] == '"' || p[k] == ' ')) {
                    size_t lt = strlen(g_to[i]);
                    if (o + lt >= cap) return 0;
                    memcpy(out + o, g_to[i], lt);
                    o += lt;
                    n = k;
                }
            }
        }
        if (n) {
            p += n;
            changed = 1;
            continue;
        }
        if (o + 1 >= cap) return 0;
        out[o++] = *p++;
    }
    out[o] = '\0';
    return changed;
}
