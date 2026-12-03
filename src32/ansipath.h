/* ansipath.h -- paths the ANSI launcher cannot spell.
 * Owner-approved wide-API exception (2026-11-23, the fifth): see
 * ansipath.c. */
#ifndef ANSIPATH_H
#define ANSIPATH_H

#include <windows.h>

/* w as an ANSI path that names the same file: w itself when every
 * character has an exact ANSI form, else its 8.3 short form when that has
 * one.  0 when neither (out then holds the lossy conversion). */
int  is3_ansi_from_w(const WCHAR *w, char *out, size_t cap);

/* This program's own path, ANSI-safe as above (GetModuleFileNameA's
 * spelling when it cannot be had). */
int  is3_self_path(char *out, size_t cap);

/* A process's program file, ANSI-safe (h opened with at least
 * PROCESS_QUERY_LIMITED_INFORMATION, or QUERY_INFORMATION | VM_READ on XP). */
int  is3_image_path(HANDLE h, char *out, DWORD cap);

/* Once, first thing: TEMP / TMP and the working folder in their ANSI-safe
 * forms when they need it (the engine inherits the variables). */
void is3_ansi_start(void);

/* The command line with every argument that names a path ANSI cannot
 * spell given in its 8.3 form; GetCommandLineA() when nothing needs it. */
const char *is3_cmdline(void);

/* ---- harness ---- */
/* The same rewrite for any wide command line (result in out). */
void is3_ansi_cmdline_of(const WCHAR *w, char *out, size_t cap);

#endif
