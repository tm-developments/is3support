/* ulookcopy.h -- a copy that always leaves a writable file (RC52z12). */
#ifndef ULOOKCOPY_H
#define ULOOKCOPY_H

/* CopyFile src -> dst, replacing dst even when it is read-only, hidden
 * or system, and leaving the new dst without the read-only attribute
 * (CopyFile carries the source's).  Nonzero on success. */
int is3_copy_writable(const char *src, const char *dst);

#endif
