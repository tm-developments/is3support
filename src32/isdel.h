/* isdel.h -- the _ISDEL.EXE deferred-delete agent and the launcher's
 * _delis43.ini writer.
 *
 * The original launcher WinExecs <package>\<IsdelName> (setup.ini
 * [Startup], default _ISDEL.EXE) right after the engine, at seg1
 * 0x1297-0x12D8, unless a deleter already answered its
 * ISDEL_MSG_DELEXISTS broadcast or finished while the launcher waited on
 * its marker ([0x131C]).  _ISDEL.EXE is a 16-bit NE program and cannot
 * run on 64-bit Windows, so the port carries a faithful Win32 port of it:
 * the standalone _isdel.exe beside setup32.exe (isdelmain.c; owner
 * decision 2026-11-17), under the same gate; when that file is missing,
 * no deleter runs (owner 2026-11-17: no "-isdel" stand-in in the
 * launcher; the next setup's sweep removes the set).  See isdel.c and
 * re/FINDINGS.md for the trace.
 */
#ifndef IS3_ISDEL_H
#define IS3_ISDEL_H

/* The standalone agent's file name, looked up in the launcher's own
 * folder only (never the package's 16-bit _ISDEL.EXE). */
#define IS3_ISDEL_EXE "_isdel.exe"

/* 1 if %WINDIR%\_delis43.ini exists.  The original records this at
 * startup (0x0449 -> [0x28]) to decide, when no deleter is launched,
 * whether _delis43.ini is its own leftover to remove. */
int is3_isdel_ini_exists(void);

/* Remove %WINDIR%\_delis43.ini (the no-deleter path, 0x12E1, and the
 * failure cleanup in sub_2104). */
void is3_isdel_remove_ini(void);

/* The launcher's writer, setup.exe v116 sub_21E2 -> sub_225A / sub_2310
 * (v104 0x214E -> 0x21C6 / 0x227C), called by sub_1B18 right after each
 * engine-set member is extracted and before the engine is started.
 *
 * register_main: take the first [file<i>] (i < 20) whose main key is
 * absent, write main=<path> and exeostype=<n>, and make it the section
 * for the alts that follow; the alt counter restarts at 0.
 * register_alt: write alt<n>=<path> in that section, n counting up. */
void is3_isdel_register_main(const char *path, int exeostype);
void is3_isdel_register_alt(const char *path);

/* Start the agent the way the original WinExecs _ISDEL.EXE: IS3_ISDEL_EXE
 * from the launcher's folder only; missing or unstartable: none.  1 if
 * started. */
int is3_isdel_start_agent(void);

/* Deleter mode: _ISDEL.EXE's WinMain.  Returns the process exit code. */
int is3_isdel_agent_main(void);

/* PORT ADDITION (owner decision 2026-11-16): remove leftover private
 * extraction folders under <base>.  A folder qualifies only when its name
 * is _is3 + 8 hex digits, it is a real directory (no reparse point), its
 * newest timestamp is at least IS3_SWEEP_AGE_MS old, it holds nothing but
 * plain files (at most 32, no reparse point) and a cut-off engine's own
 * support folders (_ISTMP<n>.DIR, privtree.c; 2026-11-30), no other
 * subfolder, and every file opens for exclusive read / write / delete (none in use: a
 * running engine keeps its image and _IS3X86.DLL busy).  Then its files
 * and the folder go.  Returns the number of folders removed. */
#define IS3_SWEEP_AGE_MS (10UL * 60UL * 1000UL)
int is3_isdel_sweep_stale(const char *base);

#endif /* IS3_ISDEL_H */
