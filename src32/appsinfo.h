/* appsinfo.h -- Apps / Programs and Features details for IS3 installs.
 * PORT ADDITION (owner request 2026-11-15, in 1.0.0), part of is3x86.dll.
 *
 * The IS3 engines write only DisplayName and UninstallString into
 * ...\CurrentVersion\Uninstall\<key> (DeinstallStart, RegDBSetItem;
 * FINDINGS "Apps details").  When the engine exits, this fills in what
 * is missing, never replacing a value the script wrote:
 *
 *   Publisher       the company of the script's InstallationInfo key
 *                   (HKLM\Software\<company>\<product>\<version>, which
 *                   the engine creates at InstallationInfo time), else
 *                   the main program's CompanyName
 *   DisplayVersion  that key's <version>, else the main program's
 *                   ProductVersion (FileVersion, then the fixed version)
 *   DisplayIcon     the main program: App Paths\<product key> default
 *                   value (or its Path + key name), else the first
 *                   shortcut's target that is a program of the package
 *   EstimatedSize   KB of the files under the folder of the uninstall
 *                   log (-f...\*.isu), else App Paths Path, else the
 *                   main program's folder; never a drive root, the
 *                   Windows folder or a Program Files / profile root
 *   NoModify,       DWORD 1 (owner, 2026-11-20, RC26): IS3's uninstallers
 *   NoRepair        only remove, so Programs and Features shows
 *                   "Uninstall", not "Uninstall/Change", and Settings no
 *                   "Modify"
 *
 * Owner's source order (2026-11-15): SETUP.INI or the script first, then
 * the main program file.  SETUP.INI holds no publisher of its own: the
 * packages that name one (TLC [Product Information], AT&T [Product
 * Defaults]) pass the same values to InstallationInfo, so the script's
 * key covers them. */
#ifndef IS3_APPSINFO_H
#define IS3_APPSINFO_H

#include <windows.h>
#include <stddef.h>

/* Resolve the folders the size count must never take. */
void appsinfo_init(void);

/* The engine created (or opened by creating) root\sub. */
void appsinfo_note_key(HKEY root, const char *sub);

/* A Wgrp95AddItemEx command line (the shortcut's target and arguments),
 * its icon file and index (NULL / "": none) and the item's name (NULL:
 * unknown). */
void appsinfo_note_shortcut(const char *cmd, const char *icon, int index,
                            const char *name);

/* Fill the noted Uninstall keys.  Runs once; later calls do nothing.
 * RC52q: after appsinfo_set_aborted (Windows ends the engine during its
 * copy, whose log the uninstaller then rejects), a noted entry naming a
 * -f .isu log is removed instead. */
void appsinfo_finish(void);
/* Windows is ending the engine during its copy (call before finish). */
void appsinfo_set_aborted(void);
/* Entries appsinfo_finish removed (harness). */
int appsinfo_removed(void);
/* RC52r: their logs deleted at once (later 0) or at the next start of
 * Windows (later 1; the engine still held it) (harness). */
int appsinfo_logs_removed(int later);

/* ---- harness only ---- */
/* Replace the registry layout (NULL keeps a value): app_root and soft are
 * where the InstallationInfo key lives, uninst / apppaths the prefixes
 * (with a trailing backslash) of the two Windows keys. */
void appsinfo_set_layout(HKEY app_root, const char *soft, const char *uninst,
                         const char *apppaths);
/* Reset everything noted and allow appsinfo_finish to run again. */
void appsinfo_reset(void);
/* The program a command line starts, or NULL (no .exe). */
const char *appsinfo_exe_of(const char *cmd, char *out, size_t n);
/* The folder of the -f log in an UninstallString when it is an .isu. */
int appsinfo_log_dir(const char *uninstall_string, char *out, size_t n);
/* Whether a folder may be counted for EstimatedSize. */
int appsinfo_dir_ok(const char *dir);
/* Total size of the files under dir, in KB rounded up. */
DWORD appsinfo_dir_kb(const char *dir);

#endif
