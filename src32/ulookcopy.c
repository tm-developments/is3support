/* ulookcopy.c -- the uninstaller look's copy into %WINDIR% (RC52z12).
 *
 * XP SP0 field round 2026-11-25 (owner): the uninstaller lost its
 * Windows 95 look.  The files in %WINDIR%\IS3.UninstLook were read-only
 * (a copy off the kit DVD; CopyFile carries the source's attributes),
 * and CopyFile refuses to replace a read-only file (access denied).
 * x86redir.c uninst_look then failed and wrote UNINST.EXE.manifest
 * without its <dependency>: unstyled.  Each copy now clears the old
 * file's attributes first and the new file's read-only after, so the
 * folder stays writable for the next setup, as uninst_look intends. */
#include <windows.h>
#include "ulookcopy.h"

int is3_copy_writable(const char *src, const char *dst)
{
    DWORD a = GetFileAttributesA(dst);
    if (a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY) &&
        (a & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)))
        SetFileAttributesA(dst, a & ~(DWORD)(FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN |
                                             FILE_ATTRIBUTE_SYSTEM));
    if (!CopyFileA(src, dst, FALSE)) return 0;
    a = GetFileAttributesA(dst);
    if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_READONLY))
        SetFileAttributesA(dst, a & ~(DWORD)FILE_ATTRIBUTE_READONLY);
    return 1;
}
