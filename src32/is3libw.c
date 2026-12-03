/* is3libw.c -- Z archive writer.  See is3libw.h for the layout. */
#include "is3libw.h"
#include "is3lib.h"
#include "dclimp.h"
#include <stdlib.h>
#include <string.h>

static const unsigned char MAGIC[8] =
    { 0x13, 0x5D, 0x65, 0x8C, 0x3A, 0x01, 0x02, 0x00 };

static void wr16(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)(v & 0xFF); p[1] = (unsigned char)((v >> 8) & 0xFF);
}
static void wr32(unsigned char *p, unsigned long v)
{
    wr16(p, v & 0xFFFF); wr16(p + 2, (v >> 16) & 0xFFFF);
}

int is3libw_build(const is3libw_member *m, int count,
                  unsigned short dosdate, unsigned short dostime,
                  unsigned char **out, size_t *out_len)
{
    unsigned char **cdata;
    size_t *csize;
    size_t total, pos, ftab, fsize, usum = 0;
    unsigned char *buf;
    int i, rc = -1;

    *out = NULL; *out_len = 0;
    if (count <= 0 || count > IS3LIB_MAX_FILES) return -1;
    cdata = calloc((size_t)count, sizeof *cdata);
    csize = calloc((size_t)count, sizeof *csize);
    if (!cdata || !csize) goto done;

    total = IS3LIB_DATA_START;
    fsize = 0;
    for (i = 0; i < count; i++) {
        size_t nl = strlen(m[i].name), cap = DCL_IMPLODE_BOUND(m[i].size);
        if (nl == 0 || nl >= IS3LIB_MAX_NAME) goto done;
        cdata[i] = malloc(cap);
        if (!cdata[i]) goto done;
        if (dcl_implode(m[i].data, m[i].size, cdata[i], cap, &csize[i]) != 0)
            goto done;
        total += csize[i];
        fsize += 0x1E + nl + 13;
        usum  += m[i].size;
    }
    ftab = total + 11;
    total = ftab + fsize;

    buf = calloc(1, total);
    if (!buf) goto done;

    memcpy(buf, MAGIC, sizeof MAGIC);
    wr16(buf + 0x0C, (unsigned long)count);
    wr16(buf + 0x0E, dosdate);
    wr16(buf + 0x10, dostime);
    wr32(buf + 0x12, (unsigned long)total);
    wr32(buf + 0x16, (unsigned long)usum);
    buf[0x1A] = 0xFF;
    buf[0x21] = 0xFF;
    wr32(buf + 0x29, (unsigned long)(ftab - 11));
    wr32(buf + 0x2D, 11);
    wr16(buf + 0x31, 1);
    wr32(buf + 0x33, (unsigned long)ftab);
    wr32(buf + 0x37, (unsigned long)fsize);

    pos = IS3LIB_DATA_START;
    for (i = 0; i < count; i++) {
        memcpy(buf + pos, cdata[i], csize[i]);
        pos += csize[i];
    }

    /* folder record */
    wr16(buf + pos, (unsigned long)count);
    wr16(buf + pos + 2, 11);
    pos += 11;

    {
        size_t off = IS3LIB_DATA_START;
        for (i = 0; i < count; i++) {
            size_t nl = strlen(m[i].name), rl = 0x1E + nl + 13;
            unsigned char *r = buf + pos;
            wr32(r + 0x03, (unsigned long)m[i].size);
            wr32(r + 0x07, (unsigned long)csize[i]);
            wr32(r + 0x0B, (unsigned long)off);
            wr16(r + 0x0F, m[i].dosdate);
            wr16(r + 0x11, m[i].dostime);
            wr32(r + 0x13, m[i].attrib);
            wr16(r + 0x17, (unsigned long)rl);
            r[0x1D] = (unsigned char)nl;
            memcpy(r + 0x1E, m[i].name, nl);
            wr32(r + 0x1E + nl + 1, m[i].ver_ms);
            wr32(r + 0x1E + nl + 5, m[i].ver_ls);
            off += csize[i];
            pos += rl;
        }
    }
    *out = buf; *out_len = total;
    rc = 0;
done:
    if (cdata) for (i = 0; i < count; i++) free(cdata[i]);
    free(cdata); free(csize);
    return rc;
}
