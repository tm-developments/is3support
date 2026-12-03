/* pkghold.c -- the launcher stays while setup's programs run from the
 * package folder.
 *
 * PORT ADDITION (owner 2026-11-22: "make sure the port can comfortably
 * handle running from 3rd party SFX stubs (7zSFX, IExpress, WinRAR,
 * WinZip, etc.)").  A self-extractor unpacks the package into a folder of
 * its own (%TEMP%\7zS...., IXP000.TMP, RarSFX0, WZSE0.TMP ...), starts its
 * SETUP.EXE (NtVdm64 maps it to setup32.exe), waits for that process and
 * then deletes the folder.  The launcher already lives until the engine
 * exits (main.c), its elevated copy too (elevate_self).  But a setup
 * script often starts programs from its own folder and does not wait for
 * them: a chained setup (another engine, from the private folder), a
 * second installer on the CD, the game's own autoplay.  Once the engine
 * is gone, the self-extractor would delete those files under them; the
 * original launcher, which quit at the handoff, would have let it do so
 * even earlier.
 *
 * So after the engine exits the launcher waits, windowless, while any
 * process started since the engine was, whose program file is inside the
 * package folder or the launcher's private folder, is still running.
 * Programs from elsewhere (Notepad with the readme, Explorer with the
 * Start menu folder, Windows' own) are not waited for, nor anything that
 * was already running.  Another copy of this launcher counts too (a
 * second 16-bit setup on the package, mapped here by NtVdm64); the
 * deleter agent beside it never does (it outlives the launcher by
 * design).  Ending setup32.exe ends only the wait. */
#include "pkghold.h"
#include "isdel.h"
#include "ansipath.h"
#include <tlhelp32.h>
#include <string.h>

#define IS3_QUERY_LIMITED 0x1000            /* PROCESS_QUERY_LIMITED_INFORMATION */

typedef DWORD (WINAPI *glpn_t)(LPCSTR, LPSTR, DWORD);
typedef void  (*pkg_anyfn)(void);

static pkg_anyfn proc_of(const char *dll, const char *name, int system_only)
{
    HMODULE m = GetModuleHandleA(dll);
    if (!m && system_only) {
        char path[MAX_PATH];
        UINT n = GetSystemDirectoryA(path, MAX_PATH - 16);
        if (n && n < MAX_PATH - 16) {
            lstrcatA(path, "\\");
            lstrcatA(path, dll);
            m = LoadLibraryA(path);                       /* System32 only */
        }
    }
    return m ? (pkg_anyfn)GetProcAddress(m, name) : NULL;
}

/* p as a long path, with a trailing backslash when it is a folder; "" if
 * it cannot be had. */
static void norm(const char *p, char *out, DWORD cap, int folder)
{
    static glpn_t glpn;
    static int tried;
    DWORD n;
    if (!tried) { glpn = (glpn_t)proc_of("kernel32.dll", "GetLongPathNameA", 0); tried = 1; }
    out[0] = '\0';
    if (!p || !*p) return;
    n = glpn ? glpn(p, out, cap) : 0;
    /* a long form ANSI cannot spell comes back with '?': both sides keep
     * the 8.3 form they were given then (ansipath.c) */
    if (!n || n >= cap || strchr(out, '?')) {
        if (strlen(p) >= cap) { out[0] = '\0'; return; }
        lstrcpyA(out, p);
    }
    n = (DWORD)strlen(out);
    if (folder && n && out[n - 1] != '\\') {
        if (n + 1 >= cap) { out[0] = '\0'; return; }
        out[n] = '\\';
        out[n + 1] = '\0';
    }
}

int is3_pkg_holders(const char *const *dirs, int n, const FILETIME *since, DWORD *pids, int max)
{
    char nd[8][MAX_PATH], img[MAX_PATH], longimg[MAX_PATH];
    char self[MAX_PATH], selfl[MAX_PATH], agent[MAX_PATH];
    int nn = 0, i, found = 0;
    DWORD sl;
    HANDLE snap;
    PROCESSENTRY32 pe;
    DWORD me = GetCurrentProcessId();

    for (i = 0; i < n && nn < 8; i++) {
        norm(dirs[i], nd[nn], MAX_PATH, 1);
        if (nd[nn][0] && strlen(nd[nn]) > 3) nn++;          /* never a drive root */
    }
    sl = is3_self_path(self, sizeof self) ? (DWORD)strlen(self) : 0;
    selfl[0] = agent[0] = '\0';
    if (sl && sl < sizeof self) {
        char *b;
        norm(self, selfl, sizeof selfl, 0);
        lstrcpyA(agent, selfl);
        b = strrchr(agent, '\\');
        if (b && (size_t)(b + 1 - agent) + sizeof IS3_ISDEL_EXE <= sizeof agent)
            lstrcpyA(b + 1, IS3_ISDEL_EXE);
        else
            agent[0] = '\0';
    }
    if (!nn && !selfl[0]) return 0;
    snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    memset(&pe, 0, sizeof pe);
    pe.dwSize = sizeof pe;
    if (Process32First(snap, &pe)) {
        do {
            HANDLE h;
            FILETIME c, x, k, u;
            if (pe.th32ProcessID == me || pe.th32ProcessID == 0) continue;
            h = OpenProcess(IS3_QUERY_LIMITED, FALSE, pe.th32ProcessID);
            if (!h) h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE,
                                    pe.th32ProcessID);
            if (!h) continue;
            if (GetProcessTimes(h, &c, &x, &k, &u) && (!since || CompareFileTime(&c, since) >= 0) &&
                is3_image_path(h, img, sizeof img)) {        /* ansipath.c */
                norm(img, longimg, sizeof longimg, 0);
                if (agent[0] && !lstrcmpiA(longimg, agent)) {
                    /* the deleter: never waited for */
                } else if (selfl[0] && !lstrcmpiA(longimg, selfl)) {
                    if (found < max && pids) pids[found] = pe.th32ProcessID;
                    found++;
                } else {
                    for (i = 0; i < nn; i++) {
                        size_t l = strlen(nd[i]);
                        if (strlen(longimg) > l && !_strnicmp(longimg, nd[i], l)) {
                            if (found < max && pids) pids[found] = pe.th32ProcessID;
                            found++;
                            break;
                        }
                    }
                }
            }
            CloseHandle(h);
        } while (Process32Next(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

void is3_pkg_hold(const char *const *dirs, int n, const FILETIME *since, int (*pump)(void))
{
    for (;;) {
        DWORD pids[MAXIMUM_WAIT_OBJECTS - 1];
        HANDLE hs[MAXIMUM_WAIT_OBJECTS - 1];
        int k = is3_pkg_holders(dirs, n, since, pids, MAXIMUM_WAIT_OBJECTS - 1), i, nh = 0;
        DWORD r;
        if (k <= 0) return;
        if (k > MAXIMUM_WAIT_OBJECTS - 1) k = MAXIMUM_WAIT_OBJECTS - 1;
        for (i = 0; i < k; i++) {
            HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pids[i]);
            if (h) hs[nh++] = h;
        }
        if (!nh) return;                      /* none we may wait on */
        /* any one ending, input, or a second: look again */
        r = MsgWaitForMultipleObjects((DWORD)nh, hs, FALSE, 1000, QS_ALLINPUT);
        if (r == WAIT_OBJECT_0 + (DWORD)nh && pump) (void)pump();
        for (i = 0; i < nh; i++) CloseHandle(hs[i]);
        if (r == WAIT_FAILED) Sleep(200);
    }
}
