/* holders.h -- "who is holding this file open?"
 *
 * Symptom this addresses: the engine is extracted to a temp directory as
 * _INS0432._MP and then fails to start, or starts and never becomes
 * responsive, because another process has a handle on the freshly
 * written file.  Antivirus and vendor background services are the usual
 * cause -- NVIDIA's nvcontainer.exe is a well-known one -- and the
 * original launcher has no concept of this: it was written in 1996, and
 * it reports a bare "Error 105" if the exec fails at all.
 *
 * Windows will name the offenders through the Restart Manager, which is
 * the same machinery behind "the file is open in another program" and
 * Resource Monitor's wait-chain view.  Restart Manager is Vista and
 * later, so rstrtmgr.dll is loaded dynamically and absence is handled
 * silently: on XP the launcher simply reports less detail.
 *
 * The types below are declared locally rather than pulled from
 * <restartmanager.h>, which does not exist when building with
 * _WIN32_WINNT=0x0501.
 */
#ifndef IS3_HOLDERS_H
#define IS3_HOLDERS_H

#include <stddef.h>

/* Appends a human-readable list of processes holding `path` to `out`.
 * Returns the number found: 0 means nothing holds it, or that the
 * Restart Manager is unavailable (XP) -- the two are indistinguishable
 * to the caller by design, since neither changes what it should do.
 * `out` is left unmodified when the count is 0.
 * `exclude_pid` (0 for none) is left out of the list and the count: the
 * engine itself always holds its own executable, which is no cause.
 */
int is3_describe_holders(const char *path, unsigned long exclude_pid, char *out, size_t cap);

/* Wait for a file to become openable with the given share mode,
 * retrying on ERROR_SHARING_VIOLATION / ERROR_LOCK_VIOLATION.
 * Returns 1 if it became available within timeout_ms, else 0.
 *
 * This is the cheap fix for a scanner that holds a new file briefly:
 * most of the time a short backoff is all that is needed, and only a
 * persistent holder needs reporting. */
int is3_wait_for_file(const char *path, unsigned long timeout_ms);

#endif /* IS3_HOLDERS_H */
