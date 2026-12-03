#include "is3pack.h"
#include "blast.h"
#include <string.h>

static unsigned short rd16(const unsigned char *p)
{
    return (unsigned short)(p[0] | (p[1] << 8));
}
static unsigned long rd32(const unsigned char *p)
{
    return (unsigned long)p[0]        | ((unsigned long)p[1] << 8)
         | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

/* Read a u16-length-prefixed name at *pos into dst. */
static int rdname(const unsigned char *d, size_t size, size_t *pos,
                  char *dst, size_t cap)
{
    unsigned short n;
    if (*pos + 2 > size) return IS3_ERR_TRUNCATED;
    n = rd16(d + *pos);
    *pos += 2;
    if (*pos + n > size)  return IS3_ERR_TRUNCATED;
    if (n >= cap)         return IS3_ERR_NAME;
    memcpy(dst, d + *pos, n);
    dst[n] = '\0';
    *pos += n;
    return IS3_OK;
}

int is3_parse(const unsigned char *d, size_t size, is3_archive *a)
{
    size_t pos, i;
    unsigned short count;

    if (!d || !a) return IS3_ERR_TRUNCATED;
    memset(a, 0, sizeof *a);

    if (size < 12)                return IS3_ERR_TRUNCATED;
    if (rd32(d) != IS3_MAGIC)     return IS3_ERR_MAGIC;
    a->version = rd16(d + 4);

    /* Copyright: unterminated, runs to the first non-printable byte. */
    pos = 8;
    while (pos < size && d[pos] >= 0x20 && d[pos] < 0x7f) pos++;
    {
        size_t n = pos - 8;
        if (n >= sizeof a->copyright) n = sizeof a->copyright - 1;
        memcpy(a->copyright, d + 8, n);
        a->copyright[n] = '\0';
    }

    if (pos + 4 > size)           return IS3_ERR_TRUNCATED;
    count = rd16(d + pos);
    pos += 4;                     /* count + reserved */
    if (count == 0 || count > IS3_MAX_MEMBERS) return IS3_ERR_COUNT;
    a->count = count;

    for (i = 0; i < count; i++) {
        is3_member *m = &a->member[i];
        int rc;
        if (pos + 20 > size) return IS3_ERR_TRUNCATED;
        m->offset = rd32(d + pos);
        m->csize  = rd32(d + pos + 4);
        m->usize  = rd32(d + pos + 8);
        pos += 20;                /* two reserved dwords follow */
        rc = rdname(d, size, &pos, m->src, IS3_MAX_NAME); if (rc) return rc;
        rc = rdname(d, size, &pos, m->dst, IS3_MAX_NAME); if (rc) return rc;
    }
    a->dir_end = (unsigned long)pos;
    return IS3_OK;
}

int is3_check(const is3_archive *a, size_t size)
{
    unsigned long expect;
    int i;
    if (a->count <= 0) return IS3_ERR_COUNT;
    expect = a->dir_end;
    for (i = 0; i < a->count; i++) {
        const is3_member *m = &a->member[i];
        if (m->offset != expect)              return IS3_ERR_LAYOUT;
        if (m->offset + m->csize < m->offset) return IS3_ERR_LAYOUT;
        expect = m->offset + m->csize;
    }
    if (expect != (unsigned long)size) return IS3_ERR_LAYOUT;
    return IS3_OK;
}

int is3_extract(const unsigned char *d, size_t size,
                const is3_member *m, unsigned char *out, size_t out_cap)
{
    size_t got = 0;
    int rc;
    if (m->offset + m->csize > size) return IS3_ERR_TRUNCATED;
    if (out_cap < m->usize)          return IS3_ERR_TRUNCATED;
    rc = dcl_explode(d + m->offset, m->csize, out, out_cap, &got);
    if (rc != DCL_OK) return IS3_ERR_DCL_BASE + rc;
    if (got != m->usize) return IS3_ERR_LAYOUT;
    return IS3_OK;
}

const char *is3_strerror(int err)
{
    if (err <= IS3_ERR_DCL_BASE) return dcl_strerror(err - IS3_ERR_DCL_BASE);
    switch (err) {
    case IS3_OK:            return "ok";
    case IS3_ERR_MAGIC:     return "not an InstallShield3 container";
    case IS3_ERR_TRUNCATED: return "file truncated";
    case IS3_ERR_COUNT:     return "implausible member count";
    case IS3_ERR_NAME:      return "member name too long";
    case IS3_ERR_LAYOUT:    return "member layout does not tile the file";
    default:                return "unknown error";
    }
}
