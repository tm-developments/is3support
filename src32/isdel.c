/* isdel.c -- the launcher side of the _ISDEL agent (setup32.exe): the
 * _delis43.ini writer (setup.exe v116 sub_225A / sub_2310), starting the
 * port's _isdel.exe, and the sweep of stale private folders.  The agent
 * itself is isdelagent.c, linked into _isdel.exe only (owner 2026-11-17:
 * no "-isdel" mode, so setup32.exe carries no deleter).  The trace of
 * the original agent is at the top of isdelagent.c; see isdel.h.
 */
#include "isdel.h"
#include "isdelpriv.h"
#include "privtree.h"
#include "ansipath.h"

#include <stdio.h>
#include <string.h>

int is3_isdel_ini_exists(void)
{
    char p[MAX_PATH];
    return windir_path(p, sizeof p, DELIS_INI) && exists(p);
}

void is3_isdel_remove_ini(void)
{
    char p[MAX_PATH];
    if (windir_path(p, sizeof p, DELIS_INI)) DeleteFileA(p);
}

/* ------------------------------------------------------------------ */
/* Launcher side: stale private folders (port addition)                */
/* ------------------------------------------------------------------ */

#define SWEEP_MAX_FILES 32
#define SWEEP_MAX_TREES 8

/* _is3 + exactly 8 hex digits: make_private_dir's names, nothing else. */
static int private_name(const char *s)
{
    int i;
    if (strncmp(s, "_is3", 4) != 0) return 0;
    for (i = 4; i < 12; i++) {
        char c = s[i];
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') ||
              (c >= 'a' && c <= 'f')))
            return 0;
    }
    return s[12] == '\0';
}

static unsigned long long ft64(const FILETIME *f)
{
    return ((unsigned long long)f->dwHighDateTime << 32) | f->dwLowDateTime;
}

/* Newest of creation / last write at least IS3_SWEEP_AGE_MS ago.  A time
 * in the future (clock set back) counts as new. */
static int old_enough(const WIN32_FIND_DATAA *fd, unsigned long long now)
{
    unsigned long long t = ft64(&fd->ftCreationTime);
    unsigned long long w = ft64(&fd->ftLastWriteTime);
    if (w > t) t = w;
    if (t > now) return 0;
    return (now - t) / 10000ULL >= IS3_SWEEP_AGE_MS;
}

/* One folder: all or nothing.  Pass 1 checks every entry and that each
 * file opens exclusively; pass 2 deletes.
 *
 * SECURITY (review 2026-11-27): the folder is pinned first by a handle
 * that does not share delete, opened on the folder itself (no junction
 * followed), so neither it nor any folder above it can be renamed or
 * replaced while the sweep works; it must be a real folder owned by
 * Administrators or SYSTEM.  Its files are then deleted by path through
 * that frozen chain (an admin-only folder: nothing can be planted in it),
 * and the folder itself is removed through the handle (Vista on); XP,
 * where no unelevated program stands below the launcher, by path. */
static int sweep_one(const char *dir)
{
    typedef BOOL (WINAPI *sfibh_t)(HANDLE, int, LPVOID, DWORD);
    static char names[SWEEP_MAX_FILES][MAX_PATH];
    static char trees[SWEEP_MAX_TREES][MAX_PATH];
    char pat[MAX_PATH];
    WIN32_FIND_DATAA fd;
    HANDLE f, pin;
    sfibh_t sfibh;
    int n = 0, nt = 0, i, ok = 1, gone = 0, del;

    if (!is3_path_join(pat, sizeof pat, dir, "*")) return 0;
    sfibh = (sfibh_t)(void (*)(void))GetProcAddress(GetModuleHandleA("kernel32.dll"),
                                                     "SetFileInformationByHandle");
    del = sfibh != NULL;
    pin = is3_priv_list(dir, pat, &del, &f, &fd);
    if (pin == INVALID_HANDLE_VALUE) return 0;
    do {
        HANDLE h;
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
        /* a cut-off engine's own support folder (privtree.c, 2026-11-30) */
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
            !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
            is3_istmp_name(fd.cFileName) && nt < SWEEP_MAX_TREES &&
            is3_path_join(trees[nt], sizeof trees[nt], dir, fd.cFileName)) {
            if (!is3_istmp_free(trees[nt])) { ok = 0; break; }
            nt++;
            continue;
        }
        if ((fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY |
                                    FILE_ATTRIBUTE_REPARSE_POINT)) ||
            n >= SWEEP_MAX_FILES ||
            !is3_path_join(names[n], sizeof names[n], dir, fd.cFileName)) {
            ok = 0;
            break;
        }
        h = CreateFileA(names[n], GENERIC_READ | GENERIC_WRITE | DELETE, 0,
                        NULL, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT,
                        NULL);
        if (h == INVALID_HANDLE_VALUE) { ok = 0; break; }   /* in use */
        CloseHandle(h);
        n++;
    } while (FindNextFileA(f, &fd));
    FindClose(f);
    if (!ok) { CloseHandle(pin); return 0; }

    for (i = 0; i < nt; i++) (void)is3_istmp_remove(trees[i]);
    for (i = 0; i < n; i++) DeleteFileA(names[i]);
    if (del) {
        BOOLEAN disp = TRUE;                    /* FILE_DISPOSITION_INFO */
        gone = sfibh(pin, 4 /* FileDispositionInfo */, &disp, sizeof disp) != 0;
        CloseHandle(pin);
        return gone;
    }
    CloseHandle(pin);
    return RemoveDirectoryA(dir) ? 1 : 0;
}

int is3_isdel_sweep_stale(const char *base)
{
    char pat[MAX_PATH];
    WIN32_FIND_DATAA fd;
    FILETIME nowft;
    unsigned long long now;
    HANDLE f;
    UINT old_mode;
    int removed = 0;

    if (!base || !base[0] || !is3_path_join(pat, sizeof pat, base, "_is3*"))
        return 0;
    GetSystemTimeAsFileTime(&nowft);
    now = ft64(&nowft);
    old_mode = SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
    f = FindFirstFileA(pat, &fd);
    if (f != INVALID_HANDLE_VALUE) {
        do {
            char dir[MAX_PATH];
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
                !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
                private_name(fd.cFileName) && old_enough(&fd, now) &&
                is3_path_join(dir, sizeof dir, base, fd.cFileName))
                removed += sweep_one(dir);
        } while (FindNextFileA(f, &fd));
        FindClose(f);
    }
    SetErrorMode(old_mode);
    return removed;
}

/* ------------------------------------------------------------------ */
/* Launcher side: start the agent, write the list                      */
/* ------------------------------------------------------------------ */

/* WinExec(p, 1): app is the full path, cl its command line.  The agent
 * gets the system folder as its working folder, as the launcher takes
 * one while it waits (main.c): it never uses a relative path, and must
 * not hold the package's folder (a CD) for the whole install. */
static int run_agent(const char *app, char *cl)
{
    char sysdir[MAX_PATH];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    UINT k = GetSystemDirectoryA(sysdir, sizeof sysdir);

    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_SHOWNORMAL;
    memset(&pi, 0, sizeof pi);
    if (!CreateProcessA(app, cl, NULL, NULL, FALSE, 0, NULL,
                        (k && k < sizeof sysdir) ? sysdir : NULL, &si, &pi))
        return 0;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 1;
}

/* Owner decision 2026-11-17: the agent is _isdel.exe beside the launcher
 * (isdelmain.c), by full path from the launcher's own folder -- never
 * the package's 16-bit _ISDEL.EXE, nor one found on any search path.
 * When it is missing or will not start, no deleter runs (owner,
 * 2026-11-17: "stay faithful"; the launcher no longer stands in for it
 * with a "-isdel" mode): the set stays in its private folder until the
 * next setup's is3_isdel_sweep_stale. */
int is3_isdel_start_agent(void)
{
    char self[MAX_PATH], dir[MAX_PATH], agent[MAX_PATH];
    char cl[MAX_PATH + 32];
    char *slash;
    DWORD n;

    if (!is3_self_path(self, sizeof self)) return 0;      /* ansipath.c */
    n = (DWORD)strlen(self);
    memcpy(dir, self, (size_t)n + 1);
    slash = strrchr(dir, '\\');
    if (slash) {
        *slash = '\0';
        if (is3_path_join(agent, sizeof agent, dir, IS3_ISDEL_EXE)) {
            DWORD a = GetFileAttributesA(agent);
            if (a != INVALID_FILE_ATTRIBUTES &&
                !(a & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) &&
                strlen(agent) + 3 <= sizeof cl) {
                sprintf(cl, "\"%s\"", agent);
                if (run_agent(agent, cl)) return 1;
            }
        }
    }
    return 0;
}

static char g_section[16];          /* ds:0x11C0 */
static int  g_alt;                  /* [0x42A] */

/* sub_225A */
void is3_isdel_register_main(const char *path, int exeostype)
{
    char ini[MAX_PATH], val[MAX_PATH], num[16];
    int i;

    if (!windir_path(ini, sizeof ini, DELIS_INI)) return;
    for (i = 0; i < MAX_FILES; i++) {
        sprintf(g_section, "file%d", i);
        GetPrivateProfileStringA(g_section, "main", SENTINEL, val,
                                 sizeof val, ini);
        if (lstrcmpiA(val, SENTINEL) == 0) break;
    }
    /* All 20 taken: the loop leaves i = 20 and the original writes
     * [file20], which neither reader looks at.  Reproduced. */
    sprintf(g_section, "file%d", i);
    WritePrivateProfileStringA(g_section, "main", path, ini);
    sprintf(num, "%d", exeostype);
    WritePrivateProfileStringA(g_section, "exeostype", num, ini);
    g_alt = 0;
}

/* sub_2310 */
void is3_isdel_register_alt(const char *path)
{
    char ini[MAX_PATH], key[16];

    if (!windir_path(ini, sizeof ini, DELIS_INI)) return;
    sprintf(key, "alt%d", g_alt);
    WritePrivateProfileStringA(g_section, key, path, ini);
    g_alt++;
}
