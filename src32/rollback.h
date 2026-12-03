/* rollback.h -- what this setup run created, undone if Windows ends it
 * during its copy.  PORT ADDITION (owner 2026-11-24, RC52s), part of
 * is3x86.dll (the engine image's file calls, x86redir.c rd_*).
 *
 * The original's Exit Setup during the copy deletes the files it copied,
 * its folder and its log (owner, 8.1).  A shut down the user lets through
 * ("Shut down anyway") ends the engine with no such clean-up, and the
 * next run of setup finds the partial install.  So every file and folder
 * the engine creates that did not exist before is noted, and if Windows
 * ends the engine during its copy they are removed, newest first; one
 * still held open goes when Windows next starts.  Nothing that existed
 * before this run is ever touched. */
#ifndef IS3_ROLLBACK_H
#define IS3_ROLLBACK_H

#include <windows.h>

/* A file the engine created (path as given; made absolute here), and
 * whether it existed just before the call (then it is not noted). */
void rb_note_file(const char *path, int existed_before);
/* A file the engine just created, with the handle it got (identity taken
 * from the handle: security review 2026-11-27). */
void rb_note_file_h(const char *path, HANDLE h);
/* A folder the engine created. */
void rb_note_dir(const char *path);
/* Remove everything noted, newest first.  Returns the number removed at
 * once; *later (may be NULL) gets the number left for the next start of
 * Windows.  Runs once. */
int rb_rollback(int *later);

/* ---- harness only ---- */
int rb_count(void);
void rb_reset(void);

#endif
