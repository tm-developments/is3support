#include "setupres.h"
#include "ne2pe.h"
#include "is3util.h"

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SETUPRES_MAX (4UL * 1024 * 1024)   /* real copies are ~6 KB */

static ne2pe_list g_res;
static int        g_open;

static int a2w_acp(const char *s, size_t n, unsigned short *out, size_t cap)
{
    int w;
    if (!n) return 0;
    w = MultiByteToWideChar(CP_ACP, 0, s, (int)n, (LPWSTR)out, (int)cap);
    return w > 0 ? w : -1;
}

static const ne2pe_res *find(unsigned type, unsigned id)
{
    ne2pe_id t, n;
    if (!g_open) return NULL;
    memset(&t, 0, sizeof t);
    memset(&n, 0, sizeof n);
    t.id = (unsigned short)type;
    n.id = (unsigned short)id;
    return ne2pe_find(&g_res, &t, &n);
}

/* Reads path's resources into *res (16-bit NE converted, or 32-bit PE if
 * allow_pe).  Returns 16 / 32, or 0 (res left empty). */
static int load_res(const char *path, int allow_pe, ne2pe_list *res,
                    char *why, size_t why_cap)
{
    HANDLE f;
    DWORD size, got = 0;
    unsigned char *d;
    int bits, rc;

    f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) {
        if (why) lstrcpynA(why, "not found", (int)why_cap);
        return 0;
    }
    size = GetFileSize(f, NULL);
    if (size == INVALID_FILE_SIZE || size < 0x40 || size > SETUPRES_MAX ||
        !(d = (unsigned char *)malloc(size))) {
        CloseHandle(f);
        if (why) lstrcpynA(why, "unusable size", (int)why_cap);
        return 0;
    }
    if (!ReadFile(f, d, size, &got, NULL) || got != size) {
        CloseHandle(f);
        free(d);
        if (why) lstrcpynA(why, "read failed", (int)why_cap);
        return 0;
    }
    CloseHandle(f);

    memset(res, 0, sizeof *res);
    bits = ne2pe_bitness(d, size);
    if (bits == 16)                   rc = ne2pe_convert(d, size, a2w_acp, res);
    else if (bits == 32 && allow_pe)  rc = ne2pe_read_pe(d, size, res);
    else                              rc = -1;
    free(d);
    if (rc != 0) {
        if (why) _snprintf(why, why_cap, "%s",
                           bits ? (res->log[0] ? res->log : "unparsable")
                                : "not an NE or PE image");
        if (why && why_cap) {
            char *nl;
            why[why_cap - 1] = '\0';
            if ((nl = strchr(why, '\n')) != NULL) *nl = '\0';
        }
        ne2pe_free(res);
        return 0;
    }
    return bits;
}

int is3_setupres_open(const char *dir, char *why, size_t why_cap)
{
    char path[MAX_PATH];
    int bits;

    is3_setupres_close();
    if (why && why_cap) why[0] = '\0';
    if (!is3_path_join(path, sizeof path, dir, "_SETUP.DLL")) {
        if (why) lstrcpynA(why, "path too long", (int)why_cap);
        return 0;
    }
    bits = load_res(path, 1, &g_res, why, why_cap);
    if (bits) g_open = 1;
    return bits;
}

const DLGTEMPLATE *is3_setupres_dialog(unsigned id)
{
    const ne2pe_res *r = find(5 /* RT_DIALOG */, id);
    if (!r || r->size < sizeof(DLGTEMPLATE)) return NULL;
    return (const DLGTEMPLATE *)(const void *)r->data;
}

static const ne2pe_res *find_in(const ne2pe_list *l, unsigned type, unsigned id)
{
    ne2pe_id t, n;
    memset(&t, 0, sizeof t);
    memset(&n, 0, sizeof n);
    t.id = (unsigned short)type;
    n.id = (unsigned short)id;
    return ne2pe_find(l, &t, &n);
}

static HICON icon_in(const ne2pe_list *l, unsigned id, int cx, int cy)
{
    const ne2pe_res *g = find_in(l, 14 /* RT_GROUP_ICON */, id), *ic;
    int iid;

    if (!g || g->size < 6) return NULL;
    iid = LookupIconIdFromDirectoryEx(g->data, TRUE, cx, cy, LR_DEFAULTCOLOR);
    if (iid <= 0) return NULL;
    ic = find_in(l, 3 /* RT_ICON */, (unsigned)iid);
    if (!ic || !ic->size) return NULL;
    return CreateIconFromResourceEx(ic->data, (DWORD)ic->size, TRUE,
                                    0x00030000, cx, cy, LR_DEFAULTCOLOR);
}

HICON is3_setupres_icon(unsigned id, int cx, int cy)
{
    return g_open ? icon_in(&g_res, id, cx, cy) : NULL;
}

/* ---- the package's own setup program (its icons) ---------------------- */

static ne2pe_list g_stub;
static int        g_stub_state;  /* 0 not tried, 1 open, -1 unusable */
static char       g_stub_path[MAX_PATH];

void is3_setupres_set_stub(const char *path)
{
    if (g_stub_state == 1) ne2pe_free(&g_stub);
    g_stub_state = 0;
    lstrcpynA(g_stub_path, path ? path : "", (int)sizeof g_stub_path);
}

HICON is3_setupres_stub_icon(unsigned id, int cx, int cy)
{
    if (g_stub_state == 0) {
        g_stub_state = -1;
        /* 16-bit only: the original's own module is the NE stub. */
        if (g_stub_path[0] && load_res(g_stub_path, 0, &g_stub, NULL, 0) == 16)
            g_stub_state = 1;
    }
    return g_stub_state == 1 ? icon_in(&g_stub, id, cx, cy) : NULL;
}

int is3_setupres_string(unsigned id, char *out, int cap)
{
    const ne2pe_res *r = find(6 /* RT_STRING */, id / 16 + 1);
    const unsigned char *p, *end;
    unsigned k, n = 0;
    int len;

    if (cap > 0) out[0] = '\0';
    if (!r || cap <= 0) return 0;
    p = r->data;
    end = r->data + r->size;
    for (k = 0; k <= id % 16; k++) {
        if (p + 2 > end) return 0;
        n = (unsigned)p[0] | ((unsigned)p[1] << 8);
        p += 2;
        if (k < id % 16) {
            if ((size_t)(end - p) < 2 * (size_t)n) return 0;
            p += 2 * (size_t)n;
        }
    }
    if (!n || (size_t)(end - p) < 2 * (size_t)n) return 0;
    len = WideCharToMultiByte(CP_ACP, 0, (LPCWSTR)(const void *)p, (int)n,
                              out, cap - 1, NULL, NULL);
    if (len <= 0) { out[0] = '\0'; return 0; }
    out[len] = '\0';
    return len;
}

void is3_setupres_close(void)
{
    if (g_open) ne2pe_free(&g_res);
    g_open = 0;
}

static char g_dir[MAX_PATH];
static int  g_tried;             /* one open attempt for error strings */

void is3_setupres_set_dir(const char *dir)
{
    lstrcpynA(g_dir, dir ? dir : "", (int)sizeof g_dir);
    g_tried = 0;
}

int is3_setupres_pkgstring(unsigned id, char *out, int cap)
{
    if (cap > 0) out[0] = '\0';
    if (!g_open && !g_tried && g_dir[0]) {
        g_tried = 1;
        is3_setupres_open(g_dir, NULL, 0);
    }
    return g_open ? is3_setupres_string(id, out, cap) : 0;
}
