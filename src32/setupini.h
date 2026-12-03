/* setupini.h -- reader for setup.ini, the launcher's own configuration.
 *
 * [Startup]
 *   EnableStatusDlg   show the progress dialog
 *   16on16            use the 16-bit engine on a 16-bit OS
 *   IsdelName         deleter executable (default _ISDEL.EXE)
 *   AppName
 *   FreeDiskSpace     extra KB required of the temp location
 *   CmdLine           extra arguments appended to the engine command line
 * [Mif]
 *   Type              "SMS" (lstrcmpi) turns on SMS status reporting
 *   FileName          MIF name passed as -m<name>; default = AppName
 *   SerialNo          passed as -m1<serial>
 *
 * [Mif] is read by sub_01EA 0x05BB-0x063A (v104 0x05A0-0x0606):
 * GetPrivateProfileString("Mif","Type","") then lstrcmpi(.., "SMS"); only
 * on a match is [0x2A] set and FileName (default: the AppName buffer
 * [0x130A]) and SerialNo (default "") read.  Otherwise both stay "".
 * The launcher writes no MIF itself: it only forwards -m / -m1 and the
 * engine generates the file (see re/FINDINGS.md, "MIF/SMS").
 * There is no [Startup] Type key; earlier notes were wrong.
 *
 * The 16on16 parse is a first-character test in the original: a value
 * beginning with 'N' or 'n' clears the flag.  Anything else, including
 * an absent key, leaves it set.
 */
#ifndef IS3_SETUPINI_H
#define IS3_SETUPINI_H

/* nSize of every GetPrivateProfileString in sub_01EA is 0x91. */
#define IS3_INI_STR 0x91

typedef struct {
    int  enable_status_dlg;
    int  use_16on16;            /* 1 = force 16-bit engine on a 16-bit OS */
    unsigned long free_disk_kb;
    char isdel_name[IS3_INI_STR];
    char app_name[IS3_INI_STR];
    char cmdline[IS3_INI_STR];
    char mif_type[IS3_INI_STR];
    char mif_filename[IS3_INI_STR];   /* [0x132C] */
    char mif_serialno[IS3_INI_STR];   /* [0x1326] */
    int  mif_enabled;                 /* [0x2A]: [Mif] Type == "SMS" */
} is3_setupini;

/* Reads <dir>\setup.ini.  Missing file or keys leave defaults in place;
 * the original treats an absent setup.ini as entirely optional. */
void is3_read_setupini(const char *dir, is3_setupini *out);

#endif /* IS3_SETUPINI_H */
