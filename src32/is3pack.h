/* is3pack.h -- reader for the InstallShield3 engine container
 * (_INST32I.EX_ and its per-architecture siblings _INST32A/M/P.EX_,
 * plus the 16-bit _INST16.EX_).
 *
 * Container layout, verified byte-exact:
 *
 *   0x00  u32   magic 0xD879AB2A
 *   0x04  u16   version (0x0100 observed)
 *   0x06  u16   reserved
 *   0x08  char  copyright text -- NOT length-prefixed and NOT
 *               NUL-terminated; it runs to the first non-printable byte
 *   +0    u16   member count
 *   +2    u16   reserved
 *         count x record:
 *           u32 offset of member data, absolute from start of file
 *           u32 compressed size
 *           u32 uncompressed size
 *           u32 reserved (0)
 *           u32 reserved (0)
 *           u16 len, char[len]   source name   e.g. "INSTALL.EXE"
 *           u16 len, char[len]   extracted-as  e.g. "_INS0432._MP"
 *         member data, back to back, no padding
 *
 * Note the geometry precedes the two names in each record.  Parsing
 * names-first desynchronizes on the second record.
 *
 * Members are PKWare DCL imploded; see blast.h.
 */
#ifndef IS3_PACK_H
#define IS3_PACK_H

#include <stddef.h>

#define IS3_MAGIC        0xD879AB2AuL
#define IS3_MAX_MEMBERS  32
#define IS3_MAX_NAME     64

enum {
    IS3_OK            =  0,
    IS3_ERR_MAGIC     = -1,
    IS3_ERR_TRUNCATED = -2,
    IS3_ERR_COUNT     = -3,
    IS3_ERR_NAME      = -4,
    IS3_ERR_LAYOUT    = -5,  /* gap, overlap, or does not end at EOF */
    /* Codec failures are returned as IS3_ERR_DCL_BASE + <dcl error>,
     * keeping them distinct from the container errors above. */
    IS3_ERR_DCL_BASE  = -100
};

typedef struct {
    char          src[IS3_MAX_NAME];  /* name inside the container      */
    char          dst[IS3_MAX_NAME];  /* name it is extracted to        */
    unsigned long offset;             /* absolute, from start of file   */
    unsigned long csize;
    unsigned long usize;
} is3_member;

typedef struct {
    unsigned short version;
    char           copyright[128];
    int            count;
    is3_member     member[IS3_MAX_MEMBERS];
    unsigned long  dir_end;           /* where member data begins       */
} is3_archive;

int is3_parse(const unsigned char *data, size_t size, is3_archive *out);

/* Integrity check: members must tile the file with no gap or overlap,
 * starting at dir_end and ending exactly at size. */
int is3_check(const is3_archive *a, size_t size);

/* Decompress one member. out must have room for member->usize bytes. */
int is3_extract(const unsigned char *data, size_t size,
                const is3_member *m, unsigned char *out, size_t out_cap);

const char *is3_strerror(int err);

#endif /* IS3_PACK_H */
