/* ansipath.c -- paths the ANSI launcher cannot spell.
 *
 * PORT ADDITION (owner 2026-11-23, the fifth wide-API exception: "Yes,
 * allow it", after the third-party SFX review).  The launcher is ANSI
 * throughout, as the original was.  Windows hands an ANSI program every
 * string in the system code page, and a character outside it arrives as
 * '?': a package unpacked by a self-extractor into %TEMP% under a user
 * name in another script (a Chinese name on English Windows), a package
 * folder named so, or setup32.exe dropped into one.  The path is then no
 * path at all, and setup stops with "SETUP.INS not found".
 *
 * Every such path still has an ASCII spelling: its 8.3 short form
 * (C:\Users\5F20~1\AppData\Local\Temp\RarSFX0), where the volume keeps
 * short names (the system drive does by default).  So the few places a
 * path comes in from outside are read wide here, once, and handed on in
 * ANSI -- unchanged when every character has an exact ANSI form, else in
 * the 8.3 form: the command line (the NtVdm64 mapping's -is3pkg, a
 * user's -f), this program's own path, the working folder, and TEMP /
 * TMP, which the engine inherits (its own GetTempPathA then works too).
 * Nothing else changes, and nothing at all where every path is ANSI
 * already, which is every path on most systems.  Wide calls are made
 * only in this file, and nothing wide is passed on. */
#include "ansipath.h"
#include <string.h>

typedef BOOL  (WINAPI *qfpinw_t)(HANDLE, DWORD, LPWSTR, PDWORD);
typedef DWORD (WINAPI *gmfnew_t)(HANDLE, HMODULE, LPWSTR, DWORD);
typedef void  (*ap_anyfn)(void);

#define AP_MAX 1024                              /* wide paths, in WCHARs */

/* w in the ANSI code page; 1 only when every character converted exactly */
static int exact(const WCHAR *w, int wlen, char *out, size_t cap)
{
    BOOL lossy = FALSE;
    int n;
    if (!cap) return 0;
    n = WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, w, wlen, out, (int)cap, NULL, &lossy);
    if (n <= 0) { out[0] = '\0'; return 0; }
    if (wlen >= 0) {                             /* not terminated by the call */
        if ((size_t)n >= cap) { out[0] = '\0'; return 0; }
        out[n] = '\0';
    }
    return !lossy;
}

int is3_ansi_from_w(const WCHAR *w, char *out, size_t cap)
{
    WCHAR s[AP_MAX], d[AP_MAX];
    DWORD n;
    const WCHAR *slash;
    size_t dl;
    if (!w || !cap) return 0;
    if (exact(w, -1, out, cap)) return 1;
    n = GetShortPathNameW(w, s, AP_MAX);
    if (n && n < AP_MAX && exact(s, -1, out, cap)) return 1;
    /* a file not there (yet): its folder's 8.3 form and its own name,
     * when that name is ANSI */
    slash = wcsrchr(w, L'\\');
    if (slash && slash != w && (dl = (size_t)(slash - w)) < AP_MAX) {
        char name[MAX_PATH];
        memcpy(d, w, dl * sizeof(WCHAR));
        d[dl] = 0;
        n = GetShortPathNameW(d, s, AP_MAX);
        if (n && n < AP_MAX && exact(slash + 1, -1, name, sizeof name) &&
            exact(s, -1, out, cap) && strlen(out) + 1 + strlen(name) < cap) {
            lstrcatA(out, "\\");
            lstrcatA(out, name);
            return 1;
        }
    }
    exact(w, -1, out, cap);                      /* the lossy spelling, as before */
    return 0;
}

int is3_self_path(char *out, size_t cap)
{
    WCHAR w[AP_MAX];
    DWORD n = GetModuleFileNameW(NULL, w, AP_MAX);
    if (n && n < AP_MAX && is3_ansi_from_w(w, out, cap)) return 1;
    n = GetModuleFileNameA(NULL, out, (DWORD)cap);
    return n && n < cap;
}

static ap_anyfn ap_proc(const char *dll, const char *name, int load)
{
    HMODULE m = GetModuleHandleA(dll);
    if (!m && load) {
        char p[MAX_PATH];
        UINT k = GetSystemDirectoryA(p, MAX_PATH - 16);
        if (k && k < MAX_PATH - 16) {
            lstrcatA(p, "\\");
            lstrcatA(p, dll);
            m = LoadLibraryA(p);                 /* System32 only */
        }
    }
    return m ? (ap_anyfn)GetProcAddress(m, name) : NULL;
}

int is3_image_path(HANDLE h, char *out, DWORD cap)
{
    static qfpinw_t qf;
    static gmfnew_t gm;
    static int tried;
    WCHAR w[AP_MAX];
    DWORD n = AP_MAX;
    if (!tried) {
        qf = (qfpinw_t)ap_proc("kernel32.dll", "QueryFullProcessImageNameW", 0);  /* Vista on */
        if (!qf) gm = (gmfnew_t)ap_proc("psapi.dll", "GetModuleFileNameExW", 1);  /* XP */
        tried = 1;
    }
    if (qf && qf(h, 0, w, &n) && n && n < AP_MAX) {
        is3_ansi_from_w(w, out, cap);
        return out[0] != '\0';
    }
    if (gm && (n = gm(h, NULL, w, AP_MAX)) != 0 && n < AP_MAX) {
        is3_ansi_from_w(w, out, cap);
        return out[0] != '\0';
    }
    return 0;
}

static void fix_var(const WCHAR *wname, const char *name)
{
    WCHAR w[AP_MAX];
    char a[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(wname, w, AP_MAX);
    if (!n || n >= AP_MAX) return;
    if (exact(w, -1, a, sizeof a)) return;       /* already fine */
    if (is3_ansi_from_w(w, a, sizeof a)) SetEnvironmentVariableA(name, a);
}

void is3_ansi_start(void)
{
    WCHAR w[AP_MAX];
    char a[MAX_PATH];
    DWORD n;
    fix_var(L"TEMP", "TEMP");
    fix_var(L"TMP", "TMP");
    n = GetCurrentDirectoryW(AP_MAX, w);
    if (n && n < AP_MAX && !exact(w, -1, a, sizeof a) && is3_ansi_from_w(w, a, sizeof a))
        SetCurrentDirectoryA(a);
}

/* ---- the command line ------------------------------------------------- */

static size_t put(char *out, size_t cap, size_t at, const char *s)
{
    size_t l = strlen(s);
    if (at + l + 1 > cap) l = at + 1 < cap ? cap - at - 1 : 0;
    memcpy(out + at, s, l);
    out[at + l] = '\0';
    return at + l;
}

/* w[0..len) as a path if it needs it, else as it is */
static size_t put_path(char *out, size_t cap, size_t at, const WCHAR *w, size_t len)
{
    WCHAR p[AP_MAX];
    char a[MAX_PATH * 2];
    if (len >= AP_MAX) len = AP_MAX - 1;
    memcpy(p, w, len * sizeof(WCHAR));
    p[len] = 0;
    if (!exact(p, -1, a, sizeof a)) is3_ansi_from_w(p, a, sizeof a);
    return put(out, cap, at, a);
}

/* One argument: its quoted parts are paths ("..."); an unquoted part that
 * needs it is a path too, after a leading -x / /x switch letter. */
static size_t put_token(char *out, size_t cap, size_t at, const WCHAR *t, size_t len)
{
    char a[MAX_PATH * 2];
    WCHAR tmp[AP_MAX];
    size_t i = 0;
    if (len < AP_MAX) {
        memcpy(tmp, t, len * sizeof(WCHAR));
        tmp[len] = 0;
        if (exact(tmp, -1, a, sizeof a)) return put(out, cap, at, a);   /* the usual case */
    }
    while (i < len) {
        if (t[i] == L'"') {
            size_t j = i + 1;
            while (j < len && t[j] != L'"') j++;
            at = put(out, cap, at, "\"");
            at = put_path(out, cap, at, t + i + 1, j - i - 1);
            if (j < len) at = put(out, cap, at, "\"");
            i = j < len ? j + 1 : j;
        } else {
            size_t j = i;
            while (j < len && t[j] != L'"') j++;
            if (i == 0 && (t[0] == L'-' || t[0] == L'/') && j > 2) {
                char sw[3];
                sw[0] = (char)t[0]; sw[1] = (char)t[1]; sw[2] = '\0';
                if ((unsigned)t[1] < 0x80) {
                    at = put(out, cap, at, sw);
                    at = put_path(out, cap, at, t + 2, j - 2);
                } else {
                    at = put_path(out, cap, at, t, j);
                }
            } else {
                at = put_path(out, cap, at, t + i, j - i);
            }
            i = j;
        }
    }
    return at;
}

void is3_ansi_cmdline_of(const WCHAR *w, char *out, size_t cap)
{
    size_t at = 0;
    if (!cap) return;
    out[0] = '\0';
    if (!w) return;
    while (*w) {
        const WCHAR *s;
        int q = 0;
        while (*w == L' ' || *w == L'\t') {
            at = put(out, cap, at, *w == L' ' ? " " : "\t");
            w++;
        }
        if (!*w) break;
        s = w;
        while (*w && (q || (*w != L' ' && *w != L'\t'))) {
            if (*w == L'"') q = !q;
            w++;
        }
        at = put_token(out, cap, at, s, (size_t)(w - s));
    }
}

const char *is3_cmdline(void)
{
    static char line[4096];
    static int done;
    const WCHAR *w;
    if (done) return line[0] ? line : GetCommandLineA();
    done = 1;
    w = GetCommandLineW();
    if (!w || exact(w, -1, line, sizeof line)) {
        line[0] = '\0';
        return GetCommandLineA();                /* nothing to change */
    }
    is3_ansi_cmdline_of(w, line, sizeof line);
    return line;
}
