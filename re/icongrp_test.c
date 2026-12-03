/* Harness: icon resources in the built modules (owner field report
 * 2026-11-14: the launcher's Error 150 box showed the setup icon, not
 * the Windows 95 stop icon).  Two .res files linked into one module each
 * number their icon images from 1, so a group of one could point at the
 * other's image.  For each module: no icon image is used by two groups;
 * and, given the res folder, groups 7811..7814 hold exactly the images
 * of res/MSG_ERROR / INFORMATION / QUESTION / WARNING.ico.
 * Build: i686-w64-mingw32-gcc -std=c99 -Wall -o icongrp.exe icongrp_test.c
 * usage: icongrp <res folder | -> <module>...   (from src32/: icongrp res setup32.exe is3x86.dll lzwserv.exe) */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

#pragma pack(push, 2)
typedef struct { BYTE w, h, colors, res; WORD planes, bpp; DWORD bytes; WORD id; } GRPENT;
typedef struct { WORD res, type, count; GRPENT e[1]; } GRPDIR;
typedef struct { BYTE w, h, colors, res; WORD planes, bpp; DWORD bytes; DWORD off; } ICOENT;
typedef struct { WORD res, type, count; ICOENT e[1]; } ICODIR;
#pragma pack(pop)

static WORD g_owner[65536];           /* RT_ICON id -> group id that uses it */
static int  g_shared;

static BOOL CALLBACK one_group(HMODULE m, LPCSTR type, LPSTR name, LONG_PTR l)
{
    HRSRC r = FindResourceA(m, name, type);
    GRPDIR *g = r ? (GRPDIR *)LockResource(LoadResource(m, r)) : NULL;
    WORD gid = IS_INTRESOURCE(name) ? LOWORD((ULONG_PTR)name) : 0xFFFF;
    int i;
    (void)l;
    if (!g) return TRUE;
    for (i = 0; i < g->count; i++) {
        WORD id = g->e[i].id;
        if (g_owner[id] && g_owner[id] != gid) {
            printf("     icon image %u used by group %u and group %u\n", id, g_owner[id], gid);
            g_shared++;
        }
        g_owner[id] = gid;
    }
    return TRUE;
}

/* the group's images equal the .ico file's, image by image */
static int same_as_file(HMODULE m, int gid, const char *path)
{
    HRSRC r = FindResourceA(m, MAKEINTRESOURCEA(gid), (LPCSTR)RT_GROUP_ICON);
    GRPDIR *g = r ? (GRPDIR *)LockResource(LoadResource(m, r)) : NULL;
    FILE *f = fopen(path, "rb");
    BYTE *buf;
    long n;
    ICODIR *d;
    int i, ok = 1;
    if (!g || !f) { if (f) fclose(f); return 0; }
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    buf = (BYTE *)malloc((size_t)n);
    if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(buf); return 0; }
    fclose(f);
    d = (ICODIR *)buf;
    if (d->count != g->count) ok = 0;
    for (i = 0; ok && i < g->count; i++) {
        HRSRC ir = FindResourceA(m, MAKEINTRESOURCEA(g->e[i].id), (LPCSTR)RT_ICON);
        void *img = ir ? LockResource(LoadResource(m, ir)) : NULL;
        DWORD sz = ir ? SizeofResource(m, ir) : 0;
        if (!img || sz != d->e[i].bytes || d->e[i].off + sz > (DWORD)n ||
            memcmp(img, buf + d->e[i].off, sz))
            ok = 0;
    }
    free(buf);
    return ok;
}

int main(int argc, char **argv)
{
    static const char *const file[4] = { "MSG_ERROR.ico", "MSG_INFORMATION.ico",
                                         "MSG_QUESTION.ico", "MSG_WARNING.ico" };
    int a, k;
    char what[300], path[MAX_PATH];
    if (argc < 3) { printf("usage: icongrp <res folder | -> <module>...\n"); return 2; }
    for (a = 2; a < argc; a++) {
        HMODULE m = LoadLibraryExA(argv[a], NULL, LOAD_LIBRARY_AS_DATAFILE);
        if (!m) { printf("FAIL %s: cannot load\n", argv[a]); fails++; continue; }
        memset(g_owner, 0, sizeof g_owner);
        g_shared = 0;
        EnumResourceNamesA(m, (LPCSTR)RT_GROUP_ICON, one_group, 0);
        sprintf(what, "%s: no icon image shared by two groups", argv[a]);
        check(g_shared == 0, what);
        if (strcmp(argv[1], "-") != 0 && FindResourceA(m, MAKEINTRESOURCEA(7811), (LPCSTR)RT_GROUP_ICON)) {
            for (k = 0; k < 4; k++) {
                sprintf(path, "%s\\%s", argv[1], file[k]);
                sprintf(what, "%s: group %d is exactly %s", argv[a], 7811 + k, file[k]);
                check(same_as_file(m, 7811 + k, path), what);
            }
        }
        FreeLibrary(m);
    }
    printf("%s (%d failure%s)\n", fails ? "FAILED" : "PASSED", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
