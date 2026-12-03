/* tempdir.h -- reimplementation of sub_12FC, the temp-directory search.
 *
 * Original behavior, in order:
 *
 *   required += FreeDiskSpace(KB from setup.ini [Startup]) * 1024
 *   1. %TEMP%                   -> space check + writability check
 *   2. GetWindowsDirectory()    -> space check + writability check
 *   3. scan drives A..Z for DRIVE_FIXED (3), then DRIVE_REMOTE (4),
 *      taking the first that passes both checks
 *   otherwise raise Error 101, formatting required>>10 as %dKB
 *
 * The space check requires STRICTLY MORE than required bytes free.
 * The writability check creates "_INS0566._MP" in the candidate
 * directory, closes it, and deletes it -- that name is the probe file,
 * not an extraction target.
 */
#ifndef IS3_TEMPDIR_H
#define IS3_TEMPDIR_H

#include <stddef.h>

/* The probe file the original creates to prove a directory is writable. */
#define IS3_PROBE_NAME "_INS0566._MP"

/* Buffer the original passes to GetWindowsDirectory is 0x91 bytes. */
#define IS3_TEMPDIR_MIN 145

/* Returns 1 and fills out on success; 0 on failure, in which case the
 * caller raises Error 101 with *needed_kb. */
int is3_find_temp_dir(unsigned long required_bytes,
                      unsigned long free_disk_space_kb,
                      char *out, size_t out_cap,
                      unsigned long *needed_kb);

/* The private extraction folder pinned for the launcher's run: not
 * renamable, nor any folder above it (security; tempdir.c).  admin_owner:
 * the folder must be owned by Administrators or SYSTEM.  Returns the
 * handle to keep open, or INVALID_HANDLE_VALUE (refused / not opened). */
#include <windows.h>
HANDLE is3_pin_private_dir(const char *dir, int admin_owner);

#endif /* IS3_TEMPDIR_H */
