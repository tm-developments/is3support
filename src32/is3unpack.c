/* is3unpack -- list and extract an InstallShield3 engine container.
 * Portable C99; used as the correctness harness for blast.c/is3pack.c. */
#include "is3pack.h"
#include "blast.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char *slurp(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    unsigned char *buf;
    long n;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    n = ftell(f);
    if (n < 0) { fclose(f); return NULL; }
    rewind(f);
    buf = (unsigned char *)malloc((size_t)n ? (size_t)n : 1);
    if (!buf) { fclose(f); return NULL; }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); fclose(f); return NULL; }
    fclose(f);
    *len = (size_t)n;
    return buf;
}

int main(int argc, char **argv)
{
    unsigned char *data;
    size_t size;
    is3_archive a;
    int rc, i, failures = 0;
    const char *outdir = (argc > 2) ? argv[2] : NULL;

    if (argc < 2) {
        fprintf(stderr, "usage: is3unpack <_INST32I.EX_> [outdir]\n");
        return 2;
    }
    data = slurp(argv[1], &size);
    if (!data) { fprintf(stderr, "cannot read %s\n", argv[1]); return 1; }

    rc = is3_parse(data, size, &a);
    if (rc != IS3_OK) { fprintf(stderr, "parse: %s\n", is3_strerror(rc)); return 1; }

    printf("version   : 0x%04X\n", a.version);
    printf("copyright : %s\n", a.copyright);
    printf("members   : %d, directory ends at 0x%lX\n\n", a.count, a.dir_end);

    rc = is3_check(&a, size);
    printf("layout    : %s\n\n", rc == IS3_OK ? "OK, file fully tiled" : is3_strerror(rc));
    if (rc != IS3_OK) failures++;

    printf("%-14s %-14s %9s %9s %9s\n", "member", "extracts as", "offset", "csize", "usize");
    for (i = 0; i < a.count; i++) {
        const is3_member *m = &a.member[i];
        printf("%-14s %-14s %9lu %9lu %9lu\n", m->src, m->dst, m->offset, m->csize, m->usize);
    }

    if (outdir) {
        putchar('\n');
        for (i = 0; i < a.count; i++) {
            const is3_member *m = &a.member[i];
            unsigned char *out = (unsigned char *)malloc(m->usize ? m->usize : 1);
            char path[512];
            FILE *f;
            if (!out) { failures++; continue; }
            rc = is3_extract(data, size, m, out, m->usize);
            if (rc != IS3_OK) {
                printf("FAIL %-14s %s\n", m->src, is3_strerror(rc));
                failures++; free(out); continue;
            }
            snprintf(path, sizeof path, "%s/%s", outdir, m->src);
            f = fopen(path, "wb");
            if (!f || fwrite(out, 1, m->usize, f) != m->usize) { failures++; }
            else printf("OK   %-14s %lu bytes\n", m->src, m->usize);
            if (f) fclose(f);
            free(out);
        }
    }
    free(data);
    return failures ? 1 : 0;
}
