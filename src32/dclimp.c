/* dclimp.c -- PKWare DCL implode compressor.  See dclimp.h.
 *
 * Bit conventions mirror blast.c exactly, since that decoder is the
 * reference this encoder is tested against (and blast.c decodes
 * PKWare's own streams byte-identically: `make check`):
 *   - bits go out LSB first;
 *   - Huffman codes are canonical, built from PKWare's run-length
 *     tables, sent MSB first and INVERTED (blast.c: `bits(s,1) ^ 1`);
 *   - extra/low bits are plain values sent LSB first. */
#include "dclimp.h"
#include <stdlib.h>
#include <string.h>

/* PKWare's fixed tables, same encoding as blast.c:
 * ((repeat_count - 1) << 4) | code_length. */
static const unsigned char LENLEN[]  = { 2,35,36,53,38,23 };
static const unsigned char DISTLEN[] = { 2,20,53,230,247,151,248 };

static const unsigned short BASE[16] =
    { 3,2,4,5,6,7,8,9,10,12,16,24,40,72,136,264 };
static const unsigned char EXTRA[16] =
    { 0,0,0,0,0,0,0,0,1,2,3,4,5,6,7,8 };

#define DICT_BITS   6
#define WINDOW      (64u << DICT_BITS)      /* 4096 */
#define MAX_MATCH   518
#define HASH_SIZE   4096u
#define MAX_CHAIN   256

typedef struct {
    unsigned short code[64];
    unsigned char  len[64];
} hcodes;

/* Canonical codes, assigned in (length, symbol) order -- the order
 * blast.c's decode() walks. */
static void build_codes(hcodes *h, const unsigned char *rep, size_t reps)
{
    size_t i, n = 0;
    unsigned next = 0;
    int bitlen, sym;

    memset(h, 0, sizeof *h);
    for (i = 0; i < reps; i++) {
        int times = (rep[i] >> 4) + 1;
        while (times-- && n < 64) h->len[n++] = (unsigned char)(rep[i] & 15);
    }
    for (bitlen = 1; bitlen <= 15; bitlen++) {
        for (sym = 0; (size_t)sym < n; sym++)
            if (h->len[sym] == bitlen) h->code[sym] = (unsigned short)next++;
        next <<= 1;
    }
}

typedef struct {
    unsigned char *out;
    size_t cap, pos;
    unsigned long acc;
    int nacc;
    int err;
} bitw;

static void putbits(bitw *w, unsigned v, int n)
{
    w->acc |= (unsigned long)(v & ((1u << n) - 1u)) << w->nacc;
    w->nacc += n;
    while (w->nacc >= 8) {
        if (w->pos >= w->cap) { w->err = 1; return; }
        w->out[w->pos++] = (unsigned char)(w->acc & 0xFF);
        w->acc >>= 8;
        w->nacc -= 8;
    }
}

static void puthuff(bitw *w, const hcodes *h, int sym)
{
    int i;
    for (i = h->len[sym] - 1; i >= 0; i--)
        putbits(w, ((h->code[sym] >> i) & 1u) ^ 1u, 1);
}

static int len_symbol(unsigned length)
{
    int s, best = -1;
    for (s = 0; s < 16; s++)
        if (BASE[s] <= length && length < BASE[s] + (1u << EXTRA[s])) best = s;
    return best;
}

static void put_match(bitw *w, const hcodes *lc, const hcodes *dc,
                      unsigned length, unsigned dist)
{
    int sym = len_symbol(length);
    int shift = (length == 2) ? 2 : DICT_BITS;
    unsigned d = dist - 1;
    putbits(w, 1, 1);
    puthuff(w, lc, sym);
    if (EXTRA[sym]) putbits(w, length - BASE[sym], EXTRA[sym]);
    if (length == 519) return;                      /* end of stream */
    puthuff(w, dc, (int)(d >> shift));
    putbits(w, d & ((1u << shift) - 1u), shift);
}

/* Cost in bits of a match, to decide whether a length-2 match beats two
 * 9-bit literals. */
static unsigned match_cost(const hcodes *lc, const hcodes *dc,
                           unsigned length, unsigned dist)
{
    int sym = len_symbol(length);
    int shift = (length == 2) ? 2 : DICT_BITS;
    return 1u + lc->len[sym] + EXTRA[sym]
         + dc->len[(dist - 1) >> shift] + (unsigned)shift;
}

static unsigned hash3(const unsigned char *p)
{
    return ((unsigned)p[0] << 6 ^ (unsigned)p[1] << 3 ^ p[2]) & (HASH_SIZE - 1);
}

int dcl_implode(const unsigned char *in, size_t in_len,
                unsigned char *out, size_t out_cap, size_t *out_len)
{
    hcodes lc, dc;
    bitw w;
    long *head, *prev;
    size_t i = 0;
    unsigned h;

    if (out_len) *out_len = 0;
    if (!out || out_cap < 2 || (!in && in_len)) return -1;

    build_codes(&lc, LENLEN, sizeof LENLEN);
    build_codes(&dc, DISTLEN, sizeof DISTLEN);

    head = malloc(HASH_SIZE * sizeof *head);
    prev = malloc((in_len ? in_len : 1) * sizeof *prev);
    if (!head || !prev) { free(head); free(prev); return -1; }
    for (h = 0; h < HASH_SIZE; h++) head[h] = -1;

    memset(&w, 0, sizeof w);
    w.out = out; w.cap = out_cap;
    out[0] = 0;                 /* literal mode: raw 8-bit */
    out[1] = DICT_BITS;         /* 4 KB dictionary */
    w.pos = 2;

    while (i < in_len && !w.err) {
        unsigned best_len = 0, best_dist = 0, step, k;

        /* length-3+ candidates through the hash chain */
        if (i + 3 <= in_len) {
            long cand = head[hash3(in + i)];
            int chain = MAX_CHAIN;
            size_t maxl = in_len - i;
            if (maxl > MAX_MATCH) maxl = MAX_MATCH;
            while (cand >= 0 && chain-- > 0 && i - (size_t)cand <= WINDOW) {
                size_t l = 0;
                while (l < maxl && in[(size_t)cand + l] == in[i + l]) l++;
                if (l > best_len) {
                    best_len = (unsigned)l; best_dist = (unsigned)(i - (size_t)cand);
                    if (l == maxl) break;
                }
                cand = prev[cand];
            }
            if (best_len < 3) best_len = 0;
        }
        /* a length-2 match only within 256 bytes, and only when cheaper */
        if (!best_len && i + 2 <= in_len) {
            size_t lim = i < 256 ? i : 256, d;
            for (d = 1; d <= lim; d++)
                if (in[i - d] == in[i] && in[i - d + 1] == in[i + 1]) {
                    if (match_cost(&lc, &dc, 2, (unsigned)d) < 18) {
                        best_len = 2; best_dist = (unsigned)d;
                    }
                    break;
                }
        }

        if (best_len) {
            put_match(&w, &lc, &dc, best_len, best_dist);
            step = best_len;
        } else {
            putbits(&w, 0, 1);
            putbits(&w, in[i], 8);
            step = 1;
        }
        for (k = 0; k < step; k++, i++) {
            if (i + 3 <= in_len) {
                h = hash3(in + i);
                prev[i] = head[h];
                head[h] = (long)i;
            } else {
                prev[i] = -1;
            }
        }
    }
    put_match(&w, &lc, &dc, 519, 1);
    if (w.nacc) putbits(&w, 0, 8 - w.nacc);         /* flush last byte */

    free(head); free(prev);
    if (w.err) return -1;
    if (out_len) *out_len = w.pos;
    return 0;
}
