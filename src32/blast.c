#include "blast.h"
#include <stdlib.h>
#include <string.h>

/* PKWare's canonical Huffman tables, stored as run-length pairs:
 * each byte is ((repeat_count - 1) << 4) | code_length. */
static const unsigned char LITLEN[] = {
    11,124,8,7,28,7,188,13,76,4,10,8,12,10,12,10,8,23,8,9,7,6,7,8,7,6,55,8,
    23,24,12,11,7,9,11,12,6,7,22,5,7,24,6,11,9,6,7,22,7,11,38,7,9,8,25,11,
    8,11,9,12,8,12,5,38,5,38,5,11,7,5,6,21,6,10,53,8,7,24,10,27,44,253,253,
    253,252,252,252,13,12,45,12,45,12,61,12,45,44,173
};
static const unsigned char LENLEN[]  = { 2,35,36,53,38,23 };
static const unsigned char DISTLEN[] = { 2,20,53,230,247,151,248 };

static const unsigned short BASE[16] =
    { 3,2,4,5,6,7,8,9,10,12,16,24,40,72,136,264 };
static const unsigned char EXTRA[16] =
    { 0,0,0,0,0,0,0,0,1,2,3,4,5,6,7,8 };

typedef struct {
    short count[16];
    short symbol[256];
} huff;

static void huff_build(huff *h, const unsigned char *rep, size_t reps)
{
    unsigned char lengths[256];
    int offs[16];
    size_t i, n = 0;
    int len, sym;

    for (i = 0; i < reps; i++) {
        int times = (rep[i] >> 4) + 1;
        int bits  = rep[i] & 15;
        while (times-- && n < sizeof lengths) lengths[n++] = (unsigned char)bits;
    }
    memset(h->count, 0, sizeof h->count);
    for (i = 0; i < n; i++) h->count[lengths[i]]++;
    h->count[0] = 0;

    offs[0] = offs[1] = 0;
    for (len = 1; len < 15; len++) offs[len + 1] = offs[len] + h->count[len];
    for (sym = 0; (size_t)sym < n; sym++)
        if (lengths[sym]) h->symbol[offs[lengths[sym]]++] = (short)sym;
}

typedef struct {
    const unsigned char *in;
    size_t len, pos;
    unsigned bitbuf;
    int bitcnt;
    int err;
} stream;

/* LSB-first bit reader. */
static int bits(stream *s, int need)
{
    unsigned val = s->bitbuf;
    while (s->bitcnt < need) {
        if (s->pos >= s->len) { s->err = DCL_ERR_TRUNCATED; return 0; }
        val |= (unsigned)s->in[s->pos++] << s->bitcnt;
        s->bitcnt += 8;
    }
    s->bitbuf = val >> need;
    s->bitcnt -= need;
    return (int)(val & ((1u << need) - 1));
}

/* PKWare stores its Huffman codes inverted, hence the ^1. */
static int decode(stream *s, const huff *h)
{
    int len, code = 0, first = 0, index = 0;
    for (len = 1; len <= 15; len++) {
        int count;
        code |= bits(s, 1) ^ 1;
        if (s->err) return -1;
        count = h->count[len];
        if (code - count < first) return h->symbol[index + (code - first)];
        index += count;
        first  = (first + count) << 1;
        code <<= 1;
    }
    s->err = DCL_ERR_CODE;
    return -1;
}

static int explode(const unsigned char *in, size_t in_len,
                   unsigned char *out, size_t out_cap, size_t *out_len,
                   int partial)
{
    huff litcode, lencode, distcode;
    stream s;
    int lit, dict;
    size_t n = 0;

    if (out_len) *out_len = 0;
    if (!in || !out) return DCL_ERR_HEADER;

    s.in = in; s.len = in_len; s.pos = 0;
    s.bitbuf = 0; s.bitcnt = 0; s.err = DCL_OK;

    lit  = bits(&s, 8);
    dict = bits(&s, 8);
    if (s.err) return s.err;
    if (lit > 1 || dict < 4 || dict > 6) return DCL_ERR_HEADER;

    huff_build(&litcode,  LITLEN,  sizeof LITLEN);
    huff_build(&lencode,  LENLEN,  sizeof LENLEN);
    huff_build(&distcode, DISTLEN, sizeof DISTLEN);

    for (;;) {
        if (bits(&s, 1)) {                      /* length/distance pair */
            int sym = decode(&s, &lencode);
            int length, shift;
            size_t dist;
            if (s.err) return s.err;
            length = BASE[sym] + bits(&s, EXTRA[sym]);
            if (s.err) return s.err;
            if (length == 519) break;           /* end of stream */

            shift = (length == 2) ? 2 : dict;
            sym = decode(&s, &distcode);
            if (s.err) return s.err;
            dist = ((size_t)sym << shift) + (size_t)bits(&s, shift) + 1;
            if (s.err) return s.err;
            if (dist > n) return DCL_ERR_DISTANCE;
            if (n + (size_t)length > out_cap) {
                if (!partial) return DCL_ERR_OVERFLOW;
                /* copy what fits, then stop */
                while (n < out_cap) { out[n] = out[n - dist]; n++; }
                break;
            }
            while (length--) { out[n] = out[n - dist]; n++; }
        } else {                                /* literal */
            int c = lit ? decode(&s, &litcode) : bits(&s, 8);
            if (s.err) return s.err;
            if (n >= out_cap) {
                if (!partial) return DCL_ERR_OVERFLOW;
                break;
            }
            out[n++] = (unsigned char)c;
        }
    }
    if (out_len) *out_len = n;
    return DCL_OK;
}

int dcl_explode(const unsigned char *in, size_t in_len,
                unsigned char *out, size_t out_cap, size_t *out_len)
{
    return explode(in, in_len, out, out_cap, out_len, 0);
}

int dcl_explode_partial(const unsigned char *in, size_t in_len,
                        unsigned char *out, size_t out_cap, size_t *out_len)
{
    return explode(in, in_len, out, out_cap, out_len, 1);
}

/* ---- streaming form -------------------------------------------------- */

/* The longest match distance is (63 << 6) + 63 + 1 = 4096, so a window
 * of 4096 bytes is all that must survive a flush. */
#define SWIN   4096
#define SINBUF 4096

typedef struct {
    dcl_in_fn in;   void *in_ctx;
    dcl_out_fn out; void *out_ctx;
    unsigned char ibuf[SINBUF];
    unsigned ilen, ipos;
    unsigned bitbuf;
    int bitcnt;
    int err;
    unsigned char win[2 * SWIN];
    size_t n;            /* bytes in win */
    size_t total;        /* bytes produced so far, for the distance check */
} sstream;

static int sbyte(sstream *s, unsigned *b)
{
    if (s->ipos >= s->ilen) {
        s->ilen = s->in(s->in_ctx, s->ibuf, SINBUF);
        s->ipos = 0;
        if (s->ilen == 0 || s->ilen > SINBUF) { s->err = DCL_ERR_TRUNCATED; return 0; }
    }
    *b = s->ibuf[s->ipos++];
    return 1;
}

static int sbits(sstream *s, int need)
{
    unsigned val = s->bitbuf, b;
    while (s->bitcnt < need) {
        if (!sbyte(s, &b)) return 0;
        val |= b << s->bitcnt;
        s->bitcnt += 8;
    }
    s->bitbuf = val >> need;
    s->bitcnt -= need;
    return (int)(val & ((1u << need) - 1));
}

static int sdecode(sstream *s, const huff *h)
{
    int len, code = 0, first = 0, index = 0;
    for (len = 1; len <= 15; len++) {
        int count;
        code |= sbits(s, 1) ^ 1;
        if (s->err) return -1;
        count = h->count[len];
        if (code - count < first) return h->symbol[index + (code - first)];
        index += count;
        first  = (first + count) << 1;
        code <<= 1;
    }
    s->err = DCL_ERR_CODE;
    return -1;
}

/* Emit the older half once the window is full, keeping SWIN bytes. */
static int sput(sstream *s, unsigned char c)
{
    if (s->n == sizeof s->win) {
        if (s->out(s->out_ctx, s->win, SWIN)) { s->err = DCL_ERR_ABORTED; return 0; }
        memmove(s->win, s->win + SWIN, SWIN);
        s->n = SWIN;
    }
    s->win[s->n++] = c;
    s->total++;
    return 1;
}

int dcl_explode_stream(dcl_in_fn in, void *in_ctx, dcl_out_fn out, void *out_ctx)
{
    static huff litcode, lencode, distcode;
    static int built;
    sstream *s;
    int lit, dict, rc;

    if (!in || !out) return DCL_ERR_HEADER;
    s = (sstream *)calloc(1, sizeof *s);
    if (!s) return DCL_ERR_ABORTED;
    s->in = in; s->in_ctx = in_ctx; s->out = out; s->out_ctx = out_ctx;

    if (!built) {
        huff_build(&litcode,  LITLEN,  sizeof LITLEN);
        huff_build(&lencode,  LENLEN,  sizeof LENLEN);
        huff_build(&distcode, DISTLEN, sizeof DISTLEN);
        built = 1;
    }

    lit  = sbits(s, 8);
    dict = sbits(s, 8);
    if (s->err) { rc = s->err; goto done; }
    if (lit > 1 || dict < 4 || dict > 6) { rc = DCL_ERR_HEADER; goto done; }

    for (;;) {
        if (sbits(s, 1)) {
            int sym = sdecode(s, &lencode);
            int length, shift;
            size_t dist;
            if (s->err) break;
            length = BASE[sym] + sbits(s, EXTRA[sym]);
            if (s->err) break;
            if (length == 519) break;
            shift = (length == 2) ? 2 : dict;
            sym = sdecode(s, &distcode);
            if (s->err) break;
            dist = ((size_t)sym << shift) + (size_t)sbits(s, shift) + 1;
            if (s->err) break;
            if (dist > s->total || dist > SWIN) { s->err = DCL_ERR_DISTANCE; break; }
            while (length--) {
                /* the source byte is read before sput may slide the window */
                if (!sput(s, s->win[s->n - dist])) break;
            }
            if (s->err) break;
        } else {
            int c = lit ? sdecode(s, &litcode) : sbits(s, 8);
            if (s->err) break;
            if (!sput(s, (unsigned char)c)) break;
        }
    }
    rc = s->err;
    if (rc == DCL_OK && s->n && s->out(s->out_ctx, s->win, (unsigned)s->n))
        rc = DCL_ERR_ABORTED;
done:
    free(s);
    return rc;
}

const char *dcl_strerror(int err)
{
    switch (err) {
    case DCL_ERR_ABORTED:   return "aborted by caller";
    case DCL_OK:            return "ok";
    case DCL_ERR_TRUNCATED: return "input truncated";
    case DCL_ERR_HEADER:    return "bad DCL header";
    case DCL_ERR_CODE:      return "invalid Huffman code";
    case DCL_ERR_DISTANCE:  return "match distance before start of output";
    case DCL_ERR_OVERFLOW:  return "output exceeds capacity";
    default:                return "unknown error";
    }
}
