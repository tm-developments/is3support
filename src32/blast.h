/* blast.h -- PKWare Data Compression Library "implode" decompressor.
 *
 * InstallShield3 uses this codec for both the .Z support archives and
 * the members of the _INST32I.EX_ engine container.  A stream begins
 * with two bytes: literal mode (0 = raw 8-bit literals, 1 = Huffman
 * coded) and log2 of the dictionary size (4, 5 or 6).
 *
 * This is a clean-room implementation written against the published
 * format description; it shares no code with PKWare's library.  Its
 * structure and Huffman tables follow Mark Adler's blast.c (zlib
 * license, Copyright (C) 2003, 2012, 2013 Mark Adler); this is an
 * altered version, not the original.  See NOTICE.txt.
 */
#ifndef IS3_BLAST_H
#define IS3_BLAST_H

#include <stddef.h>

enum {
    DCL_OK            =  0,
    DCL_ERR_TRUNCATED = -1,  /* input ran out mid-symbol              */
    DCL_ERR_HEADER    = -2,  /* bad literal flag or dictionary size   */
    DCL_ERR_CODE      = -3,  /* no Huffman code matched               */
    DCL_ERR_DISTANCE  = -4,  /* match reaches back before the output  */
    DCL_ERR_OVERFLOW  = -5   /* output would exceed out_cap           */
};

/* Decompress in_len bytes at in into out (capacity out_cap).
 * On success writes the produced length to *out_len and returns DCL_OK.
 * out must not overlap in. */
int dcl_explode(const unsigned char *in, size_t in_len,
                unsigned char *out, size_t out_cap, size_t *out_len);

/* As dcl_explode, but stops cleanly once out_cap bytes have been
 * produced instead of failing: writes the amount produced to *out_len
 * and returns DCL_OK.  Use it to sniff the head of a large member --
 * DCL is a sequential stream, so there is no way to seek into one. */
int dcl_explode_partial(const unsigned char *in, size_t in_len,
                        unsigned char *out, size_t out_cap, size_t *out_len);

/* Streaming form, shaped like PKWare's own explode(read_buf, write_buf):
 * the server process that unpacks members spanning disks (lzwserv.c) gets
 * its input volume by volume and must stop between volumes.
 *   in(ctx, buf, size)  fills up to size bytes, returns the count; 0 = no
 *                       more input (end of data or an abort).
 *   out(ctx, buf, len)  takes len decoded bytes; nonzero aborts.
 * Returns DCL_OK at the end-of-stream code, DCL_ERR_TRUNCATED when in()
 * returns 0 first, DCL_ERR_ABORTED when out() refuses, or a format error. */
typedef unsigned (*dcl_in_fn)(void *ctx, unsigned char *buf, unsigned size);
typedef int      (*dcl_out_fn)(void *ctx, const unsigned char *buf, unsigned len);

#define DCL_ERR_ABORTED (-6)

int dcl_explode_stream(dcl_in_fn in, void *in_ctx, dcl_out_fn out, void *out_ctx);

const char *dcl_strerror(int err);

#endif /* IS3_BLAST_H */
