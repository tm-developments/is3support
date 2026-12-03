/* is3conv -- Path B offline converter (owner decision 2026-11-12).
 *
 *   is3conv <16-bit package dir> <new package dir> [<reference dir>]
 *
 * A pure 16-bit IS3 package (only _INST16.EX_, an NE _ISRES.DLL in
 * _SETUP.LIB) cannot run under the 32-bit engine: the engine refuses the
 * NE resource DLL ("Setup requires _SETUP.DLL and _ISRES.DLL"), and the
 * launcher stops earlier with Error 150.  The original setup.exe would
 * have run _INST16.EX_; the port cannot run 16-bit code.  So this tool
 * makes a COPY of the package that the 32-bit engine can run, keeping
 * the package's own UI:
 *
 *   1. copies the package tree to <new package dir> (refuses an existing
 *      one; read-only attributes from a CD are cleared on the copies);
 *   2. builds _SETUP32.LIB, which both the launcher and the engine try
 *      before _SETUP.LIB (is3lib_chain):
 *        - _ISRES.DLL / _ISUSER.DLL: NE -> PE, same types and IDs
 *          (ne2pe.c); resources InstallShield's 32-bit _isres.dll has
 *          and this one lacks (Barbie: STRING block 727, the engine's
 *          own messages 11616-11631) are filled from the reference;
 *        - other 16-bit images (CTL3D.DLL, _ISRES.~DL) are left out:
 *          a 32-bit engine cannot load them;
 *        - CTL3D32.DLL / CTL3D32S.DLL from the reference library, which
 *          the 32-bit engine loads (INSTALL.EXE 0x93BE0);
 *        - every other member (BCWDEF.OBR ...) copied unchanged;
 *      each member keeps its source record's date, time, attributes
 *      and version;
 *   3. copies the reference _INST32I.EX_ when the package has none.
 *   The original _SETUP.LIB and _INST16.EX_ stay, so the copy can still
 *   be run by the original under OTVDM.
 *
 * <reference dir> holds a 32-bit IS3 package's _INST32I.EX_ and support
 * library (_setup.lib or _SETUP32.LIB).  Default: the exe's folder,
 * its reference\ subfolder (where the converter ZIP ships the repo
 * root's _INST32I.EX_ and _setup.lib), then its parent (the repo root's
 * originals).  The engine is v3.00.116; Barbie's 1994-95 script ran
 * under it in the earlier field test.
 *
 * Win32 console tool, ANSI APIs.  The converted DLL is a resource-only
 * PE shaped like the original _isres.dll (ne2pe.h). */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "is3lib.h"
#include "is3libw.h"
#include "ne2pe.h"

#define MAXM 64

static int a2w_acp(const char *s, size_t n, unsigned short *out, size_t cap)
{
    int k;
    if (n > 0x7FFFFFFF || cap > 0x7FFFFFFF) return -1;
    k = MultiByteToWideChar(CP_ACP, 0, s, (int)n, (LPWSTR)out, (int)cap);
    return (n && !k) ? -1 : k;
}

static unsigned char *slurp(const char *path, size_t *len)
{
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                           OPEN_EXISTING, 0, NULL);
    DWORD sz, got = 0;
    unsigned char *b;
    *len = 0;
    if (h == INVALID_HANDLE_VALUE) return NULL;
    sz = GetFileSize(h, NULL);
    b = (sz == INVALID_FILE_SIZE) ? NULL : malloc(sz ? sz : 1);
    if (b && (!ReadFile(h, b, sz, &got, NULL) || got != sz)) { free(b); b = NULL; }
    CloseHandle(h);
    if (b) *len = sz;
    return b;
}

static int spit(const char *path, const unsigned char *b, size_t len)
{
    HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_NEW,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD put = 0;
    int ok;
    if (h == INVALID_HANDLE_VALUE || len > 0xFFFFFFFFu) return -1;
    ok = WriteFile(h, b, (DWORD)len, &put, NULL) && put == len;
    CloseHandle(h);
    return ok ? 0 : -1;
}

static void join(char *out, size_t cap, const char *dir, const char *name)
{
    size_t n = strlen(dir);
    snprintf(out, cap, "%s%s%s", dir,
             (n && (dir[n - 1] == '\\' || dir[n - 1] == '/')) ? "" : "\\", name);
}

static int exists(const char *p)
{
    return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES;
}

static int copy_tree(const char *src, const char *dst, int *nfiles)
{
    char pat[MAX_PATH], s[MAX_PATH], d[MAX_PATH];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    int rc = 0;

    if (!CreateDirectoryA(dst, NULL)) {
        fprintf(stderr, "cannot create %s (error %lu)\n", dst, GetLastError());
        return -1;
    }
    join(pat, sizeof pat, src, "*");
    h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
        join(s, sizeof s, src, fd.cFileName);
        join(d, sizeof d, dst, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (copy_tree(s, d, nfiles) != 0) rc = -1;
        } else if (!CopyFileA(s, d, TRUE)) {
            fprintf(stderr, "cannot copy %s (error %lu)\n", s, GetLastError());
            rc = -1;
        } else {
            DWORD a = GetFileAttributesA(d);
            if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_READONLY))
                SetFileAttributesA(d, a & ~(DWORD)FILE_ATTRIBUTE_READONLY);
            (*nfiles)++;
        }
    } while (rc == 0 && FindNextFileA(h, &fd));
    FindClose(h);
    return rc;
}

typedef struct {
    unsigned char  *data;
    size_t          size;
    is3lib_archive  a;
} lib;

static int open_lib(const char *dir, const char *const *names, lib *L, char *used, size_t ucap)
{
    int i;
    for (i = 0; names[i]; i++) {
        char p[MAX_PATH];
        join(p, sizeof p, dir, names[i]);
        L->data = slurp(p, &L->size);
        if (!L->data) continue;
        if (is3lib_parse(L->data, L->size, &L->a) == IS3LIB_OK) {
            snprintf(used, ucap, "%s", p);
            return 0;
        }
        free(L->data); L->data = NULL;
    }
    return -1;
}

static unsigned char *extract(const lib *L, const is3lib_entry *e)
{
    unsigned char *o = malloc(e->usize ? e->usize : 1);
    if (o && is3lib_extract(L->data, L->size, e, o, e->usize) != IS3LIB_OK) {
        free(o); o = NULL;
    }
    return o;
}

static void meta(is3libw_member *m, const is3lib_entry *e)
{
    m->dosdate = (unsigned short)(e->dostime & 0xFFFF);
    m->dostime = (unsigned short)((e->dostime >> 16) & 0xFFFF);
    m->attrib  = e->attrib;
    m->ver_ms  = e->ver_ms;
    m->ver_ls  = e->ver_ls;
}

static int ieq(const char *a, const char *b) { return lstrcmpiA(a, b) == 0; }

/* Resources the 32-bit reference has and the converted DLL lacks. */
static void fill_from_ref(ne2pe_list *conv, const ne2pe_list *ref)
{
    int i;
    for (i = 0; i < ref->count; i++) {
        const ne2pe_res *r = &ref->r[i];
        if (ne2pe_find(conv, &r->type, &r->name)) continue;
        if (ne2pe_add_copy(conv, r) == 0) {
            if (r->type.is_name || r->name.is_name)
                printf("  filled from reference: named resource\n");
            else
                printf("  filled from reference: type %u id %u (%lu bytes)\n",
                       r->type.id, r->name.id, (unsigned long)r->size);
        }
    }
}

/* Case-insensitive search for name in the compiled script's bytes. */
static int script_names(const unsigned char *s, size_t n, const char *name)
{
    size_t k = strlen(name), i, j;
    for (i = 0; k && i + k <= n; i++) {
        for (j = 0; j < k; j++) {
            unsigned char a = s[i + j], b = (unsigned char)name[j];
            if (a >= 'a' && a <= 'z') a = (unsigned char)(a - 32);
            if (b >= 'a' && b <= 'z') b = (unsigned char)(b - 32);
            if (a != b) break;
        }
        if (j == k) return 1;
    }
    return 0;
}

/* Field run 2026-11-12 (Barbie): the script defines its custom dialog
 * from a resource of its own 16-bit helper DLL ("MyDialog" from
 * SRCDIR\MYWAV.DLL, dialogs 10104 / 12004 / 12026 and four bitmaps), so
 * the engine needs that DLL's resources in a form a 32-bit process can
 * load.  Every NE *.DLL in the copy's root that SETUP.INS names and that
 * holds DIALOG or BITMAP resources is replaced, in the copy only, by a
 * resource-only PE with the same resources (ne2pe.c).  Its code cannot be
 * converted: is3x86.dll supplies the functions scripts call in it
 * (MYWAV's StartWav / EndWav / LoadClock / EndClock).  The original
 * package keeps the 16-bit DLL for OTVDM. */
static int convert_script_dlls(const char *dst)
{
    char pat[MAX_PATH], p[MAX_PATH];
    unsigned char *ins;
    size_t inslen;
    WIN32_FIND_DATAA fd;
    HANDLE h;
    int rc = 0;

    join(p, sizeof p, dst, "SETUP.INS");
    ins = slurp(p, &inslen);
    if (!ins) { printf("no SETUP.INS: script DLLs not scanned\n"); return 0; }
    join(pat, sizeof pat, dst, "*.DLL");
    h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) { free(ins); return 0; }
    do {
        unsigned char *b, *dll = NULL;
        size_t n, dlen;
        ne2pe_list cl;
        int i, useful = 0;

        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (!lstrcmpiA(fd.cFileName, "_SETUP.DLL")) continue;   /* launcher's */
        /* Borland's runtime: is3x86.dll answers their loads itself */
        if (!lstrcmpiA(fd.cFileName, "BWCC.DLL") ||
            !lstrcmpiA(fd.cFileName, "BC402RTL.DLL")) continue;
        if (!script_names(ins, inslen, fd.cFileName)) continue;
        join(p, sizeof p, dst, fd.cFileName);
        b = slurp(p, &n);
        if (!b || ne2pe_bitness(b, n) != 16) { free(b); continue; }
        memset(&cl, 0, sizeof cl);
        if (ne2pe_convert(b, n, a2w_acp, &cl) != 0) {
            /* no resources, or none convertible: nothing to give the engine */
            ne2pe_free(&cl); free(b); continue;
        }
        for (i = 0; i < cl.count; i++)
            if (!cl.r[i].type.is_name &&
                (cl.r[i].type.id == 5 || cl.r[i].type.id == 2)) useful = 1;
        if (!useful) { ne2pe_free(&cl); free(b); continue; }
        printf("convert %-12s script DLL, NE resources -> PE (code not converted)\n",
               fd.cFileName);
        fputs(cl.log, stdout);
        if (ne2pe_write_dll(&cl, &dll, &dlen) != 0 || !DeleteFileA(p) ||
            spit(p, dll, dlen) != 0) {
            fprintf(stderr, "cannot write %s\n", p);
            rc = -1;
        } else {
            printf("  %d resources, %lu -> %lu bytes\n", cl.count,
                   (unsigned long)n, (unsigned long)dlen);
        }
        free(dll);
        ne2pe_free(&cl); free(b);
    } while (rc == 0 && FindNextFileA(h, &fd));
    FindClose(h);
    free(ins);
    return rc;
}

/* Converts one package: its library read from src, _SETUP32.LIB,
 * _INST32I.EX_ and script DLLs written to dst (copy = 1: dst is a new
 * folder the tree of src is copied to first; 0: dst == src, a package
 * nested in the copy, converted in place). */
static int convert_pkg(const char *src, const char *dst, int copy,
                       const lib *Rp, const ne2pe_list *refres,
                       const char *refdir)
{
    static const char *const src_chain[] = { "_SETUP3I.LIB", "_SETUP32.LIB", "_SETUP.LIB", NULL };
    char used[MAX_PATH], p[MAX_PATH], q[MAX_PATH];
    lib S;
    const lib R = *Rp;
    is3libw_member m[MAXM];
    unsigned char *owned[MAXM];
    int nm = 0, i, nfiles = 0, converted = 0, rc = 1;
    unsigned char *libbuf = NULL;
    size_t liblen = 0;

    memset(&S, 0, sizeof S);
    memset(m, 0, sizeof m); memset(owned, 0, sizeof owned);

    /* source */
    if (open_lib(src, src_chain, &S, used, sizeof used) != 0) {
        fprintf(stderr, "%s: no _SETUP*.LIB found\n", src);
        return 1;
    }
    printf("package library   : %s\n", used);
    if (is3lib_engine_compat(S.data, S.size, &S.a) != IS3LIB_COMPAT_16BIT) {
        fprintf(stderr, "%s: _ISRES.DLL there is not a 16-bit image; nothing to convert\n", used);
        return 1;
    }
    if (copy && exists(dst)) {
        fprintf(stderr, "%s already exists; give a new folder\n", dst);
        return 1;
    }

    /* members */
    for (i = 0; i < S.a.count && nm < MAXM - 2; i++) {
        const is3lib_entry *e = &S.a.file[i];
        unsigned char *b = extract(&S, e);
        int bits;
        if (!b) { fprintf(stderr, "cannot decompress %s\n", e->name); goto out; }
        bits = ne2pe_bitness(b, e->usize);
        if (bits == 16 && (ieq(e->name, "_ISRES.DLL") || ieq(e->name, "_ISUSER.DLL"))) {
            ne2pe_list cl;
            unsigned char *dll; size_t dlen;
            memset(&cl, 0, sizeof cl);
            printf("convert %-12s NE -> PE\n", e->name);
            if (ne2pe_convert(b, e->usize, a2w_acp, &cl) != 0) {
                fprintf(stderr, "%s: %s", e->name, cl.log);
                ne2pe_free(&cl); free(b); goto out;
            }
            fputs(cl.log, stdout);
            if (ieq(e->name, "_ISRES.DLL")) fill_from_ref(&cl, refres);
            if (ne2pe_write_dll(&cl, &dll, &dlen) != 0) {
                fprintf(stderr, "%s: cannot write the PE image\n", e->name);
                ne2pe_free(&cl); free(b); goto out;
            }
            printf("  %d resources, %lu -> %lu bytes\n", cl.count,
                   e->usize, (unsigned long)dlen);
            ne2pe_free(&cl); free(b);
            b = dll;
            snprintf(m[nm].name, sizeof m[nm].name, "%s", e->name);
            m[nm].data = b; m[nm].size = dlen;
            converted++;
        } else if (bits == 16) {
            printf("drop    %-12s 16-bit image, no use to a 32-bit engine\n", e->name);
            free(b);
            continue;
        } else {
            printf("copy    %-12s\n", e->name);
            snprintf(m[nm].name, sizeof m[nm].name, "%s", e->name);
            m[nm].data = b; m[nm].size = e->usize;
        }
        meta(&m[nm], e);
        owned[nm] = b;
        nm++;
    }
    {
        static const char *const add[] = { "CTL3D32.DLL", "CTL3D32S.DLL", NULL };
        int k, j, have;
        for (k = 0; add[k]; k++) {
            const is3lib_entry *e = is3lib_find(&R.a, add[k]);
            for (have = 0, j = 0; j < nm; j++) if (ieq(m[j].name, add[k])) have = 1;
            if (have || !e) continue;
            if (!(owned[nm] = extract(&R, e))) { fprintf(stderr, "reference %s unreadable\n", add[k]); goto out; }
            printf("add     %-12s from the reference library\n", e->name);
            snprintf(m[nm].name, sizeof m[nm].name, "%s", e->name);
            m[nm].data = owned[nm]; m[nm].size = e->usize;
            meta(&m[nm], e);
            nm++;
        }
    }
    if (!converted) { fprintf(stderr, "nothing converted\n"); goto out; }

    {
        unsigned short dd = (unsigned short)(S.data[0x0E] | (S.data[0x0F] << 8));
        unsigned short dt = (unsigned short)(S.data[0x10] | (S.data[0x11] << 8));
        if (is3libw_build(m, nm, dd, dt, &libbuf, &liblen) != 0) {
            fprintf(stderr, "cannot build _SETUP32.LIB\n"); goto out;
        }
    }
    /* self-check before touching the disk: the new archive must parse and
     * every member must decompress back to what went in */
    {
        is3lib_archive chk;
        if (is3lib_parse(libbuf, liblen, &chk) != IS3LIB_OK || chk.count != nm) {
            fprintf(stderr, "internal error: new archive does not parse\n"); goto out;
        }
        for (i = 0; i < nm; i++) {
            unsigned char *b = malloc(m[i].size ? m[i].size : 1);
            int ok = b && is3lib_extract(libbuf, liblen, &chk.file[i], b, m[i].size) == IS3LIB_OK
                       && !memcmp(b, m[i].data, m[i].size);
            free(b);
            if (!ok) { fprintf(stderr, "internal error: %s does not round-trip\n", m[i].name); goto out; }
        }
        if (is3lib_engine_compat(libbuf, liblen, &chk) != IS3LIB_COMPAT_OK) {
            fprintf(stderr, "internal error: new _ISRES.DLL is not PE\n"); goto out;
        }
    }

    if (copy) {
        if (copy_tree(src, dst, &nfiles) != 0) goto out;
        printf("copied %d files to %s\n", nfiles, dst);
    }

    join(p, sizeof p, dst, "_SETUP32.LIB");
    if (exists(p)) {
        fprintf(stderr, "%s exists in the package copy; not overwritten\n", p); goto out;
    }
    if (spit(p, libbuf, liblen) != 0) { fprintf(stderr, "cannot write %s\n", p); goto out; }
    printf("wrote %s (%lu bytes, %d members)\n", p, (unsigned long)liblen, nm);

    join(p, sizeof p, dst, "_INST32I.EX_");
    if (exists(p)) {
        printf("kept  %s (already in the package)\n", p);
    } else {
        join(q, sizeof q, refdir, "_INST32I.EX_");
        if (!CopyFileA(q, p, TRUE)) {
            fprintf(stderr, "cannot copy %s (error %lu)\n", q, GetLastError()); goto out;
        }
        printf("added %s from %s\n", p, refdir);
    }
    if (convert_script_dlls(dst) != 0) goto out;
    rc = 0;
out:
    for (i = 0; i < nm; i++) free(owned[i]);
    free(libbuf);
    free(S.data);
    return rc;
}

/* Owner, Sandbox S 2026-11-27: Barbie's uninstaller, PRINTPLY\UNINSTAL,
 * is a complete 16-bit IS3 package of its own (the same 16-bit stub as
 * UNINSTAL.EXE, its own _SETUP.LIB and uninstall SETUP.INS; HANDOFF
 * 2026-11-12), so its shortcut reached setup32.exe with nothing a 32-bit
 * engine could run.  Every folder below the copy that holds a SETUP.INS
 * and a 16-bit _SETUP.LIB, and no _SETUP32.LIB, is converted in place
 * the same way; folders with a 32-bit library (or none) are left alone. */
static int convert_nested(const char *dir, int depth, const lib *R,
                          const ne2pe_list *refres, const char *refdir,
                          int *count)
{
    char pat[MAX_PATH], sub[MAX_PATH], p[MAX_PATH];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    int rc = 0;

    if (depth > 8) return 0;
    join(pat, sizeof pat, dir, "*");
    h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        lib L;
        int sixteen = 0;
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
        join(sub, sizeof sub, dir, fd.cFileName);
        join(p, sizeof p, sub, "SETUP.INS");
        if (exists(p)) {
            join(p, sizeof p, sub, "_SETUP32.LIB");
            if (!exists(p)) {
                memset(&L, 0, sizeof L);
                join(p, sizeof p, sub, "_SETUP.LIB");
                L.data = slurp(p, &L.size);
                if (L.data && is3lib_parse(L.data, L.size, &L.a) == IS3LIB_OK &&
                    is3lib_engine_compat(L.data, L.size, &L.a) == IS3LIB_COMPAT_16BIT)
                    sixteen = 1;
                free(L.data);
            }
        }
        if (sixteen) {
            printf("\nnested 16-bit package: %s\n", sub);
            if (convert_pkg(sub, sub, 0, R, refres, refdir) != 0) rc = -1;
            else (*count)++;
        }
        if (rc == 0 && convert_nested(sub, depth + 1, R, refres, refdir, count) != 0)
            rc = -1;
    } while (rc == 0 && FindNextFileA(h, &fd));
    FindClose(h);
    return rc;
}

int main(int argc, char **argv)
{
    static const char *const ref_chain[] = { "_SETUP32.LIB", "_SETUP.LIB", NULL };
    char refdir[MAX_PATH], used[MAX_PATH], p[MAX_PATH];
    lib R;
    int rc = 1, nested = 0;
    ne2pe_list refres;
    const is3lib_entry *re;

    memset(&R, 0, sizeof R);
    memset(&refres, 0, sizeof refres);

    if (argc < 3 || argc > 4) {
        fprintf(stderr,
            "usage: is3conv <16-bit package dir> <new package dir> [<reference dir>]\n"
            "  Copies a pure 16-bit InstallShield3 package and adds a 32-bit\n"
            "  _SETUP32.LIB (the package's own _ISRES.DLL converted to PE) and\n"
            "  _INST32I.EX_, so setup32.exe can run the copy.\n"
            "  reference dir: a 32-bit IS3 package's _INST32I.EX_ + _setup.lib\n"
            "  (default: this exe's folder, its reference\\ subfolder, then its\n"
            "  parent).\n");
        return 2;
    }

    /* reference */
    if (argc == 4) {
        snprintf(refdir, sizeof refdir, "%s", argv[3]);
    } else {
        /* its reference\ subfolder (where the converter ZIP puts the
         * reference), then the exe folder, then its parent (repo).
         * SECURITY (review 2026-11-27): reference\ first, so a stray
         * _INST32I.EX_ dropped beside an unpacked converter (Downloads)
         * never becomes the converted copy's engine. */
        char *s, sub[MAX_PATH];
        GetModuleFileNameA(NULL, refdir, sizeof refdir);
        if ((s = strrchr(refdir, '\\')) != NULL) *s = 0;
        join(sub, sizeof sub, refdir, "reference");
        join(p, sizeof p, sub, "_INST32I.EX_");
        if (exists(p)) {
            snprintf(refdir, sizeof refdir, "%s", sub);
        } else {
            join(p, sizeof p, refdir, "_INST32I.EX_");
            if (!exists(p) && (s = strrchr(refdir, '\\')) != NULL) *s = 0;
        }
    }
    if (open_lib(refdir, ref_chain, &R, used, sizeof used) != 0) {
        fprintf(stderr, "reference: no support library in %s\n", refdir);
        return 1;
    }
    printf("reference library : %s\n", used);
    re = is3lib_find(&R.a, "_ISRES.DLL");
    {
        unsigned char *rb = re ? extract(&R, re) : NULL;
        if (!rb || ne2pe_bitness(rb, re->usize) != 32 ||
            ne2pe_read_pe(rb, re->usize, &refres) != 0) {
            fprintf(stderr, "reference: no usable 32-bit _ISRES.DLL in %s\n", used);
            free(rb); return 1;
        }
        free(rb);
    }

    if (convert_pkg(argv[1], argv[2], 1, &R, &refres, refdir) != 0) goto out;
    if (convert_nested(argv[2], 0, &R, &refres, refdir, &nested) != 0) goto out;
    if (nested)
        printf("\nconverted %d nested package%s too\n", nested, nested == 1 ? "" : "s");
    printf("done: run setup32.exe in %s\n", argv[2]);
    rc = 0;
out:
    ne2pe_free(&refres);
    free(R.data);
    return rc;
}
