/* handoff.h -- how the launcher hands its switch string to the engine.
 *
 * TWO PROTOCOLS EXIST, by launcher/engine version:
 *
 *   v3.00.116 (repo setup.exe)  the switch string is written to
 *       <tempdir>\_INS0432.INI and the engine is started by path alone,
 *       with NO arguments (setup.exe sub_2aec, WritePrivateProfileString
 *       at seg1:0x2B1A).
 *
 *   v3.00.104 (e.g. Rugrats IS_SETUP.EXE)  there is no INI write; the
 *       same string, prefixed with the engine path and a space, is the
 *       WinExec command line (seg1:0x1009-0x1164).  The matching engine
 *       contains no "_INS0432.INI" or "CmdLine" string at all, so it
 *       never looks at the INI -- driving it the v116 way leaves it with
 *       no -f and it reports the misleading _SETUP.LIB error.
 *
 * The port supports both and picks by probing the engine image, see
 * is3_engine_reads_ini().  _iserr31.ini and _isenv31.ini are written by
 * both versions.
 *
 * The v116 files:
 *
 *   <tempdir>\_INS0432.INI   [CommandLine] CmdLine=<switch string>
 *   %WINDIR%\_iserr31.ini    [DbgAltPath]  AltPath=<path>
 *                             [SharedErrors] 7068/7063/7064/7110=<text>
 *   %WINDIR%\_isenv31.ini    raw environment block, NOT an INI file
 *
 * The _INS0432 stem pairs with the extracted engine _INS0432._MP: the
 * engine reads its command line from a file named after itself, in its
 * own directory.
 */
#ifndef IS3_HANDOFF_H
#define IS3_HANDOFF_H

#include "setupini.h"
#include <stddef.h>

/* Build the command string the engine will read from _INS0432.INI.
 *
 * THERE IS NO PROGRAM NAME IN THIS STRING.  The original's buffer at
 * [0x1322] is a 437-byte allocation set to "" at 0x0329 and then filled
 * with lstrcpy of SETUP.EXE's own command-line ARGUMENTS at 0x0D92.  The
 * -f part is appended at 0x0FE9 only when the parser saw no -f (a user -f
 * is rewritten to the full script path instead, 0x102D), and sub_1046
 * copies the buffer and appends the rest.  The format is:
 *
 *   <user args> -f<script> " " [-z1] (-cx|-c) -x [extra] [-m<mif>] [-m1<serial>]
 *
 * Putting the engine's own path at the front -- the natural argv[0]
 * assumption -- makes the engine read it as a positional argument, and
 * it then fails with "Setup requires _SETUP.DLL and _ISRES.DLL (located
 * in _SETUP.LIB)".  That message means "I could not work out where the
 * package is", and it is produced for a malformed command line just as
 * readily as for a genuinely missing library.
 *
 * Every switch carries a LEADING space in the original's string table,
 * which is why they concatenate without separators here.
 *
 * user_args may be NULL or empty.  -f<script_path> is added only when
 * user_f is 0: the launcher's parser saw no -f switch of the user's
 * ([0x20], tested at 0x0FE2).  A user -f is instead rewritten in place
 * by is3_rewrite_f_switch before this is called (0x102D).  script_path
 * is quoted if it contains a space (sub_590A).
 *
 * logo_window: -cx vs -c is NOT a compression switch.  The original
 * tests [0x12F0] at 0x10EA (v104: [0x12B0] at 0x1067), and [0x12F0] is
 * the HWND of the bootstrap dialog returned by sub_389A at 0x0ADA -- zero
 * when the dialog was suppressed (setup.ini EnableStatusDlg, or "-s").
 * So -cx means "the launcher has a logo window up; broadcast
 * LOGO_MSG_LOGOCLOSE_30 when you are ready", -c means it has none.
 *
 * z1: [0x1C], set to 1 at 0x0D7E and cleared only by a "-z"/"-Z" switch
 * on SETUP.EXE's own command line (parser 0x0DDB / 0x0EE2).  Its meaning
 * to the engine: none, both engines consume and discard it.
 *
 * user_m / user_m1: SETUP.EXE's own command line carried -m / -m1
 * (parser 0x0F56: -m sets [0x2A] and [0x2C], -m1 sets [0x2E]).  The
 * launcher then leaves that switch to user_args and does not append its
 * own.  Otherwise, with [Mif] Type=SMS, it appends " -m<FileName>" (even
 * with an empty name) and " -m1<SerialNo>" (only if non-empty).  The
 * engine, not the launcher, writes the MIF. */
int is3_build_cmdline(char *out, size_t cap,
                      const char *user_args,
                      const char *script_path,
                      const is3_setupini *ini,
                      int logo_window,      /* -cx when set, else -c */
                      int z1,               /* -z1 when set          */
                      int user_m,           /* user gave -m<name>    */
                      int user_m1,          /* user gave -m1<serial> */
                      int user_f);          /* user gave -f<script>  */

/* The original's fix-ups of a user -f name (sub_14F4, sub_1542): a name
 * with no '\' or ':' is joined onto dir (SETUP.EXE's directory, with a
 * trailing separator); then, if that file does not exist and its last
 * component has no extension, ".INS" is appended. */
void is3_qualify_script(char *name, size_t cap, const char *dir);

/* sub_15D0 / v116 sub_185E: replace the user's own -f<name> in args with
 * " -f" + script (the parser's qualified name, quoted if it has spaces)
 * + " " + whatever followed the name.  The scan finds the first '-' or
 * '/' followed by f or F anywhere in args.  Returns 0 if the result
 * would not fit in cap (args unchanged), else 1. */
int is3_rewrite_f_switch(char *args, size_t cap, const char *script);

/* Write <tempdir>\_INS0432.INI.
 *
 * The engine builds this path itself: GetModuleFileName on its own
 * image, strip to the directory, append "_INS0432.INI", then
 * GetPrivateProfileStringA("CommandLine", "CmdLine", ...) with a 783-byte
 * buffer.  Verified by disassembly of INSTALL.EXE at 0x00401F8E.
 *
 * The profile API keeps an in-memory cache per file, and a value written
 * by this process is not guaranteed to be on disk when a DIFFERENT
 * process reads it.  The documented flush is a call with all three
 * string arguments NULL, which this function performs -- without it the
 * engine can read a stale or absent CmdLine and then report that the
 * package is missing _SETUP.LIB, because an empty command line leaves it
 * with no package directory. */
int is3_write_cmdline_ini(const char *tempdir, const char *cmdline);

/* Does this engine image read its switches from _INS0432.INI (v3.00.116
 * protocol)?  Returns 1 if the file contains the literal "_INS0432.INI",
 * 0 if it does not (v3.00.104 protocol: switches on the command line),
 * and -1 if the file cannot be read.
 *
 * PORT DEVIATION: each original launcher speaks exactly one protocol and
 * is shipped beside the engine it matches.  A single port driving both
 * engine generations has to tell them apart, and the presence of the
 * INI name in the engine is the direct evidence of which one it reads. */
int is3_engine_reads_ini(const char *enginebin);

/* Write %WINDIR%\_iserr31.ini: [DbgAltPath] AltPath= and the four
 * [SharedErrors] texts (newlines as '`'), as sub_234E does. */
int is3_write_err_ini(const char *altpath);

/* Write %WINDIR%\_isenv31.ini: the process environment as a
 * NUL-separated, double-NUL-terminated block.  Despite the extension
 * this is raw bytes, not a profile file -- writing it with
 * WritePrivateProfileString produces something the engine cannot parse.
 * The terminating double NUL is load-bearing. */
int is3_write_env_block(void);

/* Delete the handoff files, as the original's OF_DELETE calls do on the
 * failure path. */
void is3_remove_handoff(const char *tempdir);

#endif /* IS3_HANDOFF_H */
