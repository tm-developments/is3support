/* pkghold.h -- the launcher stays while setup's programs run from the
 * package folder (PORT ADDITION, owner 2026-11-22: "make sure the port
 * can comfortably handle running from 3rd party SFX stubs").  See
 * pkghold.c. */
#ifndef PKGHOLD_H
#define PKGHOLD_H

#include <windows.h>

/* Processes other than this one, created at or after *since, whose
 * program file lies inside one of the n folders: their ids into pids
 * (up to max).  Returns how many there are (may exceed max). */
int  is3_pkg_holders(const char *const *dirs, int n, const FILETIME *since,
                     DWORD *pids, int max);

/* Waits while is3_pkg_holders finds any, calling pump() whenever this
 * thread has input (NULL: none) and looking again at least every
 * second, so a program one of them starts is waited for too. */
void is3_pkg_hold(const char *const *dirs, int n, const FILETIME *since,
                  int (*pump)(void));

#endif
