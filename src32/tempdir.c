#include "tempdir.h"
#include "is3util.h"

#include <windows.h>
#include <aclapi.h>
#include <string.h>

/* sub_14E2 -- free-space test.
 *
 * The original derives the drive number from path[0], calls DOS
 * INT 21h/36h and multiplies freeClusters * sectorsPerCluster *
 * bytesPerSector into a 32-bit value.  GetDiskFreeSpaceEx is the
 * faithful modern equivalent and additionally copes with volumes
 * larger than 2GB, which the original silently could not.
 *
 * Note the comparison: the original requires STRICTLY MORE free than
 * required, not >=.  Preserved here. */
static int has_free_space(const char *path, unsigned long required)
{
    ULARGE_INTEGER avail;
    char root[8];

    if (!path || !path[0]) return 0;

    /* A bare "x:\" root, as the drive scanner produces, is passed
     * through unchanged; anything else is handed to the API whole. */
    if (path[1] == ':' && (path[2] == '\\' || path[2] == '\0')) {
        root[0] = path[0]; root[1] = ':'; root[2] = '\\'; root[3] = '\0';
        path = root;
    }
    avail.QuadPart = 0;
    if (!GetDiskFreeSpaceExA(path, &avail, NULL, NULL)) return 0;
    return avail.QuadPart > (ULONGLONG)required;
}

/* sub_1486 -- writability test.  Create the probe file, close it,
 * delete it.  The original uses OpenFile(OF_CREATE|OF_READWRITE)
 * followed by OpenFile(OF_DELETE). */
static int is_writable(const char *dir)
{
    char probe[MAX_PATH];
    HANDLE h;

    if (!is3_path_join(probe, sizeof probe, dir, IS3_PROBE_NAME)) return 0;

    h = CreateFileA(probe, GENERIC_READ | GENERIC_WRITE,
                    0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    CloseHandle(h);
    DeleteFileA(probe);
    return 1;
}

/* sub_1418 -- scan A..Z for a drive of the requested type that passes
 * both checks.  The original writes "?:\" into the caller's buffer and
 * substitutes the letter in place; it returns 0 on success and -1 when
 * no drive qualifies.  We return 1/0 instead and keep the buffer
 * semantics. */
static int scan_drives(UINT want_type, unsigned long required,
                       char *out, size_t out_cap)
{
    int i;
    if (out_cap < 4) return 0;
    out[0] = '\0'; out[1] = ':'; out[2] = '\\'; out[3] = '\0';

    for (i = 0; i < 26; i++) {
        char root[4];
        root[0] = (char)('a' + i); root[1] = ':'; root[2] = '\\'; root[3] = '\0';
        if (GetDriveTypeA(root) != want_type) continue;
        out[0] = root[0];
        if (!has_free_space(out, required)) continue;
        if (!is_writable(out))              continue;
        return 1;
    }
    out[0] = '\0';
    return 0;
}

/* SECURITY (security review 2026-11-27, redone 2026-11-27 night).  The
 * elevated launcher extracts into a private folder under the user's own
 * %TEMP%, as 1.0.0.0 did.  There the user holds "delete subfolders and
 * files" on the parent, so an unelevated program of the same user could
 * rename even an admin-only folder away and put a junction in its place,
 * steering every later use of the path (the engine started, the injected
 * DLL, the deleter's list).  SEC1 moved the base to %WINDIR%\Temp for
 * that; Microsoft Defender's cloud model then judged the elevated drop of
 * an unsigned DLL there and its injection as a trojan (10 x64, owner,
 * 2026-11-27: Trojan:Win32/Wacatac.C!ml; the same code under a new hash
 * passed, and 1.0.0.0 from %TEMP% was never flagged).  Owner: back to
 * %TEMP%, pinned.
 *
 * The pin: the folder held open for the launcher's whole run with
 * FILE_LIST_DIRECTORY and without FILE_SHARE_DELETE.  Then neither it
 * (ERROR_SHARING_VIOLATION) nor any folder above it (ERROR_ACCESS_DENIED)
 * can be renamed, so the path keeps naming this folder (host test
 * 2026-11-27 night; re/pindir_test.c).  A handle with FILE_READ_ATTRIBUTES
 * alone takes no part in sharing checks and pins nothing.
 *
 * Between CreateDirectory and the pin the folder could still be swapped,
 * so the object pinned must be a real folder (not a reparse point) whose
 * owner is Administrators or SYSTEM when admin_owner is set: the launcher
 * creates it with owner Administrators (make_private_dir), and an
 * unelevated program cannot give its own folder that owner.
 * INVALID_HANDLE_VALUE: refused or not opened. */
HANDLE is3_pin_private_dir(const char *dir, int admin_owner)
{
    static SID_IDENTIFIER_AUTHORITY nt = { SECURITY_NT_AUTHORITY };
    BY_HANDLE_FILE_INFORMATION fi;
    PSID owner = NULL, sid = NULL;
    PSECURITY_DESCRIPTOR sd = NULL;
    HANDLE h;
    int ok;

    if (!dir || !dir[0]) return INVALID_HANDLE_VALUE;
    h = CreateFileA(dir, FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES | READ_CONTROL | SYNCHRONIZE,
                    FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                    FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (h == INVALID_HANDLE_VALUE) return h;
    ok = GetFileInformationByHandle(h, &fi) &&
         (fi.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
         !(fi.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT);
    if (ok && admin_owner) {
        ok = 0;
        if (GetSecurityInfo(h, SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION, &owner, NULL,
                            NULL, NULL, &sd) == ERROR_SUCCESS && owner) {
            if (AllocateAndInitializeSid(&nt, 2, SECURITY_BUILTIN_DOMAIN_RID,
                                         DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &sid)) {
                ok = EqualSid(owner, sid);
                FreeSid(sid);
            }
            if (!ok && AllocateAndInitializeSid(&nt, 1, SECURITY_LOCAL_SYSTEM_RID,
                                                0, 0, 0, 0, 0, 0, 0, &sid)) {
                ok = EqualSid(owner, sid);
                FreeSid(sid);
            }
        }
        if (sd) LocalFree(sd);
    }
    if (!ok) {
        CloseHandle(h);
        return INVALID_HANDLE_VALUE;
    }
    return h;
}

int is3_find_temp_dir(unsigned long required_bytes,
                      unsigned long free_disk_space_kb,
                      char *out, size_t out_cap,
                      unsigned long *needed_kb)
{
    UINT old_mode;
    DWORD n;

    if (!out || out_cap < IS3_TEMPDIR_MIN) return 0;
    out[0] = '\0';

    required_bytes += free_disk_space_kb * 1024UL;
    if (needed_kb) *needed_kb = required_bytes >> 10;

    /* The original raises the error mode only around the probing, and
     * the caller restores it afterwards.  0x8003 is
     * SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX |
     * SEM_NOOPENFILEERRORBOX -- an empty floppy drive must not pop a
     * system dialog while we are walking A..Z. */
    old_mode = SetErrorMode(SEM_FAILCRITICALERRORS |
                            SEM_NOGPFAULTERRORBOX |
                            SEM_NOOPENFILEERRORBOX);

    /* 1. %TEMP% */
    n = GetEnvironmentVariableA("TEMP", out, (DWORD)out_cap);
    if (n > 0 && n < out_cap &&
        has_free_space(out, required_bytes) && is_writable(out))
        goto found;

    /* 2. the Windows directory */
    n = GetWindowsDirectoryA(out, (UINT)out_cap);
    if (n > 0 && n < out_cap &&
        has_free_space(out, required_bytes) && is_writable(out))
        goto found;

    /* 3. first fixed drive, then first network drive */
    if (scan_drives(DRIVE_FIXED,  required_bytes, out, out_cap)) goto found;
    if (scan_drives(DRIVE_REMOTE, required_bytes, out, out_cap)) goto found;

    out[0] = '\0';
    SetErrorMode(old_mode);
    return 0;

found:
    SetErrorMode(old_mode);
    return 1;
}
