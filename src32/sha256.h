/* sha256.h -- SHA-256 (FIPS 180-4), for the launcher's check of the
 * uninstaller set it hands to the elevated engine (x86inject.c).  Its own
 * code: XP SP0's CryptoAPI has no SHA-256. */
#ifndef IS3_SHA256_H
#define IS3_SHA256_H

#include <stddef.h>

typedef struct {
    unsigned int h[8];
    unsigned char buf[64];
    unsigned long long len;     /* bytes so far */
    unsigned int n;             /* bytes in buf */
} sha256_ctx;

void sha256_init(sha256_ctx *c);
void sha256_update(sha256_ctx *c, const void *data, size_t len);
/* out: 32 bytes */
void sha256_final(sha256_ctx *c, unsigned char out[32]);
/* 64 lowercase hex digits + NUL */
void sha256_hex(const unsigned char d[32], char out[65]);

#endif
