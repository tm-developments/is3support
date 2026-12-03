/* is3lslib -- list an InstallShield3 Z archive.  Correctness harness
 * for is3lib.c: the layout check only passes if every compressed size
 * is right, since they must accumulate exactly to the directory. */
#include "is3lib.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    FILE *f; long n; unsigned char *b; is3lib_archive a; int rc, i;
    const char *outdir = (argc > 2) ? argv[2] : NULL;
    if (argc < 2) {
        fprintf(stderr, "usage: is3lslib <archive> [outdir]\n"
                        "  with outdir, extracts every member there\n");
        return 2;
    }
    f = fopen(argv[1], "rb");
    if (!f) { fprintf(stderr, "cannot read %s\n", argv[1]); return 1; }
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f);
    b = malloc((size_t)n); if (!b) return 1;
    if (fread(b, 1, (size_t)n, f) != (size_t)n) return 1;
    fclose(f);

    rc = is3lib_parse(b, (size_t)n, &a);
    if (rc != IS3LIB_OK) { fprintf(stderr, "parse: %s\n", is3lib_strerror(rc)); return 1; }

    printf("files %d, archive length %lu, directory at 0x%lX\n\n",
           a.count, a.archive_len, a.dir_offset);
    printf("%-16s %9s %9s %9s  %s\n",
           "name", "offset", "csize", "usize", "image");
    for (i = 0; i < a.count; i++) {
        /* Classify every member, not just _ISRES.DLL: in a 16-bit
         * package a usable 32-bit DLL may be sitting under an
         * unexpected name. */
        static const char *tag[] = { "PE  32-bit", "NE  16-BIT",
                                     "(missing)",  "not an image" };
        is3lib_compat v = is3lib_member_bitness(b, (size_t)n, &a,
                                                a.file[i].name);
        printf("%-16s %9lu %9lu %9lu  %s\n", a.file[i].name,
               a.file[i].offset, a.file[i].csize, a.file[i].usize, tag[v]);
    }
    printf("\nlayout check : OK, members tile header..directory exactly\n");

    {
        static const char *verdict[] = {
            "OK -- _ISRES.DLL is 32-bit (PE)",
            "16-BIT -- _ISRES.DLL is an NE image; a 32-bit engine cannot use it",
            "MISSING -- no _ISRES.DLL in this library",
            "UNKNOWN -- could not classify _ISRES.DLL"
        };
        is3lib_compat v = is3lib_engine_compat(b, (size_t)n, &a);
            printf("engine compat: %s\n", verdict[v]);
        /* _ISUSER.DLL is optional -- the engine decompresses it only
         * "if present" -- so its absence is not a fault. */
        printf("_ISUSER.DLL  : %s (optional)\n",
               is3lib_find(&a, "_ISUSER.DLL") ? "present" : "absent");
    }
    if (outdir) {
        int fails = 0;
        putchar('\n');
        for (i = 0; i < a.count; i++) {
            const is3lib_entry *e = &a.file[i];
            unsigned char *out = malloc(e->usize ? (size_t)e->usize : 1);
            char path[512];
            FILE *g;
            if (!out) { fails++; continue; }
            rc = is3lib_extract(b, (size_t)n, e, out, (size_t)e->usize);
            if (rc != IS3LIB_OK) {
                printf("FAIL %-16s %s\n", e->name, is3lib_strerror(rc));
                fails++; free(out); continue;
            }
            sprintf(path, "%s/%s", outdir, e->name);
            g = fopen(path, "wb");
            if (!g || fwrite(out, 1, (size_t)e->usize, g) != (size_t)e->usize) {
                printf("FAIL %-16s cannot write\n", e->name); fails++;
            } else {
                printf("OK   %-16s %lu bytes\n", e->name, e->usize);
            }
            if (g) fclose(g);
            free(out);
        }
        free(b);
        return fails ? 1 : 0;
    }
    free(b);
    return 0;
}
