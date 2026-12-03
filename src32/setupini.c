#include "setupini.h"
#include "is3util.h"

#include <windows.h>
#include <string.h>

#define SECT_STARTUP "Startup"
#define SECT_MIF     "Mif"

static void getstr(const char *sect, const char *key, const char *def,
                   char *out, const char *ini)
{
    GetPrivateProfileStringA(sect, key, def, out, IS3_INI_STR, ini);
}

/* The original's test: value[0] == 'N' || value[0] == 'n' clears the
 * flag.  Note this means "No", "no", "none" all clear it, while "0",
 * "false" and "" do NOT -- faithfully reproduced rather than tidied. */
static int flag_is_no(const char *v)
{
    return v[0] == 'N' || v[0] == 'n';
}

void is3_read_setupini(const char *dir, is3_setupini *o)
{
    char ini[MAX_PATH];
    char buf[IS3_INI_STR];

    memset(o, 0, sizeof *o);
    o->use_16on16 = 1;                  /* set unless explicitly "No" */
    lstrcpynA(o->isdel_name, "_ISDEL.EXE", IS3_INI_STR);

    if (!is3_path_join(ini, sizeof ini, dir, "setup.ini")) return;

    getstr(SECT_STARTUP, "16on16", "", buf, ini);
    if (flag_is_no(buf)) o->use_16on16 = 0;

    getstr(SECT_STARTUP, "EnableStatusDlg", "", buf, ini);
    o->enable_status_dlg = !flag_is_no(buf);

    o->free_disk_kb =
        (unsigned long)GetPrivateProfileIntA(SECT_STARTUP, "FreeDiskSpace",
                                             0, ini);

    getstr(SECT_STARTUP, "IsdelName", "_ISDEL.EXE", o->isdel_name, ini);
    getstr(SECT_STARTUP, "AppName",   "",           o->app_name,   ini);
    getstr(SECT_STARTUP, "CmdLine",   "",           o->cmdline,    ini);

    /* 0x05BB: only Type == "SMS" (case-insensitive) reads the rest. */
    getstr(SECT_MIF, "Type", "", o->mif_type, ini);
    if (lstrcmpiA(o->mif_type, "SMS") == 0) {
        o->mif_enabled = 1;                                 /* 0x05EE */
        getstr(SECT_MIF, "FileName", o->app_name, o->mif_filename, ini);
        getstr(SECT_MIF, "SerialNo", "",          o->mif_serialno, ini);
    }
}
