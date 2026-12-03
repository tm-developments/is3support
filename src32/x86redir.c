/* x86redir.c -- is3x86.dll, injected into the engine by the default
 * (32-bit-program) build of setup32.exe.  PORT ADDITION, not in the
 * original.
 *
 * Why: IS3 scripts carry the default destination as a literal
 * "Program Files" (compiled into SETUP.INS, or from SETUP.INI such as
 * Rugrats' Default_DestinationDirectory=Program Files\...).  Neither the
 * engine nor the launcher asks Windows for the folder, and WOW64 does
 * not redirect that literal, so on 64-bit Windows every IS3 package
 * defaults to the 64-bit C:\Program Files.
 *
 * What: rewrite "<ProgramW6432>" (C:\Program Files) to
 * "<ProgramFiles(x86)>" in TEXT THE ENGINE PUTS INTO ITS WINDOWS --
 * SetWindowTextA, SetDlgItemTextA, SendMessageA / SendDlgItemMessageA
 * with WM_SETTEXT.  The destination dialog then shows the (x86) folder
 * as its default and, where the dialog's edit field is read back (Full
 * Tilt), the engine takes it as TARGETDIR, so files, the uninstall log
 * (whose paths are encoded, so they cannot be fixed afterwards),
 * registry entries and shortcuts all agree, and the unhooked UNINST.EXE
 * works later.  Where the script takes its default from SETUP.INI and
 * the dialog only displays it (Rugrats), the value is rewritten as the
 * script reads it -- see "script INI reads" below.  Where the default is
 * a compiled-in literal and the dialog only displays it (Reading
 * Blaster, 2026-11-13), the path is rewritten as a script builtin copies
 * it with lstrcpyA -- see "script path copies" below.  A script that
 * never shows a destination dialog and uses a literal directly keeps
 * C:\Program Files.
 *
 * Also GetOpenFileNameA / GetSaveFileNameA: IS3's "Choose Directory"
 * (_isres.dll DIALOG 10500) is the old-style open-file template used as
 * a folder picker.  The engine (v104 0x41CBB5-0x41CCCE) passes the
 * default path, trimmed to its nearest existing folder (0x41D06F), as
 * OPENFILENAME.lpstrInitialDir, and comdlg32 fills the Directories list
 * from it -- so without this the Path box read (x86) while the list sat
 * in the 64-bit folder (field report 2026-11-12).  lpstrInitialDir is
 * rewritten for the call, then trimmed to its nearest existing folder
 * the way the engine trims it; the caller's buffer is never touched.
 *
 * Match: case-insensitive, the whole ProgramW6432 value, followed by
 * end of string or one of  \ / " ; CR LF.  "C:\Program Files (x86)" and
 * "C:\Program Files Extra" are left alone.  Does nothing unless both
 * ProgramW6432 and ProgramFiles(x86) are set and differ (i.e. WOW64).
 *
 * How: IAT patching of the engine image at load, and of every non-system
 * module the engine loads later (LoadLibraryA/ExA hooks); GetProcAddress
 * hands out the hooks for the same names.
 *
 * Two more PORT ADDITIONS ride in the same DLL (owner request,
 * 2026-11-12, HANDOFF Path A item 8); they apply on every Windows, not
 * only WOW64:
 *
 * VERSION LIE, SCRIPT QUERIES ONLY.  Scripts such as Full Tilt!
 * Pinball's refuse the OS unless GetSystemInfo reports major version 4
 * ("Setup detected that your operating system is not capable...").
 * GetVersion / GetVersionExA answer NT 4.0 (4.0.1381, platform still
 * NT) when -- and only when -- the call comes from a script builtin:
 * a return address within the first few caller frames is one of the
 * interpreter's builtin-dispatch sites ("call [ebp-0Ch]" after
 * "push [ebp+0Ch] / mov eax,[ebp+8] / push [eax+8]"), found by byte
 * pattern in the engine image at load; the same pattern sits in v3.00.061
 * (Full Tilt, 0x46B120), the repo sample and v3.00.104 (Rugrats).  The
 * engine's own GetVersion calls (CRT init, shell and font choice) see
 * the real OS, and so does every DLL it loads.  NT 4.0 rather than
 * Windows 95: the owner's rule is that the check passes the way it
 * would on any NT-based Windows; the platform stays NT, so a script that
 * branches on IS_WINNT still takes its NT path.  Field trace
 * 2026-11-12 (Full Tilt): the refusal comes from the WINMAJOR case of the
 * GetSystemInfo dispatcher (0x47C43C via 0x47B2BE); with the lie the
 * script goes on to its DirectX step.
 *
 * NEW-SHELL CHECK (v3.00.061 only).  At start-up (0x40401F) that engine
 * takes the Explorer-shell path -- shortcuts through _WUTL95.DLL,
 * IShellLinkA -- only when GetVersion's major version is EXACTLY 4;
 * otherwise it uses Program Manager DDE, and Windows 11's Explorer
 * honors DDE CreateGroup but ignores AddItem: an empty Start Menu group
 * (Full Tilt field report 2026-11-12).  That one call site, found by its
 * instruction bytes (absent from the v3.00.104 and sample engines), also
 * gets NT 4.0.  Verified: the four Full Tilt shortcuts are saved.
 *
 * DSETUP.DLL STUB.  1995-era DirectX setup DLLs (Full Tilt's DirectX 1)
 * thunk to a 16-bit DSETUP16.DLL; they import SMapLS_* / ThunkConnect32,
 * which Windows 11's kernel32 no longer exports (the load fails, the
 * script says "Couldn't find dsetup.dll"), and where they do load they
 * refuse NT themselves.  Every Windows this port runs on ships DirectX.
 * So a LoadLibrary of any "dsetup.dll" gets this DLL instead, and
 * GetProcAddress on it hands out DirectXSetup / DirectXSetupA (return
 * DSETUPERR_SUCCESS, install nothing) and DirectXSetupGetVersion
 * (reports 4.09.00.0904, DirectX 9.0c).  Any other export is NULL, as
 * from a DLL that lacks it.  The real DSETUP.DLL is never loaded.
 *
 * UNINSTALLER SUBSTITUTION (owner request 2026-11-12, HANDOFF Path A
 * item 9; trace in FINDINGS "how the engines install uninst.exe").  At
 * start-up both engines copy <source dir>\uninst.exe to
 * %WINDIR%\uninst.exe unless the source's version is older (v061
 * 0x403A03, v104 0x403F1E).  When the launcher found IsUninst.exe
 * (unInstallShield 5.51) beside itself it names it in IS3_X86_UNINST,
 * and the engine's READS of a uninst.exe outside %WINDIR% that really
 * exists are pointed at that file instead:
 *   FindFirstFileA             exists test (v061 0x406B4B, v104 0x417AFC)
 *                              and v061's post-copy time read (0x407153);
 *                              cFileName is reported as the name asked for
 *   GetFileVersionInfoSizeA /  the version compare (v061 0x40677B,
 *   GetFileVersionInfoA        v104 0x41772C)
 *   OpenFile, read modes       the v061 copy (0x406EA8 via 0x43599B)
 *   CreateFileA, read-only     the v104 copy (0x417E6B via 0x44AE4C)
 *     OPEN_EXISTING            and its time read (0x416F86)
 * IS5 is newer than every IS3 uninst.exe, so the version check copies it
 * as %WINDIR%\uninst.exe and the UninstallString is unchanged.  Writes,
 * the %WINDIR% copy (whose real version must be compared), calls from
 * any module other than the engine image, and packages without their
 * own uninst.exe are left alone; without IsUninst.exe nothing changes.
 * v061's abort rollback (0x42C4F8) reads %WINDIR%\uninst.exe and so is
 * not redirected either.
 */
#include <windows.h>
#include <string.h>
#include <aclapi.h>
#include "grpfix.h"
#include "w95dirs.h"
#include "fxpace.h"
#include "w95box.h"
#include "w95ui.h"
#include "tbar.h"
#include "appsinfo.h"
#include "osver.h"
#include "kexport.h"
#include "rollback.h"
#include "ddecli.h"
#include "ulookcopy.h"

/* The module patch_module is working on imports only DDEML calls that
 * ddecli implements (ddecli_module_ok): its DDE calls go to ddecli. */
static int g_dde_module;

/* Windows Vista or later.  The silent-window stall (ddecli.c, send_any)
 * is seen there only (owner, 2026-11-15: "it only happens on Vista and
 * newer; XP and earlier has no stalling issue no matter what"), so on
 * XP the engine keeps Windows' own DDEML and plain SendMessage, as the
 * original ran. */
static int g_nt6;

/* IS3_THEME_ONLY: this file built as the UNINST.EXE look (verproxy.c,
 * version.dll in the IS3.UninstLook assembly, owner 2026-11-15).  The
 * host image gets the engine's window treatment (theme_wrap, the
 * highlight and scroll-bar patches) and nothing of the engine's own:
 * no version answers, path rewrites, uninstaller swap, folder notes,
 * DLL stand-ins or transition pacing. */
#ifdef IS3_THEME_ONLY
#define g_theme_only 1
int verproxy_load(void);
static int g_look_only;     /* the host exports IS3LookOnly (init) */
#else
#define g_theme_only 0
#define g_look_only 0
#endif

static char  g_pf64[MAX_PATH], g_pf32[MAX_PATH], g_sysroot[MAX_PATH];
static size_t g_pf64len;
static int   g_active;                 /* Program Files rewrite (WOW64) */
static BYTE *g_eng_lo, *g_eng_hi;      /* engine image range */
#define MAX_DISPATCH 8
static const BYTE *g_dispatch[MAX_DISPATCH];  /* builtin-call return addrs */
static int   g_ndispatch;
static const BYTE *g_shellcheck;       /* v061 "major == 4" test, or NULL */
static char  g_uninst[MAX_PATH];       /* IsUninst.exe, or "" (no swap) */
static char  g_uninst_short[MAX_PATH]; /* its 8.3 form, for OpenFile */
static int   g_uninst_takeover;        /* g_uninst is ISX's 2.20.924 unInstaller */
static HMODULE g_self, g_user32, g_kernel32, g_comdlg32, g_version, g_advapi32;

/* Every function-pointer conversion goes through this: GCC treats
 * void (*)(void) as compatible with any function type, so FARPROC <->
 * typed pointers convert without -Wcast-function-type and without void *. */
typedef void (*anyfn)(void);
typedef BOOL    (WINAPI *SetWindowTextA_t)(HWND, LPCSTR);
typedef BOOL    (WINAPI *SetDlgItemTextA_t)(HWND, int, LPCSTR);
typedef LRESULT (WINAPI *SendMessageA_t)(HWND, UINT, WPARAM, LPARAM);
typedef LRESULT (WINAPI *SendDlgItemMessageA_t)(HWND, int, UINT, WPARAM, LPARAM);
typedef HMODULE (WINAPI *LoadLibraryA_t)(LPCSTR);
typedef HMODULE (WINAPI *LoadLibraryExA_t)(LPCSTR, HANDLE, DWORD);
typedef FARPROC (WINAPI *GetProcAddress_t)(HMODULE, LPCSTR);
typedef BOOL    (WINAPI *GetFileNameA_t)(LPOPENFILENAMEA);
typedef DWORD   (WINAPI *GetVersion_t)(void);
typedef BOOL    (WINAPI *GetVersionExA_t)(LPOSVERSIONINFOA);
typedef HANDLE  (WINAPI *FindFirstFileA_t)(LPCSTR, LPWIN32_FIND_DATAA);
typedef HANDLE  (WINAPI *CreateFileA_t)(LPCSTR, DWORD, DWORD,
                                        LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
typedef HFILE   (WINAPI *OpenFile_t)(LPCSTR, LPOFSTRUCT, UINT);
typedef DWORD   (WINAPI *GetFileVersionInfoSizeA_t)(LPCSTR, LPDWORD);
typedef BOOL    (WINAPI *GetFileVersionInfoA_t)(LPCSTR, DWORD, DWORD, LPVOID);

static FindFirstFileA_t          real_FindFirstFileA;
static CreateFileA_t             real_CreateFileA;
static OpenFile_t                real_OpenFile;
static GetFileVersionInfoSizeA_t real_GetFileVersionInfoSizeA;
static GetFileVersionInfoA_t     real_GetFileVersionInfoA;

static GetVersion_t          real_GetVersion;
static GetVersionExA_t       real_GetVersionExA;
static GetFileNameA_t        real_GetOpenFileNameA;
static GetFileNameA_t        real_GetSaveFileNameA;
static SetWindowTextA_t      real_SetWindowTextA;
static SetDlgItemTextA_t     real_SetDlgItemTextA;
static SendMessageA_t        real_SendMessageA;
static SendDlgItemMessageA_t real_SendDlgItemMessageA;
static LoadLibraryA_t        real_LoadLibraryA;
static LoadLibraryExA_t      real_LoadLibraryExA;
static GetProcAddress_t      real_GetProcAddress;

/* ---- the rewrite ---------------------------------------------------- */

static int boundary(char ch)
{
    return ch == '\0' || ch == '\\' || ch == '/' || ch == '"' ||
           ch == ';' || ch == '\r' || ch == '\n';
}

/* Returns s itself when nothing matches, else buf (heap) with every
 * occurrence replaced.  Caller frees buf when the result != s. */
static const char *rewrite(const char *s)
{
    size_t n, i, hits = 0, out, pf32len;
    char *buf;

    if (!g_active || !s || IS_INTRESOURCE(s)) return s;
    n = strlen(s);
    for (i = 0; i + g_pf64len <= n; i++)
        if (CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, s + i,
                           (int)g_pf64len, g_pf64, (int)g_pf64len) == CSTR_EQUAL &&
            boundary(s[i + g_pf64len]))
            { hits++; i += g_pf64len - 1; }
    if (!hits) return s;

    pf32len = strlen(g_pf32);
    buf = (char *)HeapAlloc(GetProcessHeap(), 0,
                            n + hits * (pf32len + 1) + 1);
    if (!buf) return s;
    for (i = 0, out = 0; i < n; ) {
        if (i + g_pf64len <= n &&
            CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, s + i,
                           (int)g_pf64len, g_pf64, (int)g_pf64len) == CSTR_EQUAL &&
            boundary(s[i + g_pf64len])) {
            memcpy(buf + out, g_pf32, pf32len);
            out += pf32len;
            i += g_pf64len;
        } else {
            buf[out++] = s[i++];
        }
    }
    buf[out] = '\0';
    return buf;
}

static void done(const char *orig, const char *r)
{
    if (r != orig) HeapFree(GetProcessHeap(), 0, (void *)r);
}

/* ---- hooks ---------------------------------------------------------- */

static BOOL WINAPI hook_SetWindowTextA(HWND h, LPCSTR t)
{
    const char *r = rewrite(t);
    BOOL ok = real_SetWindowTextA(h, r);
    done(t, r);
    return ok;
}

static BOOL WINAPI hook_SetDlgItemTextA(HWND h, int id, LPCSTR t)
{
    const char *r = rewrite(t);
    BOOL ok = real_SetDlgItemTextA(h, id, r);
    done(t, r);
    return ok;
}

/* PORT DEVIATION (owner field report 2026-11-14): the engine announces
 * its progress and its logo close to the launcher with
 * SendMessageA(HWND_BROADCAST, LOGO_MSG_LOGOSTATUS_30 / _LOGOCLOSE_30,
 * ...) (FINDINGS "Engine side"; v116 0x40439A from the decompression
 * callback).  A broadcast SendMessage waits for every top-level window
 * in the session; while ShadowPlay recorded, a window of nvcontainer.exe
 * did not answer, and setup stalled at its first progress step (wait
 * chain: _INS0432._MP waiting for nvcontainer.exe).  Windows 95 had no
 * such window.  So a broadcast from a patched module:
 *  - registered messages (0xC000 and up: the LOGO / ISDEL / LZW ones,
 *    plain numbers, no pointers) go out with SendNotifyMessageA: sent at
 *    once to windows of this thread, queued for the others, no wait;
 *  - system messages, which may carry pointers (WM_SETTINGCHANGE), go
 *    out with SendMessageTimeoutA, SMTO_ABORTIFHUNG, as Windows advises
 *    for broadcasts, 500 ms per window that does not answer.
 * The engine ignores what a broadcast returns. */
/* Owner field round 2 (2026-11-15, SimCity 2000 demo): the engine's
 * window came up before the launcher's DIALOG 7500 had closed.  The
 * engine sends LOGO_MSG_LOGOCLOSE_30 as its script starts (v116 0x420DFA,
 * v077 0x46AE4E, once: flag 0x49770C), and the original launcher's handler
 * spins until its minimum display time (STRING 7111, 2 s) is up and
 * destroys the dialog before it returns -- the broadcast SendMessage kept
 * the engine waiting all that time, so nothing of the engine's showed
 * with the dialog.  The notify-broadcast above lost that.  So LOGOCLOSE
 * goes synchronously (SMTO_ABORTIFHUNG, LOGO_WAIT_MS at most) to the top-
 * level windows of the launcher (IS3_X86_LAUNCHER, set by setup32.exe),
 * and as a notification to every other unowned top-level window, which no
 * one waits on (the ShadowPlay fix stays). */
#define LOGO_WAIT_MS 35000              /* 7111 is capped at 30 s */
static DWORD g_launcher_pid;
static UINT  g_logo_close;

typedef struct { UINT m; WPARAM w; LPARAM l; HWND mine[16]; int n; } logo_ctx;

static BOOL CALLBACK logo_enum(HWND h, LPARAM p)
{
    logo_ctx *c = (logo_ctx *)p;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == g_launcher_pid) {
        if (c->n < (int)(sizeof c->mine / sizeof c->mine[0])) c->mine[c->n++] = h;
    } else if (!GetWindow(h, GW_OWNER)) {
        SendNotifyMessageA(h, c->m, c->w, c->l);
    }
    return TRUE;
}

static LRESULT logo_broadcast(UINT m, WPARAM w, LPARAM l)
{
    logo_ctx c;
    int i;
    c.m = m; c.w = w; c.l = l; c.n = 0;
    EnumWindows(logo_enum, (LPARAM)&c);
    for (i = 0; i < c.n; i++) {
        DWORD_PTR r = 0;
        if (IsWindow(c.mine[i]))
            SendMessageTimeoutA(c.mine[i], m, w, l, SMTO_NORMAL | SMTO_ABORTIFHUNG,
                                LOGO_WAIT_MS, &r);
    }
    return 1;
}

static LRESULT broadcast(UINT m, WPARAM w, LPARAM l)
{
    DWORD_PTR r = 0;
    if (m >= 0xC000 && g_launcher_pid) {
        if (!g_logo_close) g_logo_close = RegisterWindowMessageA("LOGO_MSG_LOGOCLOSE_30");
        if (m == g_logo_close) return logo_broadcast(m, w, l);
    }
    if (m >= 0xC000) return SendNotifyMessageA(HWND_BROADCAST, m, w, l) ? 1 : 0;
    SendMessageTimeoutA(HWND_BROADCAST, m, w, l, SMTO_NORMAL | SMTO_ABORTIFHUNG, 500, &r);
    return (LRESULT)r;
}

/* PORT DEVIATION (owner 2026-11-15: "make sure the engine stalling fix
 * can apply to any other apps that may cause it"): a send from a patched
 * module to one window of another process (a window the engine or a
 * script DLL found with FindWindow) waits at most XSEND_MS, and not at
 * all for a window Windows calls hung (SMTO_ABORTIFHUNG); a send that
 * gives up returns 0, as for a window that is gone.  Windows of this
 * process are sent to as before.  SendMessageTimeout marshals the same
 * messages SendMessage does. */
#define XSEND_MS 5000

static LRESULT send_any(HWND h, UINT m, WPARAM w, LPARAM l)
{
    DWORD pid = 0;
    if (g_nt6 && h && GetWindowThreadProcessId(h, &pid) && pid && pid != GetCurrentProcessId()) {
        DWORD_PTR r = 0;
        if (!SendMessageTimeoutA(h, m, w, l, SMTO_NORMAL | SMTO_ABORTIFHUNG, XSEND_MS, &r))
            return 0;
        return (LRESULT)r;
    }
    return real_SendMessageA(h, m, w, l);
}

/* The engines pass (HWND)-1, the 16-bit HWND_BROADCAST (0xFFFF) sign-
 * extended (v116 0x401724, 0x4019B1, 0x402FB1, 0x4043A5: push -1).
 * user32 keys a handle on its low word, so 0xFFFFFFFF broadcasts too;
 * comparing with HWND_BROADCAST alone missed every engine broadcast
 * (stallwatch field capture 2026-11-15: blocked in real SendMessageA,
 * hwnd FFFFFFFF, msg 0xC468, on nvcontainer.exe). */
static int is_broadcast(HWND h)
{
    ULONG_PTR v = (ULONG_PTR)h;
    return LOWORD(v) == 0xFFFF && (HIWORD(v) == 0 || HIWORD(v) == 0xFFFF);
}

static LRESULT WINAPI hook_SendMessageA(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (is_broadcast(h)) return broadcast(m, w, l);
    if (m == WM_SETTEXT && l) {
        const char *t = (const char *)l, *r = rewrite(t);
        LRESULT res = send_any(h, m, w, (LPARAM)r);
        done(t, r);
        return res;
    }
    return send_any(h, m, w, l);
}

static LRESULT WINAPI hook_SendDlgItemMessageA(HWND h, int id, UINT m,
                                               WPARAM w, LPARAM l)
{
    if (m == WM_SETTEXT && l) {
        const char *t = (const char *)l, *r = rewrite(t);
        LRESULT res = real_SendDlgItemMessageA(h, id, m, w, (LPARAM)r);
        done(t, r);
        return res;
    }
    return real_SendDlgItemMessageA(h, id, m, w, l);
}

/* Rewrite ofn->lpstrInitialDir for one call.  A rewritten folder that
 * does not exist is trimmed to its nearest existing parent (the engine
 * trimmed the 64-bit form at 0x41D06F, which may have existed where the
 * (x86) one does not). */
static BOOL file_dialog(GetFileNameA_t real, LPOPENFILENAMEA ofn)
{
    LPCSTR orig;
    const char *r;
    char dir[MAX_PATH];
    BOOL ok;

    if (!ofn || !real) return FALSE;
    orig = ofn->lpstrInitialDir;
    r = rewrite(orig);
    if (r == orig) return real(ofn);

    lstrcpynA(dir, r, sizeof dir);
    done(orig, r);
    for (;;) {
        DWORD a = GetFileAttributesA(dir);
        char *cut;
        if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY))
            break;
        cut = strrchr(dir, '\\');
        if (!cut || cut <= dir + 2) {      /* keep "C:\" */
            if (cut) cut[1] = '\0';
            break;
        }
        *cut = '\0';
    }
    ofn->lpstrInitialDir = dir;
    ok = real(ofn);
    ofn->lpstrInitialDir = orig;
    return ok;
}

/* The engine's pickers (Browse, Choose Directory) gray the thumbnail
 * buttons while they are up (owner, Sandbox 2026-11-17), whatever window
 * owns them.  Counted here and in ofn_call alike: a count, so a call that
 * passes both layers is balanced. */
static BOOL WINAPI hook_GetOpenFileNameA(LPOPENFILENAMEA ofn)
{
    BOOL r;
    tbar_modal(1);
    r = file_dialog(real_GetOpenFileNameA, ofn);
    tbar_modal(0);
    return r;
}

static BOOL WINAPI hook_GetSaveFileNameA(LPOPENFILENAMEA ofn)
{
    BOOL r;
    tbar_modal(1);
    r = file_dialog(real_GetSaveFileNameA, ofn);
    tbar_modal(0);
    return r;
}

/* ---- version lie for script queries ------------------------------- */

#define LIE_GETVERSION 0x05650004UL     /* NT 4.0, build 1381 (0x565) */

static int in_engine(const void *p)
{
    return (const BYTE *)p >= g_eng_lo && (const BYTE *)p < g_eng_hi;
}

/* fp is the hook's own frame: fp[0] = the engine caller's EBP, fp[1] =
 * the return address into the engine.  Walk a few EBP frames (the
 * engines are built with frame pointers throughout) and look for a
 * builtin-dispatch return address.  Every read is bounds-checked against
 * this thread's stack, so a frame without EBP just ends the walk. */
static int from_script(void *const *fp)
{
    NT_TIB *tib = (NT_TIB *)NtCurrentTeb();
    ULONG_PTR lo = (ULONG_PTR)tib->StackLimit, hi = (ULONG_PTR)tib->StackBase;
    int depth, k;

    for (depth = 0; depth < 6; depth++) {
        void *const *next;
        const BYTE *ret;
        if ((ULONG_PTR)fp < lo || (ULONG_PTR)fp + 2 * sizeof(void *) > hi ||
            ((ULONG_PTR)fp & 3))
            return 0;
        ret = (const BYTE *)fp[1];
        if (!in_engine(ret)) return 0;
        for (k = 0; k < g_ndispatch; k++)
            if (ret == g_dispatch[k]) return 1;
        next = (void *const *)fp[0];
        if ((ULONG_PTR)next <= (ULONG_PTR)fp) return 0;
        fp = next;
    }
    return 0;
}

static DWORD WINAPI hook_GetVersion(void)
{
    void *const *fp = (void *const *)__builtin_frame_address(0);
    int lie = (g_shellcheck && fp[1] == (const void *)g_shellcheck) ? 2
            : from_script(fp);
    return lie ? LIE_GETVERSION : real_GetVersion();
}

static BOOL WINAPI hook_GetVersionExA(LPOSVERSIONINFOA vi)
{
    void *const *fp = (void *const *)__builtin_frame_address(0);
    int lie = from_script(fp);
    BOOL ok = real_GetVersionExA(vi);
    if (ok && lie && vi) {
        vi->dwMajorVersion = 4;
        vi->dwMinorVersion = 0;
        vi->dwBuildNumber  = 1381;
        vi->dwPlatformId   = VER_PLATFORM_WIN32_NT;
        vi->szCSDVersion[0] = '\0';
    }
    return ok;
}

/* ---- the disk-meters panel's size (owner 2026-11-14) -----------------
 * PORT DEVIATION, cosmetic.  The engine sizes its three-bar panel
 * (FWinWindowNm + three VBarClassName bars) from the screen: one unit is
 * SM_CXSCREEN / 24 (/ 22 at 701..900 px, / 18 below) wide and
 * SM_CYSCREEN / 7 (/ 6 at 900 px or less) tall; the panel is 3 units wide
 * and a bitmap plus 7/6 of a unit tall (v104 0x414F7E, used at 0x41428C).
 * Made for 640x480 .. 1024x768; on the owner's 3440x1440 it came out
 * 430 px wide and ~240 px of bar.  The owner asked for it as slim as on
 * an 800x600 period screen (SimCity 3000 screenshot: ~109 px).  So inside
 * that routine only -- found by its "mov ecx,24 / cdq / idiv ecx / mov
 * [x],eax" (one hit in every engine 2.20.908 .. 3.00.118) -- the screen
 * is reported at most 800x600.  Every other GetSystemMetrics call,
 * the full-screen background's included, gets the real values. */
#define VBAR_REF_CX 800
#define VBAR_REF_CY 600
static BYTE *g_vbar_units;               /* the signature inside that routine */

/* ---- the status dialog's size (owner 2026-11-17) ---------------------
 * PORT DEVIATION, cosmetic, the meters' rule above applied once more.
 * When a script turns the status window on, the engine picks its dialog
 * by screen width (v116 0x45D130; FINDINGS "status dialog by screen
 * width"): "push 0 / call [GetSystemMetrics] / cmp eax,900 / jle" ->
 * 10301..10303 (MS Sans Serif 8, 210 DLU) at 900 px or less, else
 * 10311..10313 (MS Sans Serif 10, 218 DLU).  Every screen today is wider
 * than 900 px, so Acrobat 3.0's "Writing user information..." box came
 * out in the large form (owner: "as at 800x600").  That one call --
 * found by the shape above with "add eax,10301" within 0x40 bytes, once
 * in every IS3 engine 2.20.908 .. 3.00.118 -- is answered at most 800;
 * every other call gets the real width. */
static BYTE *g_stat_ret;                 /* return address of that call */

typedef int (WINAPI *GetSystemMetrics_t)(int);
static GetSystemMetrics_t real_GetSystemMetrics;

static int WINAPI hook_GetSystemMetrics(int n)
{
    const BYTE *ret = (const BYTE *)__builtin_return_address(0);
    int v = real_GetSystemMetrics(n);
    if ((n == SM_CXSCREEN || n == SM_CYSCREEN) && g_vbar_units &&
        ret >= g_vbar_units - 0x40 && ret < g_vbar_units + 0xA0) {
        int cap = n == SM_CXSCREEN ? VBAR_REF_CX : VBAR_REF_CY;
        if (v > cap) v = cap;
    }
    if (n == SM_CXSCREEN && g_stat_ret && ret == g_stat_ret && v > VBAR_REF_CX)
        v = VBAR_REF_CX;
    return v;
}

/* "push 0 / call [mem] / cmp eax,0x384 / jle near", then "add eax,0x283D"
 * within 0x40 bytes: the status dialog's width test.  Returns the call's
 * return address (the cmp), or NULL. */
static BYTE *find_stat_width(BYTE *p, BYTE *end)
{
    static const BYTE cmp[] = { 0x3D, 0x84, 0x03, 0x00, 0x00, 0x0F, 0x8E };
    static const BYTE add[] = { 0x05, 0x3D, 0x28, 0x00, 0x00 };
    for (p += 8; p + sizeof cmp <= end; p++) {
        BYTE *q;
        if (memcmp(p, cmp, sizeof cmp) || p[-8] != 0x6A || p[-7] != 0x00 ||
            p[-6] != 0xFF || p[-5] != 0x15)
            continue;
        for (q = p + sizeof cmp; q + sizeof add <= end && q < p + 0x40; q++)
            if (!memcmp(q, add, sizeof add)) return p;
    }
    return NULL;
}

/* ---- the disk meters' free-space bar on today's drives (owner 2026-11-15)
 * PORT DEVIATION, a fix.  The panel's third bar and its "Low" sign come
 * from one routine (v104 0x414BB3; FINDINGS "free-space meter"):
 *   free  = W1(dir)   (GetDiskFreeSpaceA: sectors * bytes * free clusters)
 *   total = W2(dir)   (the same with the total clusters)
 *   pct   = free * 100.0 / total;  "Low" when pct < 5
 * W1 / W2 (v104 0x4692DD / 0x46946B) saturate the product at 0xFFFFFFFF,
 * so on any drive with more than 4 GB free (and 4 GB in all) the bar is
 * always full, and a big drive nearly full reads as roomy.  Inside those
 * two calls only, GetDiskFreeSpaceA answers with the volume's real 64-bit
 * free and total bytes (GetDiskFreeSpaceExA), both shifted right by the
 * same amount until the total fits 32 bits, as one-byte clusters: the
 * ratio, and so the bar and the sign, come out right.  Every other free-
 * space check (the script's GetDiskSpace, the "Not enough disk space"
 * tests) keeps the stock answer.  The routine is found by its code:
 *   call W1 / mov [ebp-a],eax / [push 0] / lea eax,[ebp-x] / push eax /
 *   call W2 / mov [ebp-b],eax / cmp [ebp-b],0  ... fmul [100.0f]
 * (one hit in every engine 2.20.908 .. 3.00.118 read); the caller is read
 * from W1's / W2's standard frame (push ebp / mov ebp,esp in all). */
static const BYTE *g_dm_ret[2];          /* return addresses into the routine */
static const BYTE *g_dm_fn[2];           /* W1, W2 */
typedef BOOL (WINAPI *GetDiskFreeSpaceA_t)(LPCSTR, LPDWORD, LPDWORD, LPDWORD, LPDWORD);
static GetDiskFreeSpaceA_t real_GetDiskFreeSpaceA;

static void find_meter(BYTE *base, BYTE *p, BYTE *end)
{
    for (; p + 0xC0 <= end; p++) {
        BYTE *x, *k;
        if (p[0] != 0xE8 || p[5] != 0x89 || p[6] != 0x85) continue;
        x = p + 11;
        if (x[0] == 0x6A && x[1] == 0x00) x += 2;
        if (x[0] != 0x8D || x[1] != 0x85 || x[6] != 0x50 || x[7] != 0xE8 ||
            x[12] != 0x89 || x[13] != 0x85 || x[18] != 0x83 || x[19] != 0xBD ||
            memcmp(x + 14, x + 20, 4) || x[24] != 0x00) continue;
        for (k = x + 25; k < x + 25 + 0x80; k++) {
            DWORD a;
            float f;
            if (k[0] != 0xD8 || k[1] != 0x0D) continue;
            memcpy(&a, k + 2, 4);
            if (a < (DWORD)(UINT_PTR)g_eng_lo || a + 4 > (DWORD)(UINT_PTR)g_eng_hi) continue;
            memcpy(&f, (const void *)(UINT_PTR)a, 4);
            if (f == 100.0f) break;
        }
        if (k == x + 25 + 0x80) continue;
        {
            LONG r1, r2;
            memcpy(&r1, p + 1, 4);
            memcpy(&r2, x + 8, 4);
            g_dm_ret[0] = p + 5;
            g_dm_ret[1] = x + 12;
            g_dm_fn[0]  = p + 5 + r1;
            g_dm_fn[1]  = x + 12 + r2;
            if (g_dm_fn[0] < base || g_dm_fn[0] >= g_eng_hi ||
                g_dm_fn[1] < base || g_dm_fn[1] >= g_eng_hi)
                g_dm_ret[0] = g_dm_ret[1] = NULL;
        }
        return;
    }
}

/* Which of the meter's two calls this GetDiskFreeSpaceA is under: 0 / 1,
 * or -1.  ret0 is this hook's return address (inside W1 / W2); W1 / W2's
 * frame pointer is EBP at the hook's entry, saved at [our frame]. */
__attribute__((noinline, optimize("no-omit-frame-pointer")))
static int meter_call(const BYTE *ret0, void *const *ourframe)
{
    NT_TIB *tib = (NT_TIB *)NtCurrentTeb();
    void *const *wf;
    int i;
    if (!g_dm_ret[0]) return -1;
    for (i = 0; i < 2; i++)
        if (ret0 >= g_dm_fn[i] && ret0 < g_dm_fn[i] + 0x200) break;
    if (i == 2) return -1;
    wf = (void *const *)ourframe[0];
    if ((const void *)wf < tib->StackLimit ||
        (const void *)(wf + 2) > tib->StackBase) return -1;
    if (wf[1] == (const void *)g_dm_ret[0]) return 0;
    if (wf[1] == (const void *)g_dm_ret[1]) return 1;
    return -1;
}

__attribute__((noinline, optimize("no-omit-frame-pointer")))
static BOOL WINAPI hook_GetDiskFreeSpaceA(LPCSTR root, LPDWORD spc, LPDWORD bps,
                                          LPDWORD nfree, LPDWORD ntotal)
{
    ULARGE_INTEGER avail, tot, all;
    if (meter_call((const BYTE *)__builtin_return_address(0),
                   (void *const *)__builtin_frame_address(0)) >= 0 &&
        spc && bps && nfree && ntotal &&
        GetDiskFreeSpaceExA(root, &avail, &tot, &all) && tot.QuadPart) {
        unsigned s = 0;
        while ((tot.QuadPart >> s) > 0xFFFFFFFFu) s++;
        *spc = 1;
        *bps = 1;
        *nfree  = (DWORD)(avail.QuadPart >> s);
        *ntotal = (DWORD)(tot.QuadPart >> s);
        return TRUE;
    }
    return real_GetDiskFreeSpaceA(root, spc, bps, nfree, ntotal);
}

/* ---- "Space Available" text on today's drives (owner 2026-11-16)
 * PORT DEVIATION, a fix.  The engine's built-in component dialog shows the
 * destination drive's free space through one updater (v104 0x44DC93; the
 * same code in every IS3 engine 2.20.908 .. 3.00.118):
 *   if (IsWindow(h)) { v = W1(path, 0);  fmt(v, buf, 1, 1);
 *                      if (text differs) SetWindowTextA(h, buf); }
 * W1 saturates at 0xFFFFFFFF bytes (FINDINGS "free-space meter"), so any
 * drive with 4 GB or more free reads "4194303 K" (or "4095 MB").  fmt
 * (v104 0x40E998) divides by its unit (1024 or 1 MB) and calls
 *   wsprintfA(buf, "%ld%s" or "%ld.%ld%s", whole, [tenths,] suffix).
 * Under that one call only, and only when the stock value is the
 * saturated one, the numbers are redone from the volume's real 64-bit
 * free bytes (GetDiskFreeSpaceExA, available to the caller, like W1's
 * free clusters), printed unsigned so drives past 2 TB of K do not go
 * negative.  The text keeps the engine's own format and suffix.  The
 * updater is found by its code (one hit in every engine):
 *   [push 0] / push [ebp+0Ch] / call W1 / mov [ebp-x],eax / push 1 / push 1
 *   / lea eax,[ebp-y] / push eax / push [ebp-x] / call fmt
 * with W1 the meter's first wrapper (find_meter).  The script's own
 * GetDiskSpace keeps its stock 2 GB cap (a script LONG cannot hold more;
 * Windows 95 OSR2 reported the same 2 GB). */
static const BYTE *g_sp_ret;             /* return address after "call fmt" */
static const BYTE *g_sp_fmt;             /* fmt itself */

static void find_space(BYTE *p, BYTE *end)
{
    if (!g_dm_fn[0]) return;
    /* p at "push [ebp+0Ch]"; the "push 0" before it is absent in
     * 3.00.077 / 3.00.078, whose W1 takes one argument. */
    for (; p + 40 <= end; p++) {
        LONG r1, r2;
        if (p[0] != 0xFF || p[1] != 0x75 || p[2] != 0x0C || p[3] != 0xE8) continue;
        memcpy(&r1, p + 4, 4);
        if (p + 8 + r1 != g_dm_fn[0]) continue;
        if (p[8] != 0x89 || p[9] != 0x85 ||
            p[14] != 0x6A || p[15] != 0x01 || p[16] != 0x6A || p[17] != 0x01 ||
            p[18] != 0x8D || p[19] != 0x85 || p[24] != 0x50 ||
            p[25] != 0xFF || p[26] != 0xB5 || memcmp(p + 10, p + 27, 4) ||
            p[31] != 0xE8) continue;
        memcpy(&r2, p + 32, 4);
        g_sp_ret = p + 36;
        g_sp_fmt = p + 36 + r2;
        if (g_sp_fmt < g_eng_lo || g_sp_fmt >= g_eng_hi) g_sp_ret = g_sp_fmt = NULL;
        return;
    }
}

/* The path the updater passed to W1, if this wsprintfA is fmt's under the
 * updater; else NULL.  ourframe[0] is fmt's EBP, whose [EBP+4] is the
 * return into the updater and [EBP] the updater's EBP; the path is the
 * updater's second argument, [its EBP+0Ch]. */
__attribute__((noinline, optimize("no-omit-frame-pointer")))
static const char *space_call(const BYTE *ret0, void *const *ourframe)
{
    NT_TIB *tib = (NT_TIB *)NtCurrentTeb();
    void *const *ff, *const *uf;
    if (!g_sp_ret || ret0 < g_sp_fmt || ret0 >= g_sp_fmt + 0x200) return NULL;
    ff = (void *const *)ourframe[0];
    if ((const void *)ff < tib->StackLimit ||
        (const void *)(ff + 2) > tib->StackBase || ff[1] != (const void *)g_sp_ret)
        return NULL;
    uf = (void *const *)ff[0];
    if ((const void *)uf < tib->StackLimit ||
        (const void *)(uf + 4) > tib->StackBase)
        return NULL;
    return (const char *)uf[3];
}

/* The root W1 reads for path: "\\server\share\" or "X:\". */
static int space_root(const char *path, char *root, size_t cap)
{
    size_t n = 0;
    if (!path || !path[0] || !path[1]) return 0;
    if (path[0] == '\\' && path[1] == '\\') {
        int seps = 0;
        const char *s = path + 2;
        while (*s && (size_t)(s - path) + 4 < cap) {
            if (*s == '\\' && ++seps == 2) break;
            s++;
        }
        n = (size_t)(s - path);
        if (seps < 1 || n + 2 > cap) return 0;
        memcpy(root, path, n);
    } else {
        if (cap < 4) return 0;
        root[0] = path[0];
        root[1] = path[1];
        n = 2;
    }
    root[n] = '\\';
    root[n + 1] = '\0';
    return 1;
}

/* Rewrites the saturated "Space Available" numbers; 0 = leave as is.
 * whole / tenths are fmt's numbers; dec says whether tenths are shown. */
static int space_text(const char *path, LPSTR buf, LPCSTR fmt, int dec,
                      DWORD whole, const char *suffix)
{
    char root[MAX_PATH], f[16];
    ULARGE_INTEGER avail, tot, all;
    ULONGLONG unit, q;
    size_t i, k;

    if (whole == 0xFFFFFFFFu / 1024u)              unit = 1024;
    else if (whole == 0xFFFFFFFFu / 1048576u)      unit = 1048576;
    else return 0;                                 /* not saturated: right */
    if (!space_root(path, root, sizeof root) ||
        !GetDiskFreeSpaceExA(root, &avail, &tot, &all))
        return 0;
    q = avail.QuadPart / unit;
    if (q <= 0xFFFFFFFFu / unit) return 0;         /* under 4 GB after all */
    if (q > 0xFFFFFFFFu) q = 0xFFFFFFFFu;
    /* the engine's format with %ld -> %lu */
    for (i = k = 0; fmt[i] && k + 2 < sizeof f; i++) {
        f[k++] = fmt[i];
        if (fmt[i] == 'l' && fmt[i + 1] == 'd' && i && fmt[i - 1] == '%') {
            f[k++] = 'u';
            i++;
        }
    }
    if (fmt[i]) return 0;
    f[k] = '\0';
    if (dec) {
        DWORD tenths = (DWORD)(((avail.QuadPart % unit) * 10) / unit);
        wsprintfA(buf, f, (DWORD)q, tenths, suffix);
    } else {
        wsprintfA(buf, f, (DWORD)q, suffix);
    }
    return 1;
}

__attribute__((noinline, optimize("no-omit-frame-pointer")))
static int WINAPIV hook_wsprintfA(LPSTR buf, LPCSTR fmt, ...)
{
    const char *path = space_call((const BYTE *)__builtin_return_address(0),
                                  (void *const *)__builtin_frame_address(0));
    va_list ap;
    int r;
    va_start(ap, fmt);
    if (path && buf && fmt) {
        /* "%ld%s" or "%ld.%ld%s" (count the conversions) */
        int n = 0;
        const char *s;
        for (s = fmt; *s; s++) if (*s == '%') n++;
        if (n == 2 || n == 3) {
            va_list a2;
            DWORD whole;
            const char *suffix;
            va_copy(a2, ap);
            whole = va_arg(a2, DWORD);
            if (n == 3) (void)va_arg(a2, DWORD);
            suffix = va_arg(a2, const char *);
            va_end(a2);
            if (suffix && space_text(path, buf, fmt, n == 3, whole, suffix)) {
                va_end(ap);
                return lstrlenA(buf);
            }
        }
    }
    r = wvsprintfA(buf, fmt, ap);
    va_end(ap);
    return r;
}

/* "push [ebp+0Ch] / mov eax,[ebp+8] / push [eax+8] / call [ebp-0Ch]" */
static void find_dispatch(HMODULE eng)
{
    static const BYTE pat[] = { 0xFF, 0x75, 0x0C, 0x8B, 0x45, 0x08,
                                0xFF, 0x70, 0x08, 0xFF, 0x55, 0xF4 };
    BYTE *base = (BYTE *)eng;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(void *)
        (base + ((IMAGE_DOS_HEADER *)(void *)base)->e_lfanew);
    IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    WORD i;

    g_eng_lo = base;
    g_eng_hi = base + nt->OptionalHeader.SizeOfImage;
    for (i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++) {
        BYTE *p, *end;
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        p = base + sec->VirtualAddress;
        end = p + sec->Misc.VirtualSize;
        for (; p + sizeof pat <= end && g_ndispatch < MAX_DISPATCH; p++)
            if (!memcmp(p, pat, sizeof pat))
                g_dispatch[g_ndispatch++] = p + sizeof pat;
        /* v3.00.061 start-up (0x40401F): "call [GetVersion] / mov [ebp-4],
         * eax / ... / cmp eax,4 / jne" -- the new shell (and _WUTL95.DLL
         * shortcuts) only for major version exactly 4; anything else gets
         * Program Manager DDE, whose AddItem Windows 11 ignores. */
        if (!g_vbar_units) {                   /* "mov ecx,24 / cdq / idiv ecx / mov [x],eax" */
            static const BYTE vu[] = { 0xB9, 0x18, 0x00, 0x00, 0x00, 0x99, 0xF7, 0xF9, 0xA3 };
            BYTE *q = base + sec->VirtualAddress;
            for (; q + sizeof vu <= end; q++)
                if (!memcmp(q, vu, sizeof vu)) { g_vbar_units = q; break; }
        }
        if (!g_stat_ret) g_stat_ret = find_stat_width(base + sec->VirtualAddress, end);
        if (!g_dm_ret[0]) find_meter(base, base + sec->VirtualAddress, end);
        if (g_dm_ret[0] && !g_sp_ret) find_space(base + sec->VirtualAddress, end);
        if (!g_shellcheck) {
            static const BYTE sc[] = { 0x89, 0x45, 0xFC, 0x8B, 0x45, 0xFC,
                0x66, 0x89, 0x45, 0xF8, 0x0F, 0xB6, 0x45, 0xF8, 0x83, 0xF8,
                0x04, 0x0F, 0x85 };
            BYTE *q = base + sec->VirtualAddress + 6;
            for (; q + sizeof sc <= end; q++)
                if (q[-6] == 0xFF && q[-5] == 0x15 && !memcmp(q, sc, sizeof sc)) {
                    g_shellcheck = q;
                    break;
                }
        }
    }
}

/* ---- script INI reads (Program Files at the source) ---------------- *
 * Field result 2026-11-12: Rugrats (v3.00.104) installed to the 64-bit
 * folder although its wizard showed (x86).  Its default comes from
 * SETUP.INI, Default_DestinationDirectory=Program Files\..., read by the
 * script's GetProfString builtin (v104 0x472B5C..0x472C31:
 * GetPrivateProfileStringA(section, key, "", buf, 0x3FF, file)) and then
 * joined to the target disk; the destination dialog only displays it,
 * so the dialog-text rewrite never reached TARGETDIR.  So a value read
 * by a SCRIPT builtin (from_script) for one section and key is rewritten
 * the same way as dialog text, plus the relative form: a value that
 * starts with ProgramW6432 minus its drive ("Program Files") followed by
 * \ or / becomes "Program Files (x86)\...".  A value with no folder after
 * it (Rugrats' [Components] Item1=Program Files, a component and section
 * name) is left alone, as are key and section lists (NULL key/section),
 * the engine's own INI reads, and a result that would not fit the
 * caller's buffer. */

static char  g_rel64[MAX_PATH], g_rel32[MAX_PATH];  /* without "X:\" */
static size_t g_rel64len;

typedef DWORD (WINAPI *GetPrivateProfileStringA_t)(LPCSTR, LPCSTR, LPCSTR,
                                                    LPSTR, DWORD, LPCSTR);
static GetPrivateProfileStringA_t real_GetPrivateProfileStringA;

static DWORD WINAPI hook_GetPrivateProfileStringA(LPCSTR sec, LPCSTR key,
    LPCSTR def, LPSTR out, DWORD size, LPCSTR file)
{
    void *const *fp = (void *const *)__builtin_frame_address(0);
    DWORD n = real_GetPrivateProfileStringA(sec, key, def, out, size, file);
    const char *r;
    char *buf = NULL;
    size_t len;

    if (!g_active || !sec || !key || !out || size == 0 || n == 0 ||
        n >= size - 1 || !from_script(fp))
        return n;
    r = rewrite(out);
    if (r == out && g_rel64len &&
        CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, out,
                       (int)g_rel64len, g_rel64, (int)g_rel64len) == CSTR_EQUAL &&
        (out[g_rel64len] == '\\' || out[g_rel64len] == '/')) {
        size_t rl = strlen(g_rel32);
        buf = (char *)HeapAlloc(GetProcessHeap(), 0, rl + strlen(out) + 1);
        if (buf) {
            memcpy(buf, g_rel32, rl);
            lstrcpyA(buf + rl, out + g_rel64len);
            r = buf;
        }
    }
    if (r == out) return n;
    len = strlen(r);
    if (len + 1 <= size) {             /* else too long: kept */
        lstrcpyA(out, r);
        n = (DWORD)len;
    }
    if (buf) HeapFree(GetProcessHeap(), 0, buf);
    else done(out, r);
    return n;
}

/* ---- script path copies (literal defaults) ------------------------ *
 * Field result 2026-11-13: Reading Blaster 9-12 (engine v3.00.104)
 * installed to the 64-bit folder although its wizard showed (x86).  Its
 * script builds the default from literals (TARGETDISK ^ "Program Files"
 * ^ "Davidson\RB9_12", SETUP.INS 0xF0D), which no API sees; Full Tilt,
 * the AT&T and Acrobat add-ons do the same (FINDINGS "Survey: where IS3
 * scripts take their default folder").  The AskDestPath builtin
 * (v104 0x44D526) hands the path on only with lstrcpyA: its runner
 * 0x4326E6 copies it into the dialog's 261-byte field (0x43274A), the
 * dialog shows a copy of that, and the runner copies it back as the
 * result (0x4327B3); the text SetWindowTextA sees is a temporary, so the
 * display rewrite alone never reached TARGETDIR.  So an engine lstrcpyA
 * called from a SCRIPT builtin (from_script) whose source starts with
 * ProgramW6432 followed by \ or the end is copied with the (x86) folder:
 * dialog, result, TARGETDIR and a -r recording then agree.  Engine-
 * internal copies, other modules, and results of MAX_PATH or more are
 * left alone.  lstrcpyA has no size: every destination on the traced
 * paths is a fixed 261- or 1,024-byte field (+6 bytes here). */

typedef LPSTR (WINAPI *lstrcpyA_t)(LPSTR, LPCSTR);
static lstrcpyA_t real_lstrcpyA;

/* src begins with g_pf64 followed by '\', '/' or the end.  Never reads
 * past a NUL inside the first g_pf64len characters. */
static int pf64_prefix(const char *src)
{
    size_t i;
    for (i = 0; i < g_pf64len; i++)
        if (!src[i]) return 0;
    if (CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, src,
                       (int)g_pf64len, g_pf64, (int)g_pf64len) != CSTR_EQUAL)
        return 0;
    return src[g_pf64len] == '\0' || src[g_pf64len] == '\\' ||
           src[g_pf64len] == '/';
}

static LPSTR WINAPI hook_lstrcpyA(LPSTR dst, LPCSTR src)
{
    void *const *fp = (void *const *)__builtin_frame_address(0);
    const char *r;

    if (!g_active || !dst || !src || IS_INTRESOURCE(src) ||
        !pf64_prefix(src) || !from_script(fp))
        return real_lstrcpyA(dst, src);
    r = rewrite(src);
    if (r != src && strlen(r) < MAX_PATH) {
        real_lstrcpyA(dst, r);
        done(src, r);
        return dst;
    }
    done(src, r);
    return real_lstrcpyA(dst, src);
}

/* ---- disk meters panel background ---------------------------------- *
 * PORT DEVIATION (owner request 2026-11-13), cosmetic.  The engine's
 * disk-meters panel (the three vertical bars: files, disk transfer, free
 * space with the "Low" sign) is two engine classes, both registered with
 * hbrBackground = COLOR_BTNFACE + 1: the panel "FWinWindowNm" (the engine
 * swaps its strings: that is the class, "FWinClassNm" the window title;
 * v104 0x415089, window procedure 0x414DF8, created at 0x4142D4), which
 * holds the separators and icons, and one "VBarClassName" child per bar
 * (v104 0x4720D5, window procedure 0x471D1B, created at 0x47199E from
 * 0x41438D..0x4143FB).  Same classes in every engine seen, 2.20.908 to
 * 3.00.116.  Field run 2026-11-13: with only VBarClassName gray, each
 * bar got a gray frame and the panel stayed near white.  Its icon bitmaps carry the
 * Windows 95 button gray #C0C0C0 as their background; on Windows 95 the
 * panel was that gray too, but today's button face is near white, so
 * each icon sits in a gray box.  The class is registered with a #C0C0C0
 * brush instead, the panel's look on Windows 95.  The bars and icons are
 * unchanged.  Matched by class name and that exact system-color brush;
 * the engine image's registrations only. */

typedef ATOM (WINAPI *RegisterClassA_t)(const WNDCLASSA *);
static RegisterClassA_t real_RegisterClassA;
static HBRUSH g_vbar_brush;

/* The Windows 95 gray (panel, status windows, wizard dialogs) steps aside
 * under High Contrast, which carries the user's own colors (owner,
 * 2026-11-13). */
static int classic_ok(void)
{
    HIGHCONTRASTA hc;
    memset(&hc, 0, sizeof hc);
    hc.cbSize = sizeof hc;
    return !(SystemParametersInfoA(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0) &&
             (hc.dwFlags & HCF_HIGHCONTRASTON));
}

/* The engine's own control painting asks GetSysColor(COLOR_BTNFACE): the
 * dialog bitmap control fills around the centered bitmap with it (3.00.117
 * 0x4528FD, CreateSolidBrush + FillRect), as do its other self-drawn
 * controls.  On Windows 95 that was #C0C0C0; today it is near white, so
 * the bitmaps sat in a white frame on the gray dialogs (owner field run,
 * Barbie, 2026-11-13).  The engine image's calls get the Windows 95 value;
 * every other color, and every caller outside the engine, is untouched.
 * Not under High Contrast. */
typedef DWORD (WINAPI *GetSysColor_t)(int);
static GetSysColor_t real_GetSysColor;

static DWORD WINAPI hook_GetSysColor(int i)
{
    if (i == COLOR_BTNFACE && classic_ok()) return RGB(0xC0, 0xC0, 0xC0);
    /* The 3D edge colors too (owner, 2026-11-15: the status window's
     * ISBarCls gauge draws its sunken edge with COLOR_BTNSHADOW, today
     * #A0A0A0): Windows 95's #808080, #DFDFDF, black and white. */
    if (i == COLOR_BTNSHADOW && classic_ok()) return RGB(0x80, 0x80, 0x80);
    if (i == COLOR_3DLIGHT && classic_ok()) return RGB(0xDF, 0xDF, 0xDF);
    if (i == COLOR_3DDKSHADOW && classic_ok()) return RGB(0, 0, 0);
    if (i == COLOR_BTNHIGHLIGHT && classic_ok()) return RGB(0xFF, 0xFF, 0xFF);
    if (i == COLOR_HIGHLIGHT && classic_ok()) return RGB(0, 0, 0x80);         /* see hl_ below */
    if (i == COLOR_HIGHLIGHTTEXT && classic_ok()) return RGB(0xFF, 0xFF, 0xFF);
    return real_GetSysColor(i);
}

/* The panel's WS_BORDER (style 0x46800000, FINDINGS "disk-meters panel")
 * is drawn by user32 in COLOR_WINDOWFRAME: black on Windows 95, #646464
 * today (owner screenshot 2026-11-15), and user32's own non-client paint
 * does not go through the GetSysColor hook.  PORT DEVIATION, cosmetic:
 * the panel class's procedure is wrapped, and after the engine's (default)
 * WM_NCPAINT the 1-px border is drawn over in black.  The panel's layout,
 * bars, icons and dividers are untouched (owner 2026-11-15: the third
 * column's icons under the divider stay as the original drew them).  The
 * class is registered once per engine, so one saved procedure suffices. */
static WNDPROC g_panel_proc;

static void panel_border(HWND h)
{
    RECT r;
    HDC dc;
    if (!(GetWindowLongA(h, GWL_STYLE) & WS_BORDER) || !classic_ok() ||
        !GetWindowRect(h, &r) || !(dc = GetWindowDC(h))) return;
    SetRect(&r, 0, 0, r.right - r.left, r.bottom - r.top);
    FrameRect(dc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));
    ReleaseDC(h, dc);
}

static LRESULT CALLBACK panel_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    LRESULT r = g_panel_proc ? CallWindowProcA(g_panel_proc, h, m, w, l)
                             : DefWindowProcA(h, m, w, l);
    if (m == WM_NCPAINT || m == WM_PRINT) panel_border(h);
    return r;
}

static ATOM WINAPI hook_RegisterClassA(const WNDCLASSA *wc)
{
    if (wc && wc->lpszClassName && !IS_INTRESOURCE(wc->lpszClassName) && classic_ok() &&
        wc->hbrBackground == (HBRUSH)(ULONG_PTR)(COLOR_BTNFACE + 1) &&
        (!lstrcmpiA(wc->lpszClassName, "VBarClassName") ||
         !lstrcmpiA(wc->lpszClassName, "FWinWindowNm"))) {
        WNDCLASSA c = *wc;
        if (!g_vbar_brush) g_vbar_brush = CreateSolidBrush(RGB(0xC0, 0xC0, 0xC0));
        if (g_vbar_brush) c.hbrBackground = g_vbar_brush;
        if (!lstrcmpiA(wc->lpszClassName, "FWinWindowNm") && wc->lpfnWndProc &&
            (!g_panel_proc || g_panel_proc == wc->lpfnWndProc)) {
            g_panel_proc = wc->lpfnWndProc;
            c.lpfnWndProc = panel_proc;
        }
        return real_RegisterClassA(&c);
    }
    return real_RegisterClassA(wc);
}

/* ---- uninstaller substitution ------------------------------------- */

static const char *base_name(const char *p)
{
    const char *b = p, *s;
    for (s = p; *s; s++)
        if (*s == '\\' || *s == '/' || *s == ':') b = s + 1;
    return b;
}

/* 1 when path names a uninst.exe that exists, outside %WINDIR%. */
static int swap_uninst(LPCSTR path)
{
    char full[MAX_PATH], *leaf = NULL;
    DWORD n, a;
    size_t k;

    if (!g_uninst[0] || !path || IS_INTRESOURCE(path) ||
        lstrcmpiA(base_name(path), "uninst.exe"))
        return 0;
    n = GetFullPathNameA(path, sizeof full, full, &leaf);
    if (n == 0 || n >= sizeof full || !leaf) return 0;
    /* The engine builds the destination from GetWindowsDirectoryA, so
     * a plain comparison of the folder part is enough. */
    k = (size_t)(leaf - full);
    while (k > 3 && (full[k - 1] == '\\' || full[k - 1] == '/')) k--;
    if (k == strlen(g_sysroot) && g_sysroot[0] &&
        CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, full, (int)k,
                       g_sysroot, (int)k) == CSTR_EQUAL)
        return 0;
    a = GetFileAttributesA(full);
    if (a == INVALID_FILE_ATTRIBUTES || (a & FILE_ATTRIBUTE_DIRECTORY))
        return 0;                       /* the package has none: no swap */
    return 1;
}

/* ---- the Windows folder as Windows 95 had it ---------------------------
 * PORT DEVIATION (owner field round 2026-11-15: Barbie Print'n Play
 * "hangs at 100 % doing directory search").  Its script runs
 * FindAllFiles(WINDIR, "Print'~1.lnk", ..., RESET) -- opcode 64 (v116
 * handler 0x4255AE, worker 0x4201BE), SETUP.INS 0x1D84 -- a recursive
 * search of the whole Windows folder for an old desktop shortcut.  The
 * Windows 95 folder held a few thousand files; today's holds hundreds
 * of thousands, almost all in component stores and caches that did not
 * exist then (measured 2026-11-15, Windows 11: 42 s for C:\Windows, 35 s
 * of it WinSxS, 3.5 s servicing; longer in Windows Sandbox).  When the
 * engine image lists the Windows folder itself (FindFirstFileA on
 * "<WINDIR>\<pattern>"), those subfolders are left out of the listing:
 * WinSxS, servicing, assembly, Installer, SoftwareDistribution,
 * Microsoft.NET, SystemApps, WaaS, Containers, Prefetch, Logs.  Nothing
 * a 1990s package installs lives there, so a search finds what it found
 * on Windows 95; direct paths into them still work, and no other folder
 * is touched. */
typedef BOOL (WINAPI *FindNextFileA_t)(HANDLE, LPWIN32_FIND_DATAA);
typedef BOOL (WINAPI *FindClose_t)(HANDLE);
static FindFirstFileA_t k_FindFirstFileA;
static FindNextFileA_t  k_FindNextFileA;
static FindClose_t      k_FindClose;
#define PRUNE_HANDLES 16
static HANDLE g_prune_h[PRUNE_HANDLES];
static volatile LONG g_prune_lock;

static const char *const g_prune_names[] = {
    "WinSxS", "servicing", "assembly", "Installer", "SoftwareDistribution",
    "Microsoft.NET", "SystemApps", "WaaS", "Containers", "Prefetch", "Logs"
};

static int prune_listing_of_windir(LPCSTR pat)
{
    const char *slash = NULL, *p;
    size_t n, w = strlen(g_sysroot);
    if (!pat || !w) return 0;
    for (p = pat; *p; p++) if (*p == '\\' || *p == '/') slash = p;
    if (!slash || !strpbrk(slash, "*?")) return 0;   /* a name, not a listing */
    n = (size_t)(slash - pat);
    while (w > 0 && (g_sysroot[w - 1] == '\\' || g_sysroot[w - 1] == '/')) w--;
    return n == w && CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, pat, (int)n,
                                    g_sysroot, (int)w) == CSTR_EQUAL;
}

static int prune_entry(const WIN32_FIND_DATAA *fd)
{
    size_t k;
    if (!(fd->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return 0;
    for (k = 0; k < sizeof g_prune_names / sizeof g_prune_names[0]; k++)
        if (!lstrcmpiA(fd->cFileName, g_prune_names[k])) return 1;
    return 0;
}

static int prune_slot(HANDLE h, int add)
{
    int k, r = 0;
    while (InterlockedExchange(&g_prune_lock, 1)) Sleep(0);
    for (k = 0; k < PRUNE_HANDLES; k++) {
        if (add && !g_prune_h[k]) { g_prune_h[k] = h; r = 1; break; }
        if (!add && g_prune_h[k] == h) { g_prune_h[k] = NULL; r = 1; break; }
    }
    InterlockedExchange(&g_prune_lock, 0);
    return r;
}

static int prune_has(HANDLE h)
{
    int k, r = 0;
    while (InterlockedExchange(&g_prune_lock, 1)) Sleep(0);
    for (k = 0; k < PRUNE_HANDLES && !r; k++) r = g_prune_h[k] == h;
    InterlockedExchange(&g_prune_lock, 0);
    return r;
}

static HANDLE WINAPI pr_FindFirstFileA(LPCSTR pat, LPWIN32_FIND_DATAA fd)
{
    HANDLE h = k_FindFirstFileA(pat, fd);
    if (h == INVALID_HANDLE_VALUE || !fd || !prune_listing_of_windir(pat)) return h;
    while (prune_entry(fd)) {
        if (!k_FindNextFileA(h, fd)) {                 /* only pruned entries */
            k_FindClose(h);
            SetLastError(ERROR_FILE_NOT_FOUND);
            return INVALID_HANDLE_VALUE;
        }
    }
    prune_slot(h, 1);                                  /* table full: no pruning */
    return h;
}

static BOOL WINAPI pr_FindNextFileA(HANDLE h, LPWIN32_FIND_DATAA fd)
{
    if (!k_FindNextFileA(h, fd)) return FALSE;
    if (fd && prune_has(h))
        while (prune_entry(fd))
            if (!k_FindNextFileA(h, fd)) return FALSE;  /* ERROR_NO_MORE_FILES */
    return TRUE;
}

static BOOL WINAPI pr_FindClose(HANDLE h)
{
    prune_slot(h, 0);
    return k_FindClose(h);
}

static HANDLE WINAPI hook_FindFirstFileA(LPCSTR path, LPWIN32_FIND_DATAA fd)
{
    HANDLE h;
    if (!swap_uninst(path)) return real_FindFirstFileA(path, fd);
    h = real_FindFirstFileA(g_uninst, fd);
    if (h != INVALID_HANDLE_VALUE && fd) {
        /* Report the name that was asked for, as the real file would. */
        lstrcpynA(fd->cFileName, base_name(path), sizeof fd->cFileName);
        fd->cAlternateFileName[0] = '\0';
    }
    return h;
}

static DWORD WINAPI hook_GetFileVersionInfoSizeA(LPCSTR path, LPDWORD h)
{
    if (swap_uninst(path)) {
        path = g_uninst;
    }
    return real_GetFileVersionInfoSizeA(path, h);
}

/* The fixed version block in a version resource (VS_FIXEDFILEINFO), by
 * its signature, or NULL. */
static DWORD *fixed_info(void *data, DWORD len)
{
    BYTE *p = (BYTE *)data, *end = p + len;
    for (; p + 52 <= end; p += 4)
        if (*(DWORD *)(void *)p == 0xFEEF04BDu) return (DWORD *)(void *)p;
    return NULL;
}

static BOOL WINAPI hook_GetFileVersionInfoA(LPCSTR path, DWORD h, DWORD len,
                                            LPVOID data)
{
    BOOL r;
    int swapped = swap_uninst(path);
    if (swapped) path = g_uninst;
    r = real_GetFileVersionInfoA(path, h, len, data);
    /* Owner decision 2026-11-14: ISX's unInstaller takes over.  It is
     * 2.20.924, older than unInstallShield 5.51 (already in %WINDIR% from
     * earlier installs) and than some packages' own; the engine keeps the
     * installed copy when the new one is older (FINDINGS "how the
     * engines install uninst.exe").  To the engine's compare only, it
     * reads as newer than any; the file copied keeps its true version. */
    if (r && swapped && g_uninst_takeover) {
        DWORD *fi = fixed_info(data, len);
        if (fi) fi[2] = fi[3] = fi[4] = fi[5] = 0x7FFF7FFFu;  /* file, product */
    }
    return r;
}

/* The engine is creating %WINDIR%\uninst.exe (or v104's unin%.4x.exe)
 * from the substitute: its external manifest (requireAdministrator,
 * Common Controls 6) goes beside it under the same name + ".manifest".
 * The binary itself is copied unmodified. */
/* The IS3.UninstLook assembly (verproxy.c: the uninstaller's Windows 95
 * look) beside the launcher's UNINST.EXE goes beside the installed copy
 * too: <dir>\IS3.UninstLook\IS3.UninstLook.manifest and version.dll.
 * The assembly's manifest last, then UNINST.EXE.manifest (its caller), so
 * no manifest names a half-copied folder; the folder is then made
 * hidden (never a loose version.dll in %WINDIR%: every program there,
 * explorer.exe included, would load it).  1 when the folder is in
 * place; 0 when the launcher has none or a copy failed. */
#define UNINST_LOOK "IS3.UninstLook"
static int uninst_look(const char *installed, size_t dirlen)
{
    static const char *const files[2] = { "version.dll", UNINST_LOOK ".manifest" };
    char sdir[MAX_PATH], ddir[MAX_PATH], s[MAX_PATH], d[MAX_PATH];
    const char *leaf = base_name(g_uninst);
    size_t sl = (size_t)(leaf - g_uninst);
    int i;
    if (sl + sizeof UNINST_LOOK + 1 > sizeof sdir || dirlen + sizeof UNINST_LOOK + 2 > sizeof ddir)
        return 0;
    memcpy(sdir, g_uninst, sl);
    lstrcpyA(sdir + sl, UNINST_LOOK);
    memcpy(ddir, installed, dirlen);
    ddir[dirlen] = '\\';
    lstrcpyA(ddir + dirlen + 1, UNINST_LOOK);
    for (i = 0; i < 2; i++) {
        if (strlen(sdir) + strlen(files[i]) + 2 > sizeof s) return 0;
        wsprintfA(s, "%s\\%s", sdir, files[i]);
        if (GetFileAttributesA(s) == INVALID_FILE_ATTRIBUTES) return 0;
    }
    CreateDirectoryA(ddir, NULL);
    for (i = 0; i < 2; i++) {
        if (strlen(ddir) + strlen(files[i]) + 2 > sizeof d) return 0;
        wsprintfA(s, "%s\\%s", sdir, files[i]);
        wsprintfA(d, "%s\\%s", ddir, files[i]);
        if (!is3_copy_writable(s, d)) return 0;   /* read-only ones too (RC52z12) */
    }
    /* Hidden, to keep %WINDIR% tidy (the loader ignores the attribute).
     * The files stay writable so a later setup can replace them. */
    {
        DWORD a = GetFileAttributesA(ddir);
        if (a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_HIDDEN))
            SetFileAttributesA(ddir, a | FILE_ATTRIBUTE_HIDDEN);
    }
    return 1;
}

/* UNINST.EXE.manifest copied to dst.  Without the look in place it is
 * written with its <dependency> block left out: Windows refuses to start
 * a program whose manifest names a missing assembly (error 14001; an
 * optional="yes" dependency is ignored outright, measured 2026-11-15),
 * and the uninstaller must still elevate and run, unstyled. */
static int uninst_manifest_write(const char *src, const char *dst, int look)
{
    char buf[8192], *a, *b;
    DWORD n = 0, w = 0;
    HANDLE h;
    BOOL ok;
    if (look) return CopyFileA(src, dst, FALSE) ? 1 : 0;
    h = CreateFileA(src, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    if (!ReadFile(h, buf, sizeof buf - 1, &n, NULL)) n = 0;
    CloseHandle(h);
    if (n == 0 || n >= sizeof buf - 1) return 0;
    buf[n] = '\0';
    if ((a = strstr(buf, "<dependency")) != NULL && (b = strstr(a, "</dependency>")) != NULL) {
        b += sizeof "</dependency>" - 1;
        while (a > buf && (a[-1] == ' ' || a[-1] == '\t')) a--;
        if (*b == '\r') b++;
        if (*b == '\n') b++;
        memmove(a, b, strlen(b) + 1);
    }
    h = CreateFileA(dst, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    ok = WriteFile(h, buf, (DWORD)strlen(buf), &w, NULL);
    CloseHandle(h);
    return ok ? 1 : 0;
}

/* Hidden and read-only in %WINDIR% (owner, 2026-11-15; the folder is
 * hidden only).  An earlier copy is made normal first: CopyFile and
 * CREATE_ALWAYS refuse to replace a hidden or read-only file (access
 * denied), so a later setup still replaces it. */
static void uninst_manifest_copy(const char *src, const char *dst, int look)
{
    DWORD a = GetFileAttributesA(dst);
    if (a != INVALID_FILE_ATTRIBUTES && (a & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_SYSTEM)))
        SetFileAttributesA(dst, FILE_ATTRIBUTE_NORMAL);
    if (uninst_manifest_write(src, dst, look))
        SetFileAttributesA(dst, FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_READONLY);
}


static void uninst_manifest(LPCSTR path)
{
    char full[MAX_PATH], src[MAX_PATH + 16], dst[MAX_PATH + 16], *leaf = NULL;
    DWORD n;
    size_t k;
    if (!g_uninst[0] || !path || IS_INTRESOURCE(path)) return;
    n = GetFullPathNameA(path, sizeof full, full, &leaf);
    if (n == 0 || n >= sizeof full || !leaf) return;
    if (lstrlenA(leaf) < 8 || lstrcmpiA(leaf + lstrlenA(leaf) - 4, ".exe") ||
        CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, leaf, 4, "unin", 4) != CSTR_EQUAL)
        return;
    k = (size_t)(leaf - full);
    while (k > 3 && (full[k - 1] == '\\' || full[k - 1] == '/')) k--;
    if (!g_sysroot[0] || k != strlen(g_sysroot) ||
        CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, full, (int)k, g_sysroot, (int)k) != CSTR_EQUAL)
        return;                         /* only the installed copy */
    if (strlen(g_uninst) + 10 > sizeof src || strlen(full) + 10 > sizeof dst) return;
    lstrcpyA(src, g_uninst); lstrcatA(src, ".manifest");
    lstrcpyA(dst, full);     lstrcatA(dst, ".manifest");
    if (GetFileAttributesA(src) == INVALID_FILE_ATTRIBUTES) return;
    /* the look before the manifest that names it */
    uninst_manifest_copy(src, dst, uninst_look(full, k));
}

static HFILE WINAPI hook_OpenFile(LPCSTR path, LPOFSTRUCT ofs, UINT style)
{
    /* Read and exist tests only; OFSTRUCT holds 128 OEM characters, so
     * the 8.3 path is used when there is one. */
    HFILE r;
    if (!(style & (OF_WRITE | OF_READWRITE | OF_CREATE | OF_DELETE |
                   OF_PARSE | OF_REOPEN)) && swap_uninst(path)) {
        const char *to = g_uninst_short[0] ? g_uninst_short : g_uninst;
        /* shares read with the launcher's hold (security, 2026-11-27):
         * an exclusive / deny-read open becomes deny-write */
        if ((style & 0x70) == OF_SHARE_EXCLUSIVE || (style & 0x70) == OF_SHARE_DENY_READ)
            style = (style & ~0x70u) | OF_SHARE_DENY_WRITE;
        return real_OpenFile(to, ofs, style);
    }
    r = real_OpenFile(path, ofs, style);
    if (r != HFILE_ERROR && (style & OF_CREATE)) uninst_manifest(path);   /* v061's copy */
    return r;
}

static HANDLE WINAPI hook_CreateFileA(LPCSTR path, DWORD access, DWORD share,
                                      LPSECURITY_ATTRIBUTES sa, DWORD disp,
                                      DWORD flags, HANDLE tmpl)
{
    if (disp == OPEN_EXISTING &&
        !(access & (GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA |
                    FILE_APPEND_DATA | FILE_WRITE_ATTRIBUTES | DELETE)) &&
        swap_uninst(path)) {
        path = g_uninst;
        /* the launcher holds the set open sharing read only (security,
         * 2026-11-27, x86inject.c): this read-only open of it must share
         * read too, whatever the engine asked */
        share |= FILE_SHARE_READ;
    }
    {
        HANDLE r = real_CreateFileA(path, access, share, sa, disp, flags, tmpl);
        if (r != INVALID_HANDLE_VALUE && disp != OPEN_EXISTING &&
            (access & (GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA)))
            uninst_manifest(path);      /* v104's copy */
        return r;
    }
}

/* ---- DSETUP.DLL stand-in ------------------------------------------- */

static INT WINAPI stub_DirectXSetup(HWND h, LPSTR root, DWORD flags)
{
    (void)h; (void)root; (void)flags;
    return 0;                                   /* DSETUPERR_SUCCESS */
}

static INT WINAPI stub_DirectXSetupGetVersion(DWORD *ver, DWORD *rev)
{
    if (ver) *ver = 0x00040009;
    if (rev) *rev = 0x00000904;
    return TRUE;
}

static FARPROC dsetup_export(const char *name)
{
    if (!lstrcmpA(name, "DirectXSetup") || !lstrcmpA(name, "DirectXSetupA"))
        return (FARPROC)(anyfn)stub_DirectXSetup;
    if (!lstrcmpA(name, "DirectXSetupGetVersion"))
        return (FARPROC)(anyfn)stub_DirectXSetupGetVersion;
    return NULL;
}

static int is_dsetup(LPCSTR name)
{
    const char *b, *s;
    if (!name || IS_INTRESOURCE(name)) return 0;
    for (b = s = name; *s; s++)
        if (*s == '\\' || *s == '/' || *s == ':') b = s + 1;
    return !lstrcmpiA(b, "dsetup.dll") || !lstrcmpiA(b, "dsetup");
}

/* ---- MYWAV.DLL stand-in (Path B, 2026-11-12) ------------------------- *
 * Barbie Print'n Play's script (v3.00.071) calls a 16-bit Borland DLL,
 * MYWAV.DLL, that a 32-bit engine cannot load.  Its four exports, traced
 * in its NE code segment (FINDINGS "MYWAV.DLL"):
 *   StartWav(LPSTR)  0x29D  sndPlaySound(file, 9 = SND_ASYNC|SND_LOOP)
 *   EndWav()         0x2C1  sndPlaySound(NULL, 1 = SND_ASYNC)
 *   LoadClock()      0x2E1  SetCursor(LoadCursor(NULL, IDC_WAIT))
 *   EndClock()       0x308  SetCursor(LoadCursor(NULL, IDC_ARROW))
 * each returning what its last call returned.  Like dsetup.dll, a
 * LoadLibrary of "mywav.dll" gets this DLL and GetProcAddress hands out
 * these 32-bit equivalents, same calls, same flags. */
typedef BOOL (WINAPI *sndPlaySoundA_t)(LPCSTR, UINT);
static HMODULE sys_lib(const char *name);

static sndPlaySoundA_t snd(void)
{
    static sndPlaySoundA_t p;
    if (!p) {
        /* by full system path (security audit 2026-11-15): winmm.dll is
         * not a KnownDLL, and a bare name is looked up in the engine's own
         * folder -- the extraction folder -- first */
        HMODULE w = sys_lib("winmm.dll");
        if (w) p = (sndPlaySoundA_t)(anyfn)real_GetProcAddress(w, "sndPlaySoundA");
    }
    return p;
}

static volatile LONG g_wav_looping;        /* a StartWav loop not yet ended */

static INT WINAPI stub_StartWav(LPCSTR file)
{
    sndPlaySoundA_t p = snd();
    INT r = p ? p(file, SND_ASYNC | SND_LOOP) : 0;
    if (r) InterlockedExchange(&g_wav_looping, 1);
    return r;
}

static INT WINAPI stub_EndWav(void)
{
    sndPlaySoundA_t p = snd();
    InterlockedExchange(&g_wav_looping, 0);
    return p ? p(NULL, SND_ASYNC) : 0;
}

/* PORT DEVIATION (owner field report 2026-11-14): the music stops when
 * the engine leaves its message loop (th_PostQuitMessage).  Under the
 * 16-bit original (OTVDM) setup's task ended with its window and the
 * looping sound with it; the 32-bit engine still cleans up for a while
 * after its window has gone, and the loop played on until it exited. */
static void mywav_stop_loop(void)
{
    if (InterlockedExchange(&g_wav_looping, 0)) {
        sndPlaySoundA_t p = snd();
        if (p) p(NULL, SND_ASYNC);
    }
}

static INT WINAPI stub_LoadClock(void)
{
    return (INT)(INT_PTR)SetCursor(LoadCursorA(NULL, (LPCSTR)IDC_WAIT));
}

static INT WINAPI stub_EndClock(void)
{
    return (INT)(INT_PTR)SetCursor(LoadCursorA(NULL, (LPCSTR)IDC_ARROW));
}

static const char *leaf_of(LPCSTR name)
{
    const char *b, *s;
    for (b = s = name; *s; s++)
        if (*s == '\\' || *s == '/' || *s == ':') b = s + 1;
    return b;
}

/* MYWAV.DLL also holds the script's custom dialogs (10104, 12004, 12026)
 * and bitmaps: the script defines "MyDialog" from SRCDIR\MYWAV.DLL
 * (field run 2026-11-12: "Install has been aborted!" with the stub).
 * is3conv turns the copy's MYWAV.DLL into a 32-bit resource-only DLL;
 * that one is loaded for real (resources) and only lookups of the four
 * functions come here.  A 16-bit MYWAV.DLL fails to load and gets this
 * DLL instead (functions only, no dialogs). */
static HMODULE g_mywav;

/* 1 when the file is a PE image.  Checked before a real LoadLibrary of
 * MYWAV.DLL: loading an NE file raises the loader's "Bad Image" box
 * (0xC0000131, seen in the field 2026-11-12). */
static int file_is_pe(LPCSTR path)
{
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                           OPEN_EXISTING, 0, NULL);
    unsigned char hdr[64], sig[4];
    DWORD got = 0, off;
    int pe = 0;
    if (h == INVALID_HANDLE_VALUE) return 0;
    if (ReadFile(h, hdr, sizeof hdr, &got, NULL) && got == sizeof hdr &&
        hdr[0] == 'M' && hdr[1] == 'Z') {
        off = (DWORD)hdr[0x3C] | ((DWORD)hdr[0x3D] << 8) |
              ((DWORD)hdr[0x3E] << 16) | ((DWORD)hdr[0x3F] << 24);
        if (SetFilePointer(h, (LONG)off, NULL, FILE_BEGIN) == off &&
            ReadFile(h, sig, 4, &got, NULL) && got == 4 &&
            sig[0] == 'P' && sig[1] == 'E' && !sig[2] && !sig[3])
            pe = 1;
    }
    CloseHandle(h);
    return pe;
}

static int is_mywav_name(LPCSTR name)
{
    const char *b;
    if (!name || IS_INTRESOURCE(name)) return 0;
    b = leaf_of(name);
    return (!lstrcmpiA(b, "mywav.dll") || !lstrcmpiA(b, "mywav")) && file_is_pe(name);
}

static FARPROC mywav_export(const char *name)
{
    if (!lstrcmpiA(name, "StartWav"))  return (FARPROC)(anyfn)stub_StartWav;
    if (!lstrcmpiA(name, "EndWav"))    return (FARPROC)(anyfn)stub_EndWav;
    if (!lstrcmpiA(name, "LoadClock")) return (FARPROC)(anyfn)stub_LoadClock;
    if (!lstrcmpiA(name, "EndClock"))  return (FARPROC)(anyfn)stub_EndClock;
    return NULL;
}

static int is_mywav(LPCSTR name)
{
    const char *b;
    if (!name || IS_INTRESOURCE(name)) return 0;
    b = leaf_of(name);
    return !lstrcmpiA(b, "mywav.dll") || !lstrcmpiA(b, "mywav") ||
    /* BC402RTL.DLL (Path B, field run 2026-11-12): Barbie's script
     * UseDlls Borland's 16-bit runtime and aborts ("Install has been
     * aborted!") when the load fails -- error 193 in a 32-bit engine.  It
     * calls no function in it, so the load succeeds with this DLL and no
     * exports.  BWCC.DLL is handled by bwcc_load() below. */
           !lstrcmpiA(b, "bc402rtl.dll");
}

static int is_bwcc(LPCSTR name)
{
    const char *b;
    if (!name || IS_INTRESOURCE(name)) return 0;
    b = leaf_of(name);
    return !lstrcmpiA(b, "bwcc.dll") || !lstrcmpiA(b, "bwcc");
}

/* ---- BWCC (Path B, owner decision 2026-11-12: prefer bwcc32.dll) ----- *
 * Barbie's script UseDlls the 16-bit BWCC.DLL (Borland custom controls)
 * and aborts when that fails.  Its game-selection dialog (MYWAV.DLL
 * 12026) has two BWCC bitmap buttons, controls 101/102, class "BorBtn".
 * When the script asks for BWCC.DLL:
 *   1. If the genuine 32-bit bwcc32.dll can be loaded (from the system
 *      folder, where Borland C++ installs it), it is loaded,
 *      pinned, and its BWCCRegister(hinst) is called for every module
 *      the engine has loaded and for each one loaded later -- BWCC32
 *      registers its classes LOCAL to the module given (probe 2026-11-12),
 *      and dialogs look classes up by their own module.  The script gets
 *      bwcc32's handle.
 *   2. Otherwise this DLL registers a process-global built-in "BorBtn"
 *      and the script gets this DLL's handle.  The built-in copies what
 *      BWCC32 was measured doing (FINDINGS "BWCC32 BorBtn"): the face is
 *      bitmap 1000+id (3000+id pressed, 5000+id focused, else normal)
 *      from the dialog's module; the control keeps its top-left and is
 *      resized to bitmap + 2; the face is drawn at (1,1) on COLOR_BTNFACE;
 *      no focus rectangle.  A module without the bitmap gets a plain
 *      button.  BorRadio / BorCheck / BorStatic / BorShade / BorDlg are
 *      NOT built in (no script dialog seen uses them; is3conv already
 *      turns BorShade into a STATIC). */
typedef BOOL (WINAPI *BWCCRegister_t)(HINSTANCE);
static HMODULE        g_bwcc;
static BWCCRegister_t g_bwccreg;
static int            g_bwcc_state;            /* 0 not asked, 1 real, 2 built-in */
static HMODULE        g_mods[64];
static int            g_nmods;
static WNDPROC g_btnproc;

static HBITMAP borbtn_face(HWND h, int *missing)
{
    HINSTANCE hi = (HINSTANCE)GetWindowLongPtrA(h, GWLP_HINSTANCE);
    int id = GetDlgCtrlID(h), off;
    LRESULT st = CallWindowProcA(g_btnproc, h, BM_GETSTATE, 0, 0);
    HBITMAP b;
    off = (st & BST_PUSHED) ? 3000 : (GetFocus() == h ? 5000 : 1000);
    b = LoadBitmapA(hi, MAKEINTRESOURCEA(id + off));
    if (!b && off != 1000) b = LoadBitmapA(hi, MAKEINTRESOURCEA(id + 1000));
    *missing = !b;
    return b;
}

static LRESULT CALLBACK borbtn_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_CREATE: {
        /* BWCC32 resizes a bitmap button to its bitmap + 2, keeping the
         * top-left (66x62 for a 64x60 face). */
        LRESULT r = CallWindowProcA(g_btnproc, h, m, w, l);
        int missing;
        HBITMAP b;
        if (r == -1) return r;
        b = borbtn_face(h, &missing);
        if (!missing) {
            BITMAP bi;
            GetObjectA(b, sizeof bi, &bi);
            SetWindowPos(h, NULL, 0, 0, bi.bmWidth + 2, bi.bmHeight + 2,
                         SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            DeleteObject(b);
        }
        return r;
    }
    case WM_PAINT: {
        int missing;
        HBITMAP b = borbtn_face(h, &missing);
        PAINTSTRUCT ps;
        HDC dc, mem;
        BITMAP bi;
        RECT cr;
        if (missing) break;                     /* plain button */
        dc = BeginPaint(h, &ps);
        GetClientRect(h, &cr);
        FillRect(dc, &cr, GetSysColorBrush(COLOR_BTNFACE));
        mem = CreateCompatibleDC(dc);
        if (mem) {
            HGDIOBJ old = SelectObject(mem, b);
            GetObjectA(b, sizeof bi, &bi);
            BitBlt(dc, 1, 1, bi.bmWidth, bi.bmHeight, mem, 0, 0, SRCCOPY);
            SelectObject(mem, old);
            DeleteDC(mem);
        }
        EndPaint(h, &ps);
        DeleteObject(b);
        return 0;
    }
    case WM_ERASEBKGND: {
        int missing;
        HBITMAP b = borbtn_face(h, &missing);
        if (b) DeleteObject(b);
        if (!missing) return 1;
        break;
    }
    case BM_SETSTATE: case WM_SETFOCUS: case WM_KILLFOCUS: case WM_ENABLE:
    case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK:
    case WM_MOUSEMOVE: case WM_KEYDOWN: case WM_KEYUP: case WM_CAPTURECHANGED: {
        /* the classic button paints its own face straight to a DC on
         * these; repaint ours over it */
        LRESULT r = CallWindowProcA(g_btnproc, h, m, w, l);
        if (IsWindow(h)) { InvalidateRect(h, NULL, FALSE); UpdateWindow(h); }
        return r;
    }
    default:
        break;
    }
    return CallWindowProcA(g_btnproc, h, m, w, l);
}

static void register_borbtn(void)
{
    WNDCLASSA wc;
    if (GetClassInfoA(NULL, "BorBtn", &wc)) return;  /* someone has it */
    if (!GetClassInfoA(NULL, "BUTTON", &wc)) return;
    g_btnproc = wc.lpfnWndProc;
    wc.lpfnWndProc   = borbtn_proc;
    wc.hInstance     = g_self;
    wc.lpszClassName = "BorBtn";
    wc.style        |= CS_GLOBALCLASS;
    wc.style        &= ~(UINT)CS_PARENTDC;
    RegisterClassA(&wc);
}

static void bwcc_register_for(HMODULE m)
{
    if (g_bwcc_state != 1 || !m) return;
    g_bwccreg(m);
}

/* Remember a module the engine loaded; once BWCC32 is active, register
 * its classes for it. */
static void track_module(HMODULE m)
{
    int i;
    if (!m || m == g_self || m == g_bwcc) return;
    for (i = 0; i < g_nmods; i++) if (g_mods[i] == m) return;
    if (g_nmods < (int)(sizeof g_mods / sizeof g_mods[0])) g_mods[g_nmods++] = m;
    bwcc_register_for(m);
}

/* The script's LoadLibrary of BWCC.DLL. */
static HMODULE bwcc_load(void)
{
    if (g_bwcc_state == 0) {
        /* SECURITY (review 2026-11-27): the system folder only, where
         * Borland C++ installs it.  A bare name searched on past it into
         * the engine's current folder (the package's) and PATH, both
         * writable by an unelevated program, from the elevated engine. */
        HMODULE m = sys_lib("bwcc32.dll");
        FARPROC p = m ? real_GetProcAddress(m, "BWCCRegister") : NULL;
        if (m && p) {
            HMODULE pin;
            int i;
            g_bwcc = m;
            g_bwccreg = (BWCCRegister_t)(anyfn)p;
            g_bwcc_state = 1;
            /* the script may FreeLibrary its handle; classes must stay */
            GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_PIN, "bwcc32.dll", &pin);
            for (i = 0; i < g_nmods; i++) bwcc_register_for(g_mods[i]);
        } else {
            if (m) FreeLibrary(m);
            g_bwcc_state = 2;
            register_borbtn();
        }
    }
    return g_bwcc_state == 1 ? g_bwcc : g_self;
}

/* Lookups on this DLL's handle: the dsetup and mywav stand-ins.  Export
 * names do not overlap, so one table serves both. */
static FARPROC stub_export(const char *name)
{
    FARPROC p = mywav_export(name);
    return p ? p : dsetup_export(name);
}

/* Typedefs shared by the Windows 95 folder and visual-style wrappers. */
typedef int     (WINAPI *MessageBoxA_t)(HWND, LPCSTR, LPCSTR, UINT);
typedef HWND    (WINAPI *CreateDialogParamA_t)(HINSTANCE, LPCSTR, HWND, DLGPROC, LPARAM);
typedef INT_PTR (WINAPI *DialogBoxParamA_t)(HINSTANCE, LPCSTR, HWND, DLGPROC, LPARAM);
typedef HWND    (WINAPI *CreateDialogIndirectParamA_t)(HINSTANCE, LPCDLGTEMPLATEA, HWND, DLGPROC, LPARAM);
typedef INT_PTR (WINAPI *DialogBoxIndirectParamA_t)(HINSTANCE, LPCDLGTEMPLATEA, HWND, DLGPROC, LPARAM);
typedef DWORD   (WINAPI *GetFileAttributesA_t)(LPCSTR);
typedef BOOL    (WINAPI *CreateDirectoryA_t)(LPCSTR, LPSECURITY_ATTRIBUTES);

/* ---- the program-folder fix --------------- *
 * Added 2026-11-12 for Full Tilt (v3.00.061): its install leaves an
 * empty Start Menu group.  The engine makes shortcuts through
 * _WUTL95.DLL (Wgrp95CreateGroupEx / Wgrp95AddItemEx, IShellLinkA +
 * IPersistFile::Save) and deletes a program folder with
 * Wgrp95DeleteGroup(hwnd, group) (stdcall, 2 args; WUTL95i 0x10001635).
 * The three Wgrp95 wrappers are always installed (owner decision
 * 2026-11-12) for grpfix.c: folders the install creates are recorded,
 * and a DeleteGroup of a folder that does not exist is redirected to
 * the recorded or matching folder (grpfix.h).  The engine's own
 * DeleteFileA / RemoveDirectoryA calls are noted (not changed) so the
 * folders an uninstall empties count as the package's. */

static HMODULE g_wutl;

typedef INT (WINAPI *AddItemEx_t)(DWORD, LPCSTR, LPCSTR, LPCSTR, LPCSTR,
                                  LPCSTR, DWORD, LPCSTR, DWORD, DWORD);
typedef INT (WINAPI *CreateGroupEx_t)(DWORD, LPCSTR, LPCSTR);
typedef INT (WINAPI *DeleteGroup_t)(DWORD, LPCSTR);
typedef BOOL (WINAPI *DeleteFileA_t)(LPCSTR);
typedef BOOL (WINAPI *RemoveDirectoryA_t)(LPCSTR);

static AddItemEx_t        real_AddItemEx;
static CreateGroupEx_t    real_CreateGroupEx;
static DeleteGroup_t      real_DeleteGroup;
static DeleteFileA_t      real_DeleteFileA;
static RemoveDirectoryA_t real_RemoveDirectoryA;

/* ---- Windows Write / WordPad, gone -----------------------------------
 * PORT DEVIATION (owner field report 2026-11-15: Adobe Reader 3.0's
 * "view the readme" at Finish does nothing).  Its script starts Windows
 * Write on the readme (SETUP.INS 0x1043 "Write.exe", package in
 * C:\~EXB0000); Windows 11 24H2 removed WordPad and write.exe with it,
 * so the launch fails.  When the engine image starts write.exe or
 * wordpad.exe (bare name or path, WinExec or CreateProcessA) and no
 * such program is found, the rest of its command line, if it names an
 * existing file, is opened with the program that file type is
 * registered to (FindExecutableA: Notepad for .txt), through the same
 * call, so LaunchAppAndWait still waits on it.  Anything else, or a
 * write.exe that exists, is left as it is. */
typedef UINT (WINAPI *WinExec_t)(LPCSTR, UINT);
typedef BOOL (WINAPI *CreateProcessA_t)(LPCSTR, LPSTR, LPSECURITY_ATTRIBUTES,
                                        LPSECURITY_ATTRIBUTES, BOOL, DWORD, LPVOID, LPCSTR,
                                        LPSTARTUPINFOA, LPPROCESS_INFORMATION);
typedef HINSTANCE (WINAPI *FindExecutableA_t)(LPCSTR, LPCSTR, LPSTR);
static WinExec_t        real_WinExec;
static CreateProcessA_t real_CreateProcessA;

static int write_gone(const char *prog)
{
    const char *leaf = base_name(prog);
    char found[MAX_PATH];
    if (lstrcmpiA(leaf, "write.exe") && lstrcmpiA(leaf, "write") &&
        lstrcmpiA(leaf, "wordpad.exe") && lstrcmpiA(leaf, "wordpad"))
        return 0;
    if (GetFileAttributesA(prog) != INVALID_FILE_ATTRIBUTES) return 0;
    return !SearchPathA(NULL, prog, ".exe", sizeof found, found, NULL);
}

/* 1 when cmd's program (its first word, quoted or not) is Write itself,
 * not WordPad: RC52z18's shortcut keeps it as the target. */
static int write_named(LPCSTR cmd)
{
    char prog[MAX_PATH];
    const char *p = cmd, *leaf;
    size_t n = 0;

    if (!cmd) return 0;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '"') {
        p++;
        while (*p && *p != '"' && n < sizeof prog - 1) prog[n++] = *p++;
    } else {
        while (*p && *p != ' ' && *p != '\t' && n < sizeof prog - 1) prog[n++] = *p++;
    }
    prog[n] = '\0';
    leaf = base_name(prog);
    return !lstrcmpiA(leaf, "write.exe") || !lstrcmpiA(leaf, "write");
}

/* cmd starts a missing Write / WordPad on an existing file: doc (cap
 * bytes) gets the file, unquoted, and its length is returned; else 0.
 * app, if given, is the program (CreateProcessA's first argument). */
static int write_doc(LPCSTR app, LPCSTR cmd, char *doc, size_t cap)
{
    char prog[MAX_PATH];
    const char *p = cmd;
    size_t n = 0;
    int len;

    if (!cmd) return 0;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '"') {
        p++;
        while (*p && *p != '"' && n < sizeof prog - 1) prog[n++] = *p++;
        if (*p == '"') p++;
    } else {
        while (*p && *p != ' ' && *p != '\t' && n < sizeof prog - 1) prog[n++] = *p++;
    }
    prog[n] = '\0';
    if (app && *app) lstrcpynA(prog, app, sizeof prog);
    if (!write_gone(prog)) return 0;

    while (*p == ' ' || *p == '\t') p++;             /* the document: the rest */
    if (*p == '"') p++;
    lstrcpynA(doc, p, (int)cap);
    len = lstrlenA(doc);
    while (len > 0 && (doc[len - 1] == ' ' || doc[len - 1] == '\t' || doc[len - 1] == '"')) doc[--len] = '\0';
    if (!len || GetFileAttributesA(doc) == INVALID_FILE_ATTRIBUTES ||
        (GetFileAttributesA(doc) & FILE_ATTRIBUTE_DIRECTORY))
        return 0;
    return len;
}

/* cmd starts a missing Write / WordPad on an existing file: out gets
 * "\"<its program>\" \"<file>\"" and 1 is returned. */
static int write_standin(LPCSTR app, LPCSTR cmd, char *out, size_t cap)
{
    static FindExecutableA_t find;
    static int tried;
    char doc[MAX_PATH], exe[MAX_PATH];
    int len = write_doc(app, cmd, doc, sizeof doc);

    if (!len) return 0;

    if (!tried) {
        char path[MAX_PATH + 16];
        UINT k = GetSystemDirectoryA(path, MAX_PATH);
        tried = 1;
        if (k && k < MAX_PATH) {
            HMODULE sh;
            lstrcatA(path, "\\shell32.dll");
            if ((sh = LoadLibraryA(path)) != NULL)
                find = (FindExecutableA_t)(anyfn)GetProcAddress(sh, "FindExecutableA");
        }
    }
    exe[0] = '\0';
    if (!find || (INT_PTR)find(doc, NULL, exe) <= 32 || !exe[0]) return 0;
    if ((size_t)lstrlenA(exe) + (size_t)len + 6 > cap) return 0;
    wsprintfA(out, "\"%s\" \"%s\"", exe, doc);
    return 1;
}

/* ---- WINHELP.EXE -> WinHlp32 ------------------------------------------
 * PORT DEVIATION (owner, 2026-11-18).  Scripts open their help file with
 * the 16-bit Windows 3.1 / 95 help program, e.g. IS332 sample TWO's
 * SetupFinish: LaunchAppAndWait(WINDIR ^ "WINHELP.EXE", <file>.HLP).
 * 64-bit Windows has no WINHELP.EXE (and no 16-bit subsystem to run it);
 * 32-bit NT ran it only as a 16-bit stub that hands the file on to
 * WinHlp32.  When the engine image starts winhelp.exe (bare name or any
 * path, WinExec or CreateProcessA), %WINDIR%\winhlp32.exe is started
 * instead with the same arguments (the two take the same switches), so
 * LaunchAppAndWait still waits on it.  Windows 10 / 11's winhlp32.exe is a
 * stub that points to an article unless the user has put the real
 * WinHlp32 back (Microsoft's optional update on Vista to 8.1, or a copy
 * of it later); either way the call now reaches it.  Without a
 * winhlp32.exe the launch is left as it was.
 * 64-bit Windows only (owner, 2026-11-18): 32-bit Windows still has its
 * 16-bit subsystem and its own WINHELP.EXE, so there the script's launch
 * runs as written, as on Windows 95. */

/* 1 on 64-bit Windows (this 32-bit process under WOW64), XP 64-Bit
 * Edition's too, which may have no IsWow64Process (osver.h). */
static int os_is_64bit(void)
{
    static int known = -1;
    if (known < 0) known = is3_on_wow64();
    return known;
}

static int winhelp_standin(LPCSTR app, LPCSTR cmd, char *out, size_t cap)
{
    char prog[MAX_PATH], help[MAX_PATH + 16];
    const char *p = cmd, *leaf;
    size_t n = 0;
    UINT k;

    if (!cmd || !os_is_64bit()) return 0;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '"') {
        p++;
        while (*p && *p != '"' && n < sizeof prog - 1) prog[n++] = *p++;
        if (*p == '"') p++;
    } else {
        while (*p && *p != ' ' && *p != '\t' && n < sizeof prog - 1) prog[n++] = *p++;
    }
    prog[n] = '\0';
    if (app && *app) lstrcpynA(prog, app, sizeof prog);
    leaf = base_name(prog);
    if (lstrcmpiA(leaf, "winhelp.exe") && lstrcmpiA(leaf, "winhelp")) return 0;
    k = GetWindowsDirectoryA(help, MAX_PATH);
    if (!k || k >= MAX_PATH) return 0;
    lstrcatA(help, "\\winhlp32.exe");
    if (GetFileAttributesA(help) == INVALID_FILE_ATTRIBUTES) return 0;
    if ((size_t)lstrlenA(help) + (size_t)lstrlenA(p) + 4 > cap) return 0;
    wsprintfA(out, "\"%s\"%s", help, p);           /* the arguments as they were */
    return 1;
}

/* ---- back to the installer after an Explorer folder -------------------
 * PORT DEVIATION (owner field round 2026-11-15: "when the Explorer
 * window appears for the start folder near finish, it does not auto-tab
 * back to the installer window").  Scripts open the program folder with
 * WinExec("explorer.exe <folder>") and go on to their last dialog; on
 * Windows 95 that dialog came back to the front.  Today the folder
 * window keeps the foreground and the engine may not take it back
 * (foreground lock).  When the engine image starts explorer.exe, a
 * short-lived thread waits (at most 5 s) for a window of another
 * process to take the foreground, then gives it back to the engine
 * window that had it, attached to that thread's input for the one call.
 * The folder stays open behind. */
/* RC44 (owner, 2026-11-20: "force setup back to the main window after
 * copy is done and the explorer window for the start folder has
 * appeared"): the hand-back above covered only the engine's own
 * explorer.exe launches, waited 5 s, and gave the front to the window that
 * had it at the launch (often the copy dialog, gone by then), after ANY
 * other program took the front.  Now: also WUTL95's Wgrp95Show (its
 * WinExec, and its reuse of an open folder window, wutl_FindWindowA), up
 * to 15 s (Explorer is slow to open in the Sandbox), only for an Explorer
 * folder window (CabinetWClass) taking the front, and the front goes to
 * setup's front-most visible, enabled window at that moment (the page). */
/* RC46 (owner, RC45 Sandbox, 2026-11-21: "Undo the setup focus from export
 * start folder fix.  Keep the explorer window of the start menu entry being
 * created, but auto focus back to setup when any next dialog appears
 * after"): the folder window keeps the front when it opens; nothing is
 * taken back then.  Instead the launch arms a watch: the next window setup
 * shows after it (a new page, a message box, the last dialog) is given
 * the front if another program has it (tbar_force_front: zero-pixel
 * input, attached input, SwitchToThisWindow), as a new dialog came up in
 * front on Windows 95.  The folder window stays open behind.  When that
 * window came before the folder (the script shows its last box at once
 * and Explorer is slow to open), a folder window taking the front within
 * BACK_LATE_MS after it is answered the same way, once.  One watch at a
 * time; it ends at the first such window (or after BACK_WAIT_MS).
 * Owner, same day ("allow the invocation of the Start folder's window
 * during copy just like the original, but then auto switch back to the
 * background window upon appearance of any next dialog after (not
 * counting after the copy dialog disappears)"): only a dialog counts
 * (#32770: a page, a message box, a prompt), never the copy dialog (the
 * one holding the engine's ISBarCls gauge), not even one that opens after
 * the folder; the copy dialog closing counts for nothing.  At that
 * dialog, setup's background (the visible unowned InstallShield_Win /
 * ISINSTALLSCLASS window) is restored if minimized and raised first, so
 * it comes back with the dialog, and the dialog is given the front. */
static HWND g_back_to;
static volatile LONG g_back_on;                 /* one watch at a time */
static volatile LONG g_back_done;               /* harness: windows given the front */
/* RC47 (owner, RC46 Sandbox B1: "IS332 TWO had a brief delay before
 * switching back focus from Explorer after copy, despite the scripted ding
 * for the finish dialog"): there the Finish dialog came before the folder
 * window, the late case below, which waited for the folder to take the
 * front, then slept 300 ms ("let the folder finish opening") on a 50 ms
 * poll before giving the front back.  Now the late case polls every
 * BACK_LATE_TICK and answers at once.  Explorer takes the front once more
 * as the folder finishes opening (host: ~300 ms after the first time,
 * re/uquote_test.c 10h), so once setup has the front back it holds
 * LockSetForegroundWindow for BACK_REGRAB_MS: that second grab is refused,
 * while any key or click by the user lifts the lock at once (Windows' own
 * rule).  Should Explorer get through anyway (within BACK_REGRAB_MS of the
 * last answer, at most BACK_REGRABS answers in all), it is answered again.
 * After that a folder the user picks keeps the front.  The wait for setup's next dialog
 * polls every BACK_TICK (was 50 ms). */
#define BACK_WAIT_MS (10 * 60 * 1000)
#define BACK_LATE_MS 5000
#define BACK_KNOWN   64
#define BACK_TICK      25
#define BACK_LATE_TICK 10
#define BACK_REGRAB_MS 1000
#define BACK_REGRABS   3

typedef struct { HWND w[BACK_KNOWN]; int n; HWND fresh; HWND top; } back_seen;

/* Setup's windows that can take the front: ours, visible, enabled, not
 * minimized, not a menu, a tool window or a page-cover snapshot. */
static int back_eligible(HWND h)
{
    DWORD pid = 0;
    char cls[16];
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || !IsWindowEnabled(h) || IsIconic(h) ||
        (GetWindowLongA(h, GWL_EXSTYLE) & (WS_EX_LAYERED | WS_EX_TOOLWINDOW)))
        return 0;
    return !(GetClassNameA(h, cls, sizeof cls) && !lstrcmpA(cls, "#32768"));
}

static BOOL CALLBACK back_gauge(HWND h, LPARAM lp)
{
    char cls[16];
    if (GetClassNameA(h, cls, sizeof cls) && !lstrcmpiA(cls, "ISBarCls")) {
        *(int *)lp = 1;
        return FALSE;
    }
    return TRUE;
}

/* A dialog that counts as setup's next one: a #32770 that is not the copy
 * dialog (no ISBarCls in it, shown or not). */
static int back_next_dialog(HWND h)
{
    char cls[16];
    int gauge = 0;
    if (!GetClassNameA(h, cls, sizeof cls) || lstrcmpA(cls, "#32770")) return 0;
    EnumChildWindows(h, back_gauge, (LPARAM)&gauge);
    return !gauge;
}

/* Setup's background: visible, unowned, InstallShield_Win (3.00.10x on)
 * or ISINSTALLSCLASS (the early engines), as tbar.c's watcher finds it. */
static BOOL CALLBACK back_bg(HWND h, LPARAM lp)
{
    DWORD pid = 0;
    char cls[32];
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || GetWindow(h, GW_OWNER) ||
        !GetClassNameA(h, cls, sizeof cls) ||
        (lstrcmpiA(cls, "InstallShield_Win") && lstrcmpiA(cls, "ISINSTALLSCLASS")))
        return TRUE;
    *(HWND *)lp = h;
    return FALSE;
}

/* The background up (restored, raised, not activated), then w given the
 * front.  1: w is the foreground. */
static int back_switch(HWND w)
{
    HWND bg = NULL;
    EnumWindows(back_bg, (LPARAM)&bg);
    if (bg && bg != w) {
        if (IsIconic(bg)) ShowWindow(bg, SW_SHOWNOACTIVATE);
        SetWindowPos(bg, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    return tbar_force_front(w);
}

static BOOL CALLBACK back_snap(HWND h, LPARAM lp)
{
    back_seen *s = (back_seen *)lp;
    if (back_eligible(h) && s->n < BACK_KNOWN) s->w[s->n++] = h;
    return TRUE;
}

/* The front-most eligible window (top), and the front-most one not in the
 * snapshot (fresh). */
static BOOL CALLBACK back_scan(HWND h, LPARAM lp)
{
    back_seen *s = (back_seen *)lp;
    int i;
    if (!back_eligible(h)) return TRUE;
    if (!s->top) s->top = h;                    /* EnumWindows: top first */
    for (i = 0; i < s->n; i++) if (s->w[i] == h) return TRUE;
    if (!s->fresh && back_next_dialog(h)) s->fresh = h;
    return TRUE;
}

static int back_fg_ours(void)
{
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    return fg && pid == GetCurrentProcessId();
}

static int back_fg_folder(void)
{
    HWND fg = GetForegroundWindow();
    char cls[32];
    return fg && !back_fg_ours() && GetClassNameA(fg, cls, sizeof cls) &&
           !lstrcmpiA(cls, "CabinetWClass");
}

static DWORD WINAPI back_to_installer(LPVOID p)
{
    back_seen *s = (back_seen *)p;
    DWORD t0 = GetTickCount(), at = 0, last = 0;
    HWND want = NULL;
    int answers = 0, locked = 0;
    while (GetTickCount() - t0 < BACK_WAIT_MS) {
        Sleep(BACK_TICK);
        s->fresh = s->top = NULL;
        EnumWindows(back_scan, (LPARAM)s);
        if (!s->fresh) continue;
        want = GetLastActivePopup(s->fresh);   /* a box over the new page: the box */
        if (!want || !IsWindowVisible(want) || !IsWindowEnabled(want)) want = s->fresh;
        if (!back_fg_ours() && back_switch(want)) InterlockedIncrement(&g_back_done);
        at = GetTickCount();
        break;
    }
    while (at) {                                /* the folder after it (RC47: at once) */
        DWORD now = GetTickCount();
        if (answers ? now - last >= BACK_REGRAB_MS : now - at >= BACK_LATE_MS) break;
        Sleep(BACK_LATE_TICK);
        if (!back_fg_folder()) continue;
        s->fresh = s->top = NULL;
        EnumWindows(back_scan, (LPARAM)s);
        if (!IsWindow(want) || !IsWindowVisible(want)) want = s->top;
        if (!want) break;
        if (back_switch(want)) {
            InterlockedIncrement(&g_back_done);
            /* Explorer takes the front once more as the folder finishes
             * opening (~300 ms on the host): refused while setup, in front
             * now, holds the lock; any key or click by the user lifts it */
            if (!locked && LockSetForegroundWindow(LSFW_LOCK)) locked = 1;
        }
        last = GetTickCount();
        if (++answers >= BACK_REGRABS) break;
    }
    if (locked) {
        DWORD held = GetTickCount() - last;
        if (held < BACK_REGRAB_MS) Sleep(BACK_REGRAB_MS - held);
        LockSetForegroundWindow(LSFW_UNLOCK);
    }
    HeapFree(GetProcessHeap(), 0, s);
    InterlockedExchange(&g_back_on, 0);
    return 0;
}

static void back_start(void)
{
    HANDLE th;
    back_seen *s;
    if (InterlockedExchange(&g_back_on, 1)) return;      /* one is waiting already */
    s = (back_seen *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *s);
    if (!s) { InterlockedExchange(&g_back_on, 0); return; }
    EnumWindows(back_snap, (LPARAM)s);                  /* what is up at the launch */
    th = CreateThread(NULL, 0, back_to_installer, s, 0, NULL);
    if (th) CloseHandle(th);
    else { HeapFree(GetProcessHeap(), 0, s); InterlockedExchange(&g_back_on, 0); }
}

static void explorer_launched(const char *cmd, int ok)
{
    char prog[MAX_PATH];
    const char *p = cmd;
    size_t n = 0;
    HWND fg;
    DWORD pid = 0;
    if (!ok || !cmd) return;
    while (*p == ' ') p++;
    if (*p == '"') { p++; while (*p && *p != '"' && n < sizeof prog - 1) prog[n++] = *p++; }
    else while (*p && *p != ' ' && n < sizeof prog - 1) prog[n++] = *p++;
    prog[n] = '\0';
    if (lstrcmpiA(base_name(prog), "explorer.exe") && lstrcmpiA(base_name(prog), "explorer")) return;
    fg = g_back_to;
    g_back_to = NULL;
    if (!fg) return;
    GetWindowThreadProcessId(fg, &pid);
    if (pid != GetCurrentProcessId()) return;
    back_start();
}

/* RC44: a hand-back for WUTL95's Show, when setup has the front now
 * (RC46: the watch for setup's next window). */
static void back_if_ours(void)
{
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    if (fg && pid == GetCurrentProcessId()) back_start();
}

/* ---- the unInstaller's log path, quoted -------------------------------
 * PORT FIX (owner field round 2026-11-16, AT&T WorldNet: its deinstaller
 * removed nothing).  The unInstaller (2.20.x, parser 0x40152C) copies
 * the -f log path up to its closing quote when it starts with one, else
 * up to the first SPACE (0x401792; FINDINGS "unInstaller switches").
 * Engines and scripts start it with the log unquoted:
 *   the engines' abort rollback  <windir>\uninst.exe -a -f<log>
 *                                (v061 0x42C4F8)
 *   WorldNet's CD32 script       <Deinstall Exe> -a -f<log> [-c"<dll>"]
 * so a log under "C:\Program Files (x86)\..." reaches it as "C:\Program"
 * and, under -a (no status UI), nothing is removed and nothing is said.
 * When the engine image starts a program named uninst.exe, an unquoted
 * -f path gets quotes: the longest stretch after -f that names an
 * existing file and is followed by the end or by another switch.  Only
 * when that file's path has a blank (else the original already worked);
 * otherwise, and for any other program, the command is unchanged.
 * RC43 (owner, RC42 Sandbox: Presto! Mr. Photo's uninstall shortcut,
 * "-fC:\Program Files (x86)\...isu", failed until quoted by hand): the
 * shortcuts made through Wgrp95AddItemEx get the same quotes
 * (w_AddItemEx); a stretch ending in ".isu" counts as the log even if
 * it is not on disk yet. */
static int uninst_quote(LPCSTR app, LPCSTR cmd, char *out, size_t cap)
{
    char prog[MAX_PATH], path[MAX_PATH];
    const char *p, *f = NULL, *s, *e, *best = NULL, *isu = NULL;
    size_t n = 0, len;

    if (!cmd) return 0;
    p = cmd;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '"') {
        p++;
        while (*p && *p != '"' && n < sizeof prog - 1) prog[n++] = *p++;
        if (*p == '"') p++;
    } else {
        while (*p && *p != ' ' && *p != '\t' && n < sizeof prog - 1) prog[n++] = *p++;
    }
    prog[n] = '\0';
    if (app && *app) lstrcpynA(prog, app, sizeof prog);
    if (lstrcmpiA(base_name(prog), "uninst.exe") && lstrcmpiA(base_name(prog), "uninst"))
        return 0;

    for (; *p; p++)                     /* the first -f / /f switch */
        if ((p[0] == '-' || p[0] == '/') && (p[1] == 'f' || p[1] == 'F') &&
            p > cmd && (p[-1] == ' ' || p[-1] == '\t')) { f = p; break; }
    if (!f || f[2] == '"' || !f[2]) return 0;
    s = f + 2;

    for (e = s; ; e++) {                /* candidate ends: each blank, the end */
        if (*e && *e != ' ' && *e != '\t') continue;
        {
            const char *r = e;
            while (*r == ' ' || *r == '\t') r++;
            if ((!*r || *r == '-' || *r == '/') && (size_t)(e - s) < sizeof path) {
                DWORD a;
                memcpy(path, s, (size_t)(e - s));
                path[e - s] = '\0';
                a = GetFileAttributesA(path);
                if (a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY))
                    best = e;
                else if (!best && e - s > 4 && !lstrcmpiA(path + (e - s) - 4, ".isu"))
                    isu = e;
            }
        }
        if (!*e) break;
    }
    if (!best) best = isu;
    if (!best) return 0;
    for (e = s; e < best && *e != ' ' && *e != '\t'; e++) ;
    if (e == best) return 0;            /* no blank in it: nothing to fix */

    len = (size_t)(s - cmd) + 1 + (size_t)(best - s) + 1 + strlen(best);
    if (len + 1 > cap) return 0;
    memcpy(out, cmd, (size_t)(s - cmd));
    n = (size_t)(s - cmd);
    out[n++] = '"';
    memcpy(out + n, s, (size_t)(best - s));
    n += (size_t)(best - s);
    out[n++] = '"';
    strcpy(out + n, best);
    return 1;
}

/* Owner 2026-11-24 ("pull from the All Users program folder when Explorer
 * is invoked"): an explorer.exe started on a Windows 95 shell folder or the
 * user's Start menu opens the All Users folder the shortcuts are in
 * (w95dirs.h).  app / cmd as CreateProcessA takes them; 1: out holds the
 * new command line.  Any other program, or nothing mapped: 0. */
static int g_w95;
static int explorer_map(LPCSTR app, LPCSTR cmd, char *out, size_t cap)
{
    char prog[MAX_PATH];
    const char *p;
    size_t n = 0;
    if (!g_w95 || !cmd) return 0;
    p = cmd;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '"') { p++; while (*p && *p != '"' && n < sizeof prog - 1) prog[n++] = *p++; }
    else while (*p && *p != ' ' && *p != '\t' && n < sizeof prog - 1) prog[n++] = *p++;
    prog[n] = '\0';
    if (app && *app) lstrcpynA(prog, app, sizeof prog);
    if (lstrcmpiA(base_name(prog), "explorer.exe") && lstrcmpiA(base_name(prog), "explorer"))
        return 0;
    return w95dirs_map_args(cmd, out, cap);
}

/* ---- working folder of the programs setup starts ---------------------
 * PORT ADDITION (owner Sandbox SX, 2026-11-26: WorldNet's 7-Zip, Inno and
 * IExpress self-extractors left their temp folders behind, empty).  The
 * launcher starts the engine in the package folder (main.c, as the
 * original's WinExec did), and every program the engine starts inherits
 * that as its working folder unless the script gives another.  WorldNet's
 * script runs Program\Plugins\Cosmo\rsx\rsxsetup.exe (another installer)
 * that way.  A self-extractor deletes its folder once setup32.exe is
 * gone; the files go, but Windows keeps a folder that is some running
 * process's working folder, and the extractor does not retry.  pkghold.c
 * waits only for programs whose file is in the package or the private
 * folder.  So a program whose file is elsewhere, started with the package
 * folder (or the private folder, or one below either) as its working
 * folder, gets its own program's folder instead -- unless an argument
 * names a file that is there by a relative path (it may need it), or the
 * program cannot be found.  On Windows 95 the folder could be deleted all
 * the same (no such lock there), so nothing a program could see changes
 * but its current folder.  Everything else is as the script asked. */
static char g_wd_pkg[MAX_PATH];             /* long form, trailing '\' */
static char g_wd_priv[MAX_PATH];

static int wd_norm(const char *in, char *out, DWORD cap)
{
    char full[MAX_PATH];
    char *fp;
    DWORD n = GetFullPathNameA(in, sizeof full, full, &fp);
    if (!n || n >= sizeof full) return 0;
    n = GetLongPathNameA(full, out, cap);
    if (!n || n >= cap) lstrcpynA(out, full, (int)cap);
    n = (DWORD)strlen(out);
    if (n && out[n - 1] != '\\') {
        if (n + 1 >= cap) return 0;
        out[n] = '\\';
        out[n + 1] = '\0';
    }
    return 1;
}

static int wd_under(const char *dir, const char *root)
{
    size_t n = strlen(root);
    return n && strlen(dir) >= n && !_strnicmp(dir, root, n);
}

/* Package folder: IS3_X86_PKGDIR when a parent engine set it (a chained
 * script's engine, x86redir.c is_own_image), else the working folder the
 * engine was started in, the launcher's dir; set for the children.
 * Private folder: the engine image's own. */
static void wd_init(void)
{
    char b[MAX_PATH];
    char *s;
    DWORD n = GetEnvironmentVariableA("IS3_X86_PKGDIR", b, sizeof b);
    if (!(n && n < sizeof b)) {
        n = GetCurrentDirectoryA(sizeof b, b);
        if (!n || n >= sizeof b) return;
        SetEnvironmentVariableA("IS3_X86_PKGDIR", b);
    }
    if (!wd_norm(b, g_wd_pkg, sizeof g_wd_pkg)) g_wd_pkg[0] = '\0';
    n = GetModuleFileNameA(NULL, b, sizeof b);
    if (!n || n >= sizeof b || !(s = strrchr(b, '\\'))) return;
    s[1] = '\0';
    if (!wd_norm(b, g_wd_priv, sizeof g_wd_priv)) g_wd_priv[0] = '\0';
}

/* The program CreateProcessA / WinExec would run, as a full path, and
 * where its arguments start; 0 when it cannot be found. */
static int wd_program(LPCSTR app, LPCSTR cmd, char *full, DWORD cap, const char **args)
{
    char tok[MAX_PATH];
    const char *p, *q;
    char *fp;
    DWORD n;

    if (args) *args = "";
    if (app && *app) {
        n = SearchPathA(NULL, app, NULL, cap, full, &fp);
        if (args && cmd) {           /* cmd holds argv[0] as well */
            p = cmd;
            while (*p == ' ' || *p == '\t') p++;
            if (*p == '"') { p++; while (*p && *p != '"') p++; if (*p) p++; }
            else while (*p && *p != ' ' && *p != '\t') p++;
            *args = p;
        }
        return n && n < cap;
    }
    if (!cmd) return 0;
    p = cmd;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '"') {
        q = ++p;
        while (*q && *q != '"') q++;
        if ((size_t)(q - p) >= sizeof tok) return 0;
        memcpy(tok, p, (size_t)(q - p));
        tok[q - p] = '\0';
        if (args) *args = *q ? q + 1 : q;
        n = SearchPathA(NULL, tok, ".exe", cap, full, &fp);
        return n && n < cap;
    }
    /* Unquoted: each blank in turn ends the name, as CreateProcessA tries. */
    q = p;
    for (;;) {
        while (*q && *q != ' ' && *q != '\t') q++;
        if ((size_t)(q - p) >= sizeof tok) return 0;
        memcpy(tok, p, (size_t)(q - p));
        tok[q - p] = '\0';
        n = SearchPathA(NULL, tok, ".exe", cap, full, &fp);
        if (n && n < cap && !(GetFileAttributesA(full) & FILE_ATTRIBUTE_DIRECTORY)) {
            if (args) *args = q;
            return 1;
        }
        if (!*q) return 0;
        q++;
    }
}

/* 1 when an argument names something in dir by a relative path. */
static int wd_rel_arg(const char *args, const char *dir)
{
    char tok[MAX_PATH], path[2 * MAX_PATH];
    const char *p = args;
    size_t n;

    while (*p) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        n = 0;
        if (*p == '"') {
            p++;
            while (*p && *p != '"') { if (n < sizeof tok - 1) tok[n++] = *p; p++; }
            if (*p) p++;
        } else {
            while (*p && *p != ' ' && *p != '\t') { if (n < sizeof tok - 1) tok[n++] = *p; p++; }
        }
        tok[n] = '\0';
        if (!tok[0] || tok[0] == '\\' || tok[0] == '/' || (tok[0] && tok[1] == ':'))
            continue;                                       /* rooted, or a switch */
        if (strlen(dir) + strlen(tok) >= sizeof path) continue;
        lstrcpyA(path, dir);
        lstrcatA(path, tok);
        if (strchr(tok, '*') || strchr(tok, '?')) {
            WIN32_FIND_DATAA fd;
            HANDLE h = FindFirstFileA(path, &fd);
            if (h != INVALID_HANDLE_VALUE) { FindClose(h); return 1; }
        } else if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) {
            return 1;
        }
    }
    return 0;
}

/* 1 and out = the folder to start in instead of dir (NULL: the current
 * folder); 0: leave it. */
static int wd_move(LPCSTR app, LPCSTR cmd, LPCSTR dir, char *out, DWORD cap)
{
    char cur[MAX_PATH], prog[MAX_PATH], pdir[MAX_PATH];
    const char *args = "";
    char *s;

    if (!g_wd_pkg[0] && !g_wd_priv[0]) return 0;
    if (dir && *dir) {
        if (!wd_norm(dir, cur, sizeof cur)) return 0;
    } else {
        char b[MAX_PATH];
        DWORD n = GetCurrentDirectoryA(sizeof b, b);
        if (!n || n >= sizeof b || !wd_norm(b, cur, sizeof cur)) return 0;
    }
    if (!wd_under(cur, g_wd_pkg) && !wd_under(cur, g_wd_priv)) return 0;
    if (!wd_program(app, cmd, prog, sizeof prog, &args)) return 0;
    if (!(s = strrchr(prog, '\\'))) return 0;
    *s = '\0';
    if (!wd_norm(prog, pdir, sizeof pdir)) return 0;
    if (wd_under(pdir, g_wd_pkg) || wd_under(pdir, g_wd_priv)) return 0;
    if (wd_rel_arg(args, cur)) return 0;
    lstrcpynA(out, pdir, (int)cap);
    return 1;
}

/* CreateProcessA with the working folder decided above. */
static BOOL wd_create(LPCSTR app, LPSTR cmd, LPSECURITY_ATTRIBUTES pa,
                      LPSECURITY_ATTRIBUTES ta, BOOL inherit, DWORD flags,
                      LPVOID env, LPCSTR dir, LPSTARTUPINFOA si,
                      LPPROCESS_INFORMATION pi)
{
    char nd[MAX_PATH];
    if (wd_move(app, cmd, dir, nd, sizeof nd)) dir = nd;
    return real_CreateProcessA(app, cmd, pa, ta, inherit, flags, env, dir, si, pi);
}

/* WinExec has no folder of its own: the engine's is moved for the call. */
static UINT wd_winexec(LPCSTR cmd, UINT show)
{
    char nd[MAX_PATH], old[MAX_PATH];
    DWORD n;
    UINT r;
    if (!wd_move(NULL, cmd, NULL, nd, sizeof nd) ||
        !(n = GetCurrentDirectoryA(sizeof old, old)) || n >= sizeof old ||
        !SetCurrentDirectoryA(nd))
        return real_WinExec(cmd, show);
    r = real_WinExec(cmd, show);
    SetCurrentDirectoryA(old);
    return r;
}

static UINT WINAPI hook_WinExec(LPCSTR cmd, UINT show)
{
    char alt[2 * MAX_PATH + 8];
    char unq[1024], ex[1024];
    UINT r;
    if (explorer_map(NULL, cmd, ex, sizeof ex)) cmd = ex;
    if (uninst_quote(NULL, cmd, unq, sizeof unq)) return wd_winexec(unq, show);
    if (write_standin(NULL, cmd, alt, sizeof alt)) return wd_winexec(alt, show);
    if (winhelp_standin(NULL, cmd, alt, sizeof alt)) return wd_winexec(alt, show);
    g_back_to = GetForegroundWindow();
    r = wd_winexec(cmd, show);
#ifdef TB_DIAG
    {   /* XP x64 field round (2026-11-22): Full Tilt's "maxis.exe" at Finish */
        char cwd[MAX_PATH];
        DWORD e = GetLastError();
        if (!GetCurrentDirectoryA(sizeof cwd, cwd)) cwd[0] = 0;
        tb_log("WinExec \"%s\" show %u -> %u (error %lu), current folder \"%s\"",
               cmd ? cmd : "(null)", show, r, (unsigned long)e, cwd);
    }
#endif
    explorer_launched(cmd, r > 31);
    return r;
}

/* ---- chained scripts: the engine starting itself ---------------------
 * PORT DEVIATION (owner field report 2026-11-16: Rugrats Adventure
 * Game's QuickTime 3.0 script stops with Error 401, its Adobe Reader 3.01
 * script runs without the Windows 95 look).  A script that runs another
 * package's SETUP.INS (opcodes 0xE3 / 0xE4, "Loading external script")
 * has the engine start its own image again: CreateProcessA(NULL,
 * "<GetModuleFileNameA, short form> <args> -f<script> -ci") (v116
 * 0x4226C8..0x422866; path from 0x404BEF / 0x404C01).  Under the 16-bit
 * original that child ran on the same Windows as its parent; here it
 * would run without this DLL (no version answer, Program Files (x86),
 * look, uninstaller, ...).  So when the engine image starts its own
 * program, the child starts suspended, gets this DLL the way the launcher
 * gives it (LoadLibraryA in a remote thread; the IS3_X86_* variables are
 * inherited), and then runs.  It stays in the launcher's kill-on-close
 * job (inherited).  Any other launch is unchanged. */
static int is_own_image(LPCSTR app, LPCSTR cmd)
{
    char prog[MAX_PATH], self[MAX_PATH], shortp[MAX_PATH];
    const char *p;
    size_t n = 0;
    DWORD k;

    if (app && *app) {
        lstrcpynA(prog, app, sizeof prog);
    } else if (cmd) {
        p = cmd;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '"') {
            p++;
            while (*p && *p != '"' && n < sizeof prog - 1) prog[n++] = *p++;
        } else {
            while (*p && *p != ' ' && *p != '\t' && n < sizeof prog - 1) prog[n++] = *p++;
        }
        prog[n] = '\0';
    } else {
        return 0;
    }
    if (!prog[0]) return 0;
    k = GetModuleFileNameA(NULL, self, sizeof self);
    if (!k || k >= sizeof self) return 0;
    if (!lstrcmpiA(prog, self)) return 1;
    k = GetShortPathNameA(self, shortp, sizeof shortp);
    if (k && k < sizeof shortp && !lstrcmpiA(prog, shortp)) return 1;
    k = GetLongPathNameA(prog, shortp, sizeof shortp);
    return k && k < sizeof shortp && !lstrcmpiA(shortp, self);
}

static void inject_self(HANDLE process)
{
    char dll[MAX_PATH];
    DWORD k = GetModuleFileNameA(g_self, dll, sizeof dll);
    SIZE_T len, put = 0;
    LPVOID remote;
    HANDLE th;
    FARPROC ll = is3_export_addr(g_kernel32, "LoadLibraryA");   /* kexport.h: no shim thunk */

    if (!k || k >= sizeof dll || !ll) return;
    len = (SIZE_T)k + 1;
    remote = VirtualAllocEx(process, NULL, len, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote) return;
    if (WriteProcessMemory(process, remote, dll, len, &put) && put == len) {
        /* kernel32 is at the same address in every 32-bit process. */
        th = CreateRemoteThread(process, NULL, 0, (LPTHREAD_START_ROUTINE)ll, remote, 0, NULL);
        if (th) {
            if (WaitForSingleObject(th, 10000) != WAIT_OBJECT_0) {
                CloseHandle(th);
                return;                     /* still running: leave it its buffer */
            }
            CloseHandle(th);
        }
    }
    VirtualFreeEx(process, remote, 0, MEM_RELEASE);
}

static BOOL WINAPI hook_CreateProcessA(LPCSTR app, LPSTR cmd, LPSECURITY_ATTRIBUTES pa,
                                       LPSECURITY_ATTRIBUTES ta, BOOL inherit, DWORD flags,
                                       LPVOID env, LPCSTR dir, LPSTARTUPINFOA si,
                                       LPPROCESS_INFORMATION pi)
{
    char alt[2 * MAX_PATH + 8];
    char unq[1024], ex[1024];
    BOOL r;
    if (explorer_map(app, cmd, ex, sizeof ex)) cmd = ex;
    if (uninst_quote(app, cmd, unq, sizeof unq))
        return wd_create(app, unq, pa, ta, inherit, flags, env, dir, si, pi);
    if (cmd && write_standin(app, cmd, alt, sizeof alt))
        return wd_create(NULL, alt, pa, ta, inherit, flags, env, dir, si, pi);
    if (cmd && winhelp_standin(app, cmd, alt, sizeof alt))
        return wd_create(NULL, alt, pa, ta, inherit, flags, env, dir, si, pi);
    if (pi && is_own_image(app, cmd)) {
        r = real_CreateProcessA(app, cmd, pa, ta, inherit, flags | CREATE_SUSPENDED,
                                env, dir, si, pi);
        if (r) {
            inject_self(pi->hProcess);
            if (!(flags & CREATE_SUSPENDED)) ResumeThread(pi->hThread);
        }
        return r;
    }
    g_back_to = GetForegroundWindow();
    r = wd_create(app, cmd, pa, ta, inherit, flags, env, dir, si, pi);
    explorer_launched(app && *app ? app : cmd, r);
    return r;
}

static INT WINAPI w_CreateGroupEx(DWORD hwnd, LPCSTR grp, LPCSTR a2)
{
    INT r;
    grpfix_create st;
    grpfix_create_before(grp, &st);
    r = real_CreateGroupEx(hwnd, grp, a2);
    grpfix_create_after(&st);
    return r;
}

static INT WINAPI w_DeleteGroup(DWORD hwnd, LPCSTR grp)
{
    INT r;
    int existed = grpfix_delete_before(grp);
    r = real_DeleteGroup(hwnd, grp);
    grpfix_delete_after(grp, existed);
    return r;                       /* the script sees the real answer */
}

static BOOL WINAPI note_DeleteFileA(LPCSTR p)
{
    grpfix_note_delete(p, 0);
    return real_DeleteFileA(p);
}

static BOOL WINAPI note_RemoveDirectoryA(LPCSTR p)
{
    grpfix_note_delete(p, 1);
    return real_RemoveDirectoryA(p);
}

/* PORT DEVIATION (owner field round 2026-11-15).  Wgrp95AddItemEx splits
 * its command line into the shortcut's target and arguments at the
 * first blank, or at the closing quote when it starts with one (WUTL95i
 * 0x10003D83), then IShellLink::SetPath.  Two package scripts give it
 * what Windows 95 forgave and today's shell does not:
 *   - Presto! Mr. Photo: an unquoted target with blanks ("C:\Program
 *     Files (x86)\...\x.exe"): the link pointed at "C:\Program".  An
 *     unquoted command whose first word is no file but a longer prefix
 *     ending at a blank (or the end) is an existing file gets that
 *     prefix quoted.
 *   - iM1A2 Abrams: a bare "NOTEPAD.EXE <readme>": SetPath kept it
 *     relative and the shell resolved it against the Desktop.  A target
 *     with no folder is looked up the Windows 95 way (SearchPathA: the
 *     engine's folders, System, Windows, PATH) and written in full.
 * Anything else, and quoted commands, pass unchanged. */
static int is_plain_file(const char *p)
{
    DWORD a = GetFileAttributesA(p);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static LPCSTR shortcut_cmd(LPCSTR cmd, char *buf, size_t cap)
{
    char prog[MAX_PATH], found[MAX_PATH];
    const char *p, *rest;
    size_t n;

    if (!cmd || !*cmd || *cmd == '"' || *cmd == ' ') return cmd;
    for (p = cmd; *p && *p != ' '; p++) ;               /* the first word */
    n = (size_t)(p - cmd);
    if (n >= sizeof prog) return cmd;
    memcpy(prog, cmd, n);
    prog[n] = '\0';
    rest = p;

    if (!strchr(prog, '\\') && !strchr(prog, ':') && !strchr(prog, '/')) {
        DWORD k = SearchPathA(NULL, prog, ".exe", sizeof found, found, NULL);
        if (k == 0 || k >= sizeof found || !is_plain_file(found)) return cmd;
        if ((size_t)lstrlenA(found) + (size_t)lstrlenA(rest) + 3 > cap) return cmd;
        if (strchr(found, ' ')) wsprintfA(buf, "\"%s\"%s", found, rest);
        else wsprintfA(buf, "%s%s", found, rest);
        return buf;
    }
    if (is_plain_file(prog) || !*rest) return cmd;
    for (p = rest; ; p++) {                              /* longer prefixes */
        if (*p == ' ' || *p == '\0') {
            n = (size_t)(p - cmd);
            if (n < sizeof prog) {
                memcpy(prog, cmd, n);
                prog[n] = '\0';
                if (is_plain_file(prog)) {
                    if (n + (size_t)lstrlenA(p) + 3 > cap) return cmd;
                    wsprintfA(buf, "\"%s\"%s", prog, p);
                    return buf;
                }
            }
            if (!*p) break;
        }
    }
    return cmd;
}

/* RC46 (owner, 2026-11-21: "shortcuts that point to Winhelp.exe should be
 * automatically edited to WinHlp32.exe if an x64 OS is detected").  A
 * shortcut whose program is WINHELP.EXE (bare name or any path; IS332
 * sample TWO's and other scripts' help-file items) points at
 * %WINDIR%\winhlp32.exe with the same arguments, as the 11-18 launch
 * stand-in does (winhelp_standin: 64-bit Windows only, and only when
 * winhlp32.exe is there; 32-bit Windows keeps WINHELP.EXE, which it still
 * runs).  An icon taken from WINHELP.EXE comes from winhlp32.exe too (same
 * index), else the link would show a blank icon. */
static LPCSTR winhelp_icon(LPCSTR icon, char *buf, size_t cap)
{
    UINT k;
    if (!icon || !*icon || !os_is_64bit()) return icon;
    {
        char t[MAX_PATH];
        const char *leaf;
        lstrcpynA(t, icon[0] == '"' ? icon + 1 : icon, sizeof t);
        if (t[0] && t[lstrlenA(t) - 1] == '"') t[lstrlenA(t) - 1] = '\0';
        leaf = base_name(t);
        if (lstrcmpiA(leaf, "winhelp.exe") && lstrcmpiA(leaf, "winhelp")) return icon;
    }
    k = GetWindowsDirectoryA(buf, (UINT)cap);
    if (!k || k + 14 > cap) return icon;
    lstrcatA(buf, "\\winhlp32.exe");
    return GetFileAttributesA(buf) == INVALID_FILE_ATTRIBUTES ? icon : buf;
}

/* RC47 (owner, RC46 Sandbox B1 Z10: "put quotes around the path to the
 * hlp file, to make sure it opens without error"; WinHlp32 opened it
 * unquoted too).  For a shortcut winhelp_standin rewrote (cmd =
 * "<WINDIR>\winhlp32.exe" <args>), the help file in the arguments is
 * quoted: the token ending in ".hlp" (followed by the end or a blank).
 * Where it starts: the leftmost word start before it that, up to ".hlp",
 * names an existing file (the path may hold blanks; shortcuts are made
 * after the files are copied); else the leftmost word starting with a
 * drive ("X:") or "\\"; else the word right before.  Switches ("-n 3")
 * stay outside.  Arguments holding a quote already, or "file.hlp>window",
 * are left as they are.  1: out holds the quoted command. */
static int is_blank(char c) { return c == ' ' || c == '\t'; }

static int hlp_quote(const char *cmd, char *out, size_t cap)
{
    const char *a = cmd, *end = NULL, *st = NULL, *q;
    char path[MAX_PATH];
    DWORD at;
    if (*a == '"') { a = strchr(a + 1, '"'); if (!a) return 0; a++; }
    else while (*a && !is_blank(*a)) a++;
    if (strchr(a, '"')) return 0;
    for (q = a; *q; q++)
        if (!_strnicmp(q, ".hlp", 4) && (!q[4] || is_blank(q[4]))) { end = q + 4; break; }
    if (!end) return 0;
    for (q = a; q < end && !st; q++) {          /* an existing file, blanks and all */
        size_t n = (size_t)(end - q);
        if ((q > a && !is_blank(q[-1])) || is_blank(*q) || *q == '-' || *q == '/' ||
            n >= sizeof path)
            continue;
        memcpy(path, q, n);
        path[n] = '\0';
        at = GetFileAttributesA(path);
        if (at != INVALID_FILE_ATTRIBUTES && !(at & FILE_ATTRIBUTE_DIRECTORY)) st = q;
    }
    for (q = a; q < end && !st; q++)            /* a drive or UNC path */
        if ((q == a || is_blank(q[-1])) &&
            ((((*q | 0x20) >= 'a' && (*q | 0x20) <= 'z') && q[1] == ':') ||
             (q[0] == '\\' && q[1] == '\\')))
            st = q;
    if (!st) {                                  /* the word right before */
        for (st = end; st > a && !is_blank(st[-1]); st--) ;
        if (st == end) return 0;
    }
    if ((size_t)lstrlenA(cmd) + 3 > cap) return 0;
    memcpy(out, cmd, (size_t)(st - cmd));
    out[st - cmd] = '"';
    memcpy(out + (st - cmd) + 1, st, (size_t)(end - st));
    out[(end - cmd) + 1] = '"';
    lstrcpyA(out + (end - cmd) + 2, end);
    return 1;
}

/* Arguments: window, group, item name, command line, working folder,
 * icon file, icon index, hotkey, show command, (unused) -- WUTL95i
 * 0x100013A3 hands them to IShellLinkA SetPath / SetArguments,
 * SetWorkingDirectory, SetIconLocation, SetHotkey, SetShowCmd. */
static INT WINAPI w_AddItemEx(DWORD hwnd, LPCSTR grp, LPCSTR name,
                              LPCSTR cmd, LPCSTR wdir, LPCSTR icon, DWORD icon_ix,
                              LPCSTR hotkey, DWORD show, DWORD a9)
{
    INT r;
    grpfix_create st;
    char fixed[2 * MAX_PATH + 8], q[1024], wh[2 * MAX_PATH + 8], whq[2 * MAX_PATH + 12],
         whi[MAX_PATH];
    char doc[MAX_PATH], wexe[MAX_PATH + 16], wcmd[3 * MAX_PATH];
    LPCSTR c, noted;
    UINT wlen;
    int wd;
    if (!g_theme_only && winhelp_standin(NULL, cmd, wh, sizeof wh)) {       /* RC46 */
        cmd = hlp_quote(wh, whq, sizeof whq) ? whq : wh;                    /* RC47 */
        icon = winhelp_icon(icon, whi, sizeof whi);
    }
    /* RC52z16 (owner, Sandbox F C5: QuickTime 3.0's ReadMe shortcut is
     * "WRITE.EXE <readme.wri>", which Windows 11 24H2 no longer has; the
     * shell made it <Desktop>\WRITE.EXE): a shortcut that starts a missing
     * Write / WordPad on an existing file points at the file itself, so it
     * opens with whatever the file type is registered to, as the launch
     * stand-in does (write_standin).  An icon taken from the missing
     * program is dropped (the file type's own shows).  A Write that exists
     * (Windows 10 and older) keeps the shortcut as written.
     * RC52z18 (owner, 2026-11-26: "Use write.exe ... to be close to how it
     * originally made the shortcut"): a missing WRITE keeps Write as the
     * target, written in full as <Windows folder>\write.exe (owner: from
     * the system, never a fixed C:\WINDOWS: GetSystemWindowsDirectoryA is
     * %SystemRoot% on any drive, and unlike GetWindowsDirectoryA never a
     * per-user folder for a program that is not Terminal Server aware,
     * as the engine is not) (the bare name
     * is what the shell turned into <Desktop>\WRITE.EXE), with the document
     * quoted after it, and an icon from Write the same full path.  Where
     * Windows has no Write (11 24H2 and later) the shortcut is kept as the
     * script made it and opens nothing, by the owner's choice; the launch
     * stand-in above still opens the readme at Finish.  A missing WordPad
     * (never in the Windows folder) still points at the document. */
    wd = !g_theme_only && write_doc(NULL, cmd, doc + 1, sizeof doc - 2);
    noted = cmd;                        /* Apps details: never the document */
    if (wd && write_named(cmd) &&
        (wlen = GetSystemWindowsDirectoryA(wexe, MAX_PATH)) > 0 && wlen < MAX_PATH &&
        lstrlenA(wexe) + 11 + lstrlenA(doc + 1) + 4 < (int)sizeof wcmd) {
        if (wexe[wlen - 1] == '\\') wexe[--wlen] = '\0';
        lstrcatA(wexe, "\\write.exe");
        wsprintfA(wcmd, strchr(wexe, ' ') ? "\"%s\" \"%s\"" : "%s \"%s\"", wexe, doc + 1);
        c = wcmd;
        if (icon && icon[0] && write_gone(icon[0] == '"' ? icon + 1 : icon)) icon = wexe;
    } else if (wd) {
        int n = lstrlenA(doc + 1);
        doc[0] = '"';
        doc[n + 1] = '"';
        doc[n + 2] = '\0';
        c = doc;
        if (icon && icon[0] && write_gone(icon[0] == '"' ? icon + 1 : icon)) icon = "";
    } else {
        c = g_theme_only ? cmd : shortcut_cmd(cmd, fixed, sizeof fixed);
        if (!g_theme_only && uninst_quote(NULL, c, q, sizeof q)) c = q;    /* RC43 */
        noted = c;
    }
    grpfix_create_before(grp, &st);
    r = real_AddItemEx(hwnd, grp, name, c, wdir, icon, icon_ix, hotkey, show, a9);
    grpfix_create_after(&st);
    if (!g_theme_only) appsinfo_note_shortcut(noted, icon, (int)icon_ix, name);   /* Apps details */
    return r;
}

/* ---- program folder windows: one per folder, as on Windows 95 ---------
 * PORT FIX (owner, RC43 Sandbox 2R, Presto! Mr. Photo: "the Explorer view
 * for the start folder appeared twice at once, then a 3rd time after
 * exiting").  Scripts show the program folder through Wgrp95Show
 * (WUTL95i 0x100017B7): FindWindowA("CabinetWClass", <folder name>) and,
 * found, ShowWindow on it; only when none is found WinExec("explorer.exe
 * <folder>") (0x10001A06).  Windows 95's folder window was titled with
 * the folder's name alone, so a second Show found the first window.
 * Today's Explorer titles it "<name> - File Explorer" (host check
 * 2026-11-20), and a second explorer.exe <folder> opens a second window:
 * every Show made a new one.  In WUTL95's own imports:
 *   - FindWindowA: a CabinetWClass window titled "<name>" or
 *     "<name> - ..." counts as the folder's window when the exact title
 *     finds none;
 *   - WinExec("explorer.exe <folder>") for a folder started there in the
 *     last 5 s is not run again (its window may not be up yet: two Shows
 *     in a row); answered as started (33).
 * Anything else passes unchanged. */
typedef HWND (WINAPI *FindWindowA_t)(LPCSTR, LPCSTR);
static FindWindowA_t real_wutl_FindWindowA;
static void set_slot(FARPROC *slot, FARPROC to);
static struct { char path[MAX_PATH]; DWORD at; } g_fold[4];
static int g_fold_next;
static volatile LONG g_fold_found, g_fold_skipped;      /* harness */

typedef struct { const char *name; int n; HWND found; } cab_find;

static BOOL CALLBACK cab_enum(HWND h, LPARAM lp)
{
    cab_find *f = (cab_find *)lp;
    char cls[32], t[MAX_PATH + 64];
    if (!GetClassNameA(h, cls, sizeof cls) || lstrcmpiA(cls, "CabinetWClass")) return TRUE;
    t[0] = '\0';
    GetWindowTextA(h, t, sizeof t);            /* another process's: read directly */
    if (!lstrcmpiA(t, f->name) ||
        (CompareStringA(LOCALE_SYSTEM_DEFAULT, NORM_IGNORECASE, t, f->n, f->name, f->n) == CSTR_EQUAL &&
         t[f->n] == ' ' && t[f->n + 1] == '-' && t[f->n + 2] == ' ')) {
        f->found = h;
        return FALSE;
    }
    return TRUE;
}

static HWND WINAPI wutl_FindWindowA(LPCSTR cls, LPCSTR title)
{
    HWND h = real_wutl_FindWindowA ? real_wutl_FindWindowA(cls, title) : NULL;
    cab_find f;
    if (h || !cls || IS_INTRESOURCE(cls) || lstrcmpiA(cls, "CabinetWClass") || !title || !*title ||
        lstrlenA(title) > MAX_PATH)
        return h;
    f.name = title;
    f.n = lstrlenA(title);
    f.found = NULL;
    EnumWindows(cab_enum, (LPARAM)&f);
    if (f.found) {
        InterlockedIncrement(&g_fold_found);
        back_if_ours();                         /* Show brings it up: setup back after */
    }
    return f.found;
}

/* WUTL95's WinExec goes through wd_winexec too (owner Sandbox PW,
 * 2026-11-27, FR8: its Explorer folder window was started here with the
 * package folder inherited as its working folder, and kept a 7-Zip
 * extractor's temp folder from being removed). */
static UINT WINAPI wutl_WinExec(LPCSTR cmd, UINT show)
{
    char path[MAX_PATH], ex[1024];
    const char *p = cmd;
    int i, n;
    DWORD now = GetTickCount();
    if (!real_WinExec) return 0;
    if (explorer_map(NULL, cmd, ex, sizeof ex)) p = cmd = ex;   /* All Users (11-24) */
    if (!cmd || CompareStringA(LOCALE_SYSTEM_DEFAULT, NORM_IGNORECASE, cmd, 13,
                               "explorer.exe ", 13) != CSTR_EQUAL)
        return wd_winexec(cmd, show);
    for (p = cmd + 13; *p == ' '; p++) ;
    if (*p == '"') p++;
    lstrcpynA(path, p, sizeof path);
    for (n = lstrlenA(path); n > 0 && (path[n - 1] == ' ' || path[n - 1] == '"' ||
                                       path[n - 1] == '\\'); n--) path[n - 1] = '\0';
    if (!path[0]) return wd_winexec(cmd, show);
    for (i = 0; i < (int)(sizeof g_fold / sizeof g_fold[0]); i++)
        if (g_fold[i].path[0] && now - g_fold[i].at < 5000 && !lstrcmpiA(g_fold[i].path, path)) {
            InterlockedIncrement(&g_fold_skipped);
            return 33;                              /* started already: its window is coming */
        }
    lstrcpynA(g_fold[g_fold_next].path, path, MAX_PATH);
    g_fold[g_fold_next].at = now;
    g_fold_next = (g_fold_next + 1) % (int)(sizeof g_fold / sizeof g_fold[0]);
    back_if_ours();                             /* setup back once the folder is up (RC44) */
    return wd_winexec(cmd, show);
}

/* Owner 2026-11-24: WUTL95's own paths go to the All Users Start menu too.
 * Its program folder is CSIDL_COMMON_PROGRAMS on NT by default (3.00.x
 * WUTL95i 0x10001086, [0x10008048] = 1), CSIDL_PROGRAMS after
 * Wgrp95DefGroupType(PERSONAL); the 2.20.908 one (Abrams) reads the
 * user's Shell Folders "Programs" (0x100026B0) whenever Wgrp95Setup was
 * told it runs on the new shell.  Folders it makes go through the engine's
 * own calls (mapped by w95_wrap); here its direct ones: FindFirstFileA,
 * DeleteFileA, and MultiByteToWideChar, which turns the shortcut's path
 * into the wide string IPersistFile::Save takes. */
typedef int (WINAPI *MultiByteToWideChar_t)(UINT, DWORD, LPCSTR, int, LPWSTR, int);
static FindFirstFileA_t      wu_nx_FindFirstFileA;
static DeleteFileA_t         wu_nx_DeleteFileA;
static MultiByteToWideChar_t wu_nx_MultiByteToWideChar;

static HANDLE WINAPI wutl_FindFirstFileA(LPCSTR p, LPWIN32_FIND_DATAA fd)
{ char b[MAX_PATH]; return wu_nx_FindFirstFileA(w95dirs_map(p, b), fd); }
static BOOL WINAPI wutl_DeleteFileA(LPCSTR p)
{ char b[MAX_PATH]; return wu_nx_DeleteFileA(w95dirs_map(p, b)); }

static int WINAPI wutl_MultiByteToWideChar(UINT cp, DWORD fl, LPCSTR s, int n, LPWSTR w, int wn)
{
    char t[MAX_PATH], b[MAX_PATH];
    const char *m;
    int len, nul;
    if (!s || n == 0 || n < -1) return wu_nx_MultiByteToWideChar(cp, fl, s, n, w, wn);
    len = n == -1 ? lstrlenA(s) : n;
    nul = n != -1 && len > 0 && s[len - 1] == '\0';     /* the count holds the NUL */
    if (nul) len--;
    if (len < 4 || len >= (int)sizeof t) return wu_nx_MultiByteToWideChar(cp, fl, s, n, w, wn);
    memcpy(t, s, (size_t)len);
    t[len] = '\0';
    m = w95dirs_map(t, b);
    if (m == t) return wu_nx_MultiByteToWideChar(cp, fl, s, n, w, wn);
    return wu_nx_MultiByteToWideChar(cp, fl, m, n == -1 ? -1 : lstrlenA(m) + nul, w, wn);
}

/* WUTL95's own import slots for FindWindowA and WinExec (and the above). */
static void wutl_patch(HMODULE m)
{
    BYTE *base = (BYTE *)m;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)(void *)base;
    IMAGE_NT_HEADERS *nt;
    IMAGE_DATA_DIRECTORY *dd;
    IMAGE_IMPORT_DESCRIPTOR *imp;
    FARPROC fw = real_GetProcAddress(g_user32, "FindWindowA");
    FARPROC we = (FARPROC)(anyfn)real_WinExec;
    FARPROC ff = real_GetProcAddress(g_kernel32, "FindFirstFileA");
    FARPROC df = real_GetProcAddress(g_kernel32, "DeleteFileA");
    FARPROC mb = real_GetProcAddress(g_kernel32, "MultiByteToWideChar");

    if (g_theme_only || !m || dos->e_magic != IMAGE_DOS_SIGNATURE) return;
    nt = (IMAGE_NT_HEADERS *)(void *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return;
    dd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dd->VirtualAddress || !dd->Size) return;
    if (!real_wutl_FindWindowA) real_wutl_FindWindowA = (FindWindowA_t)(anyfn)fw;
    for (imp = (IMAGE_IMPORT_DESCRIPTOR *)(void *)(base + dd->VirtualAddress); imp->Name; imp++) {
        IMAGE_THUNK_DATA *iat = (IMAGE_THUNK_DATA *)(void *)(base + imp->FirstThunk);
        for (; iat->u1.Function; iat++) {
            FARPROC *slot = (FARPROC *)(void *)&iat->u1.Function;
            if (fw && *slot == fw) set_slot(slot, (FARPROC)(anyfn)wutl_FindWindowA);
            else if (we && *slot == we) set_slot(slot, (FARPROC)(anyfn)wutl_WinExec);
            else if (!g_w95) continue;
            else if (ff && *slot == ff) {
                wu_nx_FindFirstFileA = (FindFirstFileA_t)(anyfn)ff;
                set_slot(slot, (FARPROC)(anyfn)wutl_FindFirstFileA);
            } else if (df && *slot == df) {
                wu_nx_DeleteFileA = (DeleteFileA_t)(anyfn)df;
                set_slot(slot, (FARPROC)(anyfn)wutl_DeleteFileA);
            } else if (mb && *slot == mb) {
                wu_nx_MultiByteToWideChar = (MultiByteToWideChar_t)(anyfn)mb;
                set_slot(slot, (FARPROC)(anyfn)wutl_MultiByteToWideChar);
            }
        }
    }
}

/* ---- Apps details (appsinfo.c) ------------------------------------------
 * Owner request 2026-11-15.  Every engine (3.00.077 .. 3.00.116) creates
 * (3.00.077 one path level per call: see hook_RegCreateKeyExA)
 * its registry keys with ADVAPI32 RegCreateKeyExA: InstallationInfo's
 * Software\<company>\<product>\<version>, App Paths\<product key> and
 * DeinstallStart's Uninstall\<key> (v116 0x43D44A, 0x421F5B; FINDINGS
 * "Apps details").  The engine image's creates are noted; at its
 * ExitProcess the Uninstall keys get the values the engine never writes. */
typedef LONG (WINAPI *RegCreateKeyExA_t)(HKEY, LPCSTR, DWORD, LPSTR, DWORD, REGSAM,
                                         LPSECURITY_ATTRIBUTES, PHKEY, LPDWORD);
typedef VOID (WINAPI *ExitProcess_t)(UINT);
static RegCreateKeyExA_t real_RegCreateKeyExA;
static ExitProcess_t     real_ExitProcess;

/* Field round 2 (owner, 2026-11-15): Full Tilt's entry got no details.
 * 3.00.077's one RegCreateKeyExA (0x4495A8, in 0x4494F4) walks the path
 * a level at a time -- strtok on "\" (0x44E275), each level created under
 * the handle of the one before -- so the hook saw (HKLM, "Software"),
 * (hSoftware, "Microsoft"), ... and never "...\Uninstall\<key>".  So the
 * path behind every handle the engine's creates return is kept (until
 * its RegCloseKey), and a create under one is noted with its full path
 * from the predefined root. */
#define KP_MAX 32
typedef LONG (WINAPI *RegCloseKey_t)(HKEY);
static RegCloseKey_t real_RegCloseKey;
static struct { HKEY h, root; char path[512]; } g_kp[KP_MAX];
static CRITICAL_SECTION g_kp_cs;
static int g_kp_init;

static int kp_predefined(HKEY k)
{
    return k == HKEY_LOCAL_MACHINE || k == HKEY_CURRENT_USER ||
           k == HKEY_CLASSES_ROOT || k == HKEY_USERS;
}

static LONG WINAPI hook_RegCreateKeyExA(HKEY k, LPCSTR sub, DWORD res, LPSTR cls,
                                        DWORD opt, REGSAM sam, LPSECURITY_ATTRIBUTES sa,
                                        PHKEY out, LPDWORD disp)
{
    LONG r = real_RegCreateKeyExA(k, sub, res, cls, opt, sam, sa, out, disp);
    char full[512];
    HKEY root = NULL;
    int i, free_slot = -1;
    if (r != ERROR_SUCCESS || !sub || !g_kp_init) {
        if (r == ERROR_SUCCESS) appsinfo_note_key(k, sub);
        return r;
    }
    while (*sub == '\\') sub++;
    EnterCriticalSection(&g_kp_cs);
    if (kp_predefined(k)) {
        root = k;
        lstrcpynA(full, sub, sizeof full);
    } else {
        for (i = 0; i < KP_MAX; i++)
            if (g_kp[i].h && g_kp[i].h == k) {
                size_t a = strlen(g_kp[i].path), b = strlen(sub);
                if (a + 1 + b < sizeof full) {
                    root = g_kp[i].root;
                    memcpy(full, g_kp[i].path, a);
                    if (a && b) full[a++] = '\\';
                    memcpy(full + a, sub, b + 1);
                }
                break;
            }
    }
    if (root && out && *out && !kp_predefined(*out)) {
        for (i = 0; i < KP_MAX; i++) {
            if (g_kp[i].h == *out) { free_slot = i; break; }
            if (!g_kp[i].h && free_slot < 0) free_slot = i;
        }
        if (free_slot >= 0) {
            g_kp[free_slot].h = *out;
            g_kp[free_slot].root = root;
            lstrcpynA(g_kp[free_slot].path, full, sizeof g_kp[free_slot].path);
        }
    }
    LeaveCriticalSection(&g_kp_cs);
    if (root) appsinfo_note_key(root, full);
    else      appsinfo_note_key(k, sub);
    return r;
}

static LONG WINAPI hook_RegCloseKey(HKEY k)
{
    int i;
    if (g_kp_init && k) {
        EnterCriticalSection(&g_kp_cs);
        for (i = 0; i < KP_MAX; i++)
            if (g_kp[i].h == k) g_kp[i].h = NULL;
        LeaveCriticalSection(&g_kp_cs);
    }
    return real_RegCloseKey(k);
}

static VOID WINAPI hook_ExitProcess(UINT code)
{
    appsinfo_finish();
    real_ExitProcess(code);
}

/* The script's own restart (the engine's 0x412966 calls ExitWindowsEx;
 * UNINST.EXE through the look build too): the 4e (ii) shutdown block is
 * lifted first, so Windows' question to our own windows is answered yes. */
typedef BOOL (WINAPI *ExitWindowsEx_t)(UINT, DWORD);
static ExitWindowsEx_t real_ExitWindowsEx;

static BOOL WINAPI hook_ExitWindowsEx(UINT flags, DWORD reason)
{
    tbar_sd_lift();
    if (!real_ExitWindowsEx)
        real_ExitWindowsEx = (ExitWindowsEx_t)(anyfn)GetProcAddress(g_user32, "ExitWindowsEx");
    return real_ExitWindowsEx ? real_ExitWindowsEx(flags, reason) : FALSE;
}

static int is_wutl(LPCSTR name)
{
    const char *b, *s;
    if (!name || IS_INTRESOURCE(name)) return 0;
    for (b = s = name; *s; s++)
        if (*s == '\\' || *s == '/' || *s == ':') b = s + 1;
    return !lstrcmpiA(b, "_wutl95.dll") || !lstrcmpiA(b, "_wutl95");
}

/* ---- DirectX "installed" for EXCUSDLL.DLL checks -------------------- *
 * Owner decision 2026-11-12 (field report: Rugrats asks to install
 * DirectX 5 since the item 8 build).  The NT 4.0 answer sends Rugrats'
 * script down its Windows-95-era DirectX path.  Its DirectX helper is
 * EXCUSDLL.DLL from _SETUP32.LIB, which the script loads with UseDll
 * and calls through the engine's GetProcAddress:
 *   SetExCusData(0, ini, name)   stdcall, selects the utility by its
 *                                SETUP.INI section ("DirectX" /
 *                                "QuickTime"); order confirmed on the
 *                                real DLL 2026-11-12
 *   DetectUtilWithFeedBack(h)    stdcall; DirectX: 1 when the OS ships
 *                                DirectX (0x1000190A, real
 *                                GetVersionExA: 98+ or NT 4+), else
 *                                checks its DirectX 5 file/version
 *                                table (DDRAW.DLL 4.05.00.0155, ...):
 *                                1 = all present
 *   VerifyUtilityInstall(int *r) stdcall; DirectX: reads dxinst's result
 *                                file, *r = Result, returns *r >= 0
 * Measured 2026-11-12 on Windows 11, real DLL unhooked: DirectX
 * DetectUtilWithFeedBack already returns 1, so these wrappers only
 * guarantee the answer; if a script still offers DirectX,
 * the offer comes from its own version test, not from this DLL.
 * When the selected utility is DirectX, both answers are forced to
 * "installed" (1; *r = 0) for calls from the engine image, so the
 * script sees DirectX present whatever path led it there. */

static HMODULE g_excus;
static int     g_excus_dx;          /* last SetExCusData chose DirectX */

typedef INT (WINAPI *SetExCusData_t)(DWORD, DWORD, DWORD);
typedef INT (WINAPI *DetectUtil_t)(DWORD);
typedef INT (WINAPI *VerifyUtil_t)(INT *);
static SetExCusData_t real_SetExCusData;
static DetectUtil_t   real_DetectUtil;
static VerifyUtil_t   real_VerifyUtil;

static int is_excus(LPCSTR name)
{
    const char *b, *s;
    if (!name || IS_INTRESOURCE(name)) return 0;
    for (b = s = name; *s; s++)
        if (*s == '\\' || *s == '/' || *s == ':') b = s + 1;
    return !lstrcmpiA(b, "excusdll.dll") || !lstrcmpiA(b, "excusdll");
}

/* A stdcall argument that may be a string: is it "DirectX"? */
static int arg_is(DWORD a, const char *what)
{
    LPCSTR s = (LPCSTR)(ULONG_PTR)a;
    if (IS_INTRESOURCE(s) || IsBadStringPtrA(s, 64)) return 0;
    return !lstrcmpiA(s, what);
}

static INT WINAPI w_SetExCusData(DWORD a, DWORD b, DWORD c)
{
    if (arg_is(a, "DirectX") || arg_is(b, "DirectX") || arg_is(c, "DirectX"))
        g_excus_dx = 1;
    else if (arg_is(a, "QuickTime") || arg_is(b, "QuickTime") ||
             arg_is(c, "QuickTime"))
        g_excus_dx = 0;
    return real_SetExCusData(a, b, c);
}

static INT WINAPI w_DetectUtil(DWORD h)
{
    INT r = real_DetectUtil(h);
    return g_excus_dx ? 1 : r;
}

static INT WINAPI w_VerifyUtil(INT *res)
{
    INT r = real_VerifyUtil(res);
    if (g_excus_dx) {
        if (res) *res = 0;
        return 1;
    }
    return r;
}

static FARPROC excus_export(HMODULE m, LPCSTR name)
{
    FARPROC p = real_GetProcAddress(m, name);
    if (!p) return NULL;
    if (!lstrcmpA(name, "SetExCusData")) {
        real_SetExCusData = (SetExCusData_t)(anyfn)p;
        return (FARPROC)(anyfn)w_SetExCusData;
    }
    if (!lstrcmpA(name, "DetectUtilWithFeedBack")) {
        real_DetectUtil = (DetectUtil_t)(anyfn)p;
        return (FARPROC)(anyfn)w_DetectUtil;
    }
    if (!lstrcmpA(name, "VerifyUtilityInstall")) {
        real_VerifyUtil = (VerifyUtil_t)(anyfn)p;
        return (FARPROC)(anyfn)w_VerifyUtil;
    }
    return p;
}

static void patch_module(HMODULE m, int engine);

static int is_system_module(HMODULE m)
{
    char p[MAX_PATH];
    size_t k = strlen(g_sysroot);
    if (m == g_self) return 1;
    if (!GetModuleFileNameA(m, p, sizeof p)) return 1;
    return k && CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, p, (int)k,
                               g_sysroot, (int)k) == CSTR_EQUAL;
}

static HMODULE WINAPI hook_LoadLibraryA(LPCSTR name)
{
    HMODULE m;
    if (g_theme_only) {
        m = real_LoadLibraryA(name);
        if (m && !is_system_module(m)) patch_module(m, 0);
        return m;
    }
    if (is_bwcc(name)) return bwcc_load();
    if (is_mywav_name(name) && (m = real_LoadLibraryA(name)) != NULL) {
        g_mywav = m;
        track_module(m);
        return m;
    }
    if (is_dsetup(name) || is_mywav(name))
        return g_self;                  /* pinned in init(), FreeLibrary-safe */
#ifdef TB_DIAG
    {   /* 2026-12-02 (owner: PRG_REQ's first click "briefly froze"): who holds it */
        DWORD t0 = GetTickCount(), t1, t2;
        tb_log("XR LoadLibraryA \"%s\" ...", name ? name : "(null)");
        m = real_LoadLibraryA(name);
        t1 = GetTickCount();
        if (m && !is_system_module(m)) track_module(m);
        if (m && is_excus(name)) g_excus = m;
        if (m && is_wutl(name)) g_wutl = m;
        if (m && !is_system_module(m)) patch_module(m, 0);
        if (m && m == g_wutl) wutl_patch(m);
        t2 = GetTickCount();
        tb_log("XR LoadLibraryA \"%s\" -> %p: load %lu ms, our patching %lu ms", name ? name : "(null)",
               (void *)m, (unsigned long)(t1 - t0), (unsigned long)(t2 - t1));
        return m;
    }
#endif
    m = real_LoadLibraryA(name);
    if (m && !is_system_module(m)) track_module(m);
    if (m && is_excus(name)) g_excus = m;
    if (m && is_wutl(name)) g_wutl = m;
    if (m && !is_system_module(m)) patch_module(m, 0);
    if (m && m == g_wutl) wutl_patch(m);        /* folder windows (RC44) */
    return m;
}

static HMODULE WINAPI hook_LoadLibraryExA(LPCSTR name, HANDLE f, DWORD fl)
{
    HMODULE m;
    if (g_theme_only) {
        m = real_LoadLibraryExA(name, f, fl);
        if (m && !(fl & (LOAD_LIBRARY_AS_DATAFILE | DONT_RESOLVE_DLL_REFERENCES)) &&
            !is_system_module(m))
            patch_module(m, 0);
        return m;
    }
    if (is_bwcc(name) && !(fl & (LOAD_LIBRARY_AS_DATAFILE | DONT_RESOLVE_DLL_REFERENCES)))
        return bwcc_load();
    if (is_mywav_name(name) && (m = real_LoadLibraryExA(name, f, fl)) != NULL) {
        if (!(fl & (LOAD_LIBRARY_AS_DATAFILE | DONT_RESOLVE_DLL_REFERENCES))) g_mywav = m;
        track_module(m);
        return m;
    }
    if ((is_dsetup(name) || is_mywav(name)) &&
        !(fl & (LOAD_LIBRARY_AS_DATAFILE | DONT_RESOLVE_DLL_REFERENCES)))
        return g_self;
    m = real_LoadLibraryExA(name, f, fl);
    if (m && !(fl & (LOAD_LIBRARY_AS_DATAFILE | DONT_RESOLVE_DLL_REFERENCES)) &&
        !is_system_module(m))
        track_module(m);
    if (m && is_excus(name) &&
        !(fl & (LOAD_LIBRARY_AS_DATAFILE | DONT_RESOLVE_DLL_REFERENCES)))
        g_excus = m;
    if (m && is_wutl(name)) g_wutl = m;
    if (m && !(fl & (LOAD_LIBRARY_AS_DATAFILE | DONT_RESOLVE_DLL_REFERENCES)) &&
        !is_system_module(m))
        patch_module(m, 0);
    if (m && m == g_wutl && !(fl & (LOAD_LIBRARY_AS_DATAFILE | DONT_RESOLVE_DLL_REFERENCES)))
        wutl_patch(m);                          /* folder windows (RC44) */
    return m;
}

static FARPROC hook_for(const char *name, int engine);

/* ---- self-registering Windows' own components --------------------------
 * PORT DEVIATION (owner field round 2026-11-15, InstallShield Express 2:
 * "The following file(s) failed to Self Register: ...\redist\
 * OLEPRO32.DLL").  The engine self-registers a file by LoadLibrary +
 * GetProcAddress("DllRegisterServer") (ISX 2's 3.00.111, strings at
 * 0x953E8).  Packages of the time carried their own copies of Windows'
 * OLE files; today those are Windows components whose registry keys
 * belong to TrustedInstaller, so registering the old copy is refused
 * even elevated -- and on Windows 95, where it worked, it pointed the
 * system's classes at that copy.  When the engine image asks a module
 * for DllRegisterServer or DllUnregisterServer and a file of the same
 * name in the system folder is owned by TrustedInstaller (a Windows
 * component), it gets a function that reports success and changes
 * nothing.  Every other module registers as before; on XP (no
 * TrustedInstaller) nothing changes. */
static HRESULT WINAPI os_reg_stub(void) { return S_OK; }

static int os_component(HMODULE m)
{
    char mod[MAX_PATH], sys[MAX_PATH + 16], acct[64], dom[64];
    const char *leaf;
    PSID owner = NULL;
    PSECURITY_DESCRIPTOR sd = NULL;
    DWORD an = sizeof acct, dn = sizeof dom, k;
    SID_NAME_USE use;
    int r = 0;

    k = GetModuleFileNameA(m, mod, sizeof mod);
    if (k == 0 || k >= sizeof mod) return 0;
    leaf = base_name(mod);
    k = GetSystemDirectoryA(sys, MAX_PATH);
    if (k == 0 || k >= MAX_PATH || (size_t)k + 1 + strlen(leaf) >= sizeof sys) return 0;
    lstrcatA(sys, "\\");
    lstrcatA(sys, leaf);
    if (GetFileAttributesA(sys) == INVALID_FILE_ATTRIBUTES) return 0;
    if (GetNamedSecurityInfoA(sys, SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION, &owner,
                              NULL, NULL, NULL, &sd) != ERROR_SUCCESS)
        return 0;
    if (owner && LookupAccountSidA(NULL, owner, acct, &an, dom, &dn, &use))
        r = !lstrcmpiA(acct, "TrustedInstaller");
    if (sd) LocalFree(sd);
    return r;
}

static FARPROC fr_proc(HMODULE m, LPCSTR name);

static FARPROC WINAPI hook_GetProcAddress(HMODULE m, LPCSTR name)
{
    if (m && !IS_INTRESOURCE(name) && in_engine(__builtin_return_address(0))) {
        FARPROC f = fr_proc(m, name);          /* script font calls (WOW64) */
        if (f) return f;
    }
    if (!g_theme_only && m && !IS_INTRESOURCE(name) &&
        (!lstrcmpA(name, "DllRegisterServer") || !lstrcmpA(name, "DllUnregisterServer")) &&
        in_engine(__builtin_return_address(0)) && os_component(m)) {
        FARPROC real = real_GetProcAddress(m, name);
        if (real) return (FARPROC)(anyfn)os_reg_stub;    /* Windows' own: leave it be */
    }
    if (m == g_self && g_self)
        return IS_INTRESOURCE(name) ? NULL : stub_export(name);
    if (g_mywav && m == g_mywav)
        return IS_INTRESOURCE(name) ? NULL : mywav_export(name);
    if (g_wutl && m == g_wutl && !IS_INTRESOURCE(name)) {
        FARPROC p = real_GetProcAddress(m, name);
        if (p && !lstrcmpA(name, "Wgrp95DeleteGroup")) {
            real_DeleteGroup = (DeleteGroup_t)(anyfn)p;
            return (FARPROC)(anyfn)w_DeleteGroup;
        }
        if (p && !lstrcmpA(name, "Wgrp95AddItemEx")) {
            real_AddItemEx = (AddItemEx_t)(anyfn)p;
            return (FARPROC)(anyfn)w_AddItemEx;
        }
        if (p && !lstrcmpA(name, "Wgrp95CreateGroupEx")) {
            real_CreateGroupEx = (CreateGroupEx_t)(anyfn)p;
            return (FARPROC)(anyfn)w_CreateGroupEx;
        }
        return p;
    }
    if (g_excus && m == g_excus && !IS_INTRESOURCE(name) &&
        in_engine(__builtin_return_address(0)))
        return excus_export(m, name);
    if ((m == g_user32 || m == g_kernel32 || (g_comdlg32 && m == g_comdlg32) ||
         (g_version && m == g_version)) &&
        !IS_INTRESOURCE(name)) {
        /* Version hooks only for lookups made by the engine image itself
         * (v3.00.061 fetches GetVersionExA this way, 0x404993). */
        FARPROC h = hook_for(name, in_engine(__builtin_return_address(0)));
        if (h) return h;
    }
    return real_GetProcAddress(m, name);
}

/* ---- Windows 95 shell folders (w95dirs.c) -------------------------- *
 * Owner request 2026-11-12.  The engine image's path-taking file calls
 * get <WINDIR>\Desktop, <WINDIR>\Start Menu and <drive>\My Documents
 * rewritten to the All Users folders, then go on to whatever hook the
 * rest of this file chose for that name (or the real function). */
typedef BOOL  (WINAPI *SetCurrentDirectoryA_t)(LPCSTR);
typedef BOOL  (WINAPI *SetFileAttributesA_t)(LPCSTR, DWORD);
typedef BOOL  (WINAPI *MoveFileA_t)(LPCSTR, LPCSTR);
typedef BOOL  (WINAPI *MoveFileExA_t)(LPCSTR, LPCSTR, DWORD);

static CreateFileA_t          nx_CreateFileA;
static OpenFile_t             nx_OpenFile;
static FindFirstFileA_t       nx_FindFirstFileA;
static GetFileAttributesA_t   nx_GetFileAttributesA;
static SetFileAttributesA_t   nx_SetFileAttributesA;
static CreateDirectoryA_t     nx_CreateDirectoryA;
static RemoveDirectoryA_t     nx_RemoveDirectoryA;
static SetCurrentDirectoryA_t nx_SetCurrentDirectoryA;
static DeleteFileA_t          nx_DeleteFileA;
static MoveFileA_t            nx_MoveFileA;
static MoveFileExA_t          nx_MoveFileExA;

/* ---- deletes that follow no user-made junction (security) ---------- *
 * Security review 2026-11-27 (owner: "apply fixes to the uninstaller too
 * and engine fixes").  The engine (an uninstall script's DeleteFile /
 * RemoveDirectory) and UNINST.EXE (the files and folders in its log) run
 * elevated and delete by path.  In an install folder an unelevated
 * program can write (C:\GAMES inherits "Modify" for every user from C:\),
 * a folder on the way can be swapped for a junction between the log
 * being written and the uninstall, and the elevated delete would land in
 * the junction's target (System32, say).  So before such a call goes on,
 * the parent folder of the target is pinned by a handle that does not
 * share delete -- it and every folder above it can then not be renamed or
 * replaced until the call returns -- and its real path must be the one
 * named, or every reparse point on the way must belong to Administrators,
 * SYSTEM or TrustedInstaller (Windows' own compatibility junctions, such
 * as C:\Documents and Settings, which no user can retarget).  The target
 * itself may be a junction or link: deleting one removes only the link.
 * Refused: the call fails with ERROR_ACCESS_DENIED, nothing deleted.  XP
 * (no unelevated program below the engine, no GetFinalPathNameByHandle):
 * unchecked, as before. */
typedef DWORD (WINAPI *sd_gfpnbh_t)(HANDLE, LPSTR, DWORD, DWORD);
static sd_gfpnbh_t sd_gfpnbh;
static LONG        sd_init;

/* the owner of the object at path is Administrators, SYSTEM or
 * TrustedInstaller (the object itself, not a junction's target) */
static int sd_admin_owned(const char *path)
{
    static SID_IDENTIFIER_AUTHORITY nt = { SECURITY_NT_AUTHORITY };
    PSID owner = NULL, sid = NULL;
    PSECURITY_DESCRIPTOR sd = NULL;
    HANDLE h;
    int ok = 0;
    h = CreateFileA(path, READ_CONTROL, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                    NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT,
                    NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    if (GetSecurityInfo(h, SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION, &owner, NULL, NULL,
                        NULL, &sd) == ERROR_SUCCESS && owner) {
        if (AllocateAndInitializeSid(&nt, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS,
                                     0, 0, 0, 0, 0, 0, &sid)) {
            ok = EqualSid(owner, sid);
            FreeSid(sid);
        }
        if (!ok && AllocateAndInitializeSid(&nt, 1, SECURITY_LOCAL_SYSTEM_RID,
                                            0, 0, 0, 0, 0, 0, 0, &sid)) {
            ok = EqualSid(owner, sid);
            FreeSid(sid);
        }
        if (!ok && AllocateAndInitializeSid(&nt, 6, 80 /* SECURITY_SERVICE_ID_BASE_RID */,
                                            956008885, 3418522649u, 1831038044, 1853292631,
                                            2271478464u, 0, 0, &sid)) {      /* TrustedInstaller */
            ok = EqualSid(owner, sid);
            FreeSid(sid);
        }
    }
    if (sd) LocalFree(sd);
    CloseHandle(h);
    return ok;
}

/* every reparse point among the folders of dir (a full path) belongs to
 * an administrator account */
static int sd_chain_admin(const char *dir)
{
    char pre[MAX_PATH];
    size_t i, n = strlen(dir);
    DWORD a;
    if (n >= sizeof pre) return 0;
    for (i = 3; i <= n; i++) {                         /* after "C:\" */
        if (i < n && dir[i] != '\\') continue;
        memcpy(pre, dir, i);
        pre[i] = '\0';
        a = GetFileAttributesA(pre);
        if (a == INVALID_FILE_ATTRIBUTES) return 0;
        if ((a & FILE_ATTRIBUTE_REPARSE_POINT) && !sd_admin_owned(pre)) return 0;
    }
    return 1;
}

/* *pin: the parent folder of path, pinned; 1 if the call may go on.
 * Not checked (XP, a relative or odd path, a parent that will not open):
 * 1 with *pin INVALID_HANDLE_VALUE, the call behaves as without us. */
static int sd_begin(const char *path, HANDLE *pin)
{
    char full[MAX_PATH], lng[MAX_PATH], fin[MAX_PATH + 16];
    const char *f;
    char *slash;
    DWORD n;
    *pin = INVALID_HANDLE_VALUE;
    if (!InterlockedExchange(&sd_init, 1))
        sd_gfpnbh = (sd_gfpnbh_t)(anyfn)GetProcAddress(g_kernel32, "GetFinalPathNameByHandleA");
    if (!sd_gfpnbh || !path || !path[0]) return 1;
    n = GetFullPathNameA(path, sizeof full, full, NULL);
    if (!n || n >= sizeof full) return 1;
    while (n > 3 && full[n - 1] == '\\') full[--n] = '\0';
    slash = strrchr(full, '\\');
    if (!slash || slash - full < 2) return 1;
    if (slash - full == 2) slash[1] = '\0'; else *slash = '\0';   /* the parent */
    /* FILE_LIST_DIRECTORY (2026-11-27 night): a handle with
     * FILE_READ_ATTRIBUTES alone takes no part in sharing checks, so the
     * parent itself could still be renamed and replaced by a junction
     * between the check below and the delete (host test; tempdir.c). */
    *pin = CreateFileA(full, FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES | SYNCHRONIZE,
                       FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                       FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if (*pin == INVALID_HANDLE_VALUE) return 1;        /* the call reports what is wrong */
    n = sd_gfpnbh(*pin, fin, sizeof fin, 0);
    if (!n || n >= sizeof fin) goto refuse;
    f = fin;
    if (!strncmp(f, "\\\\?\\UNC\\", 8)) { f += 6; fin[6] = '\\'; }   /* \\server\share */
    else if (!strncmp(f, "\\\\?\\", 4)) f += 4;
    n = GetLongPathNameA(full, lng, sizeof lng);
    if (!n || n >= sizeof lng) lstrcpynA(lng, full, sizeof lng);
    if (!lstrcmpiA(f, lng) || sd_chain_admin(lng)) return 1;
refuse:
    CloseHandle(*pin);
    *pin = INVALID_HANDLE_VALUE;
    SetLastError(ERROR_ACCESS_DENIED);
    return 0;
}

static void sd_end(HANDLE pin)
{
    DWORD e = GetLastError();
    if (pin != INVALID_HANDLE_VALUE) CloseHandle(pin);
    SetLastError(e);
}

static BOOL sd_DeleteFileA(const char *p)
{
    HANDLE pin;
    BOOL r;
    if (!sd_begin(p, &pin)) return FALSE;
    r = nx_DeleteFileA(p);
    sd_end(pin);
    return r;
}

static BOOL sd_RemoveDirectoryA(const char *p)
{
    HANDLE pin;
    BOOL r;
    if (!sd_begin(p, &pin)) return FALSE;
    r = nx_RemoveDirectoryA(p);
    sd_end(pin);
    return r;
}

/* RC52s (rollback.c): each file and folder the engine creates that was not
 * there before is noted, undone if Windows ends it during its copy.
 * GetFileAttributesA here is this DLL's own import (not the engine's). */
static int rb_exists(const char *p)
{
    return p && GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES;
}

static HANDLE WINAPI rd_CreateFileA(LPCSTR p, DWORD a, DWORD s,
                                    LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD f, HANDLE t)
{
    char b[MAX_PATH];
    const char *m = w95dirs_map(p, b);
    int creates = c == CREATE_NEW || c == CREATE_ALWAYS || c == OPEN_ALWAYS;
    int had = creates ? rb_exists(m) : 1;
    HANDLE h = nx_CreateFileA(m, a, s, sa, c, f, t);
    if (h != INVALID_HANDLE_VALUE && !had) {
        DWORD e = GetLastError();
        rb_note_file_h(m, h);                         /* identity from the handle */
        SetLastError(e);
    }
    return h;
}
static HFILE WINAPI rd_OpenFile(LPCSTR p, LPOFSTRUCT o, UINT st)
{
    char b[MAX_PATH];
    const char *m = w95dirs_map(p, b);
    int had = (st & OF_CREATE) ? rb_exists(m) : 1;
    HFILE h = nx_OpenFile(m, o, st);
    if (h != HFILE_ERROR && !had && o) {
        DWORD e = GetLastError();
        rb_note_file_h(o->szPathName[0] ? o->szPathName : m, (HANDLE)(INT_PTR)h);
        SetLastError(e);
    }
    return h;
}
static HANDLE WINAPI rd_FindFirstFileA(LPCSTR p, LPWIN32_FIND_DATAA fd)
{ char b[MAX_PATH]; return nx_FindFirstFileA(w95dirs_map(p, b), fd); }
static DWORD WINAPI rd_GetFileAttributesA(LPCSTR p)
{ char b[MAX_PATH]; return nx_GetFileAttributesA(w95dirs_map(p, b)); }
static BOOL WINAPI rd_SetFileAttributesA(LPCSTR p, DWORD a)
{ char b[MAX_PATH]; return nx_SetFileAttributesA(w95dirs_map(p, b), a); }
/* Owner 2026-11-24 ("make sure no user specific copies of folders are
 * present"): a folder made for the user's Start menu goes to All Users,
 * and an empty per-user one of the same path (an earlier install's, made
 * before this mapping) is removed; RemoveDirectoryA takes only an empty
 * folder, so nothing with contents is touched. */
typedef BOOL (WINAPI *SHGetSpecialFolderPathA_t)(HWND, LPSTR, int, BOOL);

/* 1: p is a folder strictly under the user's Programs folder and not its
 * Startup folder (shell folders themselves are never removed). */
static int user_program_folder(LPCSTR p)
{
    static SHGetSpecialFolderPathA_t sp;
    char l[MAX_PATH], progs[MAX_PATH], start[MAX_PATH];
    DWORD k = GetLongPathNameA(p, l, sizeof l);
    int n;
    if (!k || k >= sizeof l) return 0;
    if (!sp) {
        HMODULE sh = LoadLibraryA("shell32.dll");
        if (sh) sp = (SHGetSpecialFolderPathA_t)(anyfn)GetProcAddress(sh, "SHGetSpecialFolderPathA");
        if (!sp) return 0;
    }
    if (!sp(NULL, progs, 0x02, FALSE) || !sp(NULL, start, 0x07, FALSE)) return 0;
    n = lstrlenA(progs);
    while (k > 3 && (l[k - 1] == '\\' || l[k - 1] == '/')) l[--k] = '\0';
    if ((int)k <= n + 1 || l[n] != '\\' ||
        CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, l, n, progs, n) != CSTR_EQUAL)
        return 0;
    return lstrcmpiA(l, start) != 0;
}

static BOOL WINAPI rd_CreateDirectoryA(LPCSTR p, LPSECURITY_ATTRIBUTES sa)
{
    char b[MAX_PATH], u[MAX_PATH];
    BOOL r = nx_CreateDirectoryA(w95dirs_map(p, b), sa);
    if (r) {
        DWORD e = GetLastError();
        rb_note_dir(w95dirs_map(p, b));                /* RC52s */
        SetLastError(e);
    }
    if (w95dirs_map_user(p, u) != p) {
        DWORD e = GetLastError();
        /* pinned, no junction followed: the user's Start menu is theirs
         * to change under the elevated engine (security review 2026-11-27) */
        if (user_program_folder(p)) grpfix_rm_empty(p);   /* unmapped */
        SetLastError(e);
    }
    return r;
}
static BOOL WINAPI rd_RemoveDirectoryA(LPCSTR p)
{ char b[MAX_PATH]; return sd_RemoveDirectoryA(w95dirs_map(p, b)); }
static BOOL WINAPI rd_SetCurrentDirectoryA(LPCSTR p)
{ char b[MAX_PATH]; return nx_SetCurrentDirectoryA(w95dirs_map(p, b)); }
static BOOL WINAPI rd_DeleteFileA(LPCSTR p)
{ char b[MAX_PATH]; return sd_DeleteFileA(w95dirs_map(p, b)); }
static BOOL WINAPI rd_MoveFileA(LPCSTR p, LPCSTR q)
{
    char b[MAX_PATH], c[MAX_PATH];
    const char *d = w95dirs_map(q, c);
    int had = rb_exists(d);
    BOOL r = nx_MoveFileA(w95dirs_map(p, b), d);
    if (r && !had) {                                  /* RC52s: a new name */
        DWORD e = GetLastError();
        rb_note_file(d, 0);
        SetLastError(e);
    }
    return r;
}
static BOOL WINAPI rd_MoveFileExA(LPCSTR p, LPCSTR q, DWORD f)
{
    char b[MAX_PATH], c[MAX_PATH];
    const char *d = q ? w95dirs_map(q, c) : NULL;
    int had = d ? rb_exists(d) : 1;
    BOOL r = nx_MoveFileExA(w95dirs_map(p, b), d, f);
    if (r && !had && !(f & MOVEFILE_DELAY_UNTIL_REBOOT)) {
        DWORD e = GetLastError();
        rb_note_file(d, 0);
        SetLastError(e);
    }
    return r;
}

/* name's rd_ hook, its next link set to inner (or the real function). */
static FARPROC w95_wrap(const char *name, FARPROC inner)
{
#define W95(fn, T) \
    if (!lstrcmpA(name, #fn)) { \
        FARPROC r = inner ? inner : GetProcAddress(g_kernel32, #fn); \
        if (!r) return NULL; \
        nx_##fn = (T)(anyfn)r; \
        return (FARPROC)(anyfn)rd_##fn; \
    }
    W95(CreateFileA, CreateFileA_t)
    W95(OpenFile, OpenFile_t)
    W95(FindFirstFileA, FindFirstFileA_t)
    W95(GetFileAttributesA, GetFileAttributesA_t)
    W95(SetFileAttributesA, SetFileAttributesA_t)
    W95(CreateDirectoryA, CreateDirectoryA_t)
    W95(RemoveDirectoryA, RemoveDirectoryA_t)
    W95(SetCurrentDirectoryA, SetCurrentDirectoryA_t)
    W95(DeleteFileA, DeleteFileA_t)
    W95(MoveFileA, MoveFileA_t)
    W95(MoveFileExA, MoveFileExA_t)
#undef W95
    return NULL;
}

/* UNINST.EXE (theme-only build), owner 2026-11-24: an install made through
 * the engine above has its Start menu folders and shortcuts in All Users,
 * while the unInstaller may look for them where the log or its own lookup
 * says: <WINDIR>\Start Menu, or the user's Start menu (a group logged
 * "personal" -> CSIDL_PROGRAMS, 0x40653F).  Here a path is rewritten only
 * when the call fails with "not found" as given and the All Users path
 * exists, so anything really installed per-user (another setup's) is
 * still found where it is and removed there first. */
static int uf_missing(void)
{
    DWORD e = GetLastError();
    return e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND;
}

/* The mapped path when it differs from p and exists (its folder, for a
 * search pattern); else NULL. */
static const char *uf_alt(const char *p, char *b, int pattern)
{
    const char *m = w95dirs_map(p, b);
    char d[MAX_PATH];
    char *s;
    DWORD a;
    if (m == p) return NULL;
    lstrcpynA(d, m, sizeof d);
    if (pattern && (s = strrchr(d, '\\')) != NULL) *s = '\0';
    a = nx_GetFileAttributesA ? nx_GetFileAttributesA(d) : GetFileAttributesA(d);
    return a == INVALID_FILE_ATTRIBUTES ? NULL : m;
}

static HANDLE WINAPI uf_FindFirstFileA(LPCSTR p, LPWIN32_FIND_DATAA fd)
{
    char b[MAX_PATH];
    const char *m;
    HANDLE h = nx_FindFirstFileA(p, fd);
    if (h == INVALID_HANDLE_VALUE && uf_missing() && (m = uf_alt(p, b, 1)) != NULL)
        h = nx_FindFirstFileA(m, fd);
    return h;
}
static DWORD WINAPI uf_GetFileAttributesA(LPCSTR p)
{
    char b[MAX_PATH];
    const char *m;
    DWORD a = nx_GetFileAttributesA(p);
    if (a == INVALID_FILE_ATTRIBUTES && uf_missing() && (m = uf_alt(p, b, 0)) != NULL)
        a = nx_GetFileAttributesA(m);
    return a;
}
static BOOL WINAPI uf_SetFileAttributesA(LPCSTR p, DWORD at)
{
    char b[MAX_PATH];
    const char *m;
    BOOL r = nx_SetFileAttributesA(p, at);
    if (!r && uf_missing() && (m = uf_alt(p, b, 0)) != NULL) r = nx_SetFileAttributesA(m, at);
    return r;
}
static BOOL WINAPI uf_DeleteFileA(LPCSTR p)
{
    char b[MAX_PATH];
    const char *m;
    BOOL r = sd_DeleteFileA(p);
    if (!r && uf_missing() && (m = uf_alt(p, b, 0)) != NULL) r = sd_DeleteFileA(m);
    return r;
}
static BOOL WINAPI uf_RemoveDirectoryA(LPCSTR p)
{
    char b[MAX_PATH];
    const char *m;
    BOOL r = sd_RemoveDirectoryA(p);
    if (!r && uf_missing() && (m = uf_alt(p, b, 0)) != NULL) r = sd_RemoveDirectoryA(m);
    return r;
}

/* The delete guard on its own, when no folder mapping is installed. */
static BOOL WINAPI sdw_DeleteFileA(LPCSTR p) { return sd_DeleteFileA(p); }
static BOOL WINAPI sdw_RemoveDirectoryA(LPCSTR p) { return sd_RemoveDirectoryA(p); }

static FARPROC sd_wrap(const char *name, FARPROC inner)
{
#define SDW(fn, T) \
    if (!lstrcmpA(name, #fn)) { \
        FARPROC r = inner ? inner : GetProcAddress(g_kernel32, #fn); \
        if (!r) return NULL; \
        nx_##fn = (T)(anyfn)r; \
        return (FARPROC)(anyfn)sdw_##fn; \
    }
    SDW(DeleteFileA, DeleteFileA_t)
    SDW(RemoveDirectoryA, RemoveDirectoryA_t)
#undef SDW
    return NULL;
}

static FARPROC uf_wrap(const char *name, FARPROC inner)
{
#define UF(fn, T) \
    if (!lstrcmpA(name, #fn)) { \
        FARPROC r = inner ? inner : GetProcAddress(g_kernel32, #fn); \
        if (!r) return NULL; \
        nx_##fn = (T)(anyfn)r; \
        return (FARPROC)(anyfn)uf_##fn; \
    }
    UF(FindFirstFileA, FindFirstFileA_t)
    UF(GetFileAttributesA, GetFileAttributesA_t)
    UF(SetFileAttributesA, SetFileAttributesA_t)
    UF(DeleteFileA, DeleteFileA_t)
    UF(RemoveDirectoryA, RemoveDirectoryA_t)
#undef UF
    return NULL;
}

/* ---- the engine's window-creating calls ---------------------------- *
 * The engine image's CreateWindowExA, dialog, MessageBoxA and file-dialog
 * calls are wrapped for the Windows 95 look (below).  From 2026-11-12 they
 * also ran in a Common Controls v6 activation context (RT_MANIFEST 7902,
 * the engine's visual styles); owner decision 2026-11-14: dropped, along
 * with theme.manifest, now that the About box and the message boxes take
 * the Windows 95 look too.  The engine's controls are user32's classic
 * ones, as on Windows 95. */
typedef HWND (WINAPI *CreateWindowExA_t)(DWORD, LPCSTR, LPCSTR, DWORD, int, int,
                                          int, int, HWND, HMENU, HINSTANCE, LPVOID);
static CreateWindowExA_t            tx_CreateWindowExA;
static CreateDialogParamA_t         tx_CreateDialogParamA;
static DialogBoxParamA_t            tx_DialogBoxParamA;
static CreateDialogIndirectParamA_t tx_CreateDialogIndirectParamA;
static DialogBoxIndirectParamA_t    tx_DialogBoxIndirectParamA;
static MessageBoxA_t                tx_MessageBoxA;
static GetFileNameA_t               tx_GetOpenFileNameA, tx_GetSaveFileNameA;
typedef BOOL (WINAPI *EndDialog_t)(HWND, INT_PTR);
typedef BOOL (WINAPI *DestroyWindow_t)(HWND);
typedef BOOL (WINAPI *ShowWindow_t)(HWND, int);
typedef VOID (WINAPI *PostQuitMessage_t)(int);
static EndDialog_t                  tx_EndDialog;
static DestroyWindow_t              tx_DestroyWindow;
static ShowWindow_t                 tx_ShowWindow;
static PostQuitMessage_t            tx_PostQuitMessage;

/* ---- the "Setup" status window: Windows 95 caption and gray -------- *
 * PORT DEVIATION (owner request 2026-11-13), cosmetic.  The engine's
 * captioned status window -- _ISRES.DLL DIALOG 10303 / 10313: a child
 * dialog with a caption ("Setup"), the two text lines 1400 / 1450, the
 * bar placeholder 1500 (replaced by ISBarCls, v104 0x45DD5F) and Cancel
 * -- is drawn on current Windows with the classic caption in today's
 * system colors (pale blue, dark text) and the near-white face.  It
 * gets the Windows 95 look: a solid navy #000080 caption with its text
 * in white, in the system caption font (always the active color: a
 * captioned child is normally drawn inactive), and a #C0C0C0 background
 * behind the dialog and its static texts.  The captionless variants
 * (10301 / 10302 / 10311 / 10312, WS_CHILD | DS_SETFONT) get the gray
 * background only (owner, same day).  The Cancel button and the bar are
 * left alone (owner).  Recognized by its shape: WS_CHILD, controls 1400,
 * 1450 and 1500 (the wizard dialogs are handled further down). */
#define STAT_PROP "IS3X86_StatusProc"
static HWND g_status_wnd;                /* the recognized "Setup" status window, or NULL */
static HBRUSH g_navy_brush;
static BOOL CALLBACK btn_hook_one(HWND c, LPARAM l);
static void dlg_frame_draw(HWND h);
static void untheme(HWND h);

static HBRUSH grey_brush(void)
{
    if (!g_vbar_brush) g_vbar_brush = CreateSolidBrush(RGB(0xC0, 0xC0, 0xC0));
    return g_vbar_brush;
}

/* Overpaint the caption strip: from the frame's inner edge to the line
 * above the client area -- navy, the small icon (system menu), the white
 * title and the caption buttons (cap_buttons, Windows 95 faces).  Used by
 * the status windows and every captioned child window the engine
 * creates (ISTWinCls, owner 2026-11-13). */
static int cap_buttons(HWND h, HDC dc, const RECT *wr, const RECT *cap);

static void stat_caption(HWND h)
{
    RECT wr, cap, sep;
    POINT o = { 0, 0 };
    HDC dc;
    NONCLIENTMETRICSA ncm;
    HFONT font = NULL, old = NULL;
    char text[128];
    int bx, top, len, left_btn;
    LONG st = GetWindowLongA(h, GWL_STYLE), ex = GetWindowLongA(h, GWL_EXSTYLE);

    if (w95_prop_get(h, W95_FRAME_PROP)) return;  /* w95box owns the frame */
    if (!GetWindowRect(h, &wr) || !ClientToScreen(h, &o)) return;
    bx  = o.x - wr.left;                     /* frame width, all sides */
    top = o.y - wr.top;                      /* frame + caption height */
    SetRect(&cap, bx, bx, (wr.right - wr.left) - bx, top - 1);
    if (cap.bottom <= cap.top || cap.right <= cap.left) return;
    if (!g_navy_brush) g_navy_brush = CreateSolidBrush(RGB(0x00, 0x00, 0x80));
    if (!g_navy_brush || !(dc = GetWindowDC(h))) return;
    FillRect(dc, &cap, g_navy_brush);
    sep = cap; sep.top = cap.bottom; sep.bottom = cap.bottom + 1;   /* line under it */
    if (grey_brush()) FillRect(dc, &sep, grey_brush());

    left_btn = cap_buttons(h, dc, &wr, &cap);
    if (left_btn > cap.left) cap.right = left_btn - 2;

    if ((st & WS_SYSMENU) && !(ex & (WS_EX_TOOLWINDOW | WS_EX_DLGMODALFRAME))) {
        HICON ic = (HICON)SendMessageA(h, WM_GETICON, ICON_SMALL, 0);
        int sz = GetSystemMetrics(SM_CXSMICON), ch = cap.bottom - cap.top;
        if (w95_icon_injected(ic)) ic = NULL;           /* given for the thumbnail only */
        if (!ic) ic = (HICON)SendMessageA(h, WM_GETICON, ICON_BIG, 0);
        if (w95_icon_injected(ic)) ic = NULL;
        if (!ic) ic = (HICON)GetClassLongPtrA(h, GCLP_HICONSM);
        if (w95_icon_placeholder(ic)) ic = NULL;        /* the thumbnail's placeholder */
        if (!ic) ic = (HICON)GetClassLongPtrA(h, GCLP_HICON);
        if (w95_icon_placeholder(ic)) ic = NULL;
        if (!ic) ic = LoadIconA(NULL, (LPCSTR)IDI_APPLICATION);
        if (sz > ch - 2) sz = ch - 2;
        if (ic && sz > 0)
            DrawIconEx(dc, cap.left + 2, cap.top + (ch - sz) / 2, ic, sz, sz, 0, NULL, DI_NORMAL);
        cap.left += sz + 2;
    }

    /* Bold MS Sans Serif 8 as Windows 95 (owner, 2026-11-15); a tool
     * window keeps the system's small caption font. */
    memset(&ncm, 0, sizeof ncm);
    ncm.cbSize = sizeof ncm;
    if ((ex & WS_EX_TOOLWINDOW) && SystemParametersInfoA(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0))
        font = CreateFontIndirectA(&ncm.lfSmCaptionFont);
    if (font) old = (HFONT)SelectObject(dc, font);
    else if (w95_caption_font()) old = (HFONT)SelectObject(dc, w95_caption_font());
    len = GetWindowTextA(h, text, sizeof text);
    if (len > 0 && cap.right > cap.left) {
        cap.left += 3;
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(0xFF, 0xFF, 0xFF));
        DrawTextA(dc, text, len, &cap,
                  DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX | DT_END_ELLIPSIS);
    }
    if (old) SelectObject(dc, old);
    if (font) DeleteObject(font);
    ReleaseDC(h, dc);
}

static LRESULT CALLBACK stat_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    WNDPROC prev = (WNDPROC)(ULONG_PTR)w95_prop_get(h, STAT_PROP);
    LRESULT r;

    if (!prev) return DefWindowProcA(h, m, w, l);
    switch (m) {
    case WM_CTLCOLORDLG:
        return (LRESULT)grey_brush();
    case WM_CTLCOLORSTATIC:
        (void)CallWindowProcA(prev, h, m, w, l);   /* the engine's text color */
        SetBkColor((HDC)w, RGB(0xC0, 0xC0, 0xC0));
        return (LRESULT)grey_brush();
    case WM_CTLCOLORBTN:
        /* Cancel's corners (a themed button filled them with this brush
         * while the engine had visual styles). */
        (void)CallWindowProcA(prev, h, m, w, l);
        btn_hook_one((HWND)l, 0);
        SetBkColor((HDC)w, RGB(0xC0, 0xC0, 0xC0));
        return (LRESULT)grey_brush();
    case WM_NCPAINT:
    case WM_NCACTIVATE:
    case WM_SETTEXT:
        r = CallWindowProcA(prev, h, m, w, l);
        dlg_frame_draw(h);
        if ((GetWindowLongA(h, GWL_STYLE) & WS_CAPTION) == WS_CAPTION)
            stat_caption(h);
        return r;
    case WM_NCDESTROY:
        r = CallWindowProcA(prev, h, m, w, l);
        w95_prop_del(h, STAT_PROP);
        if (g_status_wnd == h) g_status_wnd = NULL;
        return r;
    }
    return CallWindowProcA(prev, h, m, w, l);
}

static void maybe_status(HWND h)
{
    LONG s;
    WNDPROC prev;

    if (!h || !IsWindow(h) || w95_prop_get(h, STAT_PROP)) return;
    s = GetWindowLongA(h, GWL_STYLE);
    if (!(s & WS_CHILD) || !GetDlgItem(h, 1400) || !GetDlgItem(h, 1450) || !GetDlgItem(h, 1500) ||
        !grey_brush())
        return;
    prev = (WNDPROC)GetWindowLongPtrA(h, GWLP_WNDPROC);
    if (!prev || !w95_prop_set(h, STAT_PROP, (HANDLE)(ULONG_PTR)prev)) return;
    SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)stat_proc);
    g_status_wnd = h;                             /* cover_closing: a prompt mid-transfer */
    untheme(h);                                   /* classic caption, no hover fades */
    EnumChildWindows(h, btn_hook_one, 0);         /* Cancel, Windows 95 face */
    SetWindowPos(h, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                 SWP_NOACTIVATE | SWP_FRAMECHANGED);
    w95_frame_hook_child(h);                      /* captioned: Windows 95 caption height */
    InvalidateRect(h, NULL, TRUE);
}

/* The status dialogs are classic (owner, 2026-11-13: "ignore the
 * manifest"; the engine has no visual styles since 2026-11-14), so
 * their Cancel button and texts are the classic user32 controls, as on Windows 95.  They are
 * recognized before creation from the template: WS_CHILD and controls
 * 1400, 1450 and 1500 (DLGTEMPLATE or DLGTEMPLATEEX).
 *
 * Wizard dialogs, same day (owner): every top-level dialog of the default
 * dialog class -- _ISRES.DLL's wizard pages, "Exit Setup" (10300), the
 * disk / disk-space / read-only prompts, a package's _ISUSER.DLL pages --
 * is also answered #C0C0C0 for
 * WM_CTLCOLORDLG / STATIC / BTN when its own dialog procedure returns
 * no brush (a procedure that colors itself keeps its colors).  Since
 * 2026-11-14 (owner) that includes the engine image's own About box
 * (DIALOG 10106), which was left themed before; message boxes have their
 * own path (th_MessageBoxA).  Left alone: dialogs with a custom class
 * (BWCC's BorDlg, its own runtime), Explorer-style file pickers, and the
 * DWM title bars.  None of it under High Contrast. */
#define TM_STATUS  1
#define TM_CLASSIC 2

static const WORD *sz_or_ord(const WORD *p)
{
    if (*p == 0xFFFF) return p + 2;
    while (*p) p++;
    return p + 1;
}

static int tmpl_kind(const void *t)
{
    const WORD *p = (const WORD *)t;
    int ex, n, i, seen = 0, plain;
    DWORD style;

    if (!t) return 0;
    ex = p[0] == 1 && p[1] == 0xFFFF;
    if (ex) {                         /* ver, sig, helpID, exStyle, style, cDlgItems */
        style = *(const DWORD *)(const void *)(p + 6);
        n = p[8];
        p += 13;                      /* + x, y, cx, cy */
    } else {                          /* style, exStyle, cdit, x, y, cx, cy */
        style = *(const DWORD *)(const void *)p;
        n = p[4];
        p += 9;
    }
    p = sz_or_ord(p);                 /* menu */
    plain = *p == 0;                  /* default dialog class */
    if (!(style & WS_CHILD))
        return plain ? TM_CLASSIC : 0;
    if (n < 3 || n > 64) return 0;
    p = sz_or_ord(p);                 /* class */
    p = sz_or_ord(p);                 /* title */
    if (style & DS_SETFONT) {
        p += ex ? 3 : 1;              /* point size [, weight, italic + charset] */
        p = sz_or_ord(p);             /* face name */
    }
    for (i = 0; i < n; i++) {
        DWORD id;
        p = (const WORD *)(((ULONG_PTR)p + 3) & ~(ULONG_PTR)3);
        if (ex) { id = *(const DWORD *)(const void *)(p + 10); p += 12; }
        else    { id = p[8];                                   p += 9;  }
        if (id == 1400) seen |= 1;
        else if (id == 1450) seen |= 2;
        else if (id == 1500) seen |= 4;
        p = sz_or_ord(p);             /* class */
        p = sz_or_ord(p);             /* title */
        /* creation data: the size counts its own WORD in DLGTEMPLATE only */
        if (ex)      p = (const WORD *)(const void *)((const BYTE *)(p + 1) + *p);
        else if (*p) p = (const WORD *)(const void *)((const BYTE *)p + *p);
        else         p++;
    }
    return seen == 7 ? TM_STATUS : 0;
}

/* What to do with a dialog about to be created from module i.  Every
 * module alike since 2026-11-14 (the engine image's About box, DIALOG
 * 10106, was left themed before). */
static int dlg_kind(HINSTANCE i, const void *t)
{
    (void)i;
    if (!classic_ok()) return 0;
    return tmpl_kind(t);
}

static int res_kind(HINSTANCE i, LPCSTR n)
{
    HRSRC r = FindResourceA(i, n, (LPCSTR)RT_DIALOG);
    HGLOBAL g = r ? LoadResource(i, r) : NULL;
    return g ? dlg_kind(i, LockResource(g)) : 0;
}

/* Wizard dialogs: the engine's DLGPROC is wrapped.  The wrapper learns
 * the real procedure from g_grey_next on the dialog's first message
 * (WM_SETFONT / WM_INITDIALOG arrive inside the create call, before any
 * other dialog can be made) and keeps it in a window property. */
#define GREY_PROP "IS3X86_GreyDlgProc"
static DLGPROC g_grey_next;

/* Push buttons in those dialogs: drawn the Windows 95 way by w95box.c
 * (w95_btn_hook; moved there 2026-11-14 so the launcher shares it). */
#define BTN_PROP    W95_BTN_PROP
#define hline       w95_hline
#define vline       w95_vline
#define frame1      w95_frame1
#define btn_is_push w95_btn_is_push

/* ---- Windows 95 frames, edges, scroll bars and combo buttons --------
 * Owner, 2026-11-13: "extend the Win95 controls to the scrollbar across
 * the board", and the faint white outline on the captionless message
 * dialog (_ISRES 12012, WS_POPUP | WS_DLGFRAME).  user32 draws dialog
 * frames, sunken control edges, window scroll bars and combo buttons
 * itself, from today's system colors, so in the gray dialogs they are
 * drawn again on top, the Windows 95 way, after user32 has drawn them:
 *   dialog frame   #C0C0C0 / black, white / #808080, #C0C0C0 band
 *   sunken edge    #808080 / white, black / #C0C0C0
 *   scroll arrows  raised like a button, black glyph (pressed: flat
 *                  #808080 frame, glyph moved; disabled: embossed)
 *   thumb          raised; track: white / #C0C0C0 dither (pressed part
 *                  inverted: black / #3F3F3F, as user32 InvertRect did)
 * Scroll bar state comes from GetScrollBarInfo; user32 also draws the bars
 * straight to the screen (scrolling, list changes), so they are drawn
 * again after the messages that can change them. */
#define CTL_PROP  "IS3X86_CtlProc"
#define CTL_CACHE "IS3X86_CtlSbi"
#define CMB_PROP  "IS3X86_CmbProc"
#define DLGW_PROP "IS3X86_DlgWnd"

/* The gray control whose own procedure ctl_proc is running (the selection
 * highlight, see hl_GetSysColor), on that thread. */
static HWND  g_hl_ctl;
static DWORD g_hl_tid;
/* A gray old-style file dialog is running on this thread (comdlg32 maps
 * its folder / drive bitmaps' background to the highlight at set-up). */
static int   g_hl_ofn;
static DWORD g_hl_ofn_tid;

static const COLORREF c95_white = RGB(0xFF, 0xFF, 0xFF), c95_face = RGB(0xC0, 0xC0, 0xC0),
                      c95_dark = RGB(0x80, 0x80, 0x80), c95_black = RGB(0, 0, 0);

static void fill_c(HDC dc, const RECT *r, COLORREF c)
{
    HBRUSH b;
    if (r->right <= r->left || r->bottom <= r->top) return;
    if ((b = CreateSolidBrush(c)) != NULL) { FillRect(dc, r, b); DeleteObject(b); }
}

/* 8x8 dither in two colors (the Windows 95 scroll bar track). */
static void fill_dither(HDC dc, const RECT *r, COLORREF a, COLORREF b)
{
    static const WORD pat[8] = { 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA };
    HBITMAP bm;
    HBRUSH br;
    COLORREF ot, ob;
    if (r->right <= r->left || r->bottom <= r->top) return;
    if (!(bm = CreateBitmap(8, 8, 1, 1, pat))) return;
    if ((br = CreatePatternBrush(bm)) != NULL) {
        ot = SetTextColor(dc, a);
        ob = SetBkColor(dc, b);
        FillRect(dc, r, br);
        SetTextColor(dc, ot);
        SetBkColor(dc, ob);
        DeleteObject(br);
    }
    DeleteObject(bm);
}

static void raised95(HDC dc, RECT r)
{
    fill_c(dc, &r, c95_face);
    frame1(dc, &r, c95_face, c95_black);
    frame1(dc, &r, c95_white, c95_dark);
}

/* Triangle glyph: dir 0 up, 1 down, 2 left, 3 right. */
static void glyph95(HDC dc, const RECT *r, int dir, int pushed, int off)
{
    int w = r->right - r->left, h = r->bottom - r->top;
    int n = (w < h ? w : h) / 4, i, cx, cy, pass;
    if (n < 2) n = 2;
    for (pass = off ? 0 : 1; pass < 2; pass++) {
        COLORREF c = pass ? (off ? c95_dark : c95_black) : c95_white;
        int d = (pass ? 0 : 1) + (pushed ? 1 : 0);
        cx = r->left + w / 2 + d;
        cy = r->top + h / 2 + d;
        for (i = 0; i < n; i++) {
            int k = dir == 0 || dir == 2 ? i : n - 1 - i;    /* half-width of row i */
            if (dir < 2) hline(dc, cx - k, cx + k + 1, cy - n / 2 + i, c);
            else         vline(dc, cx - n / 2 + i, cy - k, cy + k + 1, c);
        }
    }
}

static void arrow95(HDC dc, const RECT *r, int dir, DWORD state, int off)
{
    RECT a = *r;
    int pushed = (state & STATE_SYSTEM_PRESSED) != 0;
    if (pushed) {
        fill_c(dc, &a, c95_face);
        frame1(dc, &a, c95_dark, c95_dark);
    } else {
        raised95(dc, a);
    }
    glyph95(dc, r, dir, pushed, off || (state & STATE_SYSTEM_UNAVAILABLE));
}

/* Caption button glyphs: 0 close, 1 minimize, 2 maximize, 3 restore. */
static void box95(HDC dc, int x, int y, int w, int h, COLORREF c)
{
    hline(dc, x, x + w, y, c);              /* top, two pixels */
    hline(dc, x, x + w, y + 1, c);
    hline(dc, x, x + w, y + h - 1, c);
    vline(dc, x, y, y + h, c);
    vline(dc, x + w - 1, y, y + h, c);
}

static void capglyph95(HDC dc, const RECT *r, int kind, int pushed, int off)
{
    int w = r->right - r->left, h = r->bottom - r->top;
    int n = (w < h ? w : h) - 6, pass, i;
    if (n < 4) n = 4;
    for (pass = off ? 0 : 1; pass < 2; pass++) {
        COLORREF c = pass ? (off ? c95_dark : c95_black) : c95_white;
        int d = (pass ? 0 : 1) + (pushed ? 1 : 0);
        int x0 = r->left + (w - n) / 2 + d, y0 = r->top + (h - n) / 2 + d;
        switch (kind) {
        case 0:                                         /* X, two pixels wide */
            for (i = 0; i < n - 1; i++) {
                hline(dc, x0 + i, x0 + i + 2, y0 + i, c);
                hline(dc, x0 + n - 2 - i, x0 + n - i, y0 + i, c);
            }
            break;
        case 1:                                         /* bar at the bottom */
            hline(dc, x0, x0 + n - 1, y0 + n - 2, c);
            hline(dc, x0, x0 + n - 1, y0 + n - 1, c);
            break;
        case 2:
            box95(dc, x0, y0, n, n - 1, c);
            break;
        default: {                                      /* two boxes */
            int m = n - 3;
            RECT in;
            box95(dc, x0 + 3, y0, m, m - 1, c);
            SetRect(&in, x0 + 1, y0 + 4, x0 + m - 1, y0 + 3 + m - 1);
            if (pass) fill_c(dc, &in, c95_face);
            box95(dc, x0, y0 + 3, m, m - 1, c);
            break;
        }
        }
    }
}

/* Win32 TITLEBARINFOEX (Vista+; the headers here target XP). */
typedef struct { DWORD cbSize; RECT rcTitleBar; DWORD rgstate[6]; RECT rgrect[6]; } tbix_t;
#ifndef WM_GETTITLEBARINFOEX
#define WM_GETTITLEBARINFOEX 0x033F
#endif

/* Draw the caption buttons; returns the left edge of the leftmost one
 * (window coordinates), or 0 when there are none. */
static int cap_buttons(HWND h, HDC dc, const RECT *wr, const RECT *cap)
{
    static const int idx[3] = { 5, 3, 2 };               /* close, maximize, minimize */
    LONG st = GetWindowLongA(h, GWL_STYLE);
    tbix_t t;
    RECT b[3];
    DWORD s[3];
    int k, left = 0, have = 0;

    if (!(st & WS_SYSMENU)) return 0;
    memset(&t, 0, sizeof t);
    t.cbSize = sizeof t;
    if (SendMessageA(h, WM_GETTITLEBARINFOEX, 0, (LPARAM)&t) && !IsRectEmpty(&t.rgrect[5])) {
        for (k = 0; k < 3; k++) {
            b[k] = t.rgrect[idx[k]];
            OffsetRect(&b[k], -wr->left, -wr->top);
            s[k] = t.rgstate[idx[k]];
        }
        have = 1;
    }
    if (!have) {                                          /* XP: classic metrics */
        int bw = GetSystemMetrics(SM_CXSIZE) - 2, bh = GetSystemMetrics(SM_CYSIZE) - 4;
        int y = cap->top + (cap->bottom - cap->top - bh) / 2, mm = st & (WS_MINIMIZEBOX | WS_MAXIMIZEBOX);
        SetRect(&b[0], cap->right - 2 - bw, y, cap->right - 2, y + bh);
        SetRect(&b[1], b[0].left - 2 - bw, y, b[0].left - 2, y + bh);
        SetRect(&b[2], b[1].left - bw, y, b[1].left, y + bh);
        s[0] = 0;
        s[1] = !mm ? STATE_SYSTEM_INVISIBLE : (st & WS_MAXIMIZEBOX) ? 0 : STATE_SYSTEM_UNAVAILABLE;
        s[2] = !mm ? STATE_SYSTEM_INVISIBLE : (st & WS_MINIMIZEBOX) ? 0 : STATE_SYSTEM_UNAVAILABLE;
    }
    for (k = 0; k < 3; k++) {
        int pushed, off, kind;
        RECT r = b[k];
        if ((s[k] & STATE_SYSTEM_INVISIBLE) || IsRectEmpty(&r)) continue;
        pushed = (s[k] & STATE_SYSTEM_PRESSED) != 0;
        off = (s[k] & STATE_SYSTEM_UNAVAILABLE) != 0;
        kind = k == 0 ? 0 : k == 1 ? (IsZoomed(h) ? 3 : 2) : (IsIconic(h) ? 3 : 1);
        if (pushed) {
            fill_c(dc, &r, c95_face);
            frame1(dc, &r, c95_black, c95_white);
            frame1(dc, &r, c95_dark, c95_face);
        } else {
            raised95(dc, r);
        }
        capglyph95(dc, &b[k], kind, pushed, off);
        if (!left || b[k].left < left) left = b[k].left;
    }
    return left;
}

/* Scroll bar tracking (owner field run, Barbie's Browse, 2026-11-13: the
 * track went white while scrolling and the arrows showed no pressed
 * state).  A click on a window scroll bar runs user32's own modal loop,
 * which paints the bar classic from today's system colors (a white /
 * #F0F0F0 track) and reports no pressed part to GetScrollBarInfo, so a
 * repaint after each message could neither keep up nor show the press.
 * In the gray dialogs the loop is run here instead, with the same
 * messages user32 sends (WM_V/HSCROLL line, page, thumb track / position,
 * end scroll; Wine's 200 ms / 50 ms repeat and its snap-back distance),
 * and every frame is drawn the Windows 95 way from the state below. */
#define SBT_TIMER 0x1533

static struct {
    HWND h;
    LONG which;
    int part;       /* 1 up/left arrow, 2 page up, 3 thumb, 4 page down, 5 down/right arrow */
    int pressed;    /* the mouse is over the part that was clicked */
    int thumb;      /* while dragging: thumb start, bar-relative pixels; else -1 */
} sbt;

/* Bar part under a screen point (0: none), from a GetScrollBarInfo. */
static int sb_part(const SCROLLBARINFO *s, POINT pt, int vert)
{
    const RECT *b = &s->rcScrollBar;
    int len = vert ? b->bottom - b->top : b->right - b->left;
    int o = vert ? pt.y - b->top : pt.x - b->left, btn = s->dxyLineButton;
    if (!PtInRect(b, pt)) return 0;
    if (btn * 2 > len) btn = len / 2;
    if (o < btn) return 1;
    if (o >= len - btn) return 5;
    if (s->xyThumbBottom <= s->xyThumbTop) return 0;
    if (o < s->xyThumbTop) return 2;
    if (o >= s->xyThumbBottom) return 4;
    return 3;
}

/* Wine's SCROLL_PtInRectEx: how far the mouse may stray while dragging. */
static int sb_near(const RECT *b, POINT pt, int vert)
{
    RECT r = *b;
    int w = vert ? b->right - b->left : b->bottom - b->top;
    if (vert) InflateRect(&r, w * 8, w * 2); else InflateRect(&r, w * 2, w * 8);
    return PtInRect(&r, pt);
}

static void ctl_nc_draw(HWND h);

/* Returns 0 when the click is left to user32. */
static int sb_track(HWND h, LONG which, POINT pt)
{
    SCROLLBARINFO s;
    SCROLLINFO si;
    MSG msg;
    int vert = which == OBJID_VSCROLL, len, btn, part, thsz, grab = 0, val, last, code;
    UINT sm = vert ? WM_VSCROLL : WM_HSCROLL;
    int had_capture;

    if (sbt.h) return 0;
    memset(&s, 0, sizeof s);
    s.cbSize = sizeof s;
    memset(&si, 0, sizeof si);
    si.cbSize = sizeof si;
    si.fMask = SIF_ALL;
    if (!GetScrollBarInfo(h, which, &s) ||
        (s.rgstate[0] & (STATE_SYSTEM_INVISIBLE | STATE_SYSTEM_OFFSCREEN)) ||
        !GetScrollInfo(h, vert ? SB_VERT : SB_HORZ, &si))
        return 0;
    if (s.rgstate[0] & STATE_SYSTEM_UNAVAILABLE) return 1;     /* disabled: nothing happens */
    part = sb_part(&s, pt, vert);
    if (!part) return 0;
    if (s.rgstate[part] & STATE_SYSTEM_UNAVAILABLE) return 1;  /* disabled arrow */
    len = vert ? s.rcScrollBar.bottom - s.rcScrollBar.top : s.rcScrollBar.right - s.rcScrollBar.left;
    btn = s.dxyLineButton;
    if (btn * 2 > len) btn = len / 2;
    thsz = s.xyThumbBottom - s.xyThumbTop;
    code = part == 1 ? SB_LINEUP : part == 5 ? SB_LINEDOWN : part == 2 ? SB_PAGEUP : SB_PAGEDOWN;
    val = last = si.nPos;

    sbt.h = h; sbt.which = which; sbt.part = part; sbt.pressed = 1; sbt.thumb = -1;
    if (part == 3) {
        grab = (vert ? pt.y - s.rcScrollBar.top : pt.x - s.rcScrollBar.left) - s.xyThumbTop;
        sbt.thumb = s.xyThumbTop;
    }
    /* A dropped-down combo list (ComboLBox) holds the capture and hands a
     * click on its scroll bar to itself as WM_NCLBUTTONDOWN; it keeps the
     * capture afterwards, or the drop-down would close (owner field run,
     * Browse's Drives list, 2026-11-13). */
    had_capture = GetCapture() == h;
    if (!had_capture) SetCapture(h);
    if (part != 3) {                    /* a thumb press sends nothing until it moves */
        SendMessageA(h, sm, (WPARAM)code, 0);
        SetTimer(h, SBT_TIMER, 200, NULL);
    }
    if (IsWindow(h)) ctl_nc_draw(h);

    while (IsWindow(h) && GetCapture() == h) {
        if (!GetMessageA(&msg, NULL, 0, 0)) { PostQuitMessage((int)msg.wParam); break; }
        if (msg.hwnd == h && msg.message == WM_TIMER && msg.wParam == SBT_TIMER) {
            SetTimer(h, SBT_TIMER, 50, NULL);
            if (sbt.pressed && part != 3) {
                GetScrollBarInfo(h, which, &s);
                if (sb_part(&s, pt, vert) == part) SendMessageA(h, sm, (WPARAM)code, 0);
                else sbt.pressed = 0;   /* the thumb reached the mouse */
                if (IsWindow(h)) ctl_nc_draw(h);
            }
            continue;
        }
        if (msg.hwnd == h && (msg.message == WM_MOUSEMOVE || msg.message == WM_LBUTTONUP)) {
            pt.x = (short)LOWORD(msg.lParam);
            pt.y = (short)HIWORD(msg.lParam);
            ClientToScreen(h, &pt);
            if (part == 3) {
                int npx = s.xyThumbTop, pix = len - 2 * btn - thsz;
                val = si.nPos;
                if (sb_near(&s.rcScrollBar, pt, vert)) {   /* else: snap back */
                    npx = (vert ? pt.y - s.rcScrollBar.top : pt.x - s.rcScrollBar.left) - grab;
                    if (npx < btn) npx = btn;
                    if (npx > len - btn - thsz) npx = len - btn - thsz;
                    if (pix > 0) {
                        int range = si.nPage ? si.nMax - si.nMin - (int)si.nPage + 1 : si.nMax - si.nMin;
                        val = si.nMin + (int)(((LONGLONG)(npx - btn) * range + pix / 2) / pix);
                    } else {
                        val = si.nMin;
                    }
                }
                sbt.thumb = npx;
                if (val != last) { last = val; SendMessageA(h, sm, MAKEWPARAM(SB_THUMBTRACK, (WORD)val), 0); }
            } else {
                GetScrollBarInfo(h, which, &s);
                sbt.pressed = sb_part(&s, pt, vert) == part;
            }
            if (msg.message == WM_LBUTTONUP) {
                if (part == 3) SendMessageA(h, sm, MAKEWPARAM(SB_THUMBPOSITION, (WORD)val), 0);
                break;
            }
            if (IsWindow(h)) ctl_nc_draw(h);
            continue;
        }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            if (part == 3 && last != si.nPos)
                SendMessageA(h, sm, MAKEWPARAM(SB_THUMBPOSITION, (WORD)si.nPos), 0);
            break;
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    sbt.h = NULL;
    if (IsWindow(h)) {
        KillTimer(h, SBT_TIMER);
        if (GetCapture() == h && !had_capture) ReleaseCapture();
        SendMessageA(h, sm, SB_ENDSCROLL, 0);
        if (IsWindow(h)) ctl_nc_draw(h);
    }
    return 1;
}

/* One window scroll bar, in window coordinates. */
static void sb_paint(HWND h, HDC dc, LONG which, const RECT *wr)
{
    SCROLLBARINFO s;
    RECT bar, a1, a2, tr, th;
    int vert = which == OBJID_VSCROLL, len, btn, off, k;

    memset(&s, 0, sizeof s);
    s.cbSize = sizeof s;
    if (!GetScrollBarInfo(h, which, &s) ||
        (s.rgstate[0] & (STATE_SYSTEM_INVISIBLE | STATE_SYSTEM_OFFSCREEN)))
        return;
    if (sbt.h == h && sbt.which == which) {       /* our own tracking loop is running */
        for (k = 1; k <= 5; k++) s.rgstate[k] &= ~(DWORD)STATE_SYSTEM_PRESSED;
        if (sbt.pressed && sbt.part != 3) s.rgstate[sbt.part] |= STATE_SYSTEM_PRESSED;
        if (sbt.part == 3 && sbt.thumb >= 0) {
            int sz = s.xyThumbBottom - s.xyThumbTop;
            s.xyThumbTop = sbt.thumb;
            s.xyThumbBottom = sbt.thumb + sz;
        }
    }
    bar = s.rcScrollBar;
    OffsetRect(&bar, -wr->left, -wr->top);
    len = vert ? bar.bottom - bar.top : bar.right - bar.left;
    btn = s.dxyLineButton;
    if (btn * 2 > len) btn = len / 2;
    if (btn <= 0) return;
    off = (s.rgstate[0] & STATE_SYSTEM_UNAVAILABLE) != 0;
    a1 = a2 = tr = bar;
    if (vert) {
        a1.bottom = bar.top + btn;  a2.top = bar.bottom - btn;
        tr.top = a1.bottom;         tr.bottom = a2.top;
    } else {
        a1.right = bar.left + btn;  a2.left = bar.right - btn;
        tr.left = a1.right;         tr.right = a2.left;
    }
    arrow95(dc, &a1, vert ? 0 : 2, s.rgstate[1], off);
    arrow95(dc, &a2, vert ? 1 : 3, s.rgstate[5], off);
    fill_dither(dc, &tr, c95_white, c95_face);
    if (off || s.xyThumbBottom <= s.xyThumbTop) return;
    th = bar;
    if (vert) { th.top = bar.top + s.xyThumbTop; th.bottom = bar.top + s.xyThumbBottom; }
    else      { th.left = bar.left + s.xyThumbTop; th.right = bar.left + s.xyThumbBottom; }
    /* pressed track parts */
    if (s.rgstate[2] & STATE_SYSTEM_PRESSED) {
        RECT p = tr;
        if (vert) p.bottom = th.top; else p.right = th.left;
        fill_dither(dc, &p, c95_black, RGB(0x3F, 0x3F, 0x3F));   /* the dither inverted */
    }
    if (s.rgstate[4] & STATE_SYSTEM_PRESSED) {
        RECT p = tr;
        if (vert) p.top = th.bottom; else p.left = th.right;
        fill_dither(dc, &p, c95_black, RGB(0x3F, 0x3F, 0x3F));   /* the dither inverted */
    }
    if (sbt.h == h && sbt.which == which && sbt.part == 3) {
        /* held thumb: pushed like the held arrows -- flat light gray face,
         * one #808080 frame (owner field report 2026-11-13: "the light
         * gray press-down state ... on the scrollbar's scroll") */
        fill_c(dc, &th, c95_face);
        frame1(dc, &th, c95_dark, c95_dark);
    } else {
        raised95(dc, th);
    }
}

/* The bar drawn off-screen and put up in one step (owner's recording,
 * Windows 7, 2026-11-30: without a compositor the screen showed the bar
 * between its parts: the track with no thumb, an arrow button with no
 * arrow). */
static void sb_draw(HWND h, HDC dc, LONG which, const RECT *wr)
{
    SCROLLBARINFO s;
    RECT b;
    HDC m;
    HBITMAP bm = NULL, old;
    int cx, cy;

    memset(&s, 0, sizeof s);
    s.cbSize = sizeof s;
    if (!GetScrollBarInfo(h, which, &s) ||
        (s.rgstate[0] & (STATE_SYSTEM_INVISIBLE | STATE_SYSTEM_OFFSCREEN)))
        return;
    b = s.rcScrollBar;
    OffsetRect(&b, -wr->left, -wr->top);
    cx = b.right - b.left;
    cy = b.bottom - b.top;
    m = cx > 0 && cy > 0 ? CreateCompatibleDC(dc) : NULL;
    if (m) bm = CreateCompatibleBitmap(dc, cx, cy);
    if (!bm) {
        if (m) DeleteDC(m);
        sb_paint(h, dc, which, wr);
        return;
    }
    old = (HBITMAP)SelectObject(m, bm);
    BitBlt(m, 0, 0, cx, cy, dc, b.left, b.top, SRCCOPY);   /* what it leaves alone */
    SetWindowOrgEx(m, b.left, b.top, NULL);
    SetBrushOrgEx(m, (8 - (b.left & 7)) & 7, (8 - (b.top & 7)) & 7, NULL);   /* the dither's place */
    sb_paint(h, m, which, wr);
    SetWindowOrgEx(m, 0, 0, NULL);
    BitBlt(dc, b.left, b.top, cx, cy, m, 0, 0, SRCCOPY);
    SelectObject(m, old);
    DeleteObject(bm);
    DeleteDC(m);
}

/* Non-client parts of a control: sunken edge, scroll bars, size box. */
static void ctl_nc_draw(HWND h)
{
    RECT wr, cr, e;
    POINT o = { 0, 0 };
    LONG ex = GetWindowLongA(h, GWL_EXSTYLE), st = GetWindowLongA(h, GWL_STYLE);
    HDC dc;

    if (!IsWindowVisible(h) || !GetWindowRect(h, &wr) || !(dc = GetWindowDC(h))) return;
    if (ex & WS_EX_CLIENTEDGE) {
        SetRect(&e, 0, 0, wr.right - wr.left, wr.bottom - wr.top);
        if (st & WS_BORDER) InflateRect(&e, -1, -1);
        frame1(dc, &e, c95_dark, c95_white);
        frame1(dc, &e, c95_black, c95_face);
    }
    if (st & WS_VSCROLL) sb_draw(h, dc, OBJID_VSCROLL, &wr);
    if (st & WS_HSCROLL) sb_draw(h, dc, OBJID_HSCROLL, &wr);
    if ((st & WS_VSCROLL) && (st & WS_HSCROLL) && GetClientRect(h, &cr) && ClientToScreen(h, &o)) {
        SCROLLBARINFO v, hz;
        memset(&v, 0, sizeof v); v.cbSize = sizeof v;
        memset(&hz, 0, sizeof hz); hz.cbSize = sizeof hz;
        if (GetScrollBarInfo(h, OBJID_VSCROLL, &v) && GetScrollBarInfo(h, OBJID_HSCROLL, &hz) &&
            !(v.rgstate[0] & STATE_SYSTEM_INVISIBLE) && !(hz.rgstate[0] & STATE_SYSTEM_INVISIBLE)) {
            SetRect(&e, v.rcScrollBar.left, hz.rcScrollBar.top, v.rcScrollBar.right, hz.rcScrollBar.bottom);
            OffsetRect(&e, -wr.left, -wr.top);
            fill_c(dc, &e, c95_face);                      /* size box corner */
        }
    }
    ReleaseDC(h, dc);
}

static LRESULT CALLBACK ctl_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    WNDPROC prev = (WNDPROC)(ULONG_PTR)w95_prop_get(h, CTL_PROP);
    SCROLLBARINFO *cache = (SCROLLBARINFO *)w95_prop_get(h, CTL_CACHE);
    LRESULT r;
    int force = 0;

    if (!prev) return DefWindowProcA(h, m, w, l);
    if (m == WM_NCPAINT && (GetWindowLongA(h, GWL_EXSTYLE) & WS_EX_CLIENTEDGE) &&
        !(GetWindowLongA(h, GWL_STYLE) & WS_BORDER) && classic_ok()) {
        /* the whole non-client area is ours (sunken edge, bars, size box):
         * no first paint in today's colors for the compositor to show */
        ctl_nc_draw(h);
        return 0;
    }
    if ((m == WM_NCLBUTTONDOWN || m == WM_NCLBUTTONDBLCLK) && (w == HTVSCROLL || w == HTHSCROLL) &&
        classic_ok()) {
        POINT p;
        p.x = (short)LOWORD(l);
        p.y = (short)HIWORD(l);
        if (sb_track(h, w == HTVSCROLL ? OBJID_VSCROLL : OBJID_HSCROLL, p)) return 0;
    }
    /* no "Scroll Here ..." menu (owner 2026-11-30): Windows 95 had none, it
     * came with Windows 2000 */
    if ((m == WM_NCRBUTTONDOWN || m == WM_NCRBUTTONUP || m == WM_NCRBUTTONDBLCLK) &&
        (w == HTVSCROLL || w == HTHSCROLL) && classic_ok())
        return 0;
    {
        HWND was = g_hl_ctl;
        DWORD wtid = g_hl_tid;
        g_hl_ctl = h;
        g_hl_tid = GetCurrentThreadId();
        r = CallWindowProcA(prev, h, m, w, l);
        g_hl_ctl = was;
        g_hl_tid = wtid;
    }
    switch (m) {
    case WM_NCDESTROY:
        w95_prop_del(h, CTL_PROP);
        w95_prop_del(h, CTL_CACHE);
        if (cache) HeapFree(GetProcessHeap(), 0, cache);
        return r;
    case WM_NCHITTEST: case WM_SETCURSOR: case WM_MOUSEMOVE: case WM_NCMOUSEMOVE:
    case WM_GETTEXT: case WM_GETTEXTLENGTH: case WM_GETDLGCODE: case WM_GETFONT:
    case WM_DESTROY: case WM_ERASEBKGND:
        return r;
    case WM_NCPAINT: case WM_NCACTIVATE: case WM_PAINT: case WM_ENABLE: case WM_SIZE:
    case WM_WINDOWPOSCHANGED: case WM_STYLECHANGED: case WM_SHOWWINDOW: case WM_SETREDRAW:
    case WM_VSCROLL: case WM_HSCROLL: case WM_MOUSEWHEEL: case WM_KEYDOWN: case WM_TIMER:
    case WM_NCLBUTTONDOWN: case WM_NCLBUTTONUP: case WM_NCLBUTTONDBLCLK: case WM_LBUTTONUP:
    case WM_CAPTURECHANGED: case WM_SETFOCUS: case WM_KILLFOCUS: case WM_PRINT:
    case WM_THEMECHANGED: case WM_NCMOUSELEAVE: case WM_MOUSELEAVE:
        force = 1;
        break;
    }
    if (!IsWindow(h) || !classic_ok()) return r;
    if (!force && cache) {
        /* other messages: only when a scroll bar's state changed */
        SCROLLBARINFO v, hz;
        memset(&v, 0, sizeof v);  v.cbSize = sizeof v;
        memset(&hz, 0, sizeof hz); hz.cbSize = sizeof hz;
        GetScrollBarInfo(h, OBJID_VSCROLL, &v);
        GetScrollBarInfo(h, OBJID_HSCROLL, &hz);
        if (!memcmp(&v, &cache[0], sizeof v) && !memcmp(&hz, &cache[1], sizeof hz)) return r;
    }
    ctl_nc_draw(h);
    if (cache) {
        memset(cache, 0, 2 * sizeof *cache);
        cache[0].cbSize = cache[1].cbSize = sizeof *cache;
        GetScrollBarInfo(h, OBJID_VSCROLL, &cache[0]);
        GetScrollBarInfo(h, OBJID_HSCROLL, &cache[1]);
    }
    return r;
}

/* Themed scroll bars (and themed child captions) -- uxtheme themes the
 * non-client scroll bars and captions of every window, with or without a
 * Common Controls v6 context -- animate their hover
 * states from uxtheme's own timers, so drawing over them cannot keep up
 * (owner field run, Browse dialog, 2026-11-13; re/hkofn_test.c hover
 * check read the fade colors #E7E7E7 / #EAEAEA).  Such a window's theme
 * is switched off, so user32 draws it classic and the Windows 95 paint
 * holds.  SetWindowTheme has only a wide-string form; this is the port's
 * one wide call (owner approval 2026-11-13): two empty constants, no text
 * handling.  uxtheme is loaded on demand (absent: nothing to undo). */
typedef HRESULT (WINAPI *SetWindowTheme_t)(HWND, LPCWSTR, LPCWSTR);

/* A system DLL by full path (security, 2026-11-14): the engine's own
 * folder, searched first for bare names, is the extraction folder. */
static HMODULE sys_lib(const char *name)
{
    char p[MAX_PATH + 32];
    UINT n = GetSystemDirectoryA(p, MAX_PATH);
    if (n == 0 || n >= MAX_PATH || strlen(name) + n + 2 > sizeof p) return NULL;
    p[n] = '\\';
    lstrcpyA(p + n + 1, name);
    return LoadLibraryA(p);
}

/* SetWindowTheme(h, L"", L""), the project's one wide call (owner-
 * approved exception), now in w95box.c (w95_untheme) since the launcher's
 * message boxes need it too (owner 2026-11-14, Windows 95 title bars). */
static void untheme(HWND h)
{
    w95_untheme(h);
}

/* Windows 95 showed and removed dialogs at once; Windows 11's compositor
 * fades a top-level window in and out over ~130 ms, blending the navy
 * selection and the gray face with whatever lies behind (owner field
 * recording 2026-11-13, Barbie's Choose Directory over Destination: the
 * "light blue flicker" when a dialog opened or closed was that fade,
 * frames 613-621 and 1157-1172).  The fade is switched off for the gray
 * top-level dialogs only, per window (DWMWA_TRANSITIONS_FORCEDISABLED; no
 * system setting).  dwmapi is loaded on demand: absent on XP. */
#define no_fade w95_no_fade        /* w95box.c, shared with the launcher */

/* any: take the control whatever its style (a combo box's own list:
 * ctl_proc then also runs its painting with the Windows 95 highlight, and
 * ctl_nc_draw has nothing to draw on a list with no edge or bars). */
static void ctl_hook_ex(HWND c, int any)
{
    WNDPROC prev;
    SCROLLBARINFO *cache;
    LONG st = GetWindowLongA(c, GWL_STYLE), ex = GetWindowLongA(c, GWL_EXSTYLE);
    if (w95_prop_get(c, CTL_PROP) ||
        (!any && !((st & (WS_VSCROLL | WS_HSCROLL)) || (ex & WS_EX_CLIENTEDGE))))
        return;
    prev = (WNDPROC)GetWindowLongPtrA(c, GWLP_WNDPROC);
    cache = (SCROLLBARINFO *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, 2 * sizeof *cache);
    if (!prev || !cache || !w95_prop_set(c, CTL_PROP, (HANDLE)(ULONG_PTR)prev)) {
        if (cache) HeapFree(GetProcessHeap(), 0, cache);
        return;
    }
    if (!w95_prop_set(c, CTL_CACHE, (HANDLE)cache)) HeapFree(GetProcessHeap(), 0, cache);
    SetWindowLongPtrA(c, GWLP_WNDPROC, (LONG_PTR)ctl_proc);
    if (st & (WS_VSCROLL | WS_HSCROLL)) untheme(c);   /* redraws its frame */
    ctl_nc_draw(c);
}

static void ctl_hook(HWND c) { ctl_hook_ex(c, 0); }

/* Combo boxes: the drop button and the sunken edge are client drawing. */
static void cmb_draw(HWND c)
{
    COMBOBOXINFO ci;
    RECT cr;
    HDC dc;
    if (!IsWindowVisible(c)) return;
    memset(&ci, 0, sizeof ci);
    ci.cbSize = sizeof ci;
    if (!GetComboBoxInfo(c, &ci) || !GetClientRect(c, &cr) || !(dc = GetDC(c))) return;
    if ((GetWindowLongA(c, GWL_STYLE) & 3) != CBS_SIMPLE) {
        frame1(dc, &cr, c95_dark, c95_white);
        frame1(dc, &cr, c95_black, c95_face);
        if (!(ci.stateButton & STATE_SYSTEM_INVISIBLE))
            arrow95(dc, &ci.rcButton, 1, ci.stateButton, !IsWindowEnabled(c));
    }
    ReleaseDC(c, dc);
}

/* No slide-open list (owner 2026-11-28; the setup tool's pickers likewise,
 * picker/picker.c cmb_proc): Windows 95's lists dropped at once, the slide
 * came with Windows 98.  user32's slide paces itself with its own imports
 * of GetTickCount and Sleep (Windows 11: 108 / 83 calls for one drop;
 * scratch slidetry.c): while a combo box of ours may open its list (the
 * calls below), on that thread only, the first clock read is the real
 * one and every later one 100 s on, and Sleep returns at once -- the slide
 * finds its time up after the first frame and shows the list whole
 * (Windows 11: 168 ms -> 4 ms).  Nothing session-wide.  A user32 without
 * those imports (XP SP0's: the slide is elsewhere) falls back to the
 * session-wide switch (SPI_SETCOMBOBOXANIMATION, not saved: off for the
 * call, back on at once if it was on, as w95box.c mn_anim_pause for
 * menus). */
typedef DWORD (WINAPI *DropGtc_t)(void);
typedef VOID (WINAPI *DropSleep_t)(DWORD);
static DropGtc_t   drop_real_gtc;
static DropSleep_t drop_real_sleep;
static volatile DWORD g_drop_tid;
static int g_drop_n;

static DWORD WINAPI drop_gtc(void)
{
    DWORD t = drop_real_gtc();
    if (g_drop_tid && g_drop_tid == GetCurrentThreadId() && g_drop_n++ > 0) t += 100000;
    return t;
}

static VOID WINAPI drop_sleep(DWORD ms)
{
    if (g_drop_tid && g_drop_tid == GetCurrentThreadId()) return;
    drop_real_sleep(ms);
}

/* user32's import slots of GetTickCount and Sleep (by name: any DLL,
 * api sets included), once; 1 when both are ours. */
static int drop_hooks(void)
{
    static int done = -1;
    BYTE *base = (BYTE *)g_user32;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)(void *)base;
    IMAGE_NT_HEADERS *nt;
    IMAGE_DATA_DIRECTORY *dd;
    IMAGE_IMPORT_DESCRIPTOR *imp;
    int got = 0;
    if (done >= 0) return done;
    done = 0;
    if (!base || dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    nt = (IMAGE_NT_HEADERS *)(void *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;
    dd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dd->VirtualAddress) return 0;
    for (imp = (IMAGE_IMPORT_DESCRIPTOR *)(void *)(base + dd->VirtualAddress); imp->Name; imp++) {
        IMAGE_THUNK_DATA *nm, *sl;
        if (!imp->OriginalFirstThunk) continue;
        nm = (IMAGE_THUNK_DATA *)(void *)(base + imp->OriginalFirstThunk);
        sl = (IMAGE_THUNK_DATA *)(void *)(base + imp->FirstThunk);
        for (; nm->u1.AddressOfData; nm++, sl++) {
            const char *fn;
            if (IMAGE_SNAP_BY_ORDINAL(nm->u1.Ordinal)) continue;
            fn = (const char *)((IMAGE_IMPORT_BY_NAME *)(void *)(base + nm->u1.AddressOfData))->Name;
            if (!strcmp(fn, "GetTickCount") && !drop_real_gtc) {
                drop_real_gtc = (DropGtc_t)(anyfn)sl->u1.Function;
                set_slot((FARPROC *)(void *)&sl->u1.Function, (FARPROC)(anyfn)drop_gtc);
                got |= 1;
            } else if (!strcmp(fn, "Sleep") && !drop_real_sleep) {
                drop_real_sleep = (DropSleep_t)(anyfn)sl->u1.Function;
                set_slot((FARPROC *)(void *)&sl->u1.Function, (FARPROC)(anyfn)drop_sleep);
                got |= 2;
            }
        }
    }
    done = got == 3;
    return done;
}

static LRESULT CALLBACK cmb_proc(HWND c, UINT m, WPARAM w, LPARAM l)
{
    WNDPROC prev = (WNDPROC)(ULONG_PTR)w95_prop_get(c, CMB_PROP);
    LRESULT r;
    if (!prev) return DefWindowProcA(c, m, w, l);
    if ((m == WM_LBUTTONDOWN || m == WM_LBUTTONDBLCLK || m == WM_KEYDOWN || m == WM_SYSKEYDOWN ||
         m == CB_SHOWDROPDOWN) && classic_ok()) {
        if (drop_hooks() && !g_drop_tid) {        /* the clock jump, this thread only */
            g_drop_n = 0;
            g_drop_tid = GetCurrentThreadId();
            r = CallWindowProcA(prev, c, m, w, l);
            g_drop_tid = 0;
        } else {                                  /* fallback: the session-wide switch */
            BOOL on = FALSE, off = FALSE;
            if (SystemParametersInfoA(SPI_GETCOMBOBOXANIMATION, 0, &on, 0) && on)
                off = SystemParametersInfoA(SPI_SETCOMBOBOXANIMATION, 0, (PVOID)(ULONG_PTR)FALSE, 0);
            r = CallWindowProcA(prev, c, m, w, l);
            if (off) SystemParametersInfoA(SPI_SETCOMBOBOXANIMATION, 0, (PVOID)(ULONG_PTR)TRUE, 0);
        }
    } else {
        r = CallWindowProcA(prev, c, m, w, l);
    }
    switch (m) {
    case WM_NCDESTROY:
        w95_prop_del(c, CMB_PROP);
        break;
    case WM_PAINT: case WM_ENABLE: case WM_SETFOCUS: case WM_KILLFOCUS:
    case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_CAPTURECHANGED: case WM_KEYDOWN:
    case WM_MOUSEWHEEL: case WM_SIZE: case WM_SETTEXT: case CB_SHOWDROPDOWN:
    case CB_SETCURSEL: case CB_SELECTSTRING: case WM_PRINTCLIENT:
        if (IsWindow(c) && classic_ok()) cmb_draw(c);
        break;
    }
    return r;
}

static void cmb_hook(HWND c)
{
    WNDPROC prev;
    COMBOBOXINFO ci;
    if (w95_prop_get(c, CMB_PROP)) return;
    prev = (WNDPROC)GetWindowLongPtrA(c, GWLP_WNDPROC);
    if (prev && w95_prop_set(c, CMB_PROP, (HANDLE)(ULONG_PTR)prev)) {
        SetWindowLongPtrA(c, GWLP_WNDPROC, (LONG_PTR)cmb_proc);
        cmb_draw(c);
    }
    memset(&ci, 0, sizeof ci);
    ci.cbSize = sizeof ci;
    /* Its list, whatever its style: the dropped list is a popup of the
     * desktop, not a child of the gray dialog, so only ctl_proc gives its
     * painting the Windows 95 highlight (owner field round 5, 2026-11-16:
     * ISX 2's "Available Disk Space" drive list -- four drives, no scroll
     * bar, so ctl_hook passed it by -- selected in today's blue). */
    if (GetComboBoxInfo(c, &ci)) {
        if (ci.hwndList) ctl_hook_ex(ci.hwndList, 1);
        /* and its edit (CBS_DROPDOWN / CBS_SIMPLE): selected text navy */
        if (ci.hwndItem && ci.hwndItem != c) ctl_hook_ex(ci.hwndItem, 1);
    }
}

/* Dialog frame of a captionless gray dialog (or a status window). */
static void dlg_frame_draw(HWND h)
{
    RECT wr, cr, e, band;
    POINT o = { 0, 0 };
    LONG st = GetWindowLongA(h, GWL_STYLE);
    int l, t, r, b, cap = (st & WS_CAPTION) == WS_CAPTION;
    HDC dc;

    if (w95_prop_get(h, W95_FRAME_PROP)) return;              /* w95box owns the frame */
    if (!GetWindowRect(h, &wr) || !GetClientRect(h, &cr) || !ClientToScreen(h, &o)) return;
    l = o.x - wr.left;
    r = wr.right - (o.x + cr.right);
    b = wr.bottom - (o.y + cr.bottom);
    t = cap ? l : o.y - wr.top;
    if (l < 3 || r < 3 || b < 3 || t < 3) return;             /* thin border only */
    if (!(dc = GetWindowDC(h))) return;
    SetRect(&e, 0, 0, wr.right - wr.left, wr.bottom - wr.top);
    band = e; band.bottom = t;                       fill_c(dc, &band, c95_face);
    band = e; band.top = e.bottom - b;               fill_c(dc, &band, c95_face);
    band = e; band.right = l;                        fill_c(dc, &band, c95_face);
    band = e; band.left = e.right - r;               fill_c(dc, &band, c95_face);
    frame1(dc, &e, c95_face, c95_black);
    frame1(dc, &e, c95_white, c95_dark);
    ReleaseDC(h, dc);
}

static LRESULT CALLBACK dlgw_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    WNDPROC prev = (WNDPROC)(ULONG_PTR)w95_prop_get(h, DLGW_PROP);
    LRESULT r;
    if (!prev) return DefWindowProcA(h, m, w, l);
    r = CallWindowProcA(prev, h, m, w, l);
    switch (m) {
    case WM_NCDESTROY:
        w95_prop_del(h, DLGW_PROP);
        break;
    case WM_NCPAINT: case WM_NCACTIVATE: case WM_SIZE: case WM_SHOWWINDOW:
        if (IsWindow(h) && classic_ok()) dlg_frame_draw(h);
        break;
    }
    return r;
}

static void dlgw_hook(HWND h)
{
    LONG st = GetWindowLongA(h, GWL_STYLE);
    WNDPROC prev;
    if (w95_prop_get(h, DLGW_PROP) || (st & WS_CHILD) || (st & WS_CAPTION) == WS_CAPTION ||
        !(st & (WS_DLGFRAME | WS_THICKFRAME | DS_MODALFRAME)))
        return;                                      /* DWM-framed or no frame */
    prev = (WNDPROC)GetWindowLongPtrA(h, GWLP_WNDPROC);
    if (prev && w95_prop_set(h, DLGW_PROP, (HANDLE)(ULONG_PTR)prev)) {
        SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)dlgw_proc);
        SetWindowPos(h, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                     SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
}

/* Hand one control to the Windows 95 painters (EnumChildWindows callback;
 * also called for a control the first time it asks for its colors, so
 * controls added after WM_INITDIALOG -- comdlg32's "Network..." -- are
 * caught too). */
static BOOL CALLBACK btn_hook_one(HWND c, LPARAM l)
{
    char cls[16];
    (void)l;
    if (!c || !GetClassNameA(c, cls, sizeof cls)) return TRUE;
    if (!lstrcmpiA(cls, "ComboBox")) { cmb_hook(c); return TRUE; }
    /* Combo boxes across the board (owner, 2026-11-16): one created after
     * the dialog's WM_INITDIALOG is first seen through its children --
     * its edit (WM_CTLCOLOREDIT) or its dropped list (WM_CTLCOLORLISTBOX)
     * -- so the box itself is taken from there, and a drop-down list
     * whatever its style. */
    if (!lstrcmpiA(cls, "ComboLBox")) { ctl_hook_ex(c, 1); return TRUE; }
    {
        HWND p = GetParent(c);
        char pc[16];
        if (p && GetClassNameA(p, pc, sizeof pc) && !lstrcmpiA(pc, "ComboBox")) {
            cmb_hook(p);
            return TRUE;
        }
    }
    if (lstrcmpiA(cls, "Button") || !btn_is_push(c)) {
        ctl_hook(c);
        w95_chk_hook(c);                  /* check / option: its focus dots when scaled */
        return TRUE;
    }
    w95_btn_hook(c);
    return TRUE;
}

/* Focus rectangles and underlined shortcut letters: Windows 95 always
 * showed them; since Windows 2000 a dialog hides both until the keyboard
 * is used (WM_CHANGEUISTATE UIS_INITIALIZE / UIS_SET with UISF_HIDEFOCUS
 * / UISF_HIDEACCEL, which DefDlgProc acts on only when the dialog
 * procedure leaves it unhandled).  Owner decision 2026-11-13: always show
 * them, so the gray dialogs decline such requests.  Not under High
 * Contrast (the user's own settings apply there). */
static int cues_hide(WPARAM w)
{
    WORD act = LOWORD(w), flags = HIWORD(w);
    if (!classic_ok()) return 0;
    if (act == UIS_INITIALIZE) return 1;
    return act == UIS_SET && (flags & (UISF_HIDEFOCUS | UISF_HIDEACCEL));
}

/* ---- seamless page changes (owner request 2026-11-14) -----------------
 * PORT DEVIATION, cosmetic.  The wizard's pages are modal dialogs: the
 * engine ends one (EndDialog), its script runs, and the next one is
 * created and shown.  On Windows 95 the old page's pixels stayed on the
 * screen until something painted over them -- the background window's
 * repaint is a low-priority WM_PAINT the next page normally beat -- so
 * the pages seemed to flow into each other.  Under the compositor (DWM)
 * the old page vanishes in the next frame, uncovering the setup's
 * background for the whole gap, and a new dialog can be shown a frame
 * before its controls have painted: the "flicker between pages".
 * Two things restore the Windows 95 behavior:
 *  - closing: when the engine ends or destroys a gray top-level dialog
 *    and no other gray dialog of it stays on screen (a prompt over a page
 *    leaves the page there), a snapshot of the dialog stays in its place:
 *    a topmost, click-through, non-activating layered window, shown and
 *    composited (DwmFlush) before the real call removes the dialog;
 *  - opening: every gray top-level dialog is revealed whole.  At
 *    WM_INITDIALOG a snapshot of what is on the screen where it will be
 *    (the previous page's snapshot included) covers that spot; when the
 *    dialog is shown (WM_WINDOWPOSCHANGED with SWP_SHOWWINDOW, from
 *    ShowWindow or SetWindowPos, posts a message) it is painted at once, its children
 *    too, the frame is composited, and only then does the cover go.  That
 *    covers the floating prompts too ("Exit Setup").
 * A cover lives at most COVER_MAX_MS of wall-clock time, so a long script
 * step between pages ends with the background showing, as on Windows 95
 * once the background repainted.  The covers live on a thread of their
 * own (cover_thread): until 2026-11-14 they lived on the engine's thread
 * and their timer only fired while the engine pumped messages, so a page
 * the engine closed before a long busy step stayed: Finish (fixed with
 * cover_backdrop_gone) and SimCity 2000 demo's directory page, which
 * stayed nearly a second into the file copy (owner field report).
 * Message boxes and file pickers drop it first.  Only with desktop composition: XP,
 * Vista / 7 without Aero, and High Contrast need none of it (nothing
 * vanishes before it is painted over). */
#define COVER_CLASS  "IS3X86_PageCover"
#define COVER_TIMER  0x1535
#define COVER_MAX_MS 400
/* one at a time; created, destroyed and cleared on the cover thread only,
 * read on the engine's thread (a stale non-NULL read only costs a no-op
 * request to the cover thread) */
static volatile HWND g_cover;
static HWND g_cover_host;                /* message-only window of the cover thread */
#define WM_COVER_SHOW (WM_APP + 0x35)    /* lParam: struct cover_req *, returns the cover */
#define WM_COVER_DROP (WM_APP + 0x36)
#define WM_COVER_UNDER (WM_APP + 0x37)   /* wParam: the dialog the cover goes under */
static UINT g_reveal_msg;
typedef HRESULT (WINAPI *DwmIsCompositionEnabled_t)(BOOL *);
typedef HRESULT (WINAPI *DwmFlush_t)(void);
static DwmIsCompositionEnabled_t g_dwm_comp;
static DwmFlush_t                g_dwm_flush;

static int composited(void)
{
    static int tried;
    BOOL on = FALSE;
    if (!tried) {
        HMODULE d = sys_lib("dwmapi.dll");
        tried = 1;
        if (d) {
            g_dwm_comp  = (DwmIsCompositionEnabled_t)(anyfn)GetProcAddress(d, "DwmIsCompositionEnabled");
            g_dwm_flush = (DwmFlush_t)(anyfn)GetProcAddress(d, "DwmFlush");
        }
    }
    return g_dwm_comp && g_dwm_comp(&on) == S_OK && on && classic_ok();
}

static void dwm_frame(void)
{
    GdiFlush();
    if (g_dwm_flush) (void)w95_frame_wait(50);  /* the next composed frame shows it (bounded, RC29) */
}

/* ---- the cover thread: owns every cover window and its timer ---- */
struct cover_req { RECT r; HBITMAP bm; };

static void cover_kill(void)               /* cover thread */
{
    HWND c = g_cover;
    g_cover = NULL;
    if (c) DestroyWindow(c);
}

static LRESULT CALLBACK cover_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_TIMER && w == COVER_TIMER) {        /* wall-clock: this thread always pumps */
        KillTimer(h, COVER_TIMER);
        if (h == g_cover) cover_kill(); else DestroyWindow(h);
        return 0;
    }
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcA(h, m, w, l);
}

/* cover thread: a layered, topmost, click-through window showing req->bm */
static HWND cover_make(const struct cover_req *q)
{
    SIZE sz;
    POINT src = { 0, 0 }, dst;
    BLENDFUNCTION bf;
    HDC sdc, mdc;
    HBITMAP ob;
    HWND c;

    sz.cx = q->r.right - q->r.left;
    sz.cy = q->r.bottom - q->r.top;
    c = CreateWindowExA(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE |
                        WS_EX_TRANSPARENT, COVER_CLASS, "", WS_POPUP,
                        q->r.left, q->r.top, sz.cx, sz.cy, NULL, NULL, g_self, NULL);
    if (!c) return NULL;
    sdc = GetDC(NULL);
    mdc = sdc ? CreateCompatibleDC(sdc) : NULL;
    if (!mdc) {
        if (sdc) ReleaseDC(NULL, sdc);
        DestroyWindow(c);
        return NULL;
    }
    ob = (HBITMAP)SelectObject(mdc, q->bm);
    dst.x = q->r.left;
    dst.y = q->r.top;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = 0;
    no_fade(c);
    if (UpdateLayeredWindow(c, sdc, &dst, &sz, mdc, &src, 0, &bf, ULW_ALPHA)) {
        SetWindowPos(c, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE |
                     SWP_NOACTIVATE | SWP_SHOWWINDOW);
        SetTimer(c, COVER_TIMER, COVER_MAX_MS, NULL);
        dwm_frame();                              /* on screen before anything changes */
    } else {
        DestroyWindow(c);
        c = NULL;
    }
    SelectObject(mdc, ob);
    DeleteDC(mdc);
    ReleaseDC(NULL, sdc);
    return c;
}

static LRESULT CALLBACK cover_host_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_COVER_SHOW) {
        HWND c = cover_make((const struct cover_req *)l);
        if (c) { cover_kill(); g_cover = c; }
        return (LRESULT)c;
    }
    if (m == WM_COVER_DROP) { cover_kill(); return 0; }
    if (m == WM_COVER_UNDER) {               /* no longer topmost: right under the dialog */
        HWND c = g_cover;
        if (c && IsWindow((HWND)w)) {
            SetWindowPos(c, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            SetWindowPos(c, (HWND)w, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

static DWORD WINAPI cover_thread(LPVOID ready)
{
    WNDCLASSA wc;
    MSG msg;
    (void)w95_dpi_enter();                   /* real pixels, for good: the covers are not scaled */
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = cover_proc;
    wc.hInstance = g_self;
    wc.lpszClassName = COVER_CLASS;
    RegisterClassA(&wc);
    wc.lpfnWndProc = cover_host_proc;
    wc.lpszClassName = COVER_CLASS "Host";
    RegisterClassA(&wc);
    g_cover_host = CreateWindowExA(0, COVER_CLASS "Host", "", 0, 0, 0, 0, 0, HWND_MESSAGE,
                                   NULL, g_self, NULL);
    SetEvent((HANDLE)ready);
    if (!g_cover_host) return 0;
    while (GetMessageA(&msg, NULL, 0, 0) > 0) DispatchMessageA(&msg);
    return 0;
}

/* The cover thread's host window, started on first use; NULL if none. */
static HWND cover_host(void)
{
    static int tried;
    if (!tried) {
        HANDLE ready = CreateEventA(NULL, TRUE, FALSE, NULL), th;
        tried = 1;
        th = ready ? CreateThread(NULL, 0, cover_thread, ready, 0, NULL) : NULL;
        if (th) {
            WaitForSingleObject(ready, 5000);
            CloseHandle(th);
        }
        if (ready) CloseHandle(ready);
    }
    return g_cover_host;
}

/* Engine thread.  Synchronous: when it returns, the cover is gone. */
static void cover_drop(void)
{
    if (g_cover && g_cover_host) SendMessageA(g_cover_host, WM_COVER_DROP, 0, 0);
}

/* Freezes what is on the screen inside r; replaces any earlier cover.
 * The snapshot is taken here, on the engine's thread, before it changes
 * anything; the cover thread shows it and owns it from then on.
 * In the screen's real pixels (w95_dpi_enter; owner, 10 at 150 %,
 * 2026-11-30). */
static void cover_take(HWND h, HWND host);
static void cover_show(HWND h)
{
    HWND host = cover_host();
    void *was;
    if (!host) return;
    was = w95_dpi_enter();
    cover_take(h, host);
    w95_dpi_leave(was);
}

static void cover_take(HWND h, HWND host)
{
    struct cover_req q;
    RECT rc, *r = &rc;
    HDC sdc, mdc;
    HBITMAP ob;
    int cx, cy;

    if (!GetWindowRect(h, r)) return;
    cx = r->right - r->left;
    cy = r->bottom - r->top;
    if (cx <= 0 || cy <= 0) return;
    if (!(sdc = GetDC(NULL))) return;
    mdc = CreateCompatibleDC(sdc);
    q.r = *r;
    q.bm = mdc ? CreateCompatibleBitmap(sdc, cx, cy) : NULL;
    if (q.bm) {
        ob = (HBITMAP)SelectObject(mdc, q.bm);
        BitBlt(mdc, 0, 0, cx, cy, sdc, r->left, r->top, SRCCOPY | CAPTUREBLT);
        SelectObject(mdc, ob);                    /* free for the cover thread's DC */
    }
    if (mdc) DeleteDC(mdc);
    ReleaseDC(NULL, sdc);
    if (q.bm) {
        SendMessageA(host, WM_COVER_SHOW, 0, (LPARAM)&q);
        DeleteObject(q.bm);                       /* the layered window keeps its copy */
    }
}

/* A cover still up goes right under h (under_dlgproc). */
static void cover_under(HWND h)          /* engine thread */
{
    if (g_cover && g_cover_host) SendMessageA(g_cover_host, WM_COVER_UNDER, (WPARAM)h, 0);
}

static int is_grey_top(HWND h)
{
    return h && w95_prop_get(h, GREY_PROP) && !(GetWindowLongA(h, GWL_STYLE) & WS_CHILD);
}

static BOOL CALLBACK other_grey_one(HWND w, LPARAM l)
{
    HWND *ctx = (HWND *)l;                /* [0] the closing dialog, [1] found */
    if (w != ctx[0] && IsWindowVisible(w) && is_grey_top(w)) { ctx[1] = w; return FALSE; }
    return TRUE;
}

/* A gray top-level dialog is about to be ended or destroyed. */
static void cover_closing(HWND h)
{
    HWND ctx[2];
    if (!is_grey_top(h) || !IsWindowVisible(h) || IsIconic(h) || !composited()) return;
    /* A prompt closing over the visible status window (a disk or path
     * prompt in the middle of the transfer) is no page change: nothing
     * follows it to reveal, so a cover would only freeze the closed box
     * for COVER_MAX_MS while the copying went on below (owner field round
     * 5, 2026-11-16, Abrams: "starts copying before the dialog
     * disappears"). */
    if (g_status_wnd && IsWindow(g_status_wnd) && IsWindowVisible(g_status_wnd)) return;
    ctx[0] = h;
    ctx[1] = NULL;
    EnumThreadWindows(GetWindowThreadProcessId(h, NULL), other_grey_one, (LPARAM)ctx);
    if (ctx[1]) return;                   /* a page stays under the prompt */
    cover_show(h);
}

/* The dialog is on the screen (its posted message came after the show). */
static void reveal_finish(HWND h)
{
    if (!g_cover) return;
    if (IsWindowVisible(h)) {
        RedrawWindow(h, NULL, NULL, RDW_UPDATENOW | RDW_ALLCHILDREN | RDW_FRAME);
        dwm_frame();
    }
    cover_drop();
}

/* WM_INITDIALOG of a gray top-level dialog, after the engine placed it.
 * A dialog that showed itself during its WM_INITDIALOG -- the engine's
 * Exit Setup prompt ends it with ShowWindow(SW_SHOW), 3.00.117 0x4644EC --
 * is already on the screen: a snapshot now would freeze it half drawn
 * over the real one until the cover's timer (owner 2026-11-14: the
 * prompt "frozen mid-animation" for a moment).  It is painted whole at
 * once instead, and any earlier cover goes. */
static void reveal_begin(HWND h)
{
    if (!is_grey_top(h) || !composited()) return;
    if (IsWindowVisible(h)) {
        if (!g_cover) {                   /* reveal_finish paints only under a cover */
            RedrawWindow(h, NULL, NULL, RDW_UPDATENOW | RDW_ALLCHILDREN | RDW_FRAME);
            dwm_frame();
        }
        reveal_finish(h);
        return;
    }
    if (!g_reveal_msg) g_reveal_msg = RegisterWindowMessageA("IS3X86_RevealPage");
    if (g_reveal_msg) cover_show(h);
}

static INT_PTR CALLBACK grey_dlgproc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    DLGPROC o = (DLGPROC)(ULONG_PTR)w95_prop_get(h, GREY_PROP);
    INT_PTR r;

    if (!o) {
        if (!(o = g_grey_next)) return FALSE;
        g_grey_next = NULL;
        if (!w95_prop_set(h, GREY_PROP, (HANDLE)(ULONG_PTR)o)) return o(h, m, w, l);
    }
    if (m == WM_CHANGEUISTATE && cues_hide(w)) return TRUE;     /* declined */
    if (g_reveal_msg && m == g_reveal_msg) { reveal_finish(h); return TRUE; }
    /* before the engine's procedure: it may show the dialog itself (Exit
     * Setup), and a fade begun then would play out half-faded */
    if (m == WM_INITDIALOG) { no_fade(h); w95_frame_hook(h); }   /* Windows 95 title bar */
    r = o(h, m, w, l);
    switch (m) {
    case WM_INITDIALOG:
        EnumChildWindows(h, btn_hook_one, 0);
        dlgw_hook(h);
        reveal_begin(h);                  /* placed by now; shown now or later */
        break;
    case WM_WINDOWPOSCHANGED:             /* ShowWindow and SetWindowPos alike */
        if (l && (((const WINDOWPOS *)l)->flags & SWP_SHOWWINDOW) && g_cover && g_reveal_msg)
            PostMessageA(h, g_reveal_msg, 0, 0);
        break;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
        btn_hook_one((HWND)l, 0);
        break;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
        btn_hook_one((HWND)l, 0);   /* late controls; read-only edits ask STATIC */
        /* fall through */
    case WM_CTLCOLORDLG:
        if (!r && grey_brush()) {
            if (m != WM_CTLCOLORDLG) SetBkColor((HDC)w, RGB(0xC0, 0xC0, 0xC0));
            return (INT_PTR)grey_brush();
        }
        break;
    case WM_NCDESTROY:
        w95_prop_del(h, GREY_PROP);
        break;
    }
    return r;
}

/* A modal dialog that is not one of the engine's gray pages or prompts --
 * a script DLL's own (Let's Start Learning's PRG_REQ.DLL "Program
 * Requirements", owner's host recording and log 2026-12-02): shown by
 * DialogBox itself, so no hooked ShowWindow sees it (cover_scene_change),
 * and the closing cover of the page the script had just ended stayed
 * topmost over it for its whole COVER_MAX_MS, the old page "in front of"
 * the new box.  Its procedure is wrapped: when it shows, a cover still up
 * goes right under it (cover_under) and ends by its own timer, as on
 * Windows 95, where such a box drew itself over the old page's pixels. */
#define UNDER_PROP "IS3X86_UnderDlgProc"
/* The procedure handed to the dialog's first message.  A script DLL may
 * open dialogs on threads of its own: the slot is claimed by one thread
 * at a time (under_begin; another thread's dialog meanwhile goes
 * unwrapped), taken by that thread's new dialog, and let go after the
 * call if creation failed (under_end).  The owner id is cleared before
 * the slot, so a late under_end never frees another thread's claim. */
static PVOID volatile g_under_next;
static volatile DWORD g_under_tid;
static volatile LONG g_under_script;      /* the claim is a script DLL's (UNDER_SCRIPT) */
#define UNDER_SCRIPT (-1)                 /* under_begin's kind for nd_DialogBox* */
#define SCRIPT_DLG_PROP "IS3X86_ScriptDlg"
#define SCRIPT_PAINTED_PROP "IS3X86_ScriptPainted"
/* (owner's host DIAG log 2026-12-02, Let's Start Learning) The engine hides
 * the window that owned the script DLL's box (its DlgcacClsName, shown for
 * the call) ~60 ms after the box ends; cover_backdrop_gone took that for the
 * end of the scene and dropped the box's closing snapshot, so the bare
 * background showed until the next page.  That owner's hiding ends no cover. */
static HWND g_script_owner;
/* (owner's screenshot, same day: the ended Welcome's snapshot stayed beside
 * the box, which this screen places away from the page, until its 400 ms
 * timer)  On Windows 95 the background repainted the old page's spot as soon
 * as the box's own loop ran.  So the old page's snapshot goes once the box
 * has painted itself (a message posted from its first WM_PAINT comes after
 * that paint). */
static UINT g_script_painted_msg;

static INT_PTR CALLBACK under_dlgproc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    DLGPROC o = (DLGPROC)(ULONG_PTR)w95_prop_get(h, UNDER_PROP);
    INT_PTR r;
    if (o && g_script_painted_msg && m == g_script_painted_msg && GetPropA(h, SCRIPT_DLG_PROP)) {
#ifdef TB_DIAG
        tb_log("XR script box %p painted (old page's cover %s)", (void *)h, g_cover ? "dropped" : "none");
#endif
        cover_drop();                     /* the old page's snapshot, under the box */
        return TRUE;
    }
    if (o && m == WM_PAINT && GetPropA(h, SCRIPT_DLG_PROP) && !GetPropA(h, SCRIPT_PAINTED_PROP)) {
        SetPropA(h, SCRIPT_PAINTED_PROP, (HANDLE)1);
        if (!g_script_painted_msg) g_script_painted_msg = RegisterWindowMessageA("IS3X86_ScriptPainted");
        if (g_script_painted_msg && g_cover) PostMessageA(h, g_script_painted_msg, 0, 0);
    }
    if (!o) {
        if (g_under_tid != GetCurrentThreadId() || !(o = (DLGPROC)(ULONG_PTR)g_under_next))
            return FALSE;
        LONG script = g_under_script;     /* read while the claim is still ours */
        g_under_tid = 0;
        InterlockedExchangePointer((PVOID *)&g_under_next, NULL);
        if (script) {
            SetPropA(h, SCRIPT_DLG_PROP, (HANDLE)1);   /* script_dlg_window */
            g_script_owner = GetWindow(h, GW_OWNER);   /* its hiding ends no cover */
        }
#ifdef TB_DIAG
        if (script) tb_log("XR script box %p first message %#x", (void *)h, m);
#endif
        if (!w95_prop_set(h, UNDER_PROP, (HANDLE)(ULONG_PTR)o)) return o(h, m, w, l);
    }
    r = o(h, m, w, l);
#ifdef TB_DIAG
    if (m == WM_WINDOWPOSCHANGED && l && (((const WINDOWPOS *)l)->flags & SWP_SHOWWINDOW) &&
        GetPropA(h, SCRIPT_DLG_PROP))
        tb_log("XR script box %p shown (cover %s)", (void *)h, g_cover ? "up: goes under it" : "none");
#endif
    if (m == WM_WINDOWPOSCHANGED && l && (((const WINDOWPOS *)l)->flags & SWP_SHOWWINDOW) &&
        g_cover && !(GetWindowLongA(h, GWL_STYLE) & WS_CHILD)) {
        cover_under(h);
    } else if (m == WM_NCDESTROY) {
        w95_prop_del(h, UNDER_PROP);
        RemovePropA(h, SCRIPT_DLG_PROP);
        RemovePropA(h, SCRIPT_PAINTED_PROP);
    }
    return r;
}

static DLGPROC under_begin(int kind, DLGPROC d)
{
    if (kind == TM_CLASSIC || kind == TM_STATUS || !d) return d;
    if (InterlockedCompareExchangePointer((PVOID *)&g_under_next, (PVOID)(ULONG_PTR)d, NULL))
        return d;                         /* another thread's dialog is being made */
    g_under_script = kind == UNDER_SCRIPT;
    g_under_tid = GetCurrentThreadId();
    return under_dlgproc;
}

/* (owner 2026-12-02, XP SP0, with the box's Luna caption back: "Maybe also
 * ignore the Win95 cursor on such windows?")  A script DLL's own dialog
 * (marked by under_dlgproc) gets what Windows' own dialogs get from
 * w95ui.c: the user's pointers and shadow, and Windows' own sounds while
 * it is in front -- as the original had on that Windows.  A window without
 * a caption (its drop-down list, a tip) goes by the window active on its
 * thread, as w95_window_is_windows_own does. */
static int script_dlg_window(HWND h)
{
    HWND root = h ? GetAncestor(h, GA_ROOT) : NULL;
    char cls[24];
    if (!root) return 0;
    if (GetPropA(root, SCRIPT_DLG_PROP)) return 1;
    if ((GetWindowLongA(root, GWL_STYLE) & WS_CAPTION) == WS_CAPTION ||
        GetWindowThreadProcessId(root, NULL) != GetCurrentThreadId() ||
        !GetClassNameA(root, cls, sizeof cls) ||
        (lstrcmpiA(cls, "ComboLBox") && lstrcmpiA(cls, "tooltips_class32") && lstrcmpA(cls, "#32768")))
        return 0;                         /* only its drop-down, tip or menu (not the background) */
    root = GetActiveWindow();
    return root && GetPropA(root, SCRIPT_DLG_PROP) != NULL;
}

static int native_window(HWND h)
{
    return w95_window_is_windows_own(h) || script_dlg_window(h);
}

static void under_end(void)               /* after the call: a claim never taken */
{
    if (g_under_tid == GetCurrentThreadId()) {
        g_under_tid = 0;
        InterlockedExchangePointer((PVOID *)&g_under_next, NULL);
    }
}

/* Returns the procedure to pass to the real create call. */
static DLGPROC grey_begin(int kind, DLGPROC d)
{
    if (kind != TM_CLASSIC || !d || !grey_brush()) return d;
    g_grey_next = d;
    return grey_dlgproc;
}

/* Captioned child windows the engine creates with CreateWindowExA (the
 * MDI-style ISTWinCls window: WS_CHILD | WS_CAPTION | WS_SYSMENU |
 * WS_THICKFRAME | min/max boxes, 3.00.117 0x46E958; anything else of that
 * shape).  user32 draws their caption, buttons and frame itself from
 * today's colors (top-level windows get DWM's and are left alone); owner
 * 2026-11-13: the Windows 95 navy title bar, like the status window's. */
#define CAP_PROP "IS3X86_CapProc"

static LRESULT CALLBACK cap_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    WNDPROC prev = (WNDPROC)(ULONG_PTR)w95_prop_get(h, CAP_PROP);
    LRESULT r;
    if (!prev) return DefWindowProcA(h, m, w, l);
    r = CallWindowProcA(prev, h, m, w, l);
    switch (m) {
    case WM_NCDESTROY:
        w95_prop_del(h, CAP_PROP);
        break;
    case WM_NCPAINT: case WM_NCACTIVATE: case WM_SETTEXT: case WM_SIZE:
    case WM_WINDOWPOSCHANGED: case WM_STYLECHANGED: case WM_SYSCOMMAND:
    case WM_NCLBUTTONDOWN: case WM_NCLBUTTONUP: case WM_NCMOUSEMOVE: case WM_NCMOUSELEAVE:
    case WM_CAPTURECHANGED: case WM_SETICON: case WM_ENABLE:
        if (IsWindow(h) && classic_ok() &&
            (GetWindowLongA(h, GWL_STYLE) & WS_CAPTION) == WS_CAPTION) {
            dlg_frame_draw(h);
            stat_caption(h);
        }
        break;
    }
    return r;
}

static void cap_hook(HWND h)
{
    LONG st;
    WNDPROC prev;
    if (!h || !classic_ok() || w95_prop_get(h, CAP_PROP) || w95_prop_get(h, STAT_PROP)) return;
    st = GetWindowLongA(h, GWL_STYLE);
    if (!(st & WS_CHILD) || (st & WS_CAPTION) != WS_CAPTION) return;
    prev = (WNDPROC)GetWindowLongPtrA(h, GWLP_WNDPROC);
    if (prev && w95_prop_set(h, CAP_PROP, (HANDLE)(ULONG_PTR)prev)) {
        SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)cap_proc);
        untheme(h);                               /* classic caption buttons */
        SetWindowPos(h, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                     SWP_NOACTIVATE | SWP_FRAMECHANGED);
        w95_frame_hook_child(h);                  /* Windows 95 caption height */
    }
}

#define KIND_CALL(kind, call) do { (void)(kind); fade_hook_thread(); call; g_grey_next = NULL; } while (0)

/* No compositor fade on ANY top-level window the engine's thread shows
 * (owner 2026-11-14: the background windows, then "the Choose Directory
 * popup and other similar or related popups"): the background
 * (ISINSTALLSCLASS), the file pickers (old-style and Explorer-style) and
 * the message boxes comdlg32 raises inside them itself, BWCC and other
 * custom-class dialogs, About, and whatever a script DLL opens on that
 * thread -- everything appears and vanishes at once, as on Windows 95.
 * A thread-local WH_CALLWNDPROC hook, put on each thread that makes one
 * of the engine's wrapped window calls (fade_hook_thread), sets the
 * attribute as a window is about to be shown: WM_WINDOWPOSCHANGING with
 * SWP_SHOWWINDOW (ShowWindow, SetWindowPos), WM_SHOWWINDOW (also sent
 * for a window created WS_VISIBLE), WM_INITDIALOG.  Measured 2026-11-14,
 * Windows 11 (FINDINGS "Which windows the compositor fades"): at
 * HCBT_CREATEWND DWM refuses it (E_HANDLE); at WM_CREATE it accepts it
 * and the window still fades; from those three on it holds, for the show
 * and every later hide.  Child windows are skipped (w95box.c). */
#define FADE_HOOKS 16
/* th: the thread, SYNCHRONIZE only, so a slot whose thread ended (its
 * hook went with it; its id may be reused) is seen and freed */
static struct { DWORD tid; HANDLE th; } g_fade_hooks[FADE_HOOKS];
static volatile LONG g_fade_lock;

/* Windows' own dialogs opened from setup keep the compositor's effects, as
 * they have them from Explorer (owner 2026-11-30, 8.1: Map Network Drive
 * came up with none): a Windows module's captioned window we do not frame,
 * and its drop-downs.  comdlg32's pickers stay without (owner 2026-11-14),
 * and so do user32's message boxes. */
static void thread_no_fade(HWND h)
{
    HWND root = GetAncestor(h, GA_ROOT);
    HMODULE m = root ? (HMODULE)GetWindowLongPtrA(root, GWLP_HINSTANCE) : NULL;
    if (m && m != GetModuleHandleA("comdlg32.dll") && m != GetModuleHandleA("user32.dll") &&
        w95_window_is_windows_own(h))
        return;
    no_fade(h);
}

/* (owner, 10 x64 at 150 %, 2026-12-03, flashcap capture: at its first
 * opening Choose Directory showed one frame with Windows' own white title
 * bar and caption buttons over the old page, before ours at the next.)
 * comdlg32 shows the picker while its thread is still busy with its first
 * directory and drive lists, so the compositor puts up the window before
 * anything of it -- our frame included -- is painted.  So the picker is
 * cloaked (DWMWA_CLOAK, Windows 8 on, compositor only) as it shows and
 * uncloaked from a thread timer: WM_TIMER comes only once every paint of
 * the thread is done, so it appears whole.  The picker is the first
 * top-level dialog shown on the thread during the old-style call. */
static HWND g_ofn_pick;                  /* the running call's picker (engine thread) */
typedef HRESULT (WINAPI *DwmSetWindowAttribute_t)(HWND, DWORD, LPCVOID, DWORD);
static int ofn_cloak(HWND h, BOOL on)
{
    static DwmSetWindowAttribute_t set;
    static int tried;
    if (!tried) {
        HMODULE d = sys_lib("dwmapi.dll");
        tried = 1;
        if (d) set = (DwmSetWindowAttribute_t)(anyfn)GetProcAddress(d, "DwmSetWindowAttribute");
    }
    return set && SUCCEEDED(set(h, 13 /* DWMWA_CLOAK */, &on, sizeof on));
}
static VOID CALLBACK ofn_uncloak_tick(HWND w, UINT m, UINT_PTR id, DWORD t)
{
    HWND h = g_ofn_pick;
    (void)w; (void)m; (void)t;
    KillTimer(NULL, id);
    if (h && IsWindow(h)) {
        RedrawWindow(h, NULL, NULL, RDW_UPDATENOW | RDW_ALLCHILDREN);   /* anything still due */
        GdiFlush();
        ofn_cloak(h, FALSE);
    }
}
static void ofn_showing(HWND h)
{
    char c[8];
    if (!g_hl_ofn || g_hl_ofn_tid != GetCurrentThreadId() || g_ofn_pick || !h) return;
    if ((GetWindowLongA(h, GWL_STYLE) & WS_CHILD) || IsWindowVisible(h)) return;
    if (!GetClassNameA(h, c, sizeof c) || lstrcmpA(c, "#32770")) return;
    g_ofn_pick = h;
    if (!composited() || !ofn_cloak(h, TRUE)) return;
    if (!SetTimer(NULL, 0, 10, ofn_uncloak_tick)) ofn_cloak(h, FALSE);
}

static LRESULT CALLBACK nofade_cwp(int code, WPARAM w, LPARAM l)
{
    const CWPSTRUCT *p = (const CWPSTRUCT *)l;
    if (code == HC_ACTION && p) {
        switch (p->message) {
        case WM_WINDOWPOSCHANGING:
            if (p->lParam && (((const WINDOWPOS *)p->lParam)->flags & SWP_SHOWWINDOW)) {
                ofn_showing(p->hwnd);    /* Choose Directory: whole, or not at all */
                thread_no_fade(p->hwnd);
                tbar_no_pin(p->hwnd);    /* RC52i: shown without a WM_SHOWWINDOW too */
            }
            break;
        case WM_SHOWWINDOW:
            if (p->wParam) {
                ofn_showing(p->hwnd);
                thread_no_fade(p->hwnd);
                tbar_showing(p->hwnd);   /* RC49: no attention flash unless an alert */
                tbar_no_pin(p->hwnd);    /* RC52i: no "Pin to taskbar" on its jump list */
            }
            break;
        case WM_INITDIALOG:
            thread_no_fade(p->hwnd);
            break;
        case WM_ENDSESSION:
            /* RC52p: setup now says yes to a shut down outside the copy,
             * and Windows ends it without ExitProcess: the Programs and
             * Features details (hook_ExitProcess) are written here. */
            if (p->wParam && !g_look_only) {
                /* RC52q: ended during the copy ("Shut down anyway"): the
                 * log is left invalid, so the entry goes (appsinfo.c).
                 * RC52x (owner's 8.1 SD5): any end Windows brings before the
                 * engine's own is an unfinished install (the log is closed
                 * only at its end); only the script's own restart is not. */
                int cut = !tbar_sd_lifted();
                if (cut) appsinfo_set_aborted();
                appsinfo_finish();
                /* RC52s: and what this run copied, as Exit Setup removes */
                if (cut) rb_rollback(NULL);
            }
            break;
        case WM_CONTEXTMENU: {
            /* A control's context menu (edit fields) in a window with the
             * Windows 95 frame: drawn the Windows 95 way too (owner field
             * report 2026-11-15; w95box.c w95_menu_attach). */
            HWND root = p->hwnd ? GetAncestor(p->hwnd, GA_ROOT) : NULL;
            if (root && root != p->hwnd && w95_prop_get(root, W95_FRAME_PROP))
                w95_menu_attach(p->hwnd);
            break;
        }
        }
    }
    return CallNextHookEx(NULL, code, w, l);
}

static void fade_hook_thread(void)
{
    DWORD tid = GetCurrentThreadId();
    int k, free_slot = -1;
    while (InterlockedExchange(&g_fade_lock, 1)) Sleep(0);
    for (k = 0; k < FADE_HOOKS; k++) {
        if (g_fade_hooks[k].tid && WaitForSingleObject(g_fade_hooks[k].th, 0) != WAIT_TIMEOUT) {
            CloseHandle(g_fade_hooks[k].th);      /* that thread has ended */
            g_fade_hooks[k].tid = 0;
            g_fade_hooks[k].th = NULL;
        }
        if (g_fade_hooks[k].tid == tid) { free_slot = -2; break; }
        if (!g_fade_hooks[k].tid && free_slot == -1) free_slot = k;
    }
    if (free_slot >= 0) {
        HANDLE th = OpenThread(SYNCHRONIZE, FALSE, tid);
        if (th && SetWindowsHookExA(WH_CALLWNDPROC, nofade_cwp, NULL, tid)) {
            g_fade_hooks[free_slot].tid = tid;
            g_fade_hooks[free_slot].th = th;
        } else if (th) {
            CloseHandle(th);
        }
    }
    InterlockedExchange(&g_fade_lock, 0);
}

static HWND WINAPI th_CreateWindowExA(DWORD ex, LPCSTR c, LPCSTR t, DWORD s, int x, int y,
                                      int w, int h, HWND p, HMENU m, HINSTANCE i, LPVOID l)
{
    HWND r;
    fade_hook_thread();
    r = tx_CreateWindowExA(ex, c, t, s, x, y, w, h, p, m, i, l);
    if (r && !(s & WS_CHILD) && (s & WS_CAPTION) == WS_CAPTION) w95_frame_hook(r);  /* captioned background */
    cap_hook(r);
    return r;
}
static void cover_scene_change(HWND h);
static HWND WINAPI th_CreateDialogParamA(HINSTANCE i, LPCSTR n, HWND p, DLGPROC d, LPARAM l)
{
    HWND r;
    int k = res_kind(i, n);
    KIND_CALL(k, r = tx_CreateDialogParamA(i, n, p, grey_begin(k, d), l));
    if (k == TM_STATUS) {
        maybe_status(r);
        if (r && IsWindowVisible(r)) cover_scene_change(r);   /* created visible */
    }
    return r;
}
static INT_PTR WINAPI th_DialogBoxParamA(HINSTANCE i, LPCSTR n, HWND p, DLGPROC d, LPARAM l)
{
    INT_PTR r;
    int k = res_kind(i, n);
    KIND_CALL(k, r = tx_DialogBoxParamA(i, n, p, under_begin(k, grey_begin(k, d)), l));
    under_end();
    return r;
}
static HWND WINAPI th_CreateDialogIndirectParamA(HINSTANCE i, LPCDLGTEMPLATEA n, HWND p,
                                                 DLGPROC d, LPARAM l)
{
    HWND r;
    int k = dlg_kind(i, n);
    KIND_CALL(k, r = tx_CreateDialogIndirectParamA(i, n, p, grey_begin(k, d), l));
    if (k == TM_STATUS) {
        maybe_status(r);
        if (r && IsWindowVisible(r)) cover_scene_change(r);   /* created visible */
    }
    return r;
}
static INT_PTR WINAPI th_DialogBoxIndirectParamA(HINSTANCE i, LPCDLGTEMPLATEA n, HWND p,
                                                 DLGPROC d, LPARAM l)
{
    INT_PTR r;
    int k = dlg_kind(i, n);
    KIND_CALL(k, r = tx_DialogBoxIndirectParamA(i, n, p, under_begin(k, grey_begin(k, d)), l));
    under_end();
    return r;
}
/* Message boxes: Windows 95 look (owner decision 2026-11-14), w95box.c --
 * one flat #C0C0C0 face instead of today's white text panel, Windows 95
 * push buttons, cues shown, no fade; icons and font are Windows' own.
 * Every patched module's MessageBoxA (the engine's, and script DLLs'). */
static int WINAPI th_MessageBoxA(HWND h, LPCSTR t, LPCSTR c, UINT f)
{
    LONG prev = tbar_box(f);                  /* taskbar bar red / yellow while up */
    int r;
    fade_hook_thread();
    cover_drop();
    r = w95_message_box(tx_MessageBoxA, h, t, c, f);
    tbar_box_end(prev);
    return r;
}
/* A snapshot also holds what lay under the closed page.  Once the engine
 * hides or destroys one of its other top-level windows -- the background,
 * at the end of setup (v104: ShowWindow in 0x405F24, then PostQuitMessage
 * at 0x401A74) -- that picture is stale and the cover goes with it.
 * Owner 2026-11-14: after Finish the background vanished but the Finish
 * page stayed for nearly a second: the engine had left its message loop,
 * so the cover's timer could not fire until the process ended.  For the
 * same reason the cover goes when the engine posts its quit message. */
static void cover_backdrop_gone(HWND h)
{
    if (g_cover && h && h != g_cover && h != g_script_owner && !is_grey_top(h) && IsWindowVisible(h) &&
        !(GetWindowLongA(h, GWL_STYLE) & WS_CHILD))
        cover_drop();
}
/* Pages ending: their snapshot stays until the next one is painted. */
static BOOL WINAPI th_EndDialog(HWND h, INT_PTR r)
{
#ifdef TB_DIAG
    tb_log("XR engine EndDialog %p (%Id)", (void *)h, r);
#endif
    cover_closing(h);
    return tx_EndDialog(h, r);
}
static BOOL WINAPI th_DestroyWindow(HWND h)
{ cover_backdrop_gone(h); cover_closing(h); return tx_DestroyWindow(h); }
/* A cover only bridges one wizard page to the next.  When the engine
 * shows anything else -- its "Setup" status / copy-progress window (a
 * child of the background, STAT_PROP), or a top-level window that is not
 * a gray dialog -- the scene has moved on and the snapshot would hide it
 * (owner 2026-11-14: "check for potential snapshot issues and fix them
 * all"; SimCity 2000 demo's directory page over the starting copy). */
static void cover_scene_change(HWND h)
{
    LONG s;
    if (!g_cover || !h || h == g_cover || !IsWindow(h)) return;
    s = GetWindowLongA(h, GWL_STYLE);
    if (w95_prop_get(h, STAT_PROP) || (!(s & WS_CHILD) && !is_grey_top(h)))
        cover_drop();
}
static BOOL WINAPI th_ShowWindow(HWND h, int n)
{
    BOOL r;
    fade_hook_thread();
    if (n == SW_HIDE) cover_backdrop_gone(h);
    /* (owner, XP SP0 2026-11-29, kit CHK24 recording: the setup tool's
     * Browse... showed XP's Luna title bar for a moment before its Windows
     * 95 frame) the frame came after the window was on the screen, and on
     * XP w95_retheme_foreign took the not-yet-framed comdlg32 dialog at its
     * WM_SHOWWINDOW.  In the tool (IS3LookOnly) a hidden window is framed
     * before it is shown; setup's own order is unchanged. */
    if (g_look_only && n != SW_HIDE && h && !IsWindowVisible(h)) w95_frame_hook(h);
#ifdef TB_DIAG
    {
        char c[48];
        HWND f0 = GetForegroundWindow(), f1;
        c[0] = 0;
        GetClassNameA(h, c, sizeof c);
        r = tx_ShowWindow(h, n);
        f1 = GetForegroundWindow();
        if (!(GetWindowLongA(h, GWL_STYLE) & WS_CHILD))
            tb_log("FT engine ShowWindow(%p '%s', %d) -> %d; fg %p -> %p", (void *)h, c, n, r ? 1 : 0,
                   (void *)f0, (void *)f1);
    }
#else
    r = tx_ShowWindow(h, n);
#endif
    if (n != SW_HIDE) cover_scene_change(h);     /* once it is on the screen */
    if (n != SW_HIDE) w95_frame_hook(h);         /* a captioned window of the engine (BACKGROUNDCAPTION, ...) */
    if (n != SW_HIDE) w95_default_icon(h);       /* no icon: the Windows flag on its taskbar button */
    /* RC45: the uninstaller's new windows (its splash after Yes) answer the
     * taskbar's icon request before its thread goes on working */
    if (g_theme_only && n != SW_HIDE) w95_serve_icon_asks(h, 500);
    return r;
}
static VOID WINAPI th_PostQuitMessage(int code)
{ cover_drop(); mywav_stop_loop(); tx_PostQuitMessage(code); }
/* Old-style (non-Explorer) file dialogs get the wizard's Windows 95 look
 * too (owner, 2026-11-13): IS3's "Choose Directory" is GetOpenFileNameA
 * with _ISRES.DLL DIALOG 10500 as an old-style template (v104
 * 0x41CBB5), and comdlg32 builds it itself, past the dialog wrappers.
 * A hook procedure (the engine's, wrapped, or ours alone) answers the color
 * messages #C0C0C0 when the engine's hook returns none and hands the
 * push buttons to w95_btn_hook.  Explorer-style pickers are left as
 * Windows draws them (classic, today's colors); nothing
 * changes under High Contrast.  The caller's OPENFILENAME gets its own
 * Flags hook bit and lpfnHook back after the call. */
static LPOFNHOOKPROC g_ofn_orig;

static UINT_PTR CALLBACK grey_ofnhook(HWND h, UINT m, WPARAM w, LPARAM l)
{
    UINT_PTR r;
    if (m == WM_CHANGEUISTATE && cues_hide(w)) return TRUE;     /* declined */
    r = g_ofn_orig ? g_ofn_orig(h, m, w, l) : (UINT_PTR)(m == WM_INITDIALOG);
    switch (m) {
    case WM_INITDIALOG:
        EnumChildWindows(h, btn_hook_one, 0);
        no_fade(h);                       /* old-style template: h is the dialog */
        w95_frame_hook(h);                /* Windows 95 title bar */
        break;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
        btn_hook_one((HWND)l, 0);
        break;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
        btn_hook_one((HWND)l, 0);   /* comdlg32 adds "Network..." after init */
        /* fall through */
    case WM_CTLCOLORDLG:
        if (!r && grey_brush()) {
            if (m != WM_CTLCOLORDLG) SetBkColor((HDC)w, RGB(0xC0, 0xC0, 0xC0));
            return (UINT_PTR)grey_brush();
        }
        break;
    }
    return r;
}

static BOOL ofn_call_in(GetFileNameA_t real, LPOPENFILENAMEA o);

static BOOL ofn_call(GetFileNameA_t real, LPOPENFILENAMEA o)
{
    BOOL r;
    tbar_modal(1);                        /* thumbnail buttons grayed while it is up */
    r = ofn_call_in(real, o);
    tbar_modal(0);
    return r;
}

static BOOL ofn_call_in(GetFileNameA_t real, LPOPENFILENAMEA o)
{
    BOOL r;
    fade_hook_thread();                   /* the picker and its own boxes: no fade */
    cover_drop();                         /* a picker never opens under a cover */
    if (o && o->lStructSize >= 76u /* OPENFILENAME_SIZE_VERSION_400A */ &&
        !(o->Flags & OFN_EXPLORER) && classic_ok() && grey_brush()) {
        LPOFNHOOKPROC saved = g_ofn_orig, hook = o->lpfnHook;
        DWORD had = o->Flags & OFN_ENABLEHOOK;
        g_ofn_orig = had ? hook : NULL;
        o->Flags |= OFN_ENABLEHOOK;
        o->lpfnHook = grey_ofnhook;
        {
            int was = g_hl_ofn;
            DWORD wtid = g_hl_ofn_tid;
            HWND wpick = g_ofn_pick;
            g_hl_ofn = 1;
            g_hl_ofn_tid = GetCurrentThreadId();
            g_ofn_pick = NULL;                /* ofn_showing: this call's picker */
            r = real(o);
            g_ofn_pick = wpick;
            g_hl_ofn = was;
            g_hl_ofn_tid = wtid;
        }
        if (!had) o->Flags &= ~(DWORD)OFN_ENABLEHOOK;
        o->lpfnHook = hook;
        g_ofn_orig = saved;
        return r;
    }
    r = real(o);
    return r;
}

static BOOL WINAPI th_GetOpenFileNameA(LPOPENFILENAMEA o)
{ return ofn_call(tx_GetOpenFileNameA, o); }
static BOOL WINAPI th_GetSaveFileNameA(LPOPENFILENAMEA o)
{ return ofn_call(tx_GetSaveFileNameA, o); }

static FARPROC theme_wrap(const char *name, FARPROC inner)
{
#define TH(fn, T, mod) \
    if (!lstrcmpA(name, #fn)) { \
        FARPROC r = inner ? inner : (mod ? GetProcAddress(mod, #fn) : NULL); \
        if (!r) return NULL; \
        tx_##fn = (T)(anyfn)r; \
        return (FARPROC)(anyfn)th_##fn; \
    }
    TH(CreateWindowExA, CreateWindowExA_t, g_user32)
    TH(CreateDialogParamA, CreateDialogParamA_t, g_user32)
    TH(DialogBoxParamA, DialogBoxParamA_t, g_user32)
    TH(CreateDialogIndirectParamA, CreateDialogIndirectParamA_t, g_user32)
    TH(DialogBoxIndirectParamA, DialogBoxIndirectParamA_t, g_user32)
    TH(MessageBoxA, MessageBoxA_t, g_user32)
    TH(EndDialog, EndDialog_t, g_user32)
    TH(DestroyWindow, DestroyWindow_t, g_user32)
    TH(ShowWindow, ShowWindow_t, g_user32)
    TH(PostQuitMessage, PostQuitMessage_t, g_user32)
    TH(GetOpenFileNameA, GetFileNameA_t, g_comdlg32)
    TH(GetSaveFileNameA, GetFileNameA_t, g_comdlg32)
#undef TH
    return NULL;
}

/* ---- engine clocks -------------------------------------------------- */

/* PORT DEVIATION, a fix (owner request 2026-11-16: no 32-bit time that
 * breaks).  GetTickCount and timeGetTime count milliseconds since boot
 * in 32 bits and wrap after 49.7 days of uptime.  Every engine surveyed
 * (3.00.077 .. 5.53.168, 16 builds) makes deadlines as now + delay and
 * spins `while (now < deadline)` (3.00.116: 0x403697 4 s, 0x413AC0 7 s,
 * 0x43896D 30 s, 0x420E56 300 ms): a wrap during such a wait spins for
 * 49.7 days, one just before it skips the wait.  The engine image's own
 * calls get a clock that started an hour before the engine did: the
 * same rate, the same steps, coherent between the two functions, and
 * no wrap (or sign change) for the next 24.8 days of the engine's life.
 * The low 32 bits are what GetTickCount64 would give minus its value at
 * the start, so XP gets the same clock.  Script DLLs and other modules
 * keep the system clock.  (The engines' only Unix time, the CRT time()
 * kept by the file-handle statistics, is written and never read:
 * HANDOFF section 2, 2026-11-16.)  UNINST.EXE (ISX 2.12, the theme-only
 * build, owner 2026-11-16) gets the same clock: the same CRT statistics
 * (time() 0x41C720 -> 0x4239F8, write-only) and `now + delay` spins at
 * 0x40393D (a delay argument) and 0x41732A (7 s); its 2 s wait at
 * 0x4010DF is elapsed time already.  There the clock starts when this
 * DLL loads, as a static import, before the program's first line. */
#define TICK_ORIGIN 3600000u                  /* one hour, in ms */
typedef DWORD (WINAPI *ticks_t)(void);
static DWORD   g_tick_base, g_mm_base;
static int     g_ticks_on;
static ticks_t real_timeGetTime;
static HMODULE g_winmm;

static DWORD WINAPI hook_GetTickCount(void)
{
    return GetTickCount() - g_tick_base + TICK_ORIGIN;
}

static DWORD WINAPI hook_timeGetTime(void)
{
    return real_timeGetTime() - g_mm_base + TICK_ORIGIN;
}

/* At injection, before the engine's first instruction. */
static void ticks_init(void)
{
    g_winmm = GetModuleHandleA("winmm.dll");   /* a static import, or none */
    if (g_winmm)
        real_timeGetTime = (ticks_t)(anyfn)GetProcAddress(g_winmm, "timeGetTime");
    g_tick_base = GetTickCount();
    if (real_timeGetTime) g_mm_base = real_timeGetTime();
    g_ticks_on = 1;
}

static FARPROC hook_for_inner(const char *name, int engine);

/* ---- Tell Explorer the file associations changed ----------------------
 * PORT ADDITION (owner field round 5, 2026-11-16).  Explorer caches file
 * associations and drops them on SHChangeNotify(SHCNE_ASSOCCHANGED);
 * neither the 1996 unInstaller nor the IS3 engines send it (Windows 95's
 * Explorer reread them).
 *  - UNINST.EXE (theme-only build; owner: "Yes, add it"): after Rugrats
 *    Print Shop's uninstall every association key was gone (.rds ..
 *    .rbk, RugratsPrint.Project; owner's reg queries) yet Explorer kept
 *    the file type until it was restarted.
 *  - The engine image (owner: "carry over the icon refresh into the
 *    engine on install"): a script writing associations (Print Shop's
 *    [Associations]) shows its types and icons at once.
 * The program's registry calls are watched: a key opened or created as
 * HKEY_CLASSES_ROOT\..., or ...\Software\Classes\... under HKLM / HKCU
 * (or below such a handle) is remembered; deleting a key or value there
 * marks the run, and in the engine so does creating a key or setting a
 * value there.  The notice goes out once those changes have been quiet
 * for AN_QUIET ms (while the closing box is still up), and from the
 * program's ExitProcess if one is still pending.  A run that touches no
 * class key sends nothing.  Each hook calls
 * on to whatever else this file installs for the name (the engine's Apps
 * details hooks RegCreateKeyExA / RegCloseKey / ExitProcess), else the
 * real function.  re/assocnote_test.c. */
#define AN_MAXH 64
typedef LONG (WINAPI *RegOpenKeyA_t)(HKEY, LPCSTR, PHKEY);
typedef LONG (WINAPI *RegOpenKeyExA_an_t)(HKEY, LPCSTR, DWORD, REGSAM, PHKEY);
typedef LONG (WINAPI *RegCreateKeyExA_an_t)(HKEY, LPCSTR, DWORD, LPSTR, DWORD, REGSAM,
                                            LPSECURITY_ATTRIBUTES, PHKEY, LPDWORD);
typedef LONG (WINAPI *RegDelA_t)(HKEY, LPCSTR);
typedef LONG (WINAPI *RegSetValueExA_an_t)(HKEY, LPCSTR, DWORD, DWORD, const BYTE *, DWORD);
static RegOpenKeyA_t        an_RegOpenKeyA;
static RegOpenKeyExA_an_t   an_RegOpenKeyExA;
static RegCreateKeyExA_an_t an_RegCreateKeyExA;
static RegDelA_t            an_RegDeleteKeyA, an_RegDeleteValueA;
static RegSetValueExA_an_t  an_RegSetValueExA;
static RegCloseKey_t        an_RegCloseKey;
static ExitProcess_t        an_ExitProcess;
static HKEY                 an_keys[AN_MAXH];
static int                  an_on, an_engine_writes;
/* Owner, 2026-11-16: "what if the refresh icon functions are run on finish
 * but before dismissed and closed?"  The notice goes out once the class
 * keys have been quiet for AN_QUIET ms (a helper thread), i.e. while the
 * unInstaller's "Uninstall completed" box or the engine's Finish page is
 * still up; ExitProcess sends it too if a change came after that. */
#define AN_QUIET 1500
static volatile LONG        an_dirty;
static volatile DWORD       an_last;      /* tick of the last marking change */
static HANDLE               an_evt, an_thread;

static void an_send(void)
{
    typedef void (WINAPI *SHChangeNotify_t)(LONG, UINT, LPCVOID, LPCVOID);
    HMODULE sh = LoadLibraryA("shell32.dll");
    SHChangeNotify_t fn = sh ? (SHChangeNotify_t)(anyfn)GetProcAddress(sh, "SHChangeNotify") : NULL;
    if (fn) fn(0x08000000L /* SHCNE_ASSOCCHANGED */, 0 /* SHCNF_IDLIST */, NULL, NULL);
}

static DWORD WINAPI an_quiet_thread(LPVOID p)
{
    (void)p;
    for (;;) {
        DWORD idle;
        if (WaitForSingleObject(an_evt, INFINITE) != WAIT_OBJECT_0) return 0;
        while ((idle = GetTickCount() - an_last) < AN_QUIET)     /* wrap-safe */
            Sleep(AN_QUIET - idle);
        if (InterlockedExchange((LONG *)&an_dirty, 0)) an_send();
    }
}

static void an_mark(void)
{
    an_last = GetTickCount();
    InterlockedExchange((LONG *)&an_dirty, 1);
    if (!an_evt) an_evt = CreateEventA(NULL, FALSE, FALSE, NULL);
    if (an_evt && !an_thread) an_thread = CreateThread(NULL, 0, an_quiet_thread, NULL, 0, NULL);
    if (an_evt) SetEvent(an_evt);
}

static int an_tracked(HKEY h)
{
    int i;
    if (h == HKEY_CLASSES_ROOT) return 1;
    for (i = 0; i < AN_MAXH; i++)
        if (an_keys[i] && an_keys[i] == h) return 1;
    return 0;
}

/* "Software\Classes" or "Software\Classes\..." (any case), from the start. */
static int an_classes_path(LPCSTR sub)
{
    static const char pre[] = "software\\classes";
    size_t i;
    if (!sub || IsBadStringPtrA(sub, MAX_PATH)) return 0;
    while (*sub == '\\') sub++;
    for (i = 0; pre[i]; i++) {
        char c = sub[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        if (c != pre[i]) return 0;
    }
    return sub[i] == '\0' || sub[i] == '\\';
}

static int an_class_key(HKEY root, LPCSTR sub)
{
    return an_tracked(root) ||
           ((root == HKEY_LOCAL_MACHINE || root == HKEY_CURRENT_USER) && an_classes_path(sub));
}

static void an_note(HKEY h)
{
    int i;
    if (!h || an_tracked(h)) return;
    for (i = 0; i < AN_MAXH; i++)
        if (!an_keys[i]) { an_keys[i] = h; return; }
}

static LONG WINAPI an_hook_RegOpenKeyA(HKEY root, LPCSTR sub, PHKEY out)
{
    LONG r = an_RegOpenKeyA(root, sub, out);
    if (r == ERROR_SUCCESS && out && an_class_key(root, sub)) an_note(*out);
    return r;
}

static LONG WINAPI an_hook_RegOpenKeyExA(HKEY root, LPCSTR sub, DWORD opt, REGSAM sam, PHKEY out)
{
    LONG r = an_RegOpenKeyExA(root, sub, opt, sam, out);
    if (r == ERROR_SUCCESS && out && an_class_key(root, sub)) an_note(*out);
    return r;
}

static LONG WINAPI an_hook_RegCreateKeyExA(HKEY root, LPCSTR sub, DWORD res, LPSTR cls, DWORD opt,
                                           REGSAM sam, LPSECURITY_ATTRIBUTES sa, PHKEY out,
                                           LPDWORD disp)
{
    LONG r = an_RegCreateKeyExA(root, sub, res, cls, opt, sam, sa, out, disp);
    if (r == ERROR_SUCCESS && out && an_class_key(root, sub)) {
        an_note(*out);
        if (an_engine_writes) an_mark();
    }
    return r;
}

static LONG WINAPI an_hook_RegSetValueExA(HKEY h, LPCSTR v, DWORD res, DWORD type,
                                          const BYTE *data, DWORD n)
{
    LONG r = an_RegSetValueExA(h, v, res, type, data, n);
    if (r == ERROR_SUCCESS && an_engine_writes && an_tracked(h)) an_mark();
    return r;
}

static LONG WINAPI an_hook_RegDeleteKeyA(HKEY root, LPCSTR sub)
{
    LONG r = an_RegDeleteKeyA(root, sub);
    if (r == ERROR_SUCCESS && an_class_key(root, sub)) an_mark();
    return r;
}

static LONG WINAPI an_hook_RegDeleteValueA(HKEY h, LPCSTR v)
{
    LONG r = an_RegDeleteValueA(h, v);
    if (r == ERROR_SUCCESS && an_tracked(h)) an_mark();
    return r;
}

static LONG WINAPI an_hook_RegCloseKey(HKEY h)
{
    int i;
    for (i = 0; i < AN_MAXH; i++)
        if (an_keys[i] == h) an_keys[i] = NULL;
    return an_RegCloseKey(h);
}

static VOID WINAPI an_hook_ExitProcess(UINT code)
{
    if (InterlockedExchange((LONG *)&an_dirty, 0)) an_send();    /* not yet sent */
    an_ExitProcess(code);
}

/* engine: 1 for the engine image (creates and sets count too), 0 for
 * UNINST.EXE (deletes only). */
static void an_init(int engine)
{
    HMODULE adv = GetModuleHandleA("advapi32.dll");
    if (!adv) adv = LoadLibraryA("advapi32.dll");
    if (!adv) return;
    g_advapi32 = adv;          /* patch_module then takes the advapi32 imports */
    an_engine_writes = engine;
    an_on = 1;
}

/* The name's notice hook, its next link set to inner (another hook of
 * this file) or the real function; NULL for other names. */
static FARPROC an_wrap(const char *name, FARPROC inner)
{
    HMODULE m;
    FARPROC r;
    if (!an_on) return NULL;
#define AN(fn, T, mod) \
    if (!lstrcmpA(name, #fn)) { \
        m = (mod); \
        r = inner ? inner : (m ? GetProcAddress(m, #fn) : NULL); \
        if (!r) return NULL; \
        an_##fn = (T)(anyfn)r; \
        return (FARPROC)(anyfn)an_hook_##fn; \
    }
    AN(RegOpenKeyA, RegOpenKeyA_t, g_advapi32)
    AN(RegOpenKeyExA, RegOpenKeyExA_an_t, g_advapi32)
    AN(RegCreateKeyExA, RegCreateKeyExA_an_t, g_advapi32)
    AN(RegSetValueExA, RegSetValueExA_an_t, g_advapi32)
    AN(RegDeleteKeyA, RegDelA_t, g_advapi32)
    AN(RegDeleteValueA, RegDelA_t, g_advapi32)
    AN(RegCloseKey, RegCloseKey_t, g_advapi32)
    AN(ExitProcess, ExitProcess_t, g_kernel32)
#undef AN
    return NULL;
}

/* ---- Font registrations under WOW64 -----------------------------------
 * PORT FIX (owner field round 5, 2026-11-16; Rugrats Print Shop).  A
 * script installs a TrueType font by copying it to WINSYSDIR and naming
 * it under HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Fonts (or
 * WIN.INI [Fonts], mapped to the same key), with a path such as
 * C:\Windows\system32\Rugrats_.ttf.  The 32-bit engine's system32 is
 * SysWOW64 on disk, and that key is shared by both views, so Windows'
 * own (64-bit) font loading looks in the real System32 and finds
 * nothing: every registration dangles from the start (owner's Sandbox
 * readings: all 45 Print Shop values).  On Windows 95 and on 32-bit
 * Windows the path names the file, so: in the engine image, under WOW64,
 * a value written to that key or to WIN.INI [Fonts] whose path lies in
 * the system folder, for a file that is there in SysWOW64, gets the
 * SysWOW64 path, which names the same file for 32-bit and 64-bit
 * readers.  The script's AddFontResource / RemoveFontResource calls (a
 * script DLL call into gdi32) get the same path, the file the script
 * means whether or not the kernel's font loader sees WOW64's
 * redirection.  Anything else -- another key, a file only in System32,
 * a path outside the system folder, 32-bit Windows -- is unchanged.
 * Each hook calls on to whatever else this file installs for the name.
 * re/fontreg_test.c. */
#define FR_MAXH 16
typedef BOOL (WINAPI *WriteProfileStringA_t)(LPCSTR, LPCSTR, LPCSTR);
typedef BOOL (WINAPI *WritePrivateProfileStringA_t)(LPCSTR, LPCSTR, LPCSTR, LPCSTR);
typedef int  (WINAPI *AddFontResourceA_t)(LPCSTR);
typedef int  (WINAPI *AddFontResourceExA_t)(LPCSTR, DWORD, PVOID);
static RegOpenKeyA_t                fr_RegOpenKeyA;
static RegOpenKeyExA_an_t           fr_RegOpenKeyExA;
static RegCreateKeyExA_an_t         fr_RegCreateKeyExA;
static RegSetValueExA_an_t          fr_RegSetValueExA;
static RegCloseKey_t                fr_RegCloseKey;
static WriteProfileStringA_t        fr_WriteProfileStringA;
static WritePrivateProfileStringA_t fr_WritePrivateProfileStringA;
static AddFontResourceA_t           fr_AddFontResourceA, fr_RemoveFontResourceA;
static AddFontResourceExA_t         fr_AddFontResourceExA, fr_RemoveFontResourceExA;
static int     fr_on;
static HMODULE fr_gdi32;
static char    fr_sys[MAX_PATH], fr_wow[MAX_PATH];
static size_t  fr_syslen;
static CRITICAL_SECTION fr_cs;
/* Handles on the way to the Fonts key (HKLM-relative, lower case); a
 * level-by-level walk (3.00.077) is followed like hook_RegCreateKeyExA's. */
static struct { HKEY h; char path[64]; } fr_keys[FR_MAXH];
static const char fr_target[] = "software\\microsoft\\windows nt\\currentversion\\fonts";

/* path in the system folder and its file there in SysWOW64: out = the
 * SysWOW64 path, return 1; else 0. */
static int fr_map(LPCSTR p, char *out, size_t cap)
{
    DWORD a;
    if (!fr_on || !p || IsBadStringPtrA(p, MAX_PATH)) return 0;
    if (strlen(p) <= fr_syslen + 1 || p[fr_syslen] != '\\') return 0;
    if (CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, p, (int)fr_syslen,
                       fr_sys, (int)fr_syslen) != CSTR_EQUAL)
        return 0;
    if (strlen(fr_wow) + strlen(p + fr_syslen) >= cap) return 0;
    lstrcpyA(out, fr_wow);
    lstrcatA(out, p + fr_syslen);
    a = GetFileAttributesA(out);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

/* The HKLM-relative path behind root\sub, lower case, when it is the Fonts
 * key or a key on the way to it; else 0. */
static int fr_path(HKEY root, LPCSTR sub, char *out)
{
    char full[128];
    size_t n = 0, i, t = sizeof fr_target - 1;
    if (root == HKEY_LOCAL_MACHINE) {
        full[0] = '\0';
    } else {
        int k, found = 0;
        EnterCriticalSection(&fr_cs);
        for (k = 0; k < FR_MAXH; k++)
            if (fr_keys[k].h && fr_keys[k].h == root) {
                lstrcpyA(full, fr_keys[k].path);
                found = 1;
                break;
            }
        LeaveCriticalSection(&fr_cs);
        if (!found) return 0;
    }
    n = strlen(full);
    if (sub && !IsBadStringPtrA(sub, MAX_PATH)) {
        while (*sub == '\\') sub++;
        if (*sub) {
            size_t b = strlen(sub);
            if (n + 1 + b >= sizeof full) return 0;
            if (n) full[n++] = '\\';
            memcpy(full + n, sub, b + 1);
            n += b;
        }
    }
    while (n && full[n - 1] == '\\') full[--n] = '\0';
    if (n > t) return 0;
    for (i = 0; i < n; i++) {
        char c = full[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        if (c != fr_target[i]) return 0;
        full[i] = c;
    }
    if (n < t && n && fr_target[n] != '\\') return 0;   /* a whole level */
    lstrcpyA(out, full);
    return 1;
}

static void fr_note(HKEY root, LPCSTR sub, HKEY h)
{
    char p[128];
    int k, slot = -1;
    if (!h || kp_predefined(h) || !fr_path(root, sub, p)) return;
    EnterCriticalSection(&fr_cs);
    for (k = 0; k < FR_MAXH; k++) {
        if (fr_keys[k].h == h) { slot = k; break; }
        if (!fr_keys[k].h && slot < 0) slot = k;
    }
    if (slot >= 0) {
        fr_keys[slot].h = h;
        lstrcpynA(fr_keys[slot].path, p, sizeof fr_keys[slot].path);
    }
    LeaveCriticalSection(&fr_cs);
}

static int fr_fonts_key(HKEY h)
{
    int k, r = 0;
    EnterCriticalSection(&fr_cs);
    for (k = 0; k < FR_MAXH; k++)
        if (fr_keys[k].h && fr_keys[k].h == h) {
            r = !lstrcmpA(fr_keys[k].path, fr_target);
            break;
        }
    LeaveCriticalSection(&fr_cs);
    return r;
}

static LONG WINAPI fr_hook_RegOpenKeyA(HKEY root, LPCSTR sub, PHKEY out)
{
    LONG r = fr_RegOpenKeyA(root, sub, out);
    if (r == ERROR_SUCCESS && out) fr_note(root, sub, *out);
    return r;
}

static LONG WINAPI fr_hook_RegOpenKeyExA(HKEY root, LPCSTR sub, DWORD opt, REGSAM sam, PHKEY out)
{
    LONG r = fr_RegOpenKeyExA(root, sub, opt, sam, out);
    if (r == ERROR_SUCCESS && out) fr_note(root, sub, *out);
    return r;
}

static LONG WINAPI fr_hook_RegCreateKeyExA(HKEY root, LPCSTR sub, DWORD res, LPSTR cls, DWORD opt,
                                           REGSAM sam, LPSECURITY_ATTRIBUTES sa, PHKEY out,
                                           LPDWORD disp)
{
    LONG r = fr_RegCreateKeyExA(root, sub, res, cls, opt, sam, sa, out, disp);
    if (r == ERROR_SUCCESS && out) fr_note(root, sub, *out);
    return r;
}

static LONG WINAPI fr_hook_RegSetValueExA(HKEY h, LPCSTR v, DWORD res, DWORD type,
                                          const BYTE *data, DWORD n)
{
    char p[MAX_PATH];
    if (type == REG_SZ && data && n && n <= MAX_PATH && fr_fonts_key(h) &&
        memchr(data, '\0', n) && fr_map((LPCSTR)data, p, sizeof p))
        return fr_RegSetValueExA(h, v, res, type, (const BYTE *)p, (DWORD)strlen(p) + 1);
    return fr_RegSetValueExA(h, v, res, type, data, n);
}

static LONG WINAPI fr_hook_RegCloseKey(HKEY h)
{
    int k;
    EnterCriticalSection(&fr_cs);
    for (k = 0; k < FR_MAXH; k++)
        if (fr_keys[k].h == h) fr_keys[k].h = NULL;
    LeaveCriticalSection(&fr_cs);
    return fr_RegCloseKey(h);
}

static int fr_fonts_sec(LPCSTR sec)
{
    return sec && !IsBadStringPtrA(sec, 16) && !lstrcmpiA(sec, "fonts");
}

static BOOL WINAPI fr_hook_WriteProfileStringA(LPCSTR sec, LPCSTR key, LPCSTR val)
{
    char p[MAX_PATH];
    if (fr_fonts_sec(sec) && fr_map(val, p, sizeof p))
        return fr_WriteProfileStringA(sec, key, p);
    return fr_WriteProfileStringA(sec, key, val);
}

static BOOL WINAPI fr_hook_WritePrivateProfileStringA(LPCSTR sec, LPCSTR key, LPCSTR val,
                                                      LPCSTR file)
{
    char p[MAX_PATH];
    if (fr_fonts_sec(sec) && file && !IsBadStringPtrA(file, MAX_PATH) &&
        !lstrcmpiA(base_name(file), "win.ini") && fr_map(val, p, sizeof p))
        return fr_WritePrivateProfileStringA(sec, key, p, file);
    return fr_WritePrivateProfileStringA(sec, key, val, file);
}

static int WINAPI fr_hook_AddFontResourceA(LPCSTR f)
{
    char p[MAX_PATH];
    return fr_AddFontResourceA(fr_map(f, p, sizeof p) ? p : f);
}

static int WINAPI fr_hook_RemoveFontResourceA(LPCSTR f)
{
    char p[MAX_PATH];
    return fr_RemoveFontResourceA(fr_map(f, p, sizeof p) ? p : f);
}

static int WINAPI fr_hook_AddFontResourceExA(LPCSTR f, DWORD fl, PVOID r)
{
    char p[MAX_PATH];
    return fr_AddFontResourceExA(fr_map(f, p, sizeof p) ? p : f, fl, r);
}

static int WINAPI fr_hook_RemoveFontResourceExA(LPCSTR f, DWORD fl, PVOID r)
{
    char p[MAX_PATH];
    return fr_RemoveFontResourceExA(fr_map(f, p, sizeof p) ? p : f, fl, r);
}

/* Engine image, not the theme-only build: on under WOW64 only. */
static void fr_init(void)
{
    typedef UINT (WINAPI *GetSystemWow64DirectoryA_t)(LPSTR, UINT);
    GetSystemWow64DirectoryA_t gw = (GetSystemWow64DirectoryA_t)(anyfn)
        GetProcAddress(g_kernel32, "GetSystemWow64DirectoryA");
    UINT a, b;
    if (!gw || !g_advapi32) return;                 /* before XP x64: no WOW64 */
    a = GetSystemDirectoryA(fr_sys, sizeof fr_sys);
    b = gw(fr_wow, sizeof fr_wow);
    if (!a || a >= sizeof fr_sys || !b || b >= sizeof fr_wow) return;  /* 32-bit Windows */
    while (a > 3 && fr_sys[a - 1] == '\\') fr_sys[--a] = '\0';
    while (b > 3 && fr_wow[b - 1] == '\\') fr_wow[--b] = '\0';
    if (!lstrcmpiA(fr_sys, fr_wow)) return;
    fr_syslen = a;
    fr_gdi32 = GetModuleHandleA("gdi32.dll");
    InitializeCriticalSection(&fr_cs);
    fr_on = 1;
}

/* The name's font-path hook, its next link set to inner (another hook of
 * this file) or the real function; NULL for other names. */
static FARPROC fr_wrap(const char *name, FARPROC inner)
{
    FARPROC r;
    if (!fr_on) return NULL;
#define FR(fn, T, mod) \
    if (!lstrcmpA(name, #fn)) { \
        r = inner ? inner : ((mod) ? GetProcAddress((mod), #fn) : NULL); \
        if (!r) return NULL; \
        fr_##fn = (T)(anyfn)r; \
        return (FARPROC)(anyfn)fr_hook_##fn; \
    }
    FR(RegOpenKeyA, RegOpenKeyA_t, g_advapi32)
    FR(RegOpenKeyExA, RegOpenKeyExA_an_t, g_advapi32)
    FR(RegCreateKeyExA, RegCreateKeyExA_an_t, g_advapi32)
    FR(RegSetValueExA, RegSetValueExA_an_t, g_advapi32)
    FR(RegCloseKey, RegCloseKey_t, g_advapi32)
    FR(WriteProfileStringA, WriteProfileStringA_t, g_kernel32)
    FR(WritePrivateProfileStringA, WritePrivateProfileStringA_t, g_kernel32)
    FR(AddFontResourceA, AddFontResourceA_t, fr_gdi32)
    FR(RemoveFontResourceA, AddFontResourceA_t, fr_gdi32)
    FR(AddFontResourceExA, AddFontResourceExA_t, fr_gdi32)
    FR(RemoveFontResourceExA, AddFontResourceExA_t, fr_gdi32)
#undef FR
    return NULL;
}

/* hook_GetProcAddress: a script DLL call into gdi32 for a font function. */
static FARPROC fr_proc(HMODULE m, LPCSTR name)
{
    if (fr_on && !fr_gdi32) fr_gdi32 = GetModuleHandleA("gdi32.dll");   /* loaded later */
    if (!fr_on || !fr_gdi32 || m != fr_gdi32 || IS_INTRESOURCE(name)) return NULL;
    if (lstrcmpA(name, "AddFontResourceA") && lstrcmpA(name, "RemoveFontResourceA") &&
        lstrcmpA(name, "AddFontResourceExA") && lstrcmpA(name, "RemoveFontResourceExA"))
        return NULL;
    return fr_wrap(name, NULL);
}

/* A script DLL's own modal dialogs (2026-12-02, Let's Start Learning's
 * PRG_REQ.DLL): only under_begin's cover rule, nothing of the engine's
 * look (theme_wrap stays the engine's own). */
typedef INT_PTR (WINAPI *NdBox_t)(HINSTANCE, LPCSTR, HWND, DLGPROC, LPARAM);
typedef INT_PTR (WINAPI *NdBoxInd_t)(HINSTANCE, LPCDLGTEMPLATEA, HWND, DLGPROC, LPARAM);
static NdBox_t    nd_real_box;
static NdBoxInd_t nd_real_box_ind;
/* (owner 2026-12-02, XP SP0: PRG_REQ's box had the flat classic caption;
 * the original, XP's themed one) the call runs with frame theming on where
 * the process has it off (w95_rt_themed; no compositor only). */
struct nd_call { int ind; HINSTANCE i; const void *n; HWND p; DLGPROC d; LPARAM l; };
static INT_PTR nd_run(void *ctx)
{
    struct nd_call *c = (struct nd_call *)ctx;
    return c->ind ? nd_real_box_ind(c->i, (LPCDLGTEMPLATEA)c->n, c->p, c->d, c->l)
                  : nd_real_box(c->i, (LPCSTR)c->n, c->p, c->d, c->l);
}
static INT_PTR WINAPI nd_DialogBoxParamA(HINSTANCE i, LPCSTR n, HWND p, DLGPROC d, LPARAM l)
{
    struct nd_call c;
    INT_PTR r;
    c.ind = 0; c.i = i; c.n = n; c.p = p; c.d = under_begin(UNDER_SCRIPT, d); c.l = l;
#ifdef TB_DIAG
    tb_log("XR script DialogBoxParamA enter (owner %p)", (void *)p);
#endif
    r = w95_rt_themed(nd_run, &c);
    under_end();
    return r;
}
static INT_PTR WINAPI nd_DialogBoxIndirectParamA(HINSTANCE i, LPCDLGTEMPLATEA n, HWND p,
                                                 DLGPROC d, LPARAM l)
{
    struct nd_call c;
    INT_PTR r;
    c.ind = 1; c.i = i; c.n = n; c.p = p; c.d = under_begin(UNDER_SCRIPT, d); c.l = l;
    r = w95_rt_themed(nd_run, &c);
    under_end();
    return r;
}

/* (owner's host recording 2026-12-02, Let's Start Learning: "the welcome
 * page always redraws/flickers itself every time it's closed")  As
 * PRG_REQ's box closed, the bare background showed for ~200 ms before the
 * script's next Welcome came up: under the compositor a closed window's
 * pixels go at once, where Windows 95 (and XP) left them on the screen
 * until the next page painted over them.  Its EndDialog now leaves the
 * same closing snapshot an ended page leaves (cover_closing's rules: not
 * over a page still up, not while the status window shows); the next page
 * ends it as it shows, else its own COVER_MAX_MS.  Compositor only. */
typedef BOOL (WINAPI *NdEnd_t)(HWND, INT_PTR);
static NdEnd_t nd_real_end;
static BOOL WINAPI nd_EndDialog(HWND h, INT_PTR r)
{
    if (h && GetPropA(h, SCRIPT_DLG_PROP) && IsWindowVisible(h) && !IsIconic(h) && composited() &&
        !(GetWindowLongA(h, GWL_STYLE) & WS_CHILD) &&
        !(g_status_wnd && IsWindow(g_status_wnd) && IsWindowVisible(g_status_wnd))) {
        HWND ctx[2];
        ctx[0] = h;
        ctx[1] = NULL;
        EnumThreadWindows(GetWindowThreadProcessId(h, NULL), other_grey_one, (LPARAM)ctx);
        if (!ctx[1]) cover_show(h);           /* nothing of setup's under it: bridge to the next */
#ifdef TB_DIAG
        tb_log("XR script box %p ends (cover %s)", (void *)h, ctx[1] ? "no: a page under it" : "yes");
#endif
    }
    return nd_real_end(h, r);
}

static FARPROC hook_for(const char *name, int engine)
{
    FARPROC inner;
    if (!engine && !lstrcmpA(name, "DialogBoxParamA")) {
        if (!nd_real_box) nd_real_box = (NdBox_t)(anyfn)GetProcAddress(g_user32, "DialogBoxParamA");
        if (nd_real_box) return (FARPROC)(anyfn)nd_DialogBoxParamA;
    }
    if (!engine && !lstrcmpA(name, "DialogBoxIndirectParamA")) {
        if (!nd_real_box_ind)
            nd_real_box_ind = (NdBoxInd_t)(anyfn)GetProcAddress(g_user32, "DialogBoxIndirectParamA");
        if (nd_real_box_ind) return (FARPROC)(anyfn)nd_DialogBoxIndirectParamA;
    }
    if (!engine && !lstrcmpA(name, "EndDialog")) {
        if (!nd_real_end) nd_real_end = (NdEnd_t)(anyfn)GetProcAddress(g_user32, "EndDialog");
        if (nd_real_end) return (FARPROC)(anyfn)nd_EndDialog;
    }
    /* Windows 95 cursors (w95ui.c, owner 2026-11-16): every class a
     * patched module registers gets them; the engine's panel classes
     * still pass hook_RegisterClassA (it changes only those). */
    if (!lstrcmpA(name, "RegisterClassA") && real_RegisterClassA) {
        w95ui_set_next((FARPROC)(anyfn)hook_RegisterClassA, NULL);
        return (FARPROC)(anyfn)w95ui_RegisterClassA;
    }
    if (!lstrcmpA(name, "RegisterClassExA")) return (FARPROC)(anyfn)w95ui_RegisterClassExA;
    inner = hook_for_inner(name, engine);
    if (engine) {                          /* associations notice (an_wrap) */
        FARPROC a = an_wrap(name, inner), f;
        if (a) inner = a;
        f = fr_wrap(name, inner);              /* font registrations (WOW64) */
        if (f) inner = f;
    }
    if (engine && g_w95) {
        /* The engine: always.  UNINST.EXE: only as a fallback (uf_wrap). */
        FARPROC w = g_theme_only ? uf_wrap(name, inner) : w95_wrap(name, inner);
        if (w) return w;
    } else if (engine && !g_look_only) {
        /* no folder mapping: the delete guard alone (security review
         * 2026-11-27; sd_begin) */
        FARPROC w = sd_wrap(name, inner);
        if (w) return w;
    }
    if (engine || !lstrcmpA(name, "MessageBoxA")) {
        FARPROC w = theme_wrap(name, inner);
        if (w) return w;
    }
    return inner;
}

static FARPROC hook_for_inner(const char *name, int engine)
{
    /* Program Manager DDE without waiting on silent windows (ddecli.c):
     * the engine image, and UNINST.EXE in the theme-only build. */
    if (engine && g_dde_module && name[0] == 'D' && name[1] == 'd') {
        FARPROC d = ddecli_hook_for(name);
        if (d) return d;
    }
    if (engine && (g_ndispatch || g_shellcheck)) {
        if (!lstrcmpA(name, "GetVersion"))
            return (FARPROC)(anyfn)hook_GetVersion;
        if (!lstrcmpA(name, "GetVersionExA") && real_GetVersionExA)
            return (FARPROC)(anyfn)hook_GetVersionExA;
    }
    /* Engine clocks without the 49.7-day wrap: the engine image only. */
    if (engine && g_ticks_on) {
        if (!lstrcmpA(name, "GetTickCount")) return (FARPROC)(anyfn)hook_GetTickCount;
        if (!lstrcmpA(name, "timeGetTime") && real_timeGetTime)
            return (FARPROC)(anyfn)hook_timeGetTime;
    }
    /* Program-folder fix: the engine image's deletes are noted. */
    if (engine && !g_theme_only) {
        if (!lstrcmpA(name, "DeleteFileA") && real_DeleteFileA)
            return (FARPROC)(anyfn)note_DeleteFileA;
        if (!lstrcmpA(name, "RemoveDirectoryA") && real_RemoveDirectoryA)
            return (FARPROC)(anyfn)note_RemoveDirectoryA;
    }
    /* Write / WordPad stand-in: the engine image's program launches. */
    if (engine && !g_theme_only) {
        if (!lstrcmpA(name, "WinExec") && real_WinExec)
            return (FARPROC)(anyfn)hook_WinExec;
        if (!lstrcmpA(name, "CreateProcessA") && real_CreateProcessA)
            return (FARPROC)(anyfn)hook_CreateProcessA;
    }
    /* Apps details: the engine image's key creates and its exit. */
    if (engine && !g_theme_only) {
        if (!lstrcmpA(name, "RegCreateKeyExA") && real_RegCreateKeyExA)
            return (FARPROC)(anyfn)hook_RegCreateKeyExA;
        if (!lstrcmpA(name, "RegCloseKey") && real_RegCreateKeyExA && g_kp_init)
            return (FARPROC)(anyfn)hook_RegCloseKey;
        if (!lstrcmpA(name, "ExitProcess") && real_ExitProcess)
            return (FARPROC)(anyfn)hook_ExitProcess;
    }
    /* The script's own restart: the shutdown block off first (4e (ii)). */
    if (engine && !lstrcmpA(name, "ExitWindowsEx"))
        return (FARPROC)(anyfn)hook_ExitWindowsEx;
    /* Script INI reads: the engine image, WOW64, script dispatch found. */
    if (engine && g_active && g_ndispatch && real_GetPrivateProfileStringA &&
        !lstrcmpA(name, "GetPrivateProfileStringA"))
        return (FARPROC)(anyfn)hook_GetPrivateProfileStringA;
    /* Disk meters panel background (any Windows): the engine image. */
    if (engine && real_RegisterClassA && !lstrcmpA(name, "RegisterClassA"))
        return (FARPROC)(anyfn)hook_RegisterClassA;
    /* The disk-meters panel's and the status dialog's size: the engine
     * image, either site found. */
    if (engine && (g_vbar_units || g_stat_ret) && !lstrcmpA(name, "GetSystemMetrics")) {
        if (!real_GetSystemMetrics)
            real_GetSystemMetrics = (GetSystemMetrics_t)(anyfn)GetProcAddress(g_user32, "GetSystemMetrics");
        if (real_GetSystemMetrics) return (FARPROC)(anyfn)hook_GetSystemMetrics;
    }
    /* The free-space meter's ratio: the engine image, routine found. */
    if (engine && g_dm_ret[0] && !lstrcmpA(name, "GetDiskFreeSpaceA")) {
        if (!real_GetDiskFreeSpaceA)
            real_GetDiskFreeSpaceA = (GetDiskFreeSpaceA_t)(anyfn)GetProcAddress(g_kernel32, "GetDiskFreeSpaceA");
        if (real_GetDiskFreeSpaceA) return (FARPROC)(anyfn)hook_GetDiskFreeSpaceA;
    }
    /* The component dialog's "Space Available": the engine image, updater found. */
    if (engine && g_sp_ret && !lstrcmpA(name, "wsprintfA"))
        return (FARPROC)(anyfn)hook_wsprintfA;
    /* Engine-drawn control faces (bitmap frames): the engine image. */
    if (engine && real_GetSysColor && !lstrcmpA(name, "GetSysColor"))
        return (FARPROC)(anyfn)hook_GetSysColor;
    /* Script path copies (literal defaults): same conditions. */
    if (engine && g_active && g_ndispatch && real_lstrcpyA &&
        !lstrcmpA(name, "lstrcpyA"))
        return (FARPROC)(anyfn)hook_lstrcpyA;
    /* The Windows folder's listings without today's component stores. */
    if (engine && !g_theme_only && k_FindFirstFileA && k_FindNextFileA && k_FindClose) {
        if (!lstrcmpA(name, "FindFirstFileA") && !g_uninst[0])
            return (FARPROC)(anyfn)pr_FindFirstFileA;
        if (!lstrcmpA(name, "FindNextFileA")) return (FARPROC)(anyfn)pr_FindNextFileA;
        if (!lstrcmpA(name, "FindClose"))     return (FARPROC)(anyfn)pr_FindClose;
    }
    /* Uninstaller substitution: the engine image's own calls only. */
    if (engine && g_uninst[0]) {
        if (!lstrcmpA(name, "FindFirstFileA") && real_FindFirstFileA)
            return (FARPROC)(anyfn)hook_FindFirstFileA;
        if (!lstrcmpA(name, "CreateFileA") && real_CreateFileA)
            return (FARPROC)(anyfn)hook_CreateFileA;
        if (!lstrcmpA(name, "OpenFile") && real_OpenFile)
            return (FARPROC)(anyfn)hook_OpenFile;
        if (!lstrcmpA(name, "GetFileVersionInfoSizeA") && real_GetFileVersionInfoSizeA)
            return (FARPROC)(anyfn)hook_GetFileVersionInfoSizeA;
        if (!lstrcmpA(name, "GetFileVersionInfoA") && real_GetFileVersionInfoA)
            return (FARPROC)(anyfn)hook_GetFileVersionInfoA;
    }
    if (!lstrcmpA(name, "SetWindowTextA"))      return (FARPROC)(anyfn)hook_SetWindowTextA;
    if (!lstrcmpA(name, "SetDlgItemTextA"))     return (FARPROC)(anyfn)hook_SetDlgItemTextA;
    if (!lstrcmpA(name, "SendMessageA"))        return (FARPROC)(anyfn)hook_SendMessageA;
    if (!lstrcmpA(name, "SendDlgItemMessageA")) return (FARPROC)(anyfn)hook_SendDlgItemMessageA;
    if (!lstrcmpA(name, "LoadLibraryA"))        return (FARPROC)(anyfn)hook_LoadLibraryA;
    if (!lstrcmpA(name, "LoadLibraryExA"))      return (FARPROC)(anyfn)hook_LoadLibraryExA;
    if (!lstrcmpA(name, "GetProcAddress"))      return (FARPROC)(anyfn)hook_GetProcAddress;
    if (!lstrcmpA(name, "GetOpenFileNameA") && real_GetOpenFileNameA)
        return (FARPROC)(anyfn)hook_GetOpenFileNameA;
    if (!lstrcmpA(name, "GetSaveFileNameA") && real_GetSaveFileNameA)
        return (FARPROC)(anyfn)hook_GetSaveFileNameA;
    return NULL;
}

/* ---- Windows 95 selection highlight ----------------------------------
 * Owner, 2026-11-13: "text highlights should also be Win95 blue across
 * the board".  user32 paints the selection of its list boxes, edits and
 * combo edits, and comdlg32 that of its owner-drawn Drives / Directories
 * lists, with SetBkColor(GetSysColor(COLOR_HIGHLIGHT)) -- today #0078D7.
 * Those two modules' GDI32 imports of SetBkColor / SetTextColor are
 * wrapped: today's highlight colors become Windows 95's (#000080 behind
 * white) when the DC's window is one of the gray windows (it, or a window
 * above it, carries one of the Windows 95 painters' properties).  Every
 * other window and color is untouched; nothing under High Contrast. */
typedef COLORREF (WINAPI *SetColor_t)(HDC, COLORREF);
static SetColor_t real_SetBkColor, real_SetTextColor;

/* Not in Windows' own dialogs (owner, Vista 2026-12-01: the text selected
 * in Map Network Drive was navy, not Vista's light blue): they run inside
 * Choose Directory's call (g_hl_ofn) and inside the message of the control
 * that opened them (g_hl_ctl).  w: the window painted, or NULL when not
 * known (a memory DC, GetSysColor): the one active on this thread. */
static int hl_windows_own(HWND w)
{
    if (!w) w = GetActiveWindow();
    return w && w95_window_is_windows_own(w);
}

static int hl_grey_dc(HDC dc)
{
    HWND w;
    int depth;
    /* Painting from inside a gray control's own procedure counts whatever
     * the DC: a list box scrolling paints its rows into a memory DC first
     * (owner field run 2026-11-13: the highlight flashed #0078D7 while
     * scrolling fast; harness: WM_PRINTCLIENT into a memory DC). */
    w = WindowFromDC(dc);
    if (g_hl_ctl && g_hl_tid == GetCurrentThreadId() && !hl_windows_own(w)) return 1;
    for (depth = 0; w && depth < 16; depth++, w = GetAncestor(w, GA_PARENT)) {
        if (w95_prop_get(w, CTL_PROP) || w95_prop_get(w, CMB_PROP) || w95_prop_get(w, GREY_PROP) ||
            w95_prop_get(w, STAT_PROP) || w95_prop_get(w, DLGW_PROP) || w95_prop_get(w, W95_MB_PROP))
            return 1;
    }
    return 0;
}

static COLORREF c95_color(COLORREF c, int text);

static COLORREF WINAPI hl_SetBkColor(HDC dc, COLORREF c)
{
    COLORREF n = c95_color(c, 0);
    if (n != c && hl_grey_dc(dc) && classic_ok()) c = n;
    return real_SetBkColor(dc, c);
}

static COLORREF WINAPI hl_SetTextColor(HDC dc, COLORREF c)
{
    COLORREF n = c95_color(c, 1);
    if (n != c && hl_grey_dc(dc) && classic_ok()) c = n;
    return real_SetTextColor(dc, c);
}

/* Edit controls draw their text, selection included, through the LPK
 * edit callbacks (EditDrawText), which since Windows 10 1607 live in
 * gdi32full.dll (before it in gdi32.dll or lpk.dll: see the patch list
 * at start) and take the colors from its own USER32 GetSysColor
 * import and its internal SetBkColor -- past the user32 imports above
 * (harness: no SetBkColor / ExtTextOutW call with the highlight reached
 * user32's imports while a selected edit painted).  gdi32full's
 * GetSysColor import answers the Windows 95 highlight colors while
 * ctl_proc is running a gray control's own procedure (g_hl_ctl, set
 * around that call on the UI thread), and today's colors otherwise. */
static DWORD WINAPI hl_GetSysColor(int i)
{
    DWORD me = GetCurrentThreadId();
    if (((g_hl_ctl && g_hl_tid == me) || (g_hl_ofn && g_hl_ofn_tid == me)) &&
        (i == COLOR_HIGHLIGHT || i == COLOR_HIGHLIGHTTEXT) && classic_ok() && !hl_windows_own(NULL))
        return i == COLOR_HIGHLIGHT ? RGB(0, 0, 0x80) : RGB(0xFF, 0xFF, 0xFF);
    return real_GetSysColor(i);
}

/* The rest of a selected list row is FillRect with the system highlight
 * brush, which user32 does through its GDI32 PatBlt / PolyPatBlt imports
 * (harness: the text cell came out navy, the row around it #0078D7). */
typedef BOOL (WINAPI *PatBlt_t)(HDC, int, int, int, int, DWORD);
/* user32's PolyPatBlt entries on Windows 10/11 are 24 bytes: x, y, cx,
 * cy, brush and one more DWORD (harness log 2026-11-14: entry [1]'s
 * "brush" read back entry [0]'s brush handle, 24 bytes on).  A 20-byte
 * copy, as Wine declares POLYPATBLT, handed GDI misaligned rectangles
 * whenever a brush was swapped -- a combo box (CS_PARENTDC) then filled a
 * large part of Choose Directory white (owner field report, Nicktoons
 * Nick Tunes).  The entry is 24 bytes under WOW64 and 20 on native 32-bit
 * Windows: gdi32's own PolyPatBlt steps 0x18 in Vista / 7 / 8.1 and
 * (count * 3) * 8 in XP x64's 32-bit gdi32, all WOW64, but count * 5 * 4
 * in XP SP0 and 0x14 in 10 1507 x86 (re/FINDINGS.md "user32 before
 * win32u.dll"); so the stride is chosen by is3_on_wow64 (g_pp_stride),
 * and only x, y, cx, cy and the brush at offset 16 are read. */
typedef struct { int x, y, cx, cy; HBRUSH hbr; } polypat_t;
typedef BOOL (WINAPI *PolyPatBlt_t)(HDC, DWORD, void *, DWORD, DWORD);
static DWORD g_pp_stride = 24;
static PatBlt_t real_PatBlt;
static PolyPatBlt_t real_PolyPatBlt;

/* Today's system colors that user32 paints the gray controls with, and
 * Windows 95's values for them.  Besides the selection highlight, user32
 * repaints a list's scroll bar itself (arrows, thumb, dithered track)
 * every time the list scrolls, in today's light grays, before is3x86's
 * Windows 95 repaint; the compositor can show that in-between frame
 * (owner recording 2026-11-13, keyboard scrolling in Choose Directory:
 * the bar flashed light on alternate frames).  Within the gray windows
 * those brushes and colors are swapped too, so user32's own painting
 * already comes out Windows 95. */
static const struct { int idx; COLORREF w95; } c95_map[] = {
    { COLOR_HIGHLIGHT,    RGB(0, 0, 0x80) },
    { COLOR_BTNFACE,      RGB(0xC0, 0xC0, 0xC0) },
    { COLOR_3DLIGHT,      RGB(0xC0, 0xC0, 0xC0) },
    { COLOR_SCROLLBAR,    RGB(0xC0, 0xC0, 0xC0) },
    { COLOR_BTNSHADOW,    RGB(0x80, 0x80, 0x80) },
    { COLOR_3DDKSHADOW,   RGB(0, 0, 0) },
    { COLOR_BTNHIGHLIGHT, RGB(0xFF, 0xFF, 0xFF) },
};
#define C95_N ((int)(sizeof c95_map / sizeof c95_map[0]))
static HBRUSH g_c95_brush[C95_N];

/* c is already one of the Windows 95 colors the map produces (black,
 * white, #808080, #C0C0C0, navy): a color matched by value is then left
 * alone.  Owner field round 5, 2026-11-16: with COLOR_SCROLLBAR #000000
 * in the session, the edit's inner edge (today's #696969 -> our black
 * brush) matched it by color and was mapped again to #C0C0C0, a flat
 * edit outline (RDL1's folder page); the same for black text.  In a
 * stock scheme none of today's mapped colors is such a value, so
 * nothing changes there (re/txtcol_test.c). */
static int c95_is_target(COLORREF c)
{
    int k;
    for (k = 0; k < C95_N; k++)
        if (c == c95_map[k].w95) return 1;
    return 0;
}

static HBRUSH hl_brush_for(HDC dc, HBRUSH b)
{
    typedef HBRUSH (WINAPI *GetSysColorBrush_t)(int);
    static GetSysColorBrush_t gscb;
    int k;
    if (!gscb) gscb = (GetSysColorBrush_t)(anyfn)real_GetProcAddress(g_user32, "GetSysColorBrush");
    if (!b || !gscb) return NULL;
    for (k = 0; k < C95_N && b != gscb(c95_map[k].idx); k++) ;
    if (k == C95_N) {                     /* not a stock one: by its color */
        LOGBRUSH lb;
        if (GetObjectA(b, sizeof lb, &lb) != sizeof lb || lb.lbStyle != BS_SOLID) return NULL;
        if (c95_is_target(lb.lbColor)) return NULL;
        for (k = 0; k < C95_N && lb.lbColor != real_GetSysColor(c95_map[k].idx); k++) ;
        if (k == C95_N) return NULL;
    }
    if (real_GetSysColor(c95_map[k].idx) == c95_map[k].w95 ||
        !hl_grey_dc(dc) || !classic_ok()) return NULL;
    if (!g_c95_brush[k]) g_c95_brush[k] = CreateSolidBrush(c95_map[k].w95);
    return g_c95_brush[k];
}

/* The Windows 95 value for today's color c of a system color (text
 * colors: HIGHLIGHTTEXT too; the highlight itself only as a background),
 * or c itself.
 * A text color equal to today's window or button text is text, whatever
 * else shares its value, and is never mapped (owner field round 5,
 * 2026-11-16: in a session whose COLOR_SCROLLBAR had become #000000, the
 * black text user32 sets for a static matched it and turned Windows 95
 * #C0C0C0 -- message-box and status texts vanished on the gray face,
 * the wizard's (colored by the engine itself) did not; re/txtcol_test.c). */
static COLORREF c95_color(COLORREF c, int text)
{
    int k;
    if (text && c == real_GetSysColor(COLOR_HIGHLIGHTTEXT)) return RGB(0xFF, 0xFF, 0xFF);
    if (text && (c == real_GetSysColor(COLOR_WINDOWTEXT) || c == real_GetSysColor(COLOR_BTNTEXT)))
        return c;
    if (c95_is_target(c)) return c;                      /* already Windows 95 */
    for (k = text ? 1 : 0; k < C95_N; k++)
        if (c == real_GetSysColor(c95_map[k].idx)) return c95_map[k].w95;
    return c;
}

/* A monochrome pattern brush (the dithered scroll track) takes its two
 * colors from the DC's text and background colors, which user32 sets
 * itself: mapped around the call, restored after.  Returns 1 if mapped. */
static int c95_dc_colors(HDC dc, COLORREF *ot, COLORREF *ob)
{
    COLORREF t = GetTextColor(dc), b = GetBkColor(dc), nt = c95_color(t, 1), nb = c95_color(b, 0);
    if ((nt == t && nb == b) || !hl_grey_dc(dc) || !classic_ok()) return 0;
    *ot = real_SetTextColor(dc, nt);
    *ob = real_SetBkColor(dc, nb);
    return 1;
}

static BOOL WINAPI hl_PatBlt(HDC dc, int x, int y, int w, int h, DWORD rop)
{
    HBRUSH cur = (HBRUSH)GetCurrentObject(dc, OBJ_BRUSH), nb = hl_brush_for(dc, cur);
    HGDIOBJ old;
    BOOL r;
    if (!nb) {
        LOGBRUSH lb;
        COLORREF ot, ob;
        if (cur && GetObjectA(cur, sizeof lb, &lb) == sizeof lb && lb.lbStyle == BS_PATTERN &&
            c95_dc_colors(dc, &ot, &ob)) {
            r = real_PatBlt(dc, x, y, w, h, rop);
            real_SetTextColor(dc, ot);
            real_SetBkColor(dc, ob);
            return r;
        }
        return real_PatBlt(dc, x, y, w, h, rop);
    }
    old = SelectObject(dc, nb);
    r = real_PatBlt(dc, x, y, w, h, rop);
    SelectObject(dc, old);
    return r;
}

static BOOL WINAPI hl_PolyPatBlt(HDC dc, DWORD rop, void *pv, DWORD n, DWORD mode)
{
    BYTE cp[16 * 24];
    BYTE *pp = (BYTE *)pv;
    DWORD k, st = g_pp_stride;
    int any = 0;
    if (!pp || n > 16 || (st != 20 && st != 24)) return real_PolyPatBlt(dc, rop, pv, n, mode);
    int pat = 0;
    COLORREF ot = 0, ob = 0;
    BOOL r;
    memcpy(cp, pp, n * st);
    for (k = 0; k < n; k++) {
        polypat_t e;
        HBRUSH b, nb;
        LOGBRUSH lb;
        memcpy(&e, pp + k * st, sizeof e);
        b = e.hbr ? e.hbr : (HBRUSH)GetCurrentObject(dc, OBJ_BRUSH);
        nb = hl_brush_for(dc, b);
        if (nb) { memcpy(cp + k * st + 16, &nb, sizeof nb); any = 1; }
        else if (b && GetObjectA(b, sizeof lb, &lb) == sizeof lb && lb.lbStyle == BS_PATTERN) pat = 1;
    }
    if (pat) pat = c95_dc_colors(dc, &ot, &ob);
    r = real_PolyPatBlt(dc, rop, any ? (void *)cp : pv, n, mode);
    if (pat) { real_SetTextColor(dc, ot); real_SetBkColor(dc, ob); }
    return r;
}

/* A window's scroll bar is drawn by win32k in the kernel, from today's
 * system colors: no user-mode import or WM_CTLCOLORSCROLLBAR is involved
 * (harness: with every user32 GDI import mapped, the dithered track still
 * came out #F0F0F0; no WM_CTLCOLORSCROLLBAR reached a gray control or the
 * file-dialog hook).  user32 reaches it through its win32u imports
 * NtUserSetScrollInfo / ShowScrollBar / EnableScrollBar; for a gray
 * control the Windows 95 bar is drawn again the moment such a call
 * returns, instead of after the list has finished scrolling and
 * repainting -- that gap is what the compositor showed (owner recording
 * 2026-11-13).  No win32u (before Windows 10 1607): user32's own stubs
 * for SetScrollInfo and ShowScrollBar are hooked with these same wraps
 * (sb_hook_stubs, 2026-12-01); EnableScrollBar's is not found there. */
typedef int  (WINAPI *NtSetScrollInfo_t)(HWND, int, LPCSCROLLINFO, BOOL);
typedef BOOL (WINAPI *NtShowScrollBar_t)(HWND, int, BOOL);
typedef BOOL (WINAPI *NtEnableScrollBar_t)(HWND, UINT, UINT);
static NtSetScrollInfo_t   real_NtSetScrollInfo;
static NtShowScrollBar_t   real_NtShowScrollBar;
static NtEnableScrollBar_t real_NtEnableScrollBar;

static void sb_after(HWND h)
{
    if (h && w95_prop_get(h, CTL_PROP) && classic_ok()) ctl_nc_draw(h);
}

static int WINAPI sb_NtSetScrollInfo(HWND h, int bar, LPCSCROLLINFO si, BOOL redraw)
{
    int r;
    if (redraw && bar != SB_CTL && h && w95_prop_get(h, CTL_PROP) && classic_ok()) {
        /* a gray control: the kernel does not draw the bar at all (even a
         * redraw followed at once by ours was caught by the compositor now
         * and then: harness, keyboard scrolling, ~2% of frames), ours only */
        r = real_NtSetScrollInfo(h, bar, si, FALSE);
        ctl_nc_draw(h);
        return r;
    }
    r = real_NtSetScrollInfo(h, bar, si, redraw);
    if (redraw && bar != SB_CTL) sb_after(h);
    return r;
}

static BOOL WINAPI sb_NtShowScrollBar(HWND h, int bar, BOOL show)
{
    BOOL r = real_NtShowScrollBar(h, bar, show);
    if (bar != SB_CTL) sb_after(h);
    return r;
}

static BOOL WINAPI sb_NtEnableScrollBar(HWND h, UINT bar, UINT arrows)
{
    BOOL r = real_NtEnableScrollBar(h, bar, arrows);
    if (bar != SB_CTL) sb_after(h);
    return r;
}

/* Before win32u.dll (XP .. 10 1507; owner, 10 1507 x86 2026-12-01: the
 * list's bar still flickered with today's while scrolling) user32 calls
 * the kernel through stubs of its own: SetScrollInfo's and ShowScrollBar's
 * are hooked in place (stubhook.c; re/FINDINGS.md "SetScrollInfo before
 * win32u.dll"), so the wraps above run there too.  The original is the
 * stub's trampoline; the hook stays for the process's life.
 * EnableScrollBar's stub is not found (FINDINGS): its rare calls (a bar
 * going gray) keep a frame of today's look there. */
typedef void (*stub_fn)(void);                 /* stubhook.h (its stub_export clashes) */
BYTE *stub_setscrollinfo(BYTE *user32, int from_file);
BYTE *stub_showscrollbar(BYTE *user32);
stub_fn stub_hook(BYTE *stub, stub_fn repl);

static void sb_hook_stubs(void)
{
    BYTE *u = (BYTE *)GetModuleHandleA("user32.dll"), *stub;
    stub_fn tr;
    if (!u || real_NtSetScrollInfo) return;
    if ((stub = stub_setscrollinfo(u, 1)) != NULL &&
        (tr = stub_hook(stub, (stub_fn)(anyfn)sb_NtSetScrollInfo)) != NULL)
        real_NtSetScrollInfo = (NtSetScrollInfo_t)(anyfn)tr;
    if ((stub = stub_showscrollbar(u)) != NULL &&
        (tr = stub_hook(stub, (stub_fn)(anyfn)sb_NtShowScrollBar)) != NULL)
        real_NtShowScrollBar = (NtShowScrollBar_t)(anyfn)tr;
}

static void set_slot(FARPROC *slot, FARPROC to);

/* Every import slot of m that holds SetBkColor / SetTextColor / PatBlt /
 * PolyPatBlt (and, with sys, GetSysColor). */
static void hl_patch(HMODULE m, int sys)
{
    BYTE *base = (BYTE *)m;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)(void *)base;
    IMAGE_NT_HEADERS *nt;
    IMAGE_DATA_DIRECTORY *dd;
    IMAGE_IMPORT_DESCRIPTOR *imp;

    if (!m || !real_SetBkColor || !real_SetTextColor || dos->e_magic != IMAGE_DOS_SIGNATURE) return;
    nt = (IMAGE_NT_HEADERS *)(void *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return;
    dd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dd->VirtualAddress || !dd->Size) return;
    for (imp = (IMAGE_IMPORT_DESCRIPTOR *)(void *)(base + dd->VirtualAddress); imp->Name; imp++) {
        IMAGE_THUNK_DATA *iat = (IMAGE_THUNK_DATA *)(void *)(base + imp->FirstThunk);
        for (; iat->u1.Function; iat++) {
            FARPROC *slot = (FARPROC *)(void *)&iat->u1.Function;
            if (*slot == (FARPROC)(anyfn)real_SetBkColor)        set_slot(slot, (FARPROC)(anyfn)hl_SetBkColor);
            else if (*slot == (FARPROC)(anyfn)real_SetTextColor) set_slot(slot, (FARPROC)(anyfn)hl_SetTextColor);
            else if (sys && *slot == (FARPROC)(anyfn)real_GetSysColor) set_slot(slot, (FARPROC)(anyfn)hl_GetSysColor);
            else if (real_PatBlt && *slot == (FARPROC)(anyfn)real_PatBlt) set_slot(slot, (FARPROC)(anyfn)hl_PatBlt);
            else if (real_PolyPatBlt && *slot == (FARPROC)(anyfn)real_PolyPatBlt)
                set_slot(slot, (FARPROC)(anyfn)hl_PolyPatBlt);
            else if (real_NtSetScrollInfo && *slot == (FARPROC)(anyfn)real_NtSetScrollInfo)
                set_slot(slot, (FARPROC)(anyfn)sb_NtSetScrollInfo);
            else if (real_NtShowScrollBar && *slot == (FARPROC)(anyfn)real_NtShowScrollBar)
                set_slot(slot, (FARPROC)(anyfn)sb_NtShowScrollBar);
            else if (real_NtEnableScrollBar && *slot == (FARPROC)(anyfn)real_NtEnableScrollBar)
                set_slot(slot, (FARPROC)(anyfn)sb_NtEnableScrollBar);
        }
    }
}

/* ---- IAT patching --------------------------------------------------- */

static void set_slot(FARPROC *slot, FARPROC to)
{
    DWORD old;
    if (*slot == to) return;
    if (VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &old)) {
        *slot = to;
        VirtualProtect(slot, sizeof *slot, old, &old);
    }
}

static void patch_module(HMODULE m, int engine)
{
    BYTE *base = (BYTE *)m;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)(void *)base;
    IMAGE_NT_HEADERS *nt;
    IMAGE_DATA_DIRECTORY *dd;
    IMAGE_IMPORT_DESCRIPTOR *imp;

    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return;
    nt = (IMAGE_NT_HEADERS *)(void *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return;
    dd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dd->VirtualAddress || !dd->Size) return;
    g_dde_module = g_nt6 && engine && ddecli_module_ok(m);

    for (imp = (IMAGE_IMPORT_DESCRIPTOR *)(void *)(base + dd->VirtualAddress);
         imp->Name; imp++) {
        const char *dll = (const char *)(base + imp->Name);
        HMODULE target;
        IMAGE_THUNK_DATA *iat, *names;

        if (!lstrcmpiA(dll, "user32.dll"))        target = g_user32;
        else if (!lstrcmpiA(dll, "kernel32.dll")) target = g_kernel32;
        else if (g_comdlg32 && !lstrcmpiA(dll, "comdlg32.dll")) target = g_comdlg32;
        else if (engine && g_version && !lstrcmpiA(dll, "version.dll")) target = g_version;
        else if (engine && g_advapi32 && !lstrcmpiA(dll, "advapi32.dll")) target = g_advapi32;
        else if (engine && g_ticks_on && g_winmm && !lstrcmpiA(dll, "winmm.dll")) target = g_winmm;
        else continue;
        iat   = (IMAGE_THUNK_DATA *)(void *)(base + imp->FirstThunk);
        names = imp->OriginalFirstThunk
              ? (IMAGE_THUNK_DATA *)(void *)(base + imp->OriginalFirstThunk) : NULL;

        for (; iat->u1.Function; iat++, names = names ? names + 1 : NULL) {
            FARPROC *slot = (FARPROC *)(void *)&iat->u1.Function;
            FARPROC h = NULL;
            if (names && !IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) {
                IMAGE_IMPORT_BY_NAME *ibn =
                    (IMAGE_IMPORT_BY_NAME *)(void *)(base + names->u1.AddressOfData);
                h = hook_for((const char *)ibn->Name, engine);
            } else {
                /* No name table: match by the resolved address. */
                static const char *const all[] = { "SetWindowTextA",
                    "RegisterClassA", "RegisterClassExA",
                    "SetDlgItemTextA", "SendMessageA", "SendDlgItemMessageA",
                    "LoadLibraryA", "LoadLibraryExA", "GetProcAddress",
                    "GetOpenFileNameA", "GetSaveFileNameA",
                    "GetVersion", "GetVersionExA", "GetSystemMetrics",
                    "GetDiskFreeSpaceA", "wsprintfA", "FindFirstFileA", "CreateFileA", "OpenFile",
                    "GetFileVersionInfoSizeA", "GetFileVersionInfoA",
                    "GetPrivateProfileStringA",
                    "CreateDirectoryA", "GetFileAttributesA",
                    "MessageBoxA", "EndDialog", "DestroyWindow", "ShowWindow",
                    "PostQuitMessage", "CreateDialogParamA",
                    "DialogBoxParamA", "CreateWindowExA", "CreateDialogIndirectParamA",
                    "DialogBoxIndirectParamA", "DeleteFileA",
                    "RemoveDirectoryA", "SetFileAttributesA",
                    "SetCurrentDirectoryA", "MoveFileA", "MoveFileExA",
                    "RegCreateKeyExA", "RegCloseKey", "ExitProcess", "WinExec", "CreateProcessA",
                    "RegOpenKeyA", "RegDeleteKeyA", "RegDeleteValueA",
                    "RegOpenKeyExA", "RegSetValueExA",
                    "WriteProfileStringA", "WritePrivateProfileStringA",
                    "FindNextFileA", "FindClose",
                    "DdeInitializeA", "DdeUninitialize", "DdeGetLastError",
                    "DdeCreateStringHandleA", "DdeFreeStringHandle",
                    "DdeKeepStringHandle", "DdeQueryStringA",
                    "DdeCmpStringHandles", "DdeConnect", "DdeDisconnect",
                    "DdeClientTransaction", "DdeGetData", "DdeAccessData",
                    "DdeUnaccessData", "DdeFreeDataHandle",
                    "GetTickCount", "timeGetTime", "ExitWindowsEx" };
                size_t k;
                for (k = 0; k < sizeof all / sizeof all[0]; k++)
                    if (*slot == real_GetProcAddress(target, all[k])) {
                        h = hook_for(all[k], engine);
                        break;
                    }
            }
            if (h) set_slot(slot, h);
        }
    }
}

/* ---- init ----------------------------------------------------------- */

/* IS3_THEME_ONLY: this DLL is a static import of UNINST.EXE, so DllMain
 * runs during process start-up.  On current Windows the loader fills
 * the exe's own import table after the DLL initialisers have run
 * (measured 2026-11-15, Windows 11: a patch made in DllMain was gone by
 * the time the uninstaller's first dialog came up; the same DLL loaded
 * later patches fine), so the patch is made again from a user APC: the
 * loader ends start-up with NtTestAlert, which delivers it on the main
 * thread after every import is filled and before the exe's entry point.
 * The DllMain patch stays for loaders that fill the table first (XP). */
static VOID CALLBACK theme_apc(ULONG_PTR p)
{
    (void)p;
    patch_module(GetModuleHandleA(NULL), 1);
}

static void theme_after_loader(void)
{
    HANDLE t;
    if (!g_theme_only) return;
    if (DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &t,
                        THREAD_SET_CONTEXT, FALSE, 0)) {
        QueueUserAPC(theme_apc, t, 0);
        CloseHandle(t);
    }
}

static int init(void)
{
    char x86[MAX_PATH];
    DWORD n;

    g_user32   = GetModuleHandleA("user32.dll");
    g_kernel32 = GetModuleHandleA("kernel32.dll");
    if (!g_user32 || !g_kernel32) return 0;

    if (!GetWindowsDirectoryA(g_sysroot, sizeof g_sysroot)) g_sysroot[0] = '\0';

    real_SetWindowTextA      = (SetWindowTextA_t)(anyfn)GetProcAddress(g_user32, "SetWindowTextA");
    real_SetDlgItemTextA     = (SetDlgItemTextA_t)(anyfn)GetProcAddress(g_user32, "SetDlgItemTextA");
    real_RegisterClassA      = (RegisterClassA_t)(anyfn)GetProcAddress(g_user32, "RegisterClassA");
    real_GetSysColor         = (GetSysColor_t)(anyfn)GetProcAddress(g_user32, "GetSysColor");
    real_SendMessageA        = (SendMessageA_t)(anyfn)GetProcAddress(g_user32, "SendMessageA");
    real_SendDlgItemMessageA = (SendDlgItemMessageA_t)(anyfn)GetProcAddress(g_user32, "SendDlgItemMessageA");
    real_LoadLibraryA        = (LoadLibraryA_t)(anyfn)GetProcAddress(g_kernel32, "LoadLibraryA");
    real_LoadLibraryExA      = (LoadLibraryExA_t)(anyfn)GetProcAddress(g_kernel32, "LoadLibraryExA");
    real_GetProcAddress      = (GetProcAddress_t)(anyfn)GetProcAddress(g_kernel32, "GetProcAddress");
    real_GetVersion          = (GetVersion_t)(anyfn)GetProcAddress(g_kernel32, "GetVersion");
    real_GetVersionExA       = (GetVersionExA_t)(anyfn)GetProcAddress(g_kernel32, "GetVersionExA");
    /* The real OS (this DLL's own calls are never patched); 6.2 or more
     * on Windows 8.1 and later without a manifest, still >= 6.  The
     * kernel's own version first (osver.h): a compatibility mode on the
     * engine would make GetVersion say Windows 95 (owner 2026-11-29). */
    {
        DWORD maj = 0;
        if (is3_real_version(&maj, NULL, NULL)) g_nt6 = maj >= 6;
        else g_nt6 = real_GetVersion && (LOBYTE(LOWORD(real_GetVersion())) >= 6);
    }
    if (!real_SetWindowTextA || !real_SetDlgItemTextA || !real_SendMessageA ||
        !real_SendDlgItemMessageA || !real_LoadLibraryA ||
        !real_LoadLibraryExA || !real_GetProcAddress || !real_GetVersion)
        return 0;
    /* The engine may FreeLibrary the handle it got for "dsetup.dll",
     * which is this DLL: pin it so that never unloads us. */
    {
        HMODULE pin;
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_PIN |
                           GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                           (LPCSTR)(void *)&g_self, &pin);
    }
    /* comdlg32 is a static import of both engines, so it is already
     * mapped; a module without it simply has no file-dialog hook. */
    g_comdlg32 = GetModuleHandleA("comdlg32.dll");
    if (g_comdlg32) {
        real_GetOpenFileNameA = (GetFileNameA_t)(anyfn)GetProcAddress(g_comdlg32, "GetOpenFileNameA");
        real_GetSaveFileNameA = (GetFileNameA_t)(anyfn)GetProcAddress(g_comdlg32, "GetSaveFileNameA");
    }
    {   /* Windows 95 selection highlight in the gray windows */
        HMODULE gdi = GetModuleHandleA("gdi32.dll");
        if (gdi && real_GetSysColor) {
            real_SetBkColor   = (SetColor_t)(anyfn)GetProcAddress(gdi, "SetBkColor");
            real_SetTextColor = (SetColor_t)(anyfn)GetProcAddress(gdi, "SetTextColor");
            real_PatBlt       = (PatBlt_t)(anyfn)GetProcAddress(gdi, "PatBlt");
            real_PolyPatBlt   = (PolyPatBlt_t)(anyfn)GetProcAddress(gdi, "PolyPatBlt");
            {   /* see polypat_t */
                g_pp_stride = is3_on_wow64() ? 24 : 20;
            }
            {   /* user32's kernel calls that redraw a window's scroll bar */
                HMODULE w32u = GetModuleHandleA("win32u.dll");
                if (w32u) {
                    real_NtSetScrollInfo   = (NtSetScrollInfo_t)(anyfn)GetProcAddress(w32u, "NtUserSetScrollInfo");
                    real_NtShowScrollBar   = (NtShowScrollBar_t)(anyfn)GetProcAddress(w32u, "NtUserShowScrollBar");
                    real_NtEnableScrollBar = (NtEnableScrollBar_t)(anyfn)GetProcAddress(w32u, "NtUserEnableScrollBar");
                } else {
                    sb_hook_stubs();
                }
            }
            hl_patch(g_user32, 0);
            hl_patch(g_comdlg32, 1);                          /* its owner-drawn lists */
            hl_patch(GetModuleHandleA("gdi32full.dll"), 1);   /* edit text (LPK) */
            if (!GetModuleHandleA("gdi32full.dll")) {
                /* Before Windows 10 1607 the LPK edit callbacks are in
                 * gdi32.dll itself (8.1, 10 1507: lpk.dll and usp10.dll
                 * forward there; their gdi32 imports USER32 GetSysColor)
                 * or in lpk.dll, which draws a selection through
                 * Uniscribe's ScriptStringOut in usp10.dll (XP .. 7: both
                 * import GDI32 SetBkColor / SetTextColor, usp10 USER32
                 * GetSysColor too; lpk imports usp10, so both are loaded
                 * with it; re/FINDINGS.md "user32 before win32u.dll"). */
                hl_patch(gdi, 1);
                hl_patch(GetModuleHandleA("lpk.dll"), 1);
                hl_patch(GetModuleHandleA("usp10.dll"), 1);
            }
        }
    }

    /* Windows 95 sounds, cursors and no cursor shadow (w95ui.c): the
     * engine and UNINST.EXE alike; the WAVE resources are this DLL's. */
#ifdef IS3_THEME_ONLY
    /* the setup tool only (owner 2026-11-29): the cursor shadow by the
     * pointer, off only over the tool's own windows; setup, the engine
     * and UNINST.EXE keep it by the front */
    if (real_GetProcAddress(GetModuleHandleA(NULL), "IS3LookOnly")) {
        w95ui_shadow_by_pointer(w95_window_is_setups);
        w95_on_foreign_thread = w95ui_native_cursors_here;   /* Properties: the user's cursors */
        w95ui_set_native_test(w95_window_is_foreign);         /* Confirm File Delete: likewise */
        w95_menus_all_ours();                                 /* a right-drag's drop menu too */
    } else
#endif
    w95ui_set_native_test(native_window);                     /* Map Network Drive: the user's cursors */
    w95ui_init(g_self, NULL);

    if (g_theme_only) {           /* UNINST.EXE: the look only */
        /* One shared look DLL (owner 2026-11-27): a host exe that exports
         * IS3LookOnly (the setup picker, manual ZIP) gets the Windows 95
         * look and nothing of UNINST.EXE's own: no taskbar bar, forced
         * front or shut-down holder, no clock, associations notice or All
         * Users fallback, no "Pin to taskbar" removal or attention-flash
         * stop, no clean-up at WM_ENDSESSION.  Any other host, UNINST.EXE
         * under any name, as before. */
#ifdef IS3_THEME_ONLY
        g_look_only = real_GetProcAddress(GetModuleHandleA(NULL), "IS3LookOnly") != NULL;
#endif
        if (g_look_only) {
            tbar_look_only();
        } else {
            tbar_init_uninst(GetModuleHandleA(NULL));   /* its bar on the taskbar */
            ticks_init();             /* and the clock (hook_GetTickCount) */
            an_init(0);               /* and the associations notice */
            g_w95 = w95dirs_init() > 0;   /* All Users folders as a fallback (uf_wrap) */
        }
        patch_module(GetModuleHandleA(NULL), 1);
        track_module(GetModuleHandleA(NULL));
        theme_after_loader();
        return 1;
    }

    /* Windows 7+ taskbar progress and the About thumbnail button
     * (tbar.c, owner 2026-11-17): the engine only. */
    tbar_init(g_self);

    /* Program-folder fix (grpfix.c): before the engine image is patched. */
    real_DeleteFileA     = (DeleteFileA_t)(anyfn)GetProcAddress(g_kernel32, "DeleteFileA");
    real_WinExec         = (WinExec_t)(anyfn)GetProcAddress(g_kernel32, "WinExec");
    k_FindFirstFileA     = (FindFirstFileA_t)(anyfn)GetProcAddress(g_kernel32, "FindFirstFileA");
    k_FindNextFileA      = (FindNextFileA_t)(anyfn)GetProcAddress(g_kernel32, "FindNextFileA");
    k_FindClose          = (FindClose_t)(anyfn)GetProcAddress(g_kernel32, "FindClose");
    real_CreateProcessA  = (CreateProcessA_t)(anyfn)GetProcAddress(g_kernel32, "CreateProcessA");
    real_RemoveDirectoryA = (RemoveDirectoryA_t)(anyfn)GetProcAddress(g_kernel32, "RemoveDirectoryA");
    wd_init();                             /* package / private folders (SX) */
    grpfix_init();
    g_w95 = w95dirs_init() > 0;            /* Windows 95 shell folders */

    /* Apps details (appsinfo.c): advapi32 is a static import of every
     * engine, so it is already mapped. */
    appsinfo_init();
    g_advapi32 = GetModuleHandleA("advapi32.dll");
    an_init(1);                            /* associations notice (engine: writes count) */
    fr_init();                             /* font registrations under WOW64 */
    real_ExitProcess = (ExitProcess_t)(anyfn)GetProcAddress(g_kernel32, "ExitProcess");
    if (g_advapi32)
        real_RegCreateKeyExA = (RegCreateKeyExA_t)(anyfn)
            GetProcAddress(g_advapi32, "RegCreateKeyExA");
    if (!real_RegCreateKeyExA || !real_ExitProcess)
        real_RegCreateKeyExA = NULL, real_ExitProcess = NULL;   /* both or neither */
    if (g_advapi32)
        real_RegCloseKey = (RegCloseKey_t)(anyfn)GetProcAddress(g_advapi32, "RegCloseKey");
    if (real_RegCreateKeyExA && real_RegCloseKey && !g_kp_init) {
        InitializeCriticalSection(&g_kp_cs);   /* key handle -> path (3.00.077) */
        g_kp_init = 1;
    }

    /* Uninstaller substitution: the launcher sets IS3_X86_UNINST only
     * when UNINST.EXE (ISX 2.12) sits beside it.  version.dll is a static import
     * of both engines, so it is already mapped. */
    n = GetEnvironmentVariableA("IS3_X86_UNINST", g_uninst, sizeof g_uninst);
    if (n == 0 || n >= sizeof g_uninst) {
        g_uninst[0] = '\0';
    } else {
        DWORD a = GetFileAttributesA(g_uninst);
        g_version = GetModuleHandleA("version.dll");
        real_FindFirstFileA = (FindFirstFileA_t)(anyfn)GetProcAddress(g_kernel32, "FindFirstFileA");
        if (!g_theme_only && k_FindFirstFileA && k_FindNextFileA && k_FindClose)
            real_FindFirstFileA = pr_FindFirstFileA;   /* pruned listings beneath */
        real_CreateFileA    = (CreateFileA_t)(anyfn)GetProcAddress(g_kernel32, "CreateFileA");
        real_OpenFile       = (OpenFile_t)(anyfn)GetProcAddress(g_kernel32, "OpenFile");
        if (g_version) {
            real_GetFileVersionInfoSizeA = (GetFileVersionInfoSizeA_t)(anyfn)
                GetProcAddress(g_version, "GetFileVersionInfoSizeA");
            real_GetFileVersionInfoA = (GetFileVersionInfoA_t)(anyfn)
                GetProcAddress(g_version, "GetFileVersionInfoA");
        }
        if (a == INVALID_FILE_ATTRIBUTES || (a & FILE_ATTRIBUTE_DIRECTORY)) {
            g_uninst[0] = '\0';
        } else if (!real_GetFileVersionInfoSizeA || !real_GetFileVersionInfoA ||
                   !real_FindFirstFileA || !real_CreateFileA || !real_OpenFile) {
            /* Half a swap would compare one file's version and copy
             * another: all or nothing. */
            g_uninst[0] = '\0';
        } else {
            n = GetShortPathNameA(g_uninst, g_uninst_short, sizeof g_uninst_short);
            if (n == 0 || n >= sizeof g_uninst_short) g_uninst_short[0] = '\0';
            {   /* ISX 2.12's unInstaller (2.20.924.0) takes over: see
                 * hook_GetFileVersionInfoA.  Anything else (Method 1: the
                 * package's own uninst.exe beside the launcher) does not. */
                DWORD hv = 0, sz = real_GetFileVersionInfoSizeA(g_uninst, &hv);
                void *vb = sz ? HeapAlloc(GetProcessHeap(), 0, sz) : NULL;
                if (vb && real_GetFileVersionInfoA(g_uninst, 0, sz, vb)) {
                    DWORD *fi = fixed_info(vb, sz);
                    g_uninst_takeover = fi && fi[2] == 0x00020014u && fi[3] == 0x039C0000u;
                }
                if (vb) HeapFree(GetProcessHeap(), 0, vb);
            }
        }
    }

    /* The launcher whose windows LOGOCLOSE waits for (logo_broadcast). */
    {
        char pid[16];
        DWORD k = GetEnvironmentVariableA("IS3_X86_LAUNCHER", pid, sizeof pid);
        if (k > 0 && k < sizeof pid) {
            unsigned long v = strtoul(pid, NULL, 10);
            if (v && v != GetCurrentProcessId()) g_launcher_pid = (DWORD)v;
        }
    }

    /* Program Files rewrite: WOW64 only (both folders set and distinct).
     * The version lie and the dsetup stub apply regardless. */
    n = GetEnvironmentVariableA("ProgramW6432", g_pf64, sizeof g_pf64);
    if (n > 0 && n < sizeof g_pf64 &&
        (n = GetEnvironmentVariableA("ProgramFiles(x86)", x86, sizeof x86)) > 0 &&
        n < sizeof x86 && lstrcmpiA(g_pf64, x86)) {
        lstrcpynA(g_pf32, x86, sizeof g_pf32);
        g_pf64len = strlen(g_pf64);
        g_active = 1;
        /* Relative form for script INI values: both folders "X:\..." on
         * the same drive, compared without the drive. */
        real_GetPrivateProfileStringA = (GetPrivateProfileStringA_t)(anyfn)
            GetProcAddress(g_kernel32, "GetPrivateProfileStringA");
        real_lstrcpyA = (lstrcpyA_t)(anyfn)
            GetProcAddress(g_kernel32, "lstrcpyA");
        if (g_pf64len > 3 && strlen(g_pf32) > 3 && g_pf64[1] == ':' &&
            g_pf64[2] == '\\' && g_pf32[1] == ':' && g_pf32[2] == '\\' &&
            CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, g_pf64, 3,
                           g_pf32, 3) == CSTR_EQUAL) {
            lstrcpynA(g_rel64, g_pf64 + 3, sizeof g_rel64);
            lstrcpynA(g_rel32, g_pf32 + 3, sizeof g_rel32);
            g_rel64len = strlen(g_rel64);
        }
    }

    /* The engine image.  It is injected before the engine's first
     * instruction, so only system DLLs are loaded besides it; anything
     * the engine loads later goes through the LoadLibrary hooks. */
    find_dispatch(GetModuleHandleA(NULL));
    ticks_init();                           /* engine clocks, see hook_GetTickCount */
    patch_module(GetModuleHandleA(NULL), 1);
    track_module(GetModuleHandleA(NULL));   /* the engine's own dialogs */
    fxpace_patch(GetModuleHandleA(NULL));   /* bitmap transitions paced, fxpace.c */
    fxpace_on_step(cover_drop);             /* a page's bitmap dissolves in view */
    return 1;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = (HMODULE)inst;
        DisableThreadLibraryCalls(inst);
#ifdef IS3_THEME_ONLY
        /* version.dll's exports first: without them the process cannot
         * use the real DLL through us, so fail the load (the uninstaller
         * then does not start, as for any missing import). */
        if (!verproxy_load()) return FALSE;
#endif
        init();
    }
    return TRUE;
}
