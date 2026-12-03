/* isdelpriv.h -- what the deleter (isdelagent.c, _isdel.exe only) and
 * the launcher side (isdel.c, setup32.exe) share: the original's names
 * and constants, and three small file helpers.  Private to those two. */
#ifndef IS3_ISDELPRIV_H
#define IS3_ISDELPRIV_H

#include <windows.h>
#include "is3util.h"

#define DELIS_INI   "_delis43.ini"
#define DELIS_MARK  "_INS33IS._MP"
#define ISERR_INI   "_iserr31.ini"
#define SENTINEL    "NOT_POSSIBLE_VALUE"
#define KILLSWITCH  "c:\\stopthis.now"
#define AGENT_CLASS "isdelete"
#define AGENT_TITLE "InstallSHIELD Delete"
#define MAX_FILES   20          /* 0x14 */
#define MAX_ALTS    100         /* 0x64 */
#define TIMER_ID    1400        /* 0x578 */
#define TICK_MS     3000        /* 0xBB8 */
#define HOLD_MS     90000UL     /* 0x15F90 */
#define EXISTS_ASK  0xA4D23F78UL
#define EXISTS_ACK  0x0832FBC3UL
#define TYPE_16BIT  6           /* also the default for 0xEA */

static inline int windir_path(char *out, size_t cap, const char *name)
{
    char dir[MAX_PATH];
    UINT n = GetWindowsDirectoryA(dir, sizeof dir);
    if (n == 0 || n >= sizeof dir) return 0;
    return is3_path_join(out, cap, dir, name);
}

/* OpenFile(OF_EXIST), sub_6C8. */
static inline int exists(const char *p)
{
    return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES;
}

/* OpenFile(OF_DELETE). */
static inline int of_delete(const char *p)
{
    return DeleteFileA(p) ? 1 : 0;
}

#endif
