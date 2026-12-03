/* dclimp.h -- PKWare Data Compression Library "implode" COMPRESSOR.
 *
 * The inverse of blast.h, written for is3conv (Path B, 2026-11-12): it
 * builds a 32-bit _SETUP32.LIB for a pure 16-bit package, and every
 * member of a Z archive is a DCL stream (FINDINGS: "Members are PKWare
 * DCL implode").  The original InstallShield tools compressed with
 * PKWare's own library; this encoder only has to produce a stream the
 * engine's explode accepts, not the same bytes, so it is not byte-
 * identical to an original archive.
 *
 * Stream produced: literal mode 0 (raw 8-bit literals), dictionary
 * size 6 (4 KB window), greedy LZ77 with hash chains, and the length-519
 * end-of-stream code that PKWare's explode requires.  Constraints the
 * format imposes and the encoder respects:
 *   - match length 2..518 (519 is the end marker);
 *   - distance <= 4096, and <= 256 for a length-2 match (whose distance
 *     carries 2 low bits instead of 6);
 *   - a match never reaches before the start of the output.
 *
 * Portable: no windows.h (host-testable, round-tripped through
 * blast.c by re/conv_test.c). */
#ifndef IS3_DCLIMP_H
#define IS3_DCLIMP_H

#include <stddef.h>

/* Worst-case output size for in_len input bytes: 9 bits per literal,
 * plus the 2-byte header and the end code. */
#define DCL_IMPLODE_BOUND(n) ((n) + (n) / 8 + 16)

/* Compress in[0..in_len) into out (capacity out_cap, at least
 * DCL_IMPLODE_BOUND(in_len)).  Writes the stream length to *out_len.
 * Returns 0, or -1 when out_cap is too small or memory runs out. */
int dcl_implode(const unsigned char *in, size_t in_len,
                unsigned char *out, size_t out_cap, size_t *out_len);

#endif /* IS3_DCLIMP_H */
