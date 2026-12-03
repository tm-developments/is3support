/* is3util.h -- small helpers shared by the launcher.
 *
 * is3_path_join reproduces sub_5C26 in the original: lstrcpy the
 * directory, ensure exactly one trailing separator (sub_5A58 called
 * with 1), then lstrcat the leaf.  Keeping that behavior matters
 * because the resulting strings are written verbatim into the INI
 * files the engine reads.
 */
#ifndef IS3_UTIL_H
#define IS3_UTIL_H

#include <stddef.h>

/* Returns 1 on success, 0 if the result would not fit in cap. */
int is3_path_join(char *dst, size_t cap, const char *dir, const char *leaf);

/* Appends a single '\' if dir is non-empty and does not already end in
 * '\' or '/'.  Mirrors sub_5A58(path, 1). */
int is3_ensure_sep(char *dir, size_t cap);

/* Mirrors sub_590A: if the string contains a space, wrap it in double
 * quotes in place.  A string already beginning with '"' is left alone.
 * Returns 1 if it now needs no further quoting, 0 if it would not fit.
 *
 * This matters more now than it did in 1996: the original ran from
 * 8.3 paths, whereas "C:\Program Files\..." is the norm today, and an
 * unquoted space would truncate the -f argument at the space. */
int is3_quote_if_spaces(char *s, size_t cap);

/* PORT ADDITION (owner decision 2026-11-12, NtVdm64 deployment).  The
 * installed launcher is reached through an NtVdm64 mapping whose
 * CommandLine is  -is3pkg"%m" %c  (%m = full path of the package's 16-bit
 * setup program, %c = its arguments).  The original takes the package
 * directory from its own location; installed in Program Files the port
 * has to be told instead.
 *
 * If args (program name already removed) begins with -is3pkg or /is3pkg
 * (any case), the token and the blanks after it are removed from args in
 * place, so it is never forwarded to the engine, and dir receives the
 * value's directory with a trailing '\'.  The value is quoted with " or
 * runs to the next blank.  It names the setup program, so its last path
 * component is dropped; a value ending in '\' or '/' is taken as the
 * directory itself.  Only the first token is examined: the NtVdm64
 * template puts it there, and the package's own arguments can then never
 * be mistaken for it.
 *
 * Returns 1 if present and usable, 0 if absent (args and dir untouched,
 * dir set to ""), -1 if present but unusable (empty, no directory part,
 * or too long for cap); the token is removed from args either way. */
#define IS3_PKG_SWITCH "is3pkg"
int is3_take_pkg_switch(char *args, char *dir, size_t cap);

/* PORT (2026-11-16): the same leading -is3pkg value, whole (the setup
 * program's path), into file; args untouched.  Returns 1, or 0 when
 * there is no such switch, it names a directory, or it does not fit
 * (file then ""). */
int is3_pkg_switch_file(const char *args, char *file, size_t cap);

/* PORT ADDITION (2026-11-13, NtVdm64 deployment).  Returns a pointer into
 * cmd just past the program name and the blanks after it.  A quoted
 * program name is skipped to its closing quote.  An unquoted one is
 * first compared (case-insensitive, '/' == '\') with each non-NULL,
 * non-empty name in self[0..nself-1] -- the launcher's own full and short
 * paths -- with and without a trailing ".exe"; a match followed by a
 * blank or the end is skipped whole, so an unquoted path with spaces
 * such as  C:\Program Files (x86)\...\setup32.exe -is3pkg"..."  keeps
 * -is3pkg as the first argument.  Otherwise the name runs to the first
 * blank, as before.  How Windows builds an NtVdm64 mapped command line
 * (whether MappedExeName is quoted) is not traced; this works either
 * way. */
const char *is3_skip_argv0(const char *cmd, const char *const *self,
                           int nself);

#endif /* IS3_UTIL_H */
