#include "handoff.h"
#include "is3util.h"
#include "is3err.h"
#include "setupres.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>

#define INI_CMDLINE  "_INS0432.INI"
#define INI_ERR      "_iserr31.ini"
#define INI_ENV      "_isenv31.ini"

static int cat(char *out, size_t cap, const char *s)
{
    size_t n = strlen(out), m = strlen(s);
    if (n + m + 1 > cap) return 0;
    memcpy(out + n, s, m + 1);
    return 1;
}

/* The original's two fix-ups of a user -f name, right after the parser
 * copies it (v116 0x0E73 / 0x0E81, Reading Blaster 0x0CAF / 0x0CBD):
 *
 *   sub_14F4  a name with no directory part (no '\' and no ':', sub_5552)
 *             is joined onto SETUP.EXE's own directory [0x126A];
 *   sub_1542  if the file does not exist (OpenFile OF_EXIST, sub_532E)
 *             and its last component has no extension, ".INS" is added
 *             (a trailing '.' is dropped first).
 *
 * The engine takes the script's directory as the package directory and,
 * for a bare name, falls back to its OWN directory, the temp dir
 * (INSTALL.EXE 0x402139 -> sub_466402); so "setup -funiRBM.ins", the
 * Reading Blaster uninstall shortcut, only works because of the first
 * fix-up.  dir (with trailing '\') stands in for [0x126A]. */
void is3_qualify_script(char *name, size_t cap, const char *dir)
{
    char buf[MAX_PATH];
    char *p, *dot = NULL;

    if (!strchr(name, '\\') && !strchr(name, ':') &&
        is3_path_join(buf, sizeof buf, dir, name))
        lstrcpynA(name, buf, (int)cap);

    if (GetFileAttributesA(name) != INVALID_FILE_ATTRIBUTES) return;
    for (p = name; *p; p++) {
        if (*p == '.') dot = p;
        if (*p == '\\') dot = NULL;
    }
    if (dot) {
        if (dot[1]) return;             /* has an extension */
        *dot = '\0';
    }
    if (strlen(name) + 4 < cap) strcat(name, ".INS");   /* ds:0x289 */
}

/* sub_15D0 (Reading Blaster launcher; v116 sub_185E): the user's own -f
 * is replaced in place by the launcher's qualified script path.  The
 * scan is NOT token-anchored: the first '-' or '/' followed by 'f' / 'F'
 * anywhere in the string.  A '-' or '/' that is not followed by f skips
 * the character after it too (AnsiNext from the char after the switch
 * mark, 0x1645).  The name after "-f" is skipped with the parser's token
 * rule (sub_12BC: a leading " or ' runs to the matching quote, else to a
 * space), and the string becomes
 *
 *   <text before the switch> " -f" <script, quoted if spaces> " " <rest>
 *
 * (ds:0x28E, sub_539E, ds:0x292).  The rest begins right after the name,
 * so the space that separated it from the next switch is kept. */
int is3_rewrite_f_switch(char *args, size_t cap, const char *script)
{
    char out[1024], q[MAX_PATH + 4];
    char *p, *mark = NULL;
    const char *rest = NULL;

    if (!args || !script) return 0;
    for (p = args; *p; ) {
        if (*p == '-' || *p == '/') {
            mark = p++;
            if (*p == 'f' || *p == 'F') {
                char delim = ' ';
                p++;
                if (*p == '"' || *p == '\'') delim = *p++;
                while (*p && *p != delim) p++;
                if (delim != ' ' && *p == delim) p++;
                rest = p;
                break;
            }
            if (!*p) break;
        }
        p++;
    }
    /* 0x1642: no switch mark, nothing to do.  A mark with no f after it
     * would leave the original's tail pointer NULL; it calls this only
     * after its parser saw a -f token, which this scan always finds, so
     * that case is unreachable there and left unchanged here. */
    if (!mark || !rest) return 1;

    lstrcpynA(q, script, MAX_PATH);
    if (!is3_quote_if_spaces(q, sizeof q)) return 0;
    if ((size_t)(mark - args) + 3 + strlen(q) + 1 + strlen(rest) + 1
            > sizeof out) return 0;
    memcpy(out, args, (size_t)(mark - args));
    out[mark - args] = '\0';
    cat(out, sizeof out, " -f");             /* ds:0x28E */
    cat(out, sizeof out, q);                 /* sub_539E */
    cat(out, sizeof out, " ");               /* ds:0x292 */
    cat(out, sizeof out, rest);
    if (strlen(out) + 1 > cap) return 0;
    memcpy(args, out, strlen(out) + 1);
    return 1;
}

int is3_build_cmdline(char *out, size_t cap,
                      const char *user_args,
                      const char *script_path,
                      const is3_setupini *ini,
                      int logo_window,
                      int z1,
                      int user_m,
                      int user_m1,
                      int user_f)
{
    char script[MAX_PATH + 4];

    if (!out || cap == 0) return 0;
    out[0] = '\0';

    /* The user's own arguments come FIRST, with no program name. */
    if (user_args && user_args[0]) {
        if (!cat(out, cap, user_args)) return 0;
    }

    /* -f<script>, quoted if it contains a space -- only when the parser
     * saw no -f of the user's ([0x20] at 0x0FE2; v104 [0x1264] at 0x0DBE).
     * A user -f has already been rewritten in user_args by
     * is3_rewrite_f_switch. */
    if (script_path && script_path[0] && !user_f) {
        lstrcpynA(script, script_path, MAX_PATH);
        if (!is3_quote_if_spaces(script, sizeof script)) return 0;
        if (!cat(out, cap, " -f"))   return 0;      /* ds:0x2B7 */
        if (!cat(out, cap, script))  return 0;
    }

    if (!cat(out, cap, " "))         return 0;      /* ds:0x2CB */

    if (z1 && !cat(out, cap, " -z1")) return 0;
    if (!cat(out, cap, logo_window ? " -cx" : " -c")) return 0;
    if (!cat(out, cap, " -x")) return 0;

    if (ini->cmdline[0]) {
        if (!cat(out, cap, " "))            return 0;
        if (!cat(out, cap, ini->cmdline))   return 0;
    }

    /* sub_1046 0x1148 (v104 0x10C5).  [0x2A] is set by [Mif] Type=SMS or
     * by the launcher's own -m.  " -m" goes out even with an empty name;
     * a user -m / -m1 already rides in user_args, so the launcher does not
     * add its own copy ([0x2C] / [0x2E]). */
    if (ini->mif_enabled || user_m) {
        if (!user_m) {
            if (!cat(out, cap, " -m"))              return 0;  /* ds:0x2DF */
            if (!cat(out, cap, ini->mif_filename))  return 0;
        }
        if (!user_m1 && ini->mif_serialno[0]) {
            if (!cat(out, cap, " -m1"))             return 0;  /* ds:0x2E3 */
            if (!cat(out, cap, ini->mif_serialno))  return 0;
        }
    }
    return 1;
}

int is3_write_cmdline_ini(const char *tempdir, const char *cmdline)
{
    char ini[MAX_PATH];
    int ok;

    if (!is3_path_join(ini, sizeof ini, tempdir, INI_CMDLINE)) return 0;

    ok = WritePrivateProfileStringA("CommandLine", "CmdLine",
                                    cmdline, ini) ? 1 : 0;

    /* Flush the profile cache to disk; see the header.  A cross-process
     * read without this can miss the value entirely. */
    WritePrivateProfileStringA(NULL, NULL, NULL, ini);

    /* Belt and braces: if the profile API did not produce a file we can
     * read back, write it by hand.  The format is trivial and the engine
     * parses it with GetPrivateProfileString, which is happy either way. */
    if (ok) {
        char check[16];
        GetPrivateProfileStringA("CommandLine", "CmdLine", "",
                                 check, sizeof check, ini);
        if (check[0] == '\0') ok = 0;
    }
    if (!ok) {
        HANDLE h = CreateFileA(ini, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                               FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            char buf[2600];
            DWORD w = 0;
            int n = sprintf(buf, "[CommandLine]\r\nCmdLine=%s\r\n", cmdline);
            if (n > 0)
                ok = WriteFile(h, buf, (DWORD)n, &w, NULL) && w == (DWORD)n;
            FlushFileBuffers(h);
            CloseHandle(h);
        }
    }
    return ok;
}

int is3_engine_reads_ini(const char *enginebin)
{
    static const char needle[] = INI_CMDLINE;
    const size_t nlen = sizeof needle - 1;
    char buf[65536 + sizeof needle];
    size_t carry = 0;
    HANDLE h;
    int found = 0;

    h = CreateFileA(enginebin, GENERIC_READ, FILE_SHARE_READ, NULL,
                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return -1;

    for (;;) {
        DWORD got = 0;
        size_t avail, i;
        if (!ReadFile(h, buf + carry, 65536, &got, NULL) || got == 0) break;
        avail = carry + got;
        for (i = 0; i + nlen <= avail; i++) {
            if (buf[i] == needle[0] && memcmp(buf + i, needle, nlen) == 0) {
                found = 1;
                break;
            }
        }
        if (found) break;
        /* Keep the tail so a match straddling two reads is not missed. */
        carry = avail < nlen - 1 ? avail : nlen - 1;
        memmove(buf, buf + avail - carry, carry);
    }
    CloseHandle(h);
    return found;
}

/* sub_25BE: '\n' -> '`', walking with AnsiNext so a DBCS trail byte is
 * never mistaken for 0x0A.  A profile value cannot hold a newline; the
 * engine's reader (v116 0x4050E5) turns '`' back into '\n'. */
static void newlines_to_backquotes(char *s)
{
    while (*s) {
        if (*s == '\n') *s = '`';
        s = CharNextA(s);
    }
}

/* sub_234E (v116 seg1 0x234E; v104 IS_SETUP.EXE has the same strings).
 *
 *   GetWindowsDirectory(buf, 0x91); EnsureSep; lstrcat "_iserr31.ini"
 *   [DbgAltPath] AltPath = far ptr [0x12EC]
 *   for id in 7068, 7063, 7064, 7110:                 (this order)
 *       LoadString(id, val, 0x122)                     sub_0C36
 *       wsprintf(key, "%d", id)                        ds:0x496...
 *       sub_25BE(val)                                  '\n' -> '`'
 *       [SharedErrors] <id> = val                      ds:0x499...0x4C9
 *   return 1
 *
 * These are the engine's error texts for failures that happen before it
 * has loaded its own resources (_ISRES.DLL from _SETUP.LIB): both 32-bit
 * engines read them at startup (v116 0x404E38, v104 0x404CF3), 7068 and
 * 7110 even when their heap could not be created, and then DeleteFileA
 * the INI.  The launcher supplies them because it already has them in
 * the package's (possibly localized) _SETUP.DLL.  Without the file the
 * engine falls back to "low memory (IUO)" and similar placeholders.
 *
 * The texts are 7063/7064/7068 unformatted (the engine wsprintfs 7063's
 * %d itself) and the 7110 caption.  The port takes them from its built-in
 * copy of _SETUP.DLL's string table (is3err.c), not from the package's
 * 16-bit _SETUP.DLL -- the existing "_setup.dll never loaded" deviation.
 *
 * Returns 1 if every write succeeded (the original always returns 1;
 * the port's result is only logged). */
int is3_write_err_ini(const char *altpath)
{
    static const struct { int id; is3_error e; } shared[] = {
        { 7068, IS3E_NO_MEMORY },       /* 0x1B9C */
        { 7063, IS3E_NO_TEMP },         /* 0x1B97 */
        { 7064, IS3E_EXTRACT_FAILED },  /* 0x1B98 */
        { 7110, IS3E_NONE }             /* 0x1BC6: caption */
    };
    char dir[MAX_PATH], ini[MAX_PATH];
    char val[0x122], key[0x14];
    size_t i;
    int ok;

    if (!GetWindowsDirectoryA(dir, sizeof dir)) return 0;
    if (!is3_path_join(ini, sizeof ini, dir, INI_ERR)) return 0;
    ok = WritePrivateProfileStringA("DbgAltPath", "AltPath",
                                    altpath ? altpath : "", ini) ? 1 : 0;

    for (i = 0; i < sizeof shared / sizeof shared[0]; i++) {
        /* The package's _SETUP.DLL first, as the original's sub_0C36
         * (owner decision 2026-11-13); the built-in text otherwise. */
        if (is3_setupres_pkgstring((unsigned)shared[i].id, val, (int)sizeof val) <= 0) {
            const char *s = shared[i].e == IS3E_NONE
                          ? is3_error_title() : is3_error_text(shared[i].e);
            lstrcpynA(val, s, (int)sizeof val); /* LoadString's 0x122 cap */
        }
        wsprintfA(key, "%d", shared[i].id);
        newlines_to_backquotes(val);
        if (!WritePrivateProfileStringA("SharedErrors", key, val, ini))
            ok = 0;
    }
    /* Flush, so the engine (another process) sees the file on disk; see
     * "profile-cache trap" in HANDOFF.md. */
    WritePrivateProfileStringA(NULL, NULL, NULL, ini);
    return ok;
}

int is3_write_env_block(void)
{
    char dir[MAX_PATH], path[MAX_PATH];
    LPCH env;
    const char *p;
    HANDLE h;
    DWORD written = 0, total;
    int ok;

    if (!GetWindowsDirectoryA(dir, sizeof dir)) return 0;
    if (!is3_path_join(path, sizeof path, dir, INI_ENV)) return 0;

    env = GetEnvironmentStringsA();
    if (!env) return 0;

    /* Measure: strings are NUL-separated and the block ends with an
     * empty string, i.e. a second NUL. */
    p = env;
    while (*p) p += strlen(p) + 1;
    total = (DWORD)((p - env) + 1);          /* include the final NUL */

    h = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                    FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        FreeEnvironmentStringsA(env);
        return 0;
    }
    ok = WriteFile(h, env, total, &written, NULL) && written == total;
    CloseHandle(h);
    FreeEnvironmentStringsA(env);
    return ok;
}

void is3_remove_handoff(const char *tempdir)
{
    char p[MAX_PATH], dir[MAX_PATH];
    if (is3_path_join(p, sizeof p, tempdir, INI_CMDLINE)) DeleteFileA(p);
    if (GetWindowsDirectoryA(dir, sizeof dir)) {
        if (is3_path_join(p, sizeof p, dir, INI_ERR)) DeleteFileA(p);
        if (is3_path_join(p, sizeof p, dir, INI_ENV)) DeleteFileA(p);
    }
}
