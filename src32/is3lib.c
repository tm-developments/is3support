#include "is3lib.h"
#include "blast.h"
#include <string.h>

static const unsigned char MAGIC[8] =
    { 0x13, 0x5D, 0x65, 0x8C, 0x3A, 0x01, 0x02, 0x00 };

static unsigned short rd16(const unsigned char *p)
{
    return (unsigned short)(p[0] | (p[1] << 8));
}
static unsigned long rd32(const unsigned char *p)
{
    return (unsigned long)p[0]         | ((unsigned long)p[1] << 8)
         | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

static int ieq(const char *a, const char *b)
{
    while (*a && *b) {
        char x = *a, y = *b;
        if (x >= 'a' && x <= 'z') x = (char)(x - 'a' + 'A');
        if (y >= 'a' && y <= 'z') y = (char)(y - 'a' + 'A');
        if (x != y) return 0;
        a++; b++;
    }
    return *a == *b;
}

int is3lib_parse(const unsigned char *d, size_t size, is3lib_archive *a)
{
    size_t p;
    unsigned long data_pos;
    int i, count;

    if (!d || !a) return IS3LIB_ERR_TRUNCATED;
    memset(a, 0, sizeof *a);
    if (size < IS3LIB_DATA_START)            return IS3LIB_ERR_TRUNCATED;
    if (memcmp(d, MAGIC, sizeof MAGIC) != 0) return IS3LIB_ERR_MAGIC;

    count           = rd16(d + 0x0C);
    a->archive_len  = rd32(d + 0x12);
    a->dir_offset   = rd32(d + 0x29);
    if (count <= 0 || count > IS3LIB_MAX_FILES) return IS3LIB_ERR_COUNT;
    a->count = count;

    p = (size_t)a->dir_offset;
    data_pos = IS3LIB_DATA_START;

    for (i = 0; i < count; i++) {
        is3lib_entry *e = &a->file[i];
        unsigned short reclen;
        unsigned char nlen;

        /* bounds in subtraction form: on 32-bit, p + n wraps (security
         * review 2026-11-27) */
        if (p > size || size - p < 41) return IS3LIB_ERR_TRUNCATED;
        e->usize   = rd32(d + p + 0x0E);
        e->csize   = rd32(d + p + 0x12);
        e->dostime = rd32(d + p + 0x1A);
        e->attrib  = rd32(d + p + 0x1E);
        /* InstallShield Express 2.x writes some libraries with every
         * member stored as is: flag 0x10 in the byte at +0x24, csize ==
         * usize (ISX 2.01's own _SETUP.LIB, 2026-11-14; the compressed
         * libraries seen so far have 0 there).  Both must hold. */
        e->stored  = (d[p + 0x24] & 0x10) && e->csize == e->usize;
        reclen     = rd16(d + p + 0x22);
        nlen       = d[p + 0x28];

        if (nlen == 0 || nlen >= IS3LIB_MAX_NAME) return IS3LIB_ERR_LAYOUT;
        if (size - p < (size_t)0x29 + nlen)       return IS3LIB_ERR_TRUNCATED;
        if (reclen < (unsigned short)(0x29 + nlen)) return IS3LIB_ERR_LAYOUT;

        memcpy(e->name, d + p + 0x29, nlen);
        e->name[nlen] = '\0';

        /* This reader's records are the real ones seen 11 bytes early
         * (it starts at the 11-byte folder record; is3libw.h), so the
         * real record's 13-byte tail -- u8 0, u32 version MS, u32
         * version LS, u32 0 -- starts at the name's end here. */
        if (size - p >= (size_t)0x29 + nlen + 9) {
            e->ver_ms = rd32(d + p + 0x29 + nlen + 1);
            e->ver_ls = rd32(d + p + 0x29 + nlen + 5);
        }

        e->offset = data_pos;
        if (data_pos > size || e->csize > size - data_pos) return IS3LIB_ERR_TRUNCATED;
        data_pos += e->csize;

        p += reclen;
    }

    /* Members tile the region between the header and the directory. */
    if (data_pos != a->dir_offset) return IS3LIB_ERR_LAYOUT;
    if (a->archive_len != (unsigned long)size) return IS3LIB_ERR_LAYOUT;
    return IS3LIB_OK;
}

const is3lib_entry *is3lib_find(const is3lib_archive *a, const char *name)
{
    int i;
    for (i = 0; i < a->count; i++)
        if (ieq(a->file[i].name, name)) return &a->file[i];
    return NULL;
}

int is3lib_extract(const unsigned char *d, size_t size,
                   const is3lib_entry *e, unsigned char *out, size_t out_cap)
{
    size_t got = 0;
    int rc;
    if (e->offset > size || e->csize > size - e->offset) return IS3LIB_ERR_TRUNCATED;
    if (out_cap < e->usize)          return IS3LIB_ERR_TRUNCATED;
    if (e->stored) {
        memcpy(out, d + e->offset, e->usize);
        return IS3LIB_OK;
    }
    rc = dcl_explode(d + e->offset, e->csize, out, out_cap, &got);
    if (rc != DCL_OK)       return IS3LIB_ERR_LAYOUT;
    if (got != e->usize)    return IS3LIB_ERR_LAYOUT;
    return IS3LIB_OK;
}

/* Classify a DOS/Windows image: 'NE' at e_lfanew is 16-bit, 'PE\0\0' is
 * 32-bit.  Anything else is not an executable image we recognize. */
static is3lib_compat classify_image(const unsigned char *p, size_t n)
{
    unsigned long off;
    if (n < 0x40) return IS3LIB_COMPAT_UNKNOWN;
    if (p[0] != 'M' || p[1] != 'Z') return IS3LIB_COMPAT_UNKNOWN;
    off = rd32(p + 0x3C);
    if (off > n - 4) return IS3LIB_COMPAT_UNKNOWN;     /* n >= 0x40 */
    if (p[off] == 'N' && p[off + 1] == 'E') return IS3LIB_COMPAT_16BIT;
    if (p[off] == 'P' && p[off + 1] == 'E' &&
        p[off + 2] == 0 && p[off + 3] == 0)  return IS3LIB_COMPAT_OK;
    return IS3LIB_COMPAT_UNKNOWN;
}

is3lib_compat is3lib_member_bitness(const unsigned char *d, size_t size,
                                    const is3lib_archive *a, const char *name)
{
    const is3lib_entry *e = is3lib_find(a, name);
    unsigned char hdr[4096];
    size_t want;
    size_t got = 0;

    if (!e) return IS3LIB_COMPAT_MISSING;
    if (e->offset > size || e->csize > size - e->offset) return IS3LIB_COMPAT_UNKNOWN;

    /* The DOS header plus the NE/PE signature always land well inside the
     * first few KB, and DCL is a sequential stream, so decompress only
     * that much and accept the overflow that stops it. */
    want = e->usize < sizeof hdr ? (size_t)e->usize : sizeof hdr;
    if (e->stored) {
        memcpy(hdr, d + e->offset, want);
        got = want;
    } else if (dcl_explode_partial(d + e->offset, e->csize, hdr, want, &got) < 0)
        return IS3LIB_COMPAT_UNKNOWN;
    return classify_image(hdr, got);
}

is3lib_compat is3lib_engine_compat(const unsigned char *d, size_t size,
                                   const is3lib_archive *a)
{
    return is3lib_member_bitness(d, size, a, "_ISRES.DLL");
}

const char *const *is3lib_chain(int selector)
{
    static const char *const x86[]   = { "_SETUP3I.LIB", "_SETUP32.LIB", "_SETUP.LIB", NULL };
    static const char *const alpha[] = { "_SETUP3A.LIB", "_SETUP32.LIB", "_SETUP.LIB", NULL };
    static const char *const mips[]  = { "_SETUP3M.LIB", "_SETUP32.LIB", "_SETUP.LIB", NULL };
    static const char *const ppc[]   = { "_SETUP3P.LIB", "_SETUP32.LIB", "_SETUP.LIB", NULL };
    static const char *const gen[]   = { "_SETUP32.LIB", "_SETUP.LIB", NULL };
    switch (selector) {
    case 1: case 2: case 7: return x86;
    case 3:                 return alpha;
    case 4:                 return mips;
    case 5:                 return ppc;
    default:                return gen;
    }
}

const char *is3lib_strerror(int err)
{
    switch (err) {
    case IS3LIB_OK:            return "ok";
    case IS3LIB_ERR_MAGIC:     return "not an InstallShield Z archive";
    case IS3LIB_ERR_TRUNCATED: return "archive truncated";
    case IS3LIB_ERR_COUNT:     return "implausible file count";
    case IS3LIB_ERR_LAYOUT:    return "directory does not tile the archive";
    default:                   return "unknown error";
    }
}
