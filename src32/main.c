/* main.c -- InstallShield3 setup launcher, 32-bit x86 reimplementation.
 *
 * Sequence, following sub_196C -> sub_1046 in the original:
 *
 *   1  locate our own directory (the package root)
 *   2  read setup.ini
 *   3  classify the platform                        -> selector
 *   4  resolve the engine container                 -> Error 102 / 150
 *   5  resolve + check the support library          -> Error 150
 *   6  find a temp directory with room              -> Error 101
 *   7  extract the engine container members         -> Error 112
 *   8  write the three handoff files
 *   9  start the engine, then the deleter agent (isdel.c)
 *  10  stay until the bootstrap dialog closes (with -SMS: until the
 *      deleter reports ISDEL_MSG_DELDONE), then exit
 *
 * Cleanup of the extracted engine set is NOT done here on success, as in
 * the original: the launcher records it in %WINDIR%\_delis43.ini and the
 * deleter agent removes it.  The agent starts right after the engine and
 * runs alongside both the launcher (while the dialog is up) and the
 * engine; it finds the running engine in use on every 3 s tick and
 * deletes the set once the engine has exited.
 *
 * Deviations from the original, each deliberate:
 *
 *  - The 2-second GetTickCount spin before the failure dialog is
 *    replaced by a real wait on the process handle.  The spin existed to
 *    give the failed child time to die before its files were deleted;
 *    waiting on the handle does that correctly instead of hopefully.
 *  - _setup.dll is probed for presence (Error 103) but never loaded: it
 *    is a 16-bit NE DLL and a 32-bit process cannot LoadLibrary it.  The
 *    bootstrap dialog's resources are read from it by setupres.c (NE ->
 *    Win32 in memory); its error strings are compiled into this binary.
 *  - The support library is checked before the engine starts, so a
 *    16-bit package is refused here with Error 150 rather than by the
 *    engine's own dialog after it has already appeared.
 */
#include "is3pack.h"
#include "is3lib.h"
#include "is3util.h"
#include "is3err.h"
#include "platform.h"
#include "tempdir.h"
#include "setupini.h"
#include "handoff.h"
#include "statusdlg.h"
#include "holders.h"
#include "isdel.h"
#include "mainwnd.h"
#include "x86inject.h"
#include "setupres.h"
#include "enginejob.h"
#include "pkghold.h"
#include "ansipath.h"
#include "osver.h"

#include <windows.h>
#include <commctrl.h>
#include "w95box.h"
#include "w95ui.h"
#include "tbar.h"
#include "fgtrace.h"
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *g_app = "Setup";

/* The conversion in a format string: 's', 'd', 0 for none, '?' for
 * anything else or more than one ("%%" is a literal). */
static char fmt_conv(const char *f)
{
    char c = 0;
    for (; *f; f++) {
        if (*f != '%') continue;
        if (f[1] == '%') { f++; continue; }
        if (c || (f[1] != 's' && f[1] != 'd')) return '?';
        c = f[1];
        f++;
    }
    return c;
}

/* Error box, as the original's sub_1630 (LoadString text + caption,
 * wsprintf, MessageBox).  Text and caption come from the package's
 * _SETUP.DLL (strings 7061..7068, caption 7110; owner decision
 * 2026-11-13), except Error 103: _SETUP.DLL is missing, so its text 7067
 * and caption 7112 are the launcher's own (launcher.rc), as SETUP.EXE's
 * are.  is3err.c's built-in texts when neither is available. */
/* 32-bit Windows (native x86, not WOW64): it can run 16-bit programs.
 * GetNativeSystemInfo is XP's; without it the system is older and 32-bit. */
static int native_x86(void)
{
    typedef void (WINAPI *gnsi_t)(LPSYSTEM_INFO);
    gnsi_t gnsi = (gnsi_t)(void (*)(void))GetProcAddress(GetModuleHandleA("kernel32.dll"),
                                                         "GetNativeSystemInfo");
    SYSTEM_INFO si;
    memset(&si, 0, sizeof si);
    if (!gnsi) return 1;
    gnsi(&si);
    return si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_INTEL;
}

static void fail(is3_error e, const char *arg, unsigned long num)
{
    char msg[1024], pkgfmt[1024], title[128];
    const char *fmt = e == IS3E_ENGINE_IS_16BIT && native_x86()
                      ? is3_error_text_16bit_native32() : is3_error_text(e);
    int id = is3_error_strid(e);

    /* A package string is a printf format here: use it only when it has
     * the same single %s / %d (or none) as the built-in text. */
    if (e == IS3E_NO_SETUP_DLL) {
        /* No _SETUP.DLL: SETUP.EXE's own 7067 / 7112, as sub_1630. */
        HINSTANCE self = GetModuleHandleA(NULL);
        if (LoadStringA(self, 7067, pkgfmt, (int)sizeof pkgfmt) > 0)
            fmt = pkgfmt;
        if (LoadStringA(self, 7112, title, (int)sizeof title) <= 0)
            lstrcpynA(title, is3_error_title(), (int)sizeof title);
    } else {
        if (id &&
            is3_setupres_pkgstring((unsigned)id, pkgfmt, (int)sizeof pkgfmt) > 0 &&
            fmt_conv(pkgfmt) == fmt_conv(fmt))
            fmt = pkgfmt;
        if (is3_setupres_pkgstring(7110, title, (int)sizeof title) <= 0)
            lstrcpynA(title, is3_error_title(), (int)sizeof title);
    }

    if (strstr(fmt, "%s") && arg)      _snprintf(msg, sizeof msg, fmt, arg);
    else if (strstr(fmt, "%d"))        _snprintf(msg, sizeof msg, fmt, (int)num);
    else                               lstrcpynA(msg, fmt, sizeof msg);
    msg[sizeof msg - 1] = '\0';

    {   /* red on the dialog's taskbar bar if extraction had started (tbar.c) */
        LONG prev = tbar_box(MB_ICONSTOP);
        w95_message_box(MessageBoxA, NULL, msg, title, MB_OK | MB_ICONSTOP | MB_SETFOREGROUND);
        tbar_box_end(prev);
    }
}

static unsigned char *slurp(const char *path, size_t *len)
{
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD size, got = 0;
    unsigned char *buf;
    if (h == INVALID_HANDLE_VALUE) return NULL;
    size = GetFileSize(h, NULL);
    if (size == INVALID_FILE_SIZE || size == 0) { CloseHandle(h); return NULL; }
    buf = (unsigned char *)malloc(size);
    if (!buf) { CloseHandle(h); return NULL; }
    if (!ReadFile(h, buf, size, &got, NULL) || got != size) {
        free(buf); CloseHandle(h); return NULL;
    }
    CloseHandle(h);
    *len = got;
    return buf;
}

static int write_file(const char *path, const unsigned char *d, size_t n)
{
    HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD w = 0;
    int ok;
    if (h == INVALID_HANDLE_VALUE) return 0;
    ok = WriteFile(h, d, (DWORD)n, &w, NULL) && w == (DWORD)n;
    CloseHandle(h);
    return ok;
}

/* PORT ADDITION (owner request 2026-11-15: DPI awareness for the
 * launcher, the engine, every dialog and the uninstaller).  Windows'
 * "System (Enhanced)" mode, GDI scaling: the process stays DPI-unaware
 * (every window keeps its 96-dpi pixel layout, as the 16-bit originals
 * and the Windows 95 look need), but on a scaled display Windows draws
 * its GDI text and lines at the real resolution instead of stretching a
 * 96-dpi bitmap, so text is sharp.  Windows 10 1703 (build 15063) and
 * later; nothing changes at 100 %.  The launcher and UNINST.EXE carry it
 * in their manifests; the engine (and the port's own LZWSERV
 * replacement) get it from an external manifest written beside them
 * (<name>.manifest; neither image has one of its own -- checked by
 * re/gdiscale_test.c, which shows Windows reading such a manifest for a
 * ._MP name).  Only written where GDI scaling exists, so older Windows
 * see exactly the original's file set.  Registered with _ISDEL like the
 * engine set, so it goes with it. */
static const char GDI_MANIFEST[] =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n"
    "<assembly xmlns=\"urn:schemas-microsoft-com:asm.v1\" manifestVersion=\"1.0\">\r\n"
    "  <application xmlns=\"urn:schemas-microsoft-com:asm.v3\">\r\n"
    "    <windowsSettings>\r\n"
    "      <gdiScaling xmlns=\"http://schemas.microsoft.com/SMI/2017/WindowsSettings\">true</gdiScaling>\r\n"
    "    </windowsSettings>\r\n"
    "  </application>\r\n"
    "</assembly>\r\n";

static int gdi_scaling_os(void)
{
    /* the kernel's own version (osver.h; a compatibility mode can change
     * what RtlGetVersion reports) */
    DWORD maj = 0, min = 0, build = 0;
    if (!is3_real_version(&maj, &min, &build)) return 0;
    return maj > 10 || (maj == 10 && build >= 15063);
}

/* exe's external manifest name, or 0 if it does not fit. */
static int gdi_manifest_path(char *out, size_t cap, const char *exe)
{
    size_t n = strlen(exe);
    if (n + sizeof ".manifest" > cap) return 0;
    memcpy(out, exe, n);
    memcpy(out + n, ".manifest", sizeof ".manifest");
    return 1;
}

static void write_gdi_manifest(const char *exe)
{
    char man[MAX_PATH];
    if (!gdi_scaling_os() || !gdi_manifest_path(man, sizeof man, exe)) return;
    if (write_file(man, (const unsigned char *)GDI_MANIFEST,
                   sizeof GDI_MANIFEST - 1))
        is3_isdel_register_alt(man);
}

/* Our own command-line ARGUMENTS, with the program name removed.  This is
 * what the original copies into its command buffer at 0x0D92.
 *
 * PORT ADDITION (NtVdm64 deployment, 2026-11-12): when pkg is not NULL
 * the leading -is3pkg"<setup program>" is taken out and its directory
 * goes to pkg (see is3_take_pkg_switch).  *pkgrc gets that function's
 * result.
 *
 * PORT ADDITION (2026-11-13): an unquoted program name is matched against
 * our own full and short paths before falling back to "up to the first
 * blank", so an NtVdm64 mapping to a Program Files path with spaces still
 * leaves -is3pkg first (is3_skip_argv0). */
/* The package's 16-bit setup program as -is3pkg named it ("" if not). */
static char g_stub[MAX_PATH];

static void self_args(char *out, size_t cap, char *pkg, size_t pkgcap,
                      int *pkgrc)
{
    const char *p = is3_cmdline();               /* ANSI-safe (ansipath.c) */
    char full[MAX_PATH], shrt[MAX_PATH];
    const char *self[2];
    DWORD len;

    out[0] = '\0';
    if (!p) return;

    full[0] = shrt[0] = '\0';
    if (!is3_self_path(full, sizeof full)) full[0] = '\0';
    if (full[0]) {
        len = GetShortPathNameA(full, shrt, sizeof shrt);
        if (len == 0 || len >= sizeof shrt) shrt[0] = '\0';
    }
    self[0] = full;
    self[1] = shrt;
    p = is3_skip_argv0(p, self, 2);

    lstrcpynA(out, p, (int)cap);

    if (pkg) {
        (void)is3_pkg_switch_file(out, g_stub, sizeof g_stub);
        *pkgrc = is3_take_pkg_switch(out, pkg, pkgcap);
    }

    /* Trim trailing whitespace left by the removal. */
    {
        size_t n = strlen(out);
        while (n > 0 && (out[n - 1] == ' ' || out[n - 1] == '\t')) out[--n] = '\0';
    }
}

/* The engine started but never became responsive: the holder list is
 * the single most useful thing we can tell the user.  Not fatal.
 *
 * Owner field report 2026-11-14: the box listed only the engine itself
 * ("InstallShield Engine EXE"), which always holds its own executable,
 * and as a modal MessageBox it stayed up after the engine had come up.
 * Now the engine's own process is left out (no other holder: no box),
 * and the box runs on its own thread so the launcher keeps waiting; it
 * is closed as soon as the engine responds, its logo closes or it
 * exits (wedge_box_close). */
typedef struct {
    char   msg[1536];
    HANDLE thread;
    DWORD  tid;
} wedge_box;

static DWORD WINAPI wedge_box_thread(LPVOID p)
{
    wedge_box *b = (wedge_box *)p;
    w95_message_box(MessageBoxA, NULL, b->msg, "Setup",
                    MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
    return 0;
}

static int report_wedged_engine(const char *enginebin, DWORD engine_pid, wedge_box *b)
{
    char detail[1024];
    detail[0] = '\0';
    b->thread = NULL;
    b->tid = 0;
    if (!is3_describe_holders(enginebin, engine_pid, detail, sizeof detail)) return 0;
    sprintf(b->msg,
        "Setup has started but is not responding.  These "
        "programs are holding the setup engine open and may "
        "be the cause:\r\n\r\n%s\r\n"
        "Setup will keep waiting.  Closing the program(s) "
        "above may let it continue.", detail);
    b->thread = CreateThread(NULL, 0, wedge_box_thread, b, 0, &b->tid);
    return b->thread != NULL;
}

static BOOL CALLBACK wedge_box_close_one(HWND h, LPARAM l)
{
    (void)l;
    PostMessageA(h, WM_CLOSE, 0, 0);
    return TRUE;
}

/* Closes the box if it is still up (the user may have pressed OK). */
static void wedge_box_close(wedge_box *b)
{
    if (!b->thread) return;
    if (WaitForSingleObject(b->thread, 0) == WAIT_TIMEOUT) {
        EnumThreadWindows(b->tid, wedge_box_close_one, 0);
        WaitForSingleObject(b->thread, 5000);
    }
    CloseHandle(b->thread);
    b->thread = NULL;
}

/* 1 once the engine is responsive (idle for input) or gone. */
static int engine_settled(HANDLE proc)
{
    DWORD r;
    if (WaitForSingleObject(proc, 0) == WAIT_OBJECT_0) return 1;
    r = WaitForInputIdle(proc, 0);
    return r == 0 || r == WAIT_FAILED;
}

/* The launcher's own switches, as the original's parser at 0x0DA8-0x0FD6
 * reads them: a '-' or '/' at the start of a token, then a
 * case-insensitive letter.
 *
 *   z    [0x1C] = 0      suppress the default " -z1"        (0x0EE2)
 *   sms  [0x1A] = 1      stay until the install finishes    (0x0F23)
 *   s    [0x18] = 1      no bootstrap dialog, hence "-c"     (0x0F2C)
 *   m1   [0x2E] = 1      user gave -m1<serial>              (0x0F6F)
 *   m    [0x2A] = [0x2C] = 1   user gave -m[<name>]         (0x0F94)
 *
 * "-sm" followed by anything but 's' sets neither.  The -m / -m1
 * arguments are skipped with sub_154A's token rule (a leading " or '
 * runs to the matching quote, otherwise to a space), so a quoted MIF name
 * cannot hide a switch.  -f<name> is copied out the same way (0x0E4F).
 * Other argument-taking switches (-d, -e) are not skipped past here;
 * their arguments are paths or names that do not begin a new token with
 * '-' or '/'.
 *
 * -SMS keeps the launcher running after the dialog closes, until the
 * deleter broadcasts ISDEL_MSG_DELDONE ([0x1A]: the dialog's WM_DESTROY
 * does not quit, 0x3D12 via [0xDDA]; wndproc 0x0170 quits on DELDONE). */
typedef struct {
    int z1;          /* [0x1C], initialized to 1 at 0x0D7E */
    int no_dialog;   /* [0x18] */
    int sms;         /* [0x1A] */
    int mif;         /* [0x2C] (and [0x2A]) */
    int mif_serial;  /* [0x2E] */
    int f;           /* [0x20] (v104 [0x1264]): user gave -f<script> */
    char fname[MAX_PATH];  /* [0x1338]: that name, quotes stripped */
} launcher_switches;

/* sub_154A's scan: past a token that may be quoted with " or '. */
static const char *skip_arg_token(const char *p)
{
    char delim = ' ';
    if (*p == '"' || *p == '\'') delim = *p++;
    while (*p && *p != delim) p++;
    if (delim != ' ' && *p == delim) p++;
    return p;
}

static void parse_launcher_switches(const char *a, launcher_switches *sw)
{
    int at_token = 1;

    sw->z1 = 1;
    sw->no_dialog = 0;
    sw->sms = 0;
    sw->mif = 0;
    sw->mif_serial = 0;
    sw->f = 0;
    sw->fname[0] = '\0';

    while (*a) {
        if (at_token && (*a == '-' || *a == '/')) {
            char c = a[1];
            if (c == 'f' || c == 'F') {
                /* 0x0E4F: [0x20] = 1, sub_154A copies the name (quotes
                 * stripped) into [0x1338]; a later -f overwrites it.
                 * Qualified by qualify_script() once the package dir is
                 * known.  An unterminated quote, which the original
                 * reports (sub_13A2), runs to the end here. */
                const char *p = a + 2;
                char delim = ' ';
                size_t n = 0;
                if (*p == '"' || *p == '\'') delim = *p++;
                while (*p && *p != delim) {
                    if (n + 1 < sizeof sw->fname) sw->fname[n++] = *p;
                    p++;
                }
                if (delim != ' ' && *p == delim) p++;
                sw->fname[n] = '\0';
                sw->f = 1;
                at_token = 0;
                a = p;
                continue;
            } else if (c == 'z' || c == 'Z') {
                sw->z1 = 0;
            } else if (c == 's' || c == 'S') {
                if (a[2] == 'm' || a[2] == 'M') {
                    if (a[3] == 's' || a[3] == 'S') sw->sms = 1;
                } else {
                    sw->no_dialog = 1;
                }
            } else if (c == 'm' || c == 'M') {
                const char *p = a + 2;
                if (*p == '1') {
                    sw->mif_serial = 1;
                    p = skip_arg_token(p + 1);
                } else {
                    sw->mif = 1;
                    if (*p && *p != ' ') p = skip_arg_token(p);
                }
                at_token = 0;
                a = p;
                continue;
            }
        }
        at_token = (*a == ' ');
        a++;
    }
}

/* Our own directory, with a trailing separator. */
static int self_dir(char *out, size_t cap)
{
    char *p;
    if (!is3_self_path(out, cap)) return 0;
    p = strrchr(out, '\\');
    if (!p) return 0;
    p[1] = '\0';
    return 1;
}

/* Resolve the _SETUP*.LIB chain and verify the engine can use it.
 * *libsize gets the size of the library found (sub_26D0 + sub_27DA, as
 * sub_25EC uses it for the progress total), 0 if none. */
static is3_error check_support_library(const char *dir, int selector,
                                       char *libname, size_t namecap,
                                       unsigned long *libsize)
{
    const char *const *chain = is3lib_chain(selector);
    int i;

    *libsize = 0;
    for (i = 0; chain[i]; i++) {
        char path[MAX_PATH];
        unsigned char *data;
        size_t size;
        is3lib_archive a;
        is3lib_compat v;

        if (!is3_path_join(path, sizeof path, dir, chain[i])) continue;
        data = slurp(path, &size);
        if (!data) continue;

        lstrcpynA(libname, chain[i], (int)namecap);
        *libsize = (unsigned long)size;

        if (is3lib_parse(data, size, &a) != IS3LIB_OK) {
            free(data);
            return IS3E_EXTRACT_FAILED;          /* 112 */
        }
        v = is3lib_engine_compat(data, size, &a);
        free(data);

        switch (v) {
        case IS3LIB_COMPAT_OK:      return IS3E_NONE;
        case IS3LIB_COMPAT_16BIT:   return IS3E_ENGINE_IS_16BIT;   /* 150 */
        case IS3LIB_COMPAT_MISSING: return IS3E_ENGINE_IS_16BIT;
        default:                    return IS3E_EXTRACT_FAILED;
        }
    }
    /* No support library at all.  The engine would raise its own dialog;
     * say so here instead. */
    lstrcpynA(libname, "_SETUP.LIB", (int)namecap);
    return IS3E_ENGINE_IS_16BIT;
}

/* sub_28F2: 1 iff system.ini [Boot] Shell, reduced to its file name and
 * upper-cased, contains "EXPLORER.EXE" (default "ProgMan.exe").  On NT
 * the [boot] section is mapped to the Winlogon key by IniFileMapping. */
static int shell_is_explorer(void)
{
    char buf[0x91];
    char *name, *p;

    if (!GetPrivateProfileStringA("Boot", "Shell", "ProgMan.exe", buf,
                                  sizeof buf, "system.ini"))
        return 0;
    for (name = p = buf; *p; p++)              /* sub_295A */
        if (*p == '\\' || *p == ':') name = p + 1;
    CharUpperA(name);                          /* AnsiUpper */
    return strstr(name, "EXPLORER.EXE") != NULL;
}

/* sub_1B18's engine set, in its order.  The first member is registered
 * as [file<i>] main, the rest as alts (sub_21E2 flags 1 / 2). */
static const char *const engine_set[] = {
    "INSTALL.EXE", "LZWSERV.EXE", "WUTL95I.DLL", "BOOT32.EXE", "BOOT16.EXE"
};
#define ENGINE_SET_N ((int)(sizeof engine_set / sizeof engine_set[0]))

/* PORT ADDITION (2026-11-12): the container's LZWSERV.EXE is a 16-bit NE
 * program, yet the 32-bit engine starts it (as _INZ0432._MP) to unpack
 * any member that spans disks; 64-bit Windows cannot run it.  When the
 * member is NE, the launcher writes its own 32-bit server (lzwserv.c,
 * RCDATA 7901) under the same name instead.  Returns the replacement
 * image, or NULL to keep the member. */
#define IS3_RES_LZWSERV 7901
static const unsigned char *lzwserv_replacement(const unsigned char *member,
                                                size_t n, DWORD *size)
{
    HINSTANCE inst = GetModuleHandleA(NULL);
    HRSRC rs;
    HGLOBAL hg;
    unsigned long off;
    if (n < 0x40 || member[0] != 'M' || member[1] != 'Z') return NULL;
    off = (unsigned long)member[0x3C] | (unsigned long)member[0x3D] << 8 |
          (unsigned long)member[0x3E] << 16 | (unsigned long)member[0x3F] << 24;
    if (off + 2 > n || member[off] != 'N' || member[off + 1] != 'E') return NULL;
    rs = FindResourceA(inst, MAKEINTRESOURCEA(IS3_RES_LZWSERV), (LPCSTR)RT_RCDATA);
    if (!rs || !(hg = LoadResource(inst, rs)) || !(*size = SizeofResource(inst, rs)))
        return NULL;
    return (const unsigned char *)LockResource(hg);
}

static int engine_member_wanted(int k, int exeostype, int selector,
                                int explorer)
{
    switch (k) {
    case 0: case 1: return 1;
    case 2: return exeostype == 1 || explorer;                 /* 0x1B9E */
    case 3: return exeostype == 6 && selector >= 2 && selector <= 5;
    case 4: return exeostype == 7 && (selector == 6 || selector == 7);
    }
    return 0;
}

static int find_member(const is3_archive *a, const char *name)
{
    int i;
    for (i = 0; i < a->count; i++)
        if (lstrcmpiA(a->member[i].src, name) == 0) return i;
    return -1;
}

/* The private folder's pin (tempdir.c is3_pin_private_dir), held for the
 * run; released only to remove the folder after a failure. */
static HANDLE g_tempdir_pin = INVALID_HANDLE_VALUE;

/* sub_2104: after a failed extraction or exec, delete the extracted
 * INSTALL.EXE, LZWSERV.EXE and WUTL95I.DLL, then _delis43.ini if it was
 * not there when setup started.  The handoff files go too (port). */
static void cleanup_failed(const char *tempdir, const is3_archive *a,
                           int delis_existed)
{
    int k;
    for (k = 0; k < 3; k++) {
        char path[MAX_PATH];
        int i = find_member(a, engine_set[k]);
        if (i >= 0 &&
            is3_path_join(path, sizeof path, tempdir, a->member[i].dst)) {
            char man[MAX_PATH];
            DeleteFileA(path);
            if (gdi_manifest_path(man, sizeof man, path)) DeleteFileA(man);
        }
    }
    if (!delis_existed) is3_isdel_remove_ini();
    is3_remove_handoff(tempdir);
    {   /* our private folder, if that is what tempdir is (empty only) */
        const char *leaf = strrchr(tempdir, '\\');
        if (leaf && !strncmp(leaf + 1, "_is3", 4)) {
            if (g_tempdir_pin != INVALID_HANDLE_VALUE) {
                CloseHandle(g_tempdir_pin);
                g_tempdir_pin = INVALID_HANDLE_VALUE;
            }
            RemoveDirectoryA(tempdir);
        }
    }
}

static int launcher(void);

/* PORT ADDITION (owner decision 2026-11-13): self-elevation.
 *
 * The manifest asks for asInvoker, not requireAdministrator: Windows'
 * 16-bit redirect (NtVdm64) starts MappedExeName with a plain
 * CreateProcess, which cannot show a UAC prompt, so a requireAdministrator
 * launcher failed there with "Windows cannot access the specified device,
 * path, or file" (ERROR_ELEVATION_REQUIRED).  Windows' own IS5 target
 * (SysWOW64\InstallShield\setup.exe) has no execution level either.
 *
 * So the launcher elevates itself: on Vista and later, when UAC is on and
 * this process is not elevated, it starts itself again with the "runas"
 * verb and the same arguments, waits, and returns the child's exit code.
 * Still exactly one UAC prompt.  XP has no UAC: GetTokenInformation
 * (TokenElevation) fails there and nothing happens.  With UAC off
 * (EnableLUA = 0) "runas" would not elevate and would loop, so no
 * relaunch.  If the user cancels the prompt the launcher exits quietly;
 * any other failure falls back to running unelevated as before.
 *
 * Returns 1 when the elevated copy ran (its exit code in *rc). */
#define IS3_TOKEN_ELEVATION 20          /* TokenElevation (Vista SDK) */
#ifndef KEY_WOW64_64KEY
#define KEY_WOW64_64KEY 0x0100
#endif
#ifndef SEE_MASK_NOCLOSEPROCESS
#define SEE_MASK_NOCLOSEPROCESS 0x00000040
#endif

static int uac_enabled(void)
{
    HKEY k;
    DWORD v = 1, sz = sizeof v, type = 0;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE,
            "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Policies\\System",
            0, KEY_QUERY_VALUE | KEY_WOW64_64KEY, &k) != ERROR_SUCCESS)
        return 1;                       /* default on Vista and later */
    if (RegQueryValueExA(k, "EnableLUA", NULL, &type, (LPBYTE)&v, &sz)
            != ERROR_SUCCESS || type != REG_DWORD)
        v = 1;
    RegCloseKey(k);
    return v != 0;
}

static int elevate_self(int *rc)
{
    HANDLE tok;
    DWORD elevated = 0, got = 0;
    BOOL ok;
    char self[MAX_PATH], cwd[MAX_PATH];
    char args[2048];
    SHELLEXECUTEINFOA sei;
    DWORD code = 1, len;

    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return 0;
    ok = GetTokenInformation(tok, (TOKEN_INFORMATION_CLASS)IS3_TOKEN_ELEVATION,
                             &elevated, sizeof elevated, &got);
    CloseHandle(tok);
    if (!ok || elevated || !uac_enabled()) return 0;   /* XP / done / UAC off */

    if (!is3_self_path(self, sizeof self)) return 0;
    self_args(args, sizeof args, NULL, 0, NULL);       /* -is3pkg kept */
    len = GetCurrentDirectoryA(sizeof cwd, cwd);
    if (len == 0 || len >= sizeof cwd) cwd[0] = '\0';

    memset(&sei, 0, sizeof sei);
    sei.cbSize = sizeof sei;
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = "runas";
    /* RC53: our right to the front passes on to the elevated copy (Vista
     * x64 RTM, a double-click on the 16-bit stub: setup came up behind). */
    (void)AllowSetForegroundWindow(ASFW_ANY);
    sei.lpFile = self;
    sei.lpParameters = args[0] ? args : NULL;
    sei.lpDirectory = cwd[0] ? cwd : NULL;
    sei.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExA(&sei)) {
        if (GetLastError() == ERROR_CANCELLED) {        /* user said no */
            *rc = (int)ERROR_CANCELLED;
            return 1;
        }
        return 0;                                       /* run unelevated */
    }
    if (sei.hProcess) {
        WaitForSingleObject(sei.hProcess, INFINITE);
        if (!GetExitCodeProcess(sei.hProcess, &code)) code = 1;
        CloseHandle(sei.hProcess);
    }
    *rc = (int)code;
    return 1;
}

/* Deleter mode is chosen by the first argument alone; nothing else of
 * the launcher runs.  Every launcher exit sends DELENABLE(1), as sub_196
 * does on each WinMain exit path. */
/* ---- Security hardening (owner request 2026-11-14) ---------------------
 * The launcher runs elevated (runas relaunch) and is often started from a
 * download or CD folder.  These are port deviations from the 16-bit
 * original, which predates all of it. */

/* DLL planting: Windows searches the program's own folder first for DLLs
 * loaded by bare name (ours: rstrtmgr.dll; Windows' own on our behalf:
 * uxtheme, dwmapi, version, ...), so a DLL dropped next to setup.exe in a
 * Downloads folder would run as administrator.  From here on only the
 * system folder is searched (SetDefaultDllDirectories: Windows 8, and 7 /
 * Vista with KB2533623); older systems at least drop the current folder
 * (SetDllDirectory("")).  Full-path loads (_SETUP.DLL as data, the
 * injected is3x86.dll) are unaffected. */
static void harden_dll_search(void)
{
    typedef BOOL (WINAPI *sddd_t)(DWORD);
    typedef BOOL (WINAPI *sdd_t)(LPCSTR);
    HMODULE k = GetModuleHandleA("kernel32.dll");
    sddd_t sddd = k ? (sddd_t)(void (*)(void))GetProcAddress(k, "SetDefaultDllDirectories") : NULL;
    sdd_t sdd = k ? (sdd_t)(void (*)(void))GetProcAddress(k, "SetDllDirectoryA") : NULL;
    if (sddd && sddd(0x00000800 /* LOAD_LIBRARY_SEARCH_SYSTEM32 */)) return;
    if (sdd) sdd("");
}

/* A member name from the package becomes a file name in the extraction
 * folder: a bare name only, nothing that could climb out of it. */
static int safe_leaf(const char *name)
{
    const char *p;
    if (!name || !name[0] || !strcmp(name, ".") || !strcmp(name, "..")) return 0;
    for (p = name; *p; p++)
        if (*p == '\\' || *p == '/' || *p == ':') return 0;
    return strstr(name, "..") == NULL;
}

/* 1 if this process runs elevated (Vista on), 0 otherwise or unknown. */
static int running_elevated(void)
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

/* The original extracts the engine set straight into %TEMP% under fixed
 * names.  An unelevated program of the same user can write there too:
 * plant a link at _INS0432._MP before we write it, or swap a file between
 * our write and the engine's use of it, and so run code as the elevated
 * launcher.  The port extracts into a folder of its own, created fresh
 * (never an existing one) under the chosen temp base: _is3XXXXXXXX.
 * Elevated, its ACL admits only SYSTEM and Administrators (an unelevated
 * token holds Administrators only for deny), so nothing below it can be
 * planted or changed by an unelevated program.  On success *dir becomes
 * the new folder; 0 (*dir unchanged) if none could be made. */
static int make_private_dir(char *dir, size_t cap)
{
    typedef BOOL (WINAPI *cssd_t)(LPCSTR, DWORD, PSECURITY_DESCRIPTOR *, PULONG);
    HMODULE adv = GetModuleHandleA("advapi32.dll");
    cssd_t cssd = adv ? (cssd_t)(void (*)(void))GetProcAddress(adv,
                  "ConvertStringSecurityDescriptorToSecurityDescriptorA") : NULL;
    SECURITY_ATTRIBUTES sa, *psa = NULL;
    PSECURITY_DESCRIPTOR sd = NULL;
    LARGE_INTEGER qpc;
    unsigned long seed;
    int tries, made = 0;

    /* 2026-11-27 night: owner Administrators set explicitly, the identity
     * is3_pin_private_dir checks (an unelevated program cannot give its
     * own folder that owner). */
    if (running_elevated() && cssd &&
        cssd("O:BAD:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)", 1 /* SDDL_REVISION_1 */, &sd, NULL)) {
        sa.nLength = sizeof sa;
        sa.lpSecurityDescriptor = sd;
        sa.bInheritHandle = FALSE;
        psa = &sa;
    }
    QueryPerformanceCounter(&qpc);
    seed = (unsigned long)qpc.LowPart ^ ((unsigned long)GetCurrentProcessId() << 16) ^ GetTickCount();
    for (tries = 0; tries < 32 && !made; tries++) {
        char leaf[16], path[MAX_PATH];
        seed = seed * 1103515245UL + 12345UL + (unsigned long)tries;
        sprintf(leaf, "_is3%08lX", seed & 0xFFFFFFFFUL);
        if (!is3_path_join(path, sizeof path, dir, leaf) || strlen(path) + 1 > cap) break;
        if (CreateDirectoryA(path, psa)) {
            strcpy(dir, path);
            made = 1;
        } else if (GetLastError() != ERROR_ALREADY_EXISTS) {
            break;
        }
    }
    if (sd) LocalFree(sd);
    return made;
}

int main(void)
{
    int rc;

    /* PORT ADDITION (owner 2026-11-29): Windows XP or later as it really
     * is, before anything else (osver.h): Windows 9x / Me with KernelEx is
     * refused (the fixes are not made for it), and a compatibility mode is
     * not honored -- its version layers (WIN95 ... WIN81RTM) are taken out
     * of this environment, so the engine and everything it starts run
     * without them; other layers (installer detection's, RunAsAdmin,
     * HighDpiAware ...) are passed on as before.  The engine's own NT 4.0
     * answer to script builtins (x86redir.c hook_GetVersion*) is ours and
     * unchanged.  A plain box: no look code runs on a refused Windows. */
    if (!is3_os_supported()) {
        /* owner 2026-11-29: these words; "cannot be run on pre-release versions" 2026-12-02 */
        MessageBoxA(NULL, is3_os_beta() ? is3_os_server() ?
                    "The 32-Bit InstallShield3 launcher cannot be run on pre-release versions of Windows Server 2003." :
                    "The 32-Bit InstallShield3 launcher cannot be run on pre-release versions of Windows XP." :
                    "The 32-Bit InstallShield3 launcher only works on Windows XP or newer.",
                    "Setup", MB_OK | MB_ICONSTOP | MB_SETFOREGROUND);
        return 1;
    }
    is3_drop_version_layers();

    harden_dll_search();                  /* before anything loads a DLL */
    /* Paths ANSI cannot spell (a package in %TEMP% under a user name in
     * another script): TEMP / TMP and the working folder in 8.3 form, in
     * this copy and the elevated one alike (ansipath.c). */
    is3_ansi_start();
    /* RC52m: asked to end after the engine at a shut down (enginejob.c). */
    is3_job_shutdown_last();
    /* No private switches: the "-isdel" deleter mode is gone (owner,
     * 2026-11-17); the agent is _isdel.exe only. */
    if (elevate_self(&rc)) return rc;

    /* PORT DEVIATION, cosmetic (owner 2026-11-16 / 2026-11-17): Windows
     * 95 sounds, cursors and no cursor shadow for the launcher's own
     * windows (w95ui.c); the WAVE resources are this exe's. */
    w95ui_init(GetModuleHandleA(NULL), GetModuleHandleA(NULL));

    /* PORT DEVIATION (owner decision 2026-11-14, replacing the visual
     * styles of 2026-11-12): the launcher's own windows have the Windows
     * 95 look.  setup32.manifest no longer binds Common Controls v6, and
     * the error boxes go through w95_message_box (w95box.c).
     * InitCommonControls is kept: harmless with comctl32 5.x.
     * SECURITY (review 2026-11-27): called through comctl32.dll loaded by
     * full path from the system folder, not a static import -- comctl32
     * is not a KnownDLL, so an import was looked up beside setup32.exe
     * (a Downloads folder) before main() and harden_dll_search ran. */
    {
        char p[MAX_PATH + 16];
        UINT n = GetSystemDirectoryA(p, MAX_PATH);
        HMODULE cc;
        if (n && n < MAX_PATH) {
            strcat(p, "\\comctl32.dll");
            cc = LoadLibraryA(p);
            if (cc) {
                void (WINAPI *icc)(void) =
                    (void (WINAPI *)(void))(void (*)(void))GetProcAddress(cc, "InitCommonControls");
                if (icc) icc();
            }
        }
    }

    rc = launcher();
    is3_proto_release_deleter();
    is3_proto_destroy_window();
    return rc;
}

static int launcher(void)
{
    char dir[MAX_PATH], engine[MAX_PATH], tempdir[IS3_TEMPDIR_MIN + 64];
    char enginebin[MAX_PATH], cmdline[2048], libname[64];
    char execline[MAX_PATH + 2048 + 4];
    int  ini_mode = 1;
    char script[MAX_PATH];
    char userargs[512];
    launcher_switches sw;
    int  delis_existed;
    is3_setupini ini;
    is3_archive arch;
    unsigned char *container = NULL;
    size_t csize = 0;
    unsigned long needed_kb = 0, total = 0, libsize = 0;
    is3_engine_result er;
    is3_error e;
    int selector, i;
    PROCESS_INFORMATION pi;
    DWORD jobflags;
    STARTUPINFOA si;
    int  exeostype, explorer, k, deleter = 0, privdir = 0, elevated;
    int  x86hook = 0;
    char x86dll[MAX_PATH];
    int  pkgrc = 0;

    /* The original parses its own switches (sub_0D74) before creating the
     * dialog; the whole argument string is still forwarded to the engine
     * unchanged, less our private -is3pkg. */
    self_args(userargs, sizeof userargs, dir, sizeof dir, &pkgrc);

    /* 1 + 2.  The package directory is the launcher's own, as in the
     * original, unless the NtVdm64 mapping named the package's 16-bit
     * setup program with -is3pkg (port addition).  An unusable -is3pkg
     * falls back to our own directory; the missing SETUP.INS is then
     * reported as usual. */
    if (pkgrc != 1 && !self_dir(dir, sizeof dir)) return 1;
    is3_setupres_set_dir(dir);          /* error texts: _SETUP.DLL */
    /* The package's own stub, for the icons its _SETUP.DLL lacks (the
     * original's own module): the program -is3pkg named, else SETUP.EXE
     * beside SETUP.INS (manual drop-in, IS3Sandbox.bat). */
    {
        size_t sl = strlen(g_stub);
        if (pkgrc != 1 || sl < 4 || lstrcmpiA(g_stub + sl - 4, ".exe"))   /* e.g. SETUP.INS */
            if (!is3_path_join(g_stub, sizeof g_stub, dir, "SETUP.EXE")) g_stub[0] = '\0';
    }
    is3_setupres_set_stub(g_stub);
    is3_read_setupini(dir, &ini);
    if (ini.app_name[0]) g_app = ini.app_name;

    parse_launcher_switches(userargs, &sw);
    if (sw.f) {
        /* The fix-ups, then (at the end of the original's parser, 0x102D)
         * the user's -f in the forwarded string becomes the full path. */
        is3_qualify_script(sw.fname, sizeof sw.fname, dir);
        (void)is3_rewrite_f_switch(userargs, sizeof userargs, sw.fname);
    }
    delis_existed = is3_isdel_ini_exists();          /* [0x28], 0x0449 */

    /* sub_1EA 0x044C: register the protocol messages and tell stale
     * agents and engines to go away. */
    is3_proto_init();

    /* sub_BDE (WinMain, right after sub_1EA, before the switches, the
     * dialog and the engine check of Error 102): _SETUP.DLL must exist,
     * else Error 103 (0x0C0A).  Presence only; see the header comment.
     * (Owner field report 2026-11-15: an empty folder showed Error 102
     * because the port checked the engine first.) */
    {
        char probe[MAX_PATH];
        if (is3_path_join(probe, sizeof probe, dir, "_SETUP.DLL") &&
            GetFileAttributesA(probe) == INVALID_FILE_ATTRIBUTES) {
            fail(IS3E_NO_SETUP_DLL, NULL, 0);
            return 1;
        }
    }

    /* sub_768 0x0886: hold any live deleter (DELENABLE 0, 90 s) while
     * this run sets up; released on exit. */
    is3_proto_hold_deleter();

    /* Visual confirmation that something is happening, as early as
     * possible: everything after this point can take noticeable time on
     * optical media or a slow network share. */
    {
        /* sub_A12 runs after sub_0C70 ([0x134A]) and sub_28F2 ([0x12E0],
         * only for a 32-bit engine): the corner placement next to a
         * background bitmap keeps clear of the taskbar when either says
         * there is one. */
        int sel0 = is3_platform_selector();
        int tray = sel0 == IS3_SEL_WIN95 ||
                   (sel0 != IS3_SEL_WIN16 && sel0 != IS3_SEL_WIN32S &&
                    shell_is_explorer());
        is3_status_show(!sw.no_dialog, ini.enable_status_dlg, ini.app_name,
                        dir, tray);
    }

    /* sub_A12: the hidden main window, then the DELEXISTS query. */
    (void)is3_proto_create_window();

    /* 3 */
    selector = is3_platform_selector();

    /* 4 */
    er = is3_resolve_engine(selector, dir, engine, sizeof engine);
    if (er == IS3_ENGINE_ONLY_16) { is3_status_hide(); fail(IS3E_ENGINE_IS_16BIT, engine, 0); return 1; }
    if (er == IS3_ENGINE_MISSING) { is3_status_hide(); fail(IS3E_BAD_PLATFORM, NULL, 0); return 1; }

    /* The script must exist before anything else is worth doing: its
     * full path is what tells the engine where the package lives. */
    if (!is3_path_join(script, sizeof script, dir, "SETUP.INS") ||
        GetFileAttributesA(script) == INVALID_FILE_ATTRIBUTES) {
        is3_status_hide();
        fail(IS3E_NO_SCRIPT, script, 0);
        return 1;
    }

    /* 5 */
    e = check_support_library(dir, selector, libname, sizeof libname,
                              &libsize);
    if (e != IS3E_NONE) { is3_status_hide(); fail(e, libname, 0); return 1; }

    /* 6 -- the required size is the sum of the container's uncompressed
     * members, which is what sub_3032 computes. */
    container = slurp(engine, &csize);
    if (!container) { fail(IS3E_EXTRACT_FAILED, NULL, 0); return 1; }
    if (is3_parse(container, csize, &arch) != IS3_OK ||
        is3_check(&arch, csize) != IS3_OK) {
        free(container); fail(IS3E_EXTRACT_FAILED, NULL, 0); return 1;
    }
    for (i = 0; i < arch.count; i++) total += arch.member[i].usize;

    /* sub_25EC -> sub_3A62: gauge total = 2 * library size + the sum of
     * every member's compressed size (sub_3032's second result). */
    {
        unsigned long ptotal = 2UL * libsize;
        for (i = 0; i < arch.count; i++) ptotal += arch.member[i].csize;
        is3_status_set_total(ptotal);
    }

    /* The base is the original's search (%TEMP% first) elevated or not.
     * SEC1 used %WINDIR%\Temp when elevated; Defender's cloud model took
     * the elevated drop of the engine DLL there for a trojan (owner,
     * 2026-11-27 night: back to %TEMP%, pinned; tempdir.c). */
    elevated = running_elevated();
    if (!is3_find_temp_dir(total, ini.free_disk_kb, tempdir, sizeof tempdir, &needed_kb)) {
        free(container); is3_status_hide();
        fail(IS3E_NO_TEMP, NULL, needed_kb);
        return 1;
    }

    /* Security deviation: a fresh private folder under the temp base
     * (make_private_dir).  Unelevated (XP, UAC off: no boundary to
     * cross), if none can be made the base itself is used, as the
     * original does.  Elevated, never: fixed names in a folder others can
     * write are what the private folder exists to avoid (security review
     * 2026-11-27: a user could deny folder creation in a base to force
     * that fallback). */
    /* Port addition (owner 2026-11-16): first clear leftover private
     * folders under the same base -- killed runs, and runs from before
     * the agent below was started for every private folder.  Elevated,
     * they are admin-only, so the user's own cleanup cannot remove them.
     * Elevated, also those the SEC1 build left in %WINDIR%\Temp (the
     * sweep pins each folder and takes only admin-owned ones: isdel.c). */
    (void)is3_isdel_sweep_stale(tempdir);
    if (elevated) {
        char old[MAX_PATH];
        UINT n = GetWindowsDirectoryA(old, sizeof old);
        if (n && n < sizeof old - 5) {
            strcat(old, "\\Temp");
            (void)is3_isdel_sweep_stale(old);
        }
    }
    privdir = make_private_dir(tempdir, sizeof tempdir);
    if (!privdir && elevated) {
        free(container); is3_status_hide();
        fail(IS3E_NO_TEMP, NULL, needed_kb);
        return 1;
    }
    /* SECURITY (2026-11-27 night): the private folder pinned until this
     * process ends (closed by Windows at exit; the deleter pins it again
     * itself): no rename of it or of %TEMP% above it, so no junction can
     * take its name.  Elevated, a folder that is not ours (swapped before
     * the pin) is refused outright. */
    if (privdir) {
        g_tempdir_pin = is3_pin_private_dir(tempdir, elevated);
        if (g_tempdir_pin == INVALID_HANDLE_VALUE && elevated) {
            free(container); is3_status_hide();
            fail(IS3E_NO_TEMP, NULL, needed_kb);
            return 1;
        }
    }

    /* sub_1EBC: give a deleter that is still working in this directory
     * up to 10 s to finish. */
    is3_proto_wait_marker(tempdir);

    /* 7 -- sub_1B18: extract the engine set under each member's stored
     * destination name (where the _INS0432._MP / _INS0432.INI pairing
     * comes from), registering each file in _delis43.ini as it lands.
     * [0x1312] exeostype is the selector for a 32-bit engine (0x08F0). */
    exeostype = selector;
    explorer = (exeostype != 6 && exeostype != 7) ? shell_is_explorer() : 0;
    enginebin[0] = '\0';
    for (k = 0; k < ENGINE_SET_N; k++) {
        const is3_member *m;
        unsigned char *out;
        char path[MAX_PATH];
        int ok, want_man = 0;

        if (!engine_member_wanted(k, exeostype, selector, explorer))
            continue;
        i = find_member(&arch, engine_set[k]);
        if (i < 0) {
            free(container); is3_status_hide();
            cleanup_failed(tempdir, &arch, delis_existed);
            fail(IS3E_EXTRACT_FAILED, NULL, 0); return 1;
        }
        m = &arch.member[i];
        if (!safe_leaf(m->dst)) {         /* security: a bare file name only */
            free(container); is3_status_hide();
            cleanup_failed(tempdir, &arch, delis_existed);
            fail(IS3E_EXTRACT_FAILED, NULL, 0); return 1;
        }
        out = (unsigned char *)malloc(m->usize ? m->usize : 1);
        if (!out) { free(container); fail(IS3E_NO_MEMORY, NULL, 0); return 1; }
        if (is3_extract(container, csize, m, out, m->usize) != IS3_OK ||
            !is3_path_join(path, sizeof path, tempdir, m->dst)) {
            free(out); free(container); is3_status_hide();
            cleanup_failed(tempdir, &arch, delis_existed);
            fail(IS3E_EXTRACT_FAILED, NULL, 0); return 1;
        }
        {
            DWORD rsize = 0;
            const unsigned char *rep = k == 1
                ? lzwserv_replacement(out, m->usize, &rsize) : NULL;
            ok = rep ? write_file(path, rep, rsize)
                     : write_file(path, out, m->usize);
            want_man = k == 0 || rep != NULL;
        }
        free(out);
        if (!ok) {
            free(container); is3_status_hide();
            cleanup_failed(tempdir, &arch, delis_existed);
            fail(IS3E_EXTRACT_FAILED, NULL, 0); return 1;
        }
        if (k == 0) {
            lstrcpynA(enginebin, path, sizeof enginebin);
            is3_isdel_register_main(path, exeostype);   /* sub_225A */
        } else {
            is3_isdel_register_alt(path);               /* sub_2310 */
        }
        /* GDI scaling (write_gdi_manifest): the engine, and our own
         * LZWSERV (the container's 16-bit one is not a Win32 image);
         * after the registration, so it joins that file's entry. */
        if (want_man) write_gdi_manifest(path);

        is3_status_step(m->csize);      /* callback 0x1E44 -> sub_3A86 */
        if (is3_status_pump()) {        /* user hit Cancel */
            free(container); is3_status_hide();
            cleanup_failed(tempdir, &arch, delis_existed);
            return 1;
        }
    }
    free(container);
    container = NULL;

    if (!enginebin[0]) { fail(IS3E_EXEC_FAILED, NULL, 0); return 1; }

    /* 8 */
    /* -cx exactly when the bootstrap dialog is up ([0x12F0] at 0x10EA):
     * it asks the engine to broadcast LOGO_MSG_LOGOCLOSE_30 when ready.
     * -z1 ([0x1C]) is on unless "setup -z"; both engines consume and
     * ignore it (v116 0x40243D, v104 0x40239B), but the original sends
     * it, so the port does too. */
    if (!is3_build_cmdline(cmdline, sizeof cmdline, userargs, script,
                           &ini, is3_status_active(), sw.z1,
                           sw.mif, sw.mif_serial, sw.f)) {
        fail(IS3E_BAD_QUOTE, ini.cmdline, 0);
        return 1;
    }
    /* Which protocol does this engine speak?  See handoff.h. */
    {
        int r = is3_engine_reads_ini(enginebin);
        ini_mode = (r != 0);            /* unreadable -> assume v116 */
    }

    if (ini_mode) (void)is3_write_cmdline_ini(tempdir, cmdline);
    (void)is3_write_err_ini(dir);
    (void)is3_write_env_block();

    /* 9 -- v116: the engine takes no arguments; its configuration is in
     * _INS0432.INI beside it.  v104: the WinExec string is
     * <tempdir>\<engine> + " " + the switch string (seg1:0x1009).  The
     * original's path was an 8.3 DOS path and never needed quoting; the
     * short name is the faithful equivalent, quoted only if short names
     * are disabled on this volume and the long path has a space. */
    execline[0] = '\0';
    if (!ini_mode) {
        char argv0[MAX_PATH + 2];
        DWORD sn = GetShortPathNameA(enginebin, argv0, MAX_PATH);
        if (sn == 0 || sn >= MAX_PATH)
            lstrcpynA(argv0, enginebin, MAX_PATH);
        if (!is3_quote_if_spaces(argv0, sizeof argv0) ||
            strlen(argv0) + 1 + strlen(cmdline) + 1 > sizeof execline) {
            fail(IS3E_EXEC_FAILED, NULL, 0);
            return 1;
        }
        sprintf(execline, "%s %s", argv0, cmdline);
    }

    /* A freshly written executable in a temp directory is a magnet for
     * antivirus and vendor background services, which may still hold a
     * handle on it when we try to exec.  Wait briefly for the file to
     * become openable before blaming the package: in the common case a
     * scanner releases it within a second or two. */
    if (!is3_wait_for_file(enginebin, 5000)) {
        char detail[1024];
        detail[0] = '\0';
        if (is3_describe_holders(enginebin, 0, detail, sizeof detail)) {
            char msg[1536];
            sprintf(msg,
                "Setup cannot start because another program is holding "
                "the setup engine open:\r\n\r\n%s\r\n"
                "Close the program(s) above and run Setup again.\r\n\r\n"
                "Error 105.", detail);
            is3_status_hide();
            w95_message_box(MessageBoxA, NULL, msg, "Setup Initialization Error",
                            MB_OK | MB_ICONSTOP | MB_SETFOREGROUND);
            cleanup_failed(tempdir, &arch, delis_existed);
            return 1;
        }
        /* Could not identify a holder (or this is XP).  Fall through and
         * let CreateProcess try anyway -- it may still succeed. */
    }

    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    memset(&pi, 0, sizeof pi);

    /* Working directory is the PACKAGE directory, not the temp dir.  The
     * original's WinExec inherited setup.exe's own cwd, and the engine
     * resolves _SETUP.LIB relative to the package -- its error text says
     * "located with SETUP.EXE".  Handing it tempdir instead makes it
     * fail to find the library it needs. */
    /* PORT ADDITION (owner request, 2026-11-12): in the default build on
     * 64-bit Windows the engine starts suspended with is3x86.dll injected,
     * which rewrites "C:\Program Files" to the (x86) folder in its dialog
     * text (x86redir.c).  The DLL is deleted with the engine set by the
     * deleter agent. */
    {
        const char *why = "";
        x86hook = is3_x86_prepare(tempdir, x86dll, sizeof x86dll, &why);
        if (x86hook) {
            char un[MAX_PATH];
            is3_isdel_register_alt(x86dll);
            /* HANDOFF item 9: UNINST.EXE (ISX 2.12) beside the launcher
             * stands in for the package's uninst.exe (x86redir.c). */
            (void)is3_x86_uninst(un, sizeof un);
            /* LOGOCLOSE waits for DIALOG 7500 to go (statusdlg.c). */
            (void)is3_x86_launcher_env();
        }
    }

    /* RC52z8: out of the launcher's own job before Windows 8, so the
     * engine can join its kill-on-close one (enginejob.c); a job that
     * refuses breakaway gets the old call. */
    jobflags = is3_job_create_flags();
    if (!(jobflags && CreateProcessA(enginebin, ini_mode ? NULL : execline,
                                     NULL, NULL, FALSE, CREATE_SUSPENDED | jobflags,
                                     NULL, dir, &si, &pi)) &&
        !CreateProcessA(enginebin, ini_mode ? NULL : execline,
                        NULL, NULL, FALSE, CREATE_SUSPENDED,
                        NULL, dir, &si, &pi)) {
        DWORD err = GetLastError();
        if (x86hook) DeleteFileA(x86dll);
        is3_status_hide();
        cleanup_failed(tempdir, &arch, delis_existed);     /* 0x128D */
        fail(err == ERROR_NOT_ENOUGH_MEMORY || err == ERROR_OUTOFMEMORY
             ? IS3E_NO_MEMORY : IS3E_EXEC_FAILED, NULL, 0);
        return 1;
    }
    /* Suspended for both: the engine joins its kill-on-close job before
     * it runs a single instruction (enginejob.c, force-closed launcher). */
    is3_job_arm(pi.hProcess);
    if (x86hook) {
        /* A failed injection only loses the redirect: the engine still
         * runs, with the original 64-bit Program Files default. */
        (void)is3_x86_inject(pi.hProcess, x86dll);
    }
    /* RC53: the engine's background may take the front from us (the
     * original's engine came up in front; see statusdlg.c's start). */
#ifdef TB_DIAG
    {
        BOOL asfw = AllowSetForegroundWindow(pi.dwProcessId);
        DWORD asfw_err = asfw ? 0 : GetLastError();
        char note[80];
        is3_fgtrace_start(pi.dwProcessId);
        wsprintfA(note, "AllowSetForegroundWindow(engine) %d error %lu", asfw ? 1 : 0,
                  (unsigned long)asfw_err);
        FT_NOTE(note);
    }
#else
    (void)AllowSetForegroundWindow(pi.dwProcessId);
#endif
    ResumeThread(pi.hThread);

    /* The deferred-delete agent, success path 0x1297-0x12F7, right after
     * the engine's WinExec: unless a deleter is already alive ([0x131C]),
     * start one if <package>\<IsdelName> exists; otherwise, if
     * _delis43.ini was not there when setup started ([0x28]), delete it.
     * _ISDEL.EXE is 16-bit, so the agent started is the port's 32-bit
     * _isdel.exe beside this program -- see isdel.c.  If that is missing
     * or will not start, no deleter runs and our _delis43.ini goes, as
     * when none is started (the next setup's sweep takes the set). */
    {
        char isdel[MAX_PATH];
        if (is3_proto_deleter_alive()) {
            /* a deleter is already alive: none started */
        } else if (is3_path_join(isdel, sizeof isdel, dir, ini.isdel_name) &&
                   GetFileAttributesA(isdel) != INVALID_FILE_ATTRIBUTES) {
            deleter = is3_isdel_start_agent();
            if (!deleter && !delis_existed) is3_isdel_remove_ini();
        } else if (privdir) {
            /* PORT DEVIATION (owner 2026-11-16): a package without
             * _ISDEL.EXE (Full Tilt, SimCity 2000 demo, Abrams, Mr.
             * Photo) left its set in %TEMP% on Windows 95 too, but under
             * fixed names the next run overwrote.  The port's private
             * folder is new each run and admin-only, so it would pile up
             * where nothing else can remove it: start the agent anyway
             * (_isdel.exe; the package's file is never run). */
            deleter = is3_isdel_start_agent();
            if (!deleter && !delis_existed) is3_isdel_remove_ini();
        } else if (!delis_existed) {
            is3_isdel_remove_ini();
        }
    }

    /* 10 -- the original's lifetime: WinMain sits in its message loop
     * until the bootstrap dialog's WM_DESTROY quits it (0x3D12); if the
     * dialog is already gone when the work is done, it quits at once
     * (0x0125).  With -SMS ([0x1A] -> [0xDDA]) neither quits, and only
     * ISDEL_MSG_DELDONE ends the loop (0x0170). */
    if (is3_status_active()) {
        /* The bootstrap dialog stays up until the engine broadcasts
         * LOGO_MSG_LOGOCLOSE_30 (we passed -cx) -- see statusdlg.c.  The
         * loop must keep pumping: the broadcast is a SendMessage, and a
         * launcher blocked in a plain wait would stall the engine.  The
         * 30 s mark is the port's wedge check (holders.c). */
        int w;
        is3_status_engine_started();
        w = is3_status_wait_engine(pi.hProcess, 30000);
        if (w == IS3_WAIT_TIMEOUT) {
            wedge_box box;
            box.thread = NULL;
            if (!engine_settled(pi.hProcess))
                report_wedged_engine(enginebin, pi.dwProcessId, &box);
            for (;;) {                    /* keep pumping; drop the box once moot */
                w = is3_status_wait_engine(pi.hProcess, 500);
                if (w != IS3_WAIT_TIMEOUT) break;
                if (box.thread && engine_settled(pi.hProcess)) wedge_box_close(&box);
            }
            wedge_box_close(&box);
        }
    } else if (WaitForInputIdle(pi.hProcess, 30000) == WAIT_TIMEOUT) {
        wedge_box box;                                 /* port addition */
        if (report_wedged_engine(enginebin, pi.dwProcessId, &box)) {
            while (!engine_settled(pi.hProcess) &&
                   WaitForSingleObject(box.thread, 500) == WAIT_TIMEOUT)
                ;
            wedge_box_close(&box);
        }
    }
    is3_status_hide();

    /* PORT DEVIATION (owner field round 2026-11-15: "setup32.exe is not
     * running when control is handed completely to the engine, so there's
     * no easier way to force-stop the setup").  The original quits here
     * (above).  The port stays, windowless, until the engine exits, its
     * kill-on-close job still armed (enginejob.c): ending setup32.exe in
     * Task Manager ends the setup.  Programs the engine starts are not
     * in the job and are never touched.  The working folder leaves the
     * package (and CD) for the system folder meanwhile. */
    {
        char sysdir[MAX_PATH];
        UINT n = GetSystemDirectoryA(sysdir, sizeof sysdir);
        if (n && n < sizeof sysdir) SetCurrentDirectoryA(sysdir);
    }
    while (MsgWaitForMultipleObjects(1, &pi.hProcess, FALSE, INFINITE, QS_ALLINPUT) ==
           WAIT_OBJECT_0 + 1)
        is3_status_pump();
    is3_job_disarm();                 /* the engine is gone */

    /* PORT ADDITION (owner 2026-11-22, third-party SFX stubs): and while
     * a program setup started from the package folder or the private
     * folder still runs (a chained setup, the game's autoplay), so a
     * self-extractor waiting on this process does not delete its folder
     * under it (pkghold.c). */
    {
        FILETIME c, x, kt, u;
        const char *holdirs[2];
        int nd = 0;
        holdirs[nd++] = dir;
        if (privdir) holdirs[nd++] = tempdir;
        if (GetProcessTimes(pi.hProcess, &c, &x, &kt, &u))
            is3_pkg_hold(holdirs, nd, &c, is3_status_pump);
    }

    /* The private folder's work is done: the pin goes before the deleter
     * is waited for (-SMS), which waits for the folder itself. */
    if (g_tempdir_pin != INVALID_HANDLE_VALUE) {
        CloseHandle(g_tempdir_pin);
        g_tempdir_pin = INVALID_HANDLE_VALUE;
    }

    if (sw.sms) {
        if (deleter || is3_proto_deleter_alive()) {
            while (!is3_proto_deldone()) is3_proto_pump(INFINITE);
        } else {
            /* Deviation: with no deleter in play the original would wait
             * for a DELDONE that never comes.  The port has the engine's
             * process handle and waits for it instead. */
            while (MsgWaitForMultipleObjects(1, &pi.hProcess, FALSE,
                                             INFINITE, QS_ALLINPUT) ==
                   WAIT_OBJECT_0 + 1)
                is3_status_pump();
        }
    }

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 0;
}
