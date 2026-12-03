/* privtree.h -- deleting in the launcher's private folders (privtree.c). */
#ifndef IS3_PRIVTREE_H
#define IS3_PRIVTREE_H

#include <windows.h>

/* 1: an engine's support folder's name, _ISTMP<n>.DIR. */
int is3_istmp_name(const char *s);

/* The folder pinned for a deletion (no rename of it or above it; a real
 * folder; elevated: admin-owned).  INVALID_HANDLE_VALUE: refused, or held
 * by someone (GetLastError ERROR_SHARING_VIOLATION). */
HANDLE is3_priv_pin(const char *dir, int del);
HANDLE is3_priv_list(const char *dir, const char *pat, int *del, HANDLE *find, WIN32_FIND_DATAA *fd);

/* A support folder: 1 when nothing in it is in use and it holds no
 * reparse point; then removed with all it holds (1: gone). */
int is3_istmp_free(const char *dir);
int is3_istmp_remove(const char *dir);

/* Every support folder in a private folder removed, each all or nothing.
 * 1: one is left because it is in use (or the private folder is still
 * pinned by the launcher): try again later. */
int is3_istmp_clear(const char *priv);

#endif
