/* grpfix.h -- Start menu folder fix for engine-run uninstall scripts.
 * PORT ADDITION (owner decision 2026-11-12, HANDOFF §2, FINDINGS
 * "Reading Blaster 9-12 leaves its Start menu folder").  Part of
 * is3x86.dll; x86redir.c calls it from its _WUTL95.DLL wrappers.
 *
 * Some scripts create a program folder under one name and delete it
 * under another (Reading Blaster 9-12: "Davidson\Reading Blaster Ages
 * 9-12" on NT, deleted as "Reading Blaster Ages 9-12").  When a script
 * deletes a folder that does not exist, this finds the folder it most
 * likely meant and deletes that instead:
 *
 *   record   at install, every folder Wgrp95CreateGroupEx / AddItemEx
 *            actually created is written to %WINDIR%\_is3grp.ini
 *            ([Groups] <folder>=<topmost folder created>|<package dir>);
 *            a record whose last name matches is used first;
 *   search   with no record (installs made before this existed), one
 *            level of Programs subfolders (All Users, then the user) is
 *            searched for a folder of that name whose every entry is a
 *            shortcut belonging to this package: target, working
 *            directory or arguments under the package directory, or
 *            under a folder this engine run deleted files from.
 *
 * Exactly one candidate, or nothing is done.  Only files directly in
 * the folder are deleted; a folder holding a subfolder is left.  A
 * script that deletes a folder that exists is never redirected. */
#ifndef IS3_GRPFIX_H
#define IS3_GRPFIX_H

#include <windows.h>

/* Resolve the Programs folders, the record file and the package dir
 * (from the engine's -f switch). */
void grpfix_init(void);

/* Harness only: replace what grpfix_init found.  NULL keeps a value. */
void grpfix_set_paths(const char *common_programs, const char *user_programs,
                      const char *record_ini, const char *package_dir);

/* The engine is about to delete this file (is_dir 0) or directory
 * (is_dir 1): remember its folder as one of this package's. */
void grpfix_note_delete(const char *path, int is_dir);

#define GRPFIX_BASES 2
typedef struct {
    char path[GRPFIX_BASES][MAX_PATH];  /* the group under each base, or "" */
    char top[GRPFIX_BASES][MAX_PATH];   /* first missing component, or "" */
} grpfix_create;

/* Around Wgrp95CreateGroupEx / Wgrp95AddItemEx(group). */
void grpfix_create_before(const char *group, grpfix_create *st);
void grpfix_create_after(const grpfix_create *st);

/* Around Wgrp95DeleteGroup(group): before returns whether it exists. */
int  grpfix_delete_before(const char *group);
void grpfix_delete_after(const char *group, int existed);

/* SECURITY (review 2026-11-27): an empty folder in a tree an unelevated
 * program can change (the user's Start menu) removed without following a
 * junction or a renamed parent (pinned by handle; grpfix.c).  1 if gone. */
int  grpfix_rm_empty(const char *dir);

#endif
