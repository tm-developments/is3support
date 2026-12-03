/* w95dirs.h -- Windows 95 shell folders, mapped to their NT homes.
 * PORT ADDITION (owner request 2026-11-12), part of is3x86.dll.
 *
 * IS3-era scripts build shell paths by hand from WINDIR, the Windows 95
 * layout: Reading Blaster 9-12 copies its Start menu shortcut from
 * "<WINDIR>\Start Menu\Programs\..." to "<WINDIR>\Desktop" and its
 * uninstall deletes it there.  On NT neither folder is the real one.
 * The engine image's file calls get these prefixes rewritten:
 *
 *   <WINDIR>\Desktop          -> All Users desktop   (CSIDL 0x19)
 *   <WINDIR>\Start Menu       -> All Users Start menu (CSIDL 0x16)
 *   <system drive>\My Documents -> All Users documents (CSIDL 0x2E)
 *   the user's Start menu     -> All Users Start menu (CSIDL 0x0B -> 0x16;
 *     long and 8.3 forms; owner 2026-11-24)
 *
 * All Users, because _WUTL95.DLL puts the shortcuts in the All Users
 * Start menu (field log 2026-11-12), and Windows 95 had one desktop.
 * The user's own Start menu too (owner 2026-11-24, Windows 7 Abrams: the
 * 2.20.908 engine's older _WUTL95.DLL takes its Programs folder from the
 * user's Shell Folders key, so its program folder window opened an empty
 * per-user copy while the shortcuts were in All Users): IS3 setups
 * install for every user, so nothing of theirs goes per-user.
 * Case-insensitive, whole components ("Desktop2" is left alone).  An
 * entry whose folder Windows cannot name is off. */
#ifndef IS3_W95DIRS_H
#define IS3_W95DIRS_H

#include <windows.h>
#include <stddef.h>

#define W95DIRS_N          5
#define W95DIRS_USER       3   /* the user's Start menu, long form */
#define W95DIRS_USER_SHORT 4   /* the same, 8.3 form (when it differs) */

/* Returns the number of active entries. */
int w95dirs_init(void);

/* Harness only: set entry i (0 desktop, 1 Start menu, 2 documents,
 * 3 / 4 the user's Start menu). */
void w95dirs_set(int i, const char *from, const char *to);

/* in, or buf holding the rewritten path (buf: MAX_PATH bytes). */
const char *w95dirs_map(const char *in, char *buf);

/* The same, the user's Start menu entries only. */
const char *w95dirs_map_user(const char *in, char *buf);

/* A command line: every mapped folder that starts an argument (at the
 * start, or after a blank, a quote, a comma or '=') is rewritten.
 * 1: out (cap bytes) holds the new line; 0: nothing to change. */
int w95dirs_map_args(const char *in, char *out, size_t cap);

#endif
