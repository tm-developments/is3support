/* ne2pe.c -- NE resource DLL -> PE resource DLL.  See ne2pe.h. */
#include "ne2pe.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

typedef unsigned char u8;

/* ------------------------------------------------------------------ */
/* little helpers                                                      */

static unsigned rd16(const u8 *p) { return (unsigned)p[0] | ((unsigned)p[1] << 8); }
static unsigned long rd32(const u8 *p)
{
    return (unsigned long)p[0] | ((unsigned long)p[1] << 8)
         | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

typedef struct { u8 *p; size_t n, cap; int err; } buf;

static void b_put(buf *b, const void *src, size_t n)
{
    if (b->err) return;
    if (b->n + n > b->cap) {
        size_t nc = b->cap ? b->cap * 2 : 256;
        u8 *q;
        while (nc < b->n + n) nc *= 2;
        q = realloc(b->p, nc);
        if (!q) { b->err = 1; return; }
        b->p = q; b->cap = nc;
    }
    if (src) memcpy(b->p + b->n, src, n); else memset(b->p + b->n, 0, n);
    b->n += n;
}
static void b_u16(buf *b, unsigned v)
{
    u8 t[2]; t[0] = (u8)(v & 0xFF); t[1] = (u8)((v >> 8) & 0xFF); b_put(b, t, 2);
}
static void b_u32(buf *b, unsigned long v)
{
    b_u16(b, (unsigned)(v & 0xFFFF)); b_u16(b, (unsigned)((v >> 16) & 0xFFFF));
}
static void b_align(buf *b, size_t a) { while (!b->err && b->n % a) b_put(b, NULL, 1); }
static void b_set16(buf *b, size_t at, unsigned v)
{
    if (b->err) return;
    b->p[at] = (u8)(v & 0xFF); b->p[at + 1] = (u8)((v >> 8) & 0xFF);
}
static void b_set32(buf *b, size_t at, unsigned long v)
{
    b_set16(b, at, (unsigned)(v & 0xFFFF)); b_set16(b, at + 2, (unsigned)((v >> 16) & 0xFFFF));
}

/* ANSI bytes -> UTF-16 into b, plus a terminating 0 unit when term. */
static int b_wstr(buf *b, ne2pe_a2w a2w, const char *s, size_t n, int term)
{
    unsigned short tmp[1024];
    int k, i;
    if (n > sizeof tmp / sizeof tmp[0]) return -1;
    k = n ? a2w(s, n, tmp, sizeof tmp / sizeof tmp[0]) : 0;
    if (k < 0) return -1;
    for (i = 0; i < k; i++) b_u16(b, tmp[i]);
    if (term) b_u16(b, 0);
    return k;
}

static void note(ne2pe_list *l, const char *fmt, ...)
{
    size_t used = strlen(l->log);
    va_list ap;
    if (used + 2 >= sizeof l->log) return;
    va_start(ap, fmt);
    vsnprintf(l->log + used, sizeof l->log - used, fmt, ap);
    va_end(ap);
}

static int ieq(const char *a, const char *b)
{
    for (;; a++, b++) {
        char x = *a, y = *b;
        if (x >= 'a' && x <= 'z') x = (char)(x - 32);
        if (y >= 'a' && y <= 'z') y = (char)(y - 32);
        if (x != y) return 0;
        if (!x) return 1;
    }
}

int ne2pe_bitness(const u8 *d, size_t n)
{
    unsigned long off;
    if (n < 0x40 || d[0] != 'M' || d[1] != 'Z') return 0;
    off = rd32(d + 0x3C);
    if (off > n - 4) return 0;       /* n >= 0x40; off + 4 wrapped (security review 2026-11-27) */
    if (d[off] == 'N' && d[off + 1] == 'E') return 16;
    if (d[off] == 'P' && d[off + 1] == 'E' && !d[off + 2] && !d[off + 3]) return 32;
    return 0;
}

/* ------------------------------------------------------------------ */
/* list                                                                */

static int add(ne2pe_list *l, const ne2pe_id *t, const ne2pe_id *nm,
               u8 *data, size_t size)
{
    if (l->count == l->cap) {
        int nc = l->cap ? l->cap * 2 : 64;
        ne2pe_res *q = realloc(l->r, (size_t)nc * sizeof *q);
        if (!q) return -1;
        l->r = q; l->cap = nc;
    }
    l->r[l->count].type = *t;
    l->r[l->count].name = *nm;
    l->r[l->count].data = data;
    l->r[l->count].size = size;
    l->count++;
    return 0;
}

static int id_eq(const ne2pe_id *a, const ne2pe_id *b)
{
    if (a->is_name != b->is_name) return 0;
    return a->is_name ? ieq(a->name, b->name) : a->id == b->id;
}

const ne2pe_res *ne2pe_find(const ne2pe_list *l, const ne2pe_id *t,
                            const ne2pe_id *nm)
{
    int i;
    for (i = 0; i < l->count; i++)
        if (id_eq(&l->r[i].type, t) && id_eq(&l->r[i].name, nm)) return &l->r[i];
    return NULL;
}

int ne2pe_add_copy(ne2pe_list *l, const ne2pe_res *r)
{
    u8 *d = malloc(r->size ? r->size : 1);
    if (!d) return -1;
    memcpy(d, r->data, r->size);
    if (add(l, &r->type, &r->name, d, r->size) != 0) { free(d); return -1; }
    return 0;
}

void ne2pe_free(ne2pe_list *l)
{
    int i;
    for (i = 0; i < l->count; i++) free(l->r[i].data);
    free(l->r);
    l->r = NULL; l->count = l->cap = 0;
}

static void id_str(const ne2pe_id *x, char *out, size_t cap)
{
    if (x->is_name) snprintf(out, cap, "\"%s\"", x->name);
    else snprintf(out, cap, "%u", x->id);
}

/* ------------------------------------------------------------------ */
/* Win16 readers                                                       */

typedef struct { const u8 *d; size_t end; int bad; } rd;

/* A Win16 template string: 0xFF + WORD ordinal, or NUL-terminated ANSI. */
typedef struct { int is_ord; unsigned ord; const char *s; size_t n; } sz16;

static size_t rd_sz(rd *r, size_t p, sz16 *out)
{
    memset(out, 0, sizeof *out);
    if (p >= r->end) { r->bad = 1; return p; }
    if (r->d[p] == 0xFF) {
        if (p + 3 > r->end) { r->bad = 1; return p; }
        out->is_ord = 1; out->ord = rd16(r->d + p + 1);
        return p + 3;
    }
    out->s = (const char *)r->d + p;
    while (p < r->end && r->d[p]) p++;
    if (p >= r->end) { r->bad = 1; return p; }
    out->n = (size_t)((const char *)r->d + p - out->s);
    return p + 1;
}

/* Win32 template string: 0x0000 (empty), 0xFFFF + ordinal, or wide. */
static void put_sz(buf *b, ne2pe_a2w a2w, const sz16 *s)
{
    if (s->is_ord) { b_u16(b, 0xFFFF); b_u16(b, s->ord); }
    else if (b_wstr(b, a2w, s->s, s->n, 1) < 0) b->err = 1;
}

/* ------------------------------------------------------------------ */
/* DIALOG                                                              */

#define DS_SETFONT_ 0x40UL

static int conv_dialog(rd *r, size_t p, ne2pe_a2w a2w, buf *o,
                       ne2pe_list *L, const char *rid)
{
    unsigned long style;
    unsigned cdit, i;
    sz16 menu, cls, cap, face;

    if (p + 13 > r->end) return -1;
    style = rd32(r->d + p);
    cdit  = r->d[p + 4];
    b_u32(o, style);
    b_u32(o, 0);                                    /* exstyle */
    b_u16(o, cdit);
    b_put(o, r->d + p + 5, 8);                      /* x y cx cy */
    p += 13;
    p = rd_sz(r, p, &menu); put_sz(o, a2w, &menu);
    p = rd_sz(r, p, &cls);  put_sz(o, a2w, &cls);
    p = rd_sz(r, p, &cap);  put_sz(o, a2w, &cap);
    if (style & DS_SETFONT_) {
        if (p + 2 > r->end) return -1;
        b_u16(o, rd16(r->d + p));
        p = rd_sz(r, p + 2, &face); put_sz(o, a2w, &face);
    }
    for (i = 0; i < cdit && !r->bad; i++) {
        unsigned long istyle;
        sz16 icls, txt;
        unsigned atom = 0;
        unsigned extra;

        if (p + 14 > r->end) return -1;
        b_align(o, 4);
        istyle = rd32(r->d + p + 10);
        {
            /* class first, the style may depend on it */
            size_t q = p + 14;
            if (q >= r->end) return -1;
            if (r->d[q] & 0x80) { atom = r->d[q]; q++; memset(&icls, 0, sizeof icls); }
            else q = rd_sz(r, q, &icls);
            if (!atom && !icls.is_ord && icls.n == 8 &&
                !memcmp(icls.s, "BorShade", 8)) {
                /* Deviation (Path B): Borland BWCC "BorShade" -> an etched
                 * STATIC.  BSS_GROUP 1 -> SS_ETCHEDFRAME, BSS_HDIP 2 /
                 * BSS_HBUMP 4 -> SS_ETCHEDHORZ, BSS_VDIP 3 / BSS_VBUMP 5
                 * -> SS_ETCHEDVERT.  WS_* bits kept. */
                unsigned long bs = istyle & 0xFFFF, ss;
                ss = (bs == 2 || bs == 4) ? 0x10 : (bs == 3 || bs == 5) ? 0x11 : 0x12;
                istyle = (istyle & 0xFFFF0000UL) | ss;
                atom = 0x82;
                note(L, "  dialog %s: BWCC BorShade (style %lu) -> etched STATIC\n", rid, bs);
            } else if (!atom && !icls.is_ord && icls.n == 6 &&
                       !memcmp(icls.s, "BorBtn", 6)) {
                note(L, "  dialog %s: BWCC BorBtn kept (is3x86.dll registers it "
                        "in the engine)\n", rid);
            } else if (!atom && !icls.is_ord) {
                note(L, "  dialog %s: custom control class \"%.*s\" kept; it must be "
                        "registered when the dialog opens\n", rid, (int)icls.n, icls.s);
            }
            b_u32(o, istyle);
            b_u32(o, 0);                            /* exstyle */
            b_put(o, r->d + p, 10);                 /* x y cx cy id */
            if (atom) { b_u16(o, 0xFFFF); b_u16(o, atom); }
            else put_sz(o, a2w, &icls);
            q = rd_sz(r, q, &txt); put_sz(o, a2w, &txt);
            if (q >= r->end) return -1;
            extra = r->d[q];
            if (q + 1 + extra > r->end) return -1;
            b_u16(o, extra);
            b_put(o, r->d + q + 1, extra);
            p = q + 1 + extra;
        }
    }
    return r->bad || o->err ? -1 : 0;
}

/* ------------------------------------------------------------------ */
/* STRING                                                              */

static int conv_strings(rd *r, size_t p, ne2pe_a2w a2w, buf *o)
{
    int k;
    for (k = 0; k < 16; k++) {
        unsigned n;
        size_t at;
        int w;
        if (p >= r->end) { b_u16(o, 0); continue; }   /* short block */
        n = r->d[p++];
        if (p + n > r->end) return -1;
        at = o->n;
        b_u16(o, 0);
        w = b_wstr(o, a2w, (const char *)r->d + p, n, 0);
        if (w < 0) return -1;
        b_set16(o, at, (unsigned)w);
        p += n;
    }
    return o->err ? -1 : 0;
}

/* ------------------------------------------------------------------ */
/* MENU                                                                */

static size_t conv_menu_items(rd *r, size_t p, ne2pe_a2w a2w, buf *o, int depth)
{
    if (depth > 16) { r->bad = 1; return p; }
    for (;;) {
        unsigned flags;
        sz16 s;
        if (p + 2 > r->end) { r->bad = 1; return p; }
        flags = rd16(r->d + p); p += 2;
        b_u16(o, flags);
        if (!(flags & 0x10)) {                      /* not MF_POPUP: id */
            if (p + 2 > r->end) { r->bad = 1; return p; }
            b_u16(o, rd16(r->d + p)); p += 2;
        }
        p = rd_sz(r, p, &s);
        if (r->bad) return p;
        put_sz(o, a2w, &s);
        if (flags & 0x10) p = conv_menu_items(r, p, a2w, o, depth + 1);
        if (r->bad || (flags & 0x80)) return p;     /* MF_END */
    }
}

static int conv_menu(rd *r, size_t p, ne2pe_a2w a2w, buf *o)
{
    unsigned hdr;
    if (p + 4 > r->end) return -1;
    hdr = rd16(r->d + p + 2);
    b_u16(o, rd16(r->d + p)); b_u16(o, 0);
    p += 4 + hdr;
    conv_menu_items(r, p, a2w, o, 0);
    return r->bad || o->err ? -1 : 0;
}

/* ------------------------------------------------------------------ */
/* ACCELERATOR: Win16 5-byte entries -> Win32 8-byte entries          */

static int conv_accel(rd *r, size_t p, buf *o)
{
    for (; p + 5 <= r->end; p += 5) {
        unsigned fl = r->d[p];
        b_u16(o, fl); b_u16(o, rd16(r->d + p + 1)); b_u16(o, rd16(r->d + p + 3)); b_u16(o, 0);
        if (fl & 0x80) return o->err ? -1 : 0;
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* VERSION                                                             */

static int conv_ver(rd *r, size_t base, size_t p, size_t lim, int depth,
                    int in_sfi, ne2pe_a2w a2w, buf *o)
{
    unsigned cb, cbv;
    sz16 key;
    size_t node_end, vstart, q, at;
    int text;

    if (depth > 8 || p + 4 > lim) return -1;
    cb = rd16(r->d + p); cbv = rd16(r->d + p + 2);
    node_end = p + cb;
    if (cb < 4 || node_end > lim) return -1;
    rd_sz(r, p + 4, &key);
    if (r->bad || key.is_ord) return -1;
    vstart = p + 4 + key.n + 1;
    vstart = base + ((vstart - base + 3) & ~(size_t)3);
    if (vstart + cbv > node_end) return -1;

    text = (depth == 3 && in_sfi);
    b_align(o, 4);
    at = o->n;
    b_u16(o, 0); b_u16(o, 0);
    b_u16(o, (cbv && !text) ? 0u : (depth ? 1u : 0u));
    if (b_wstr(o, a2w, key.s, key.n, 1) < 0) return -1;
    b_align(o, 4);
    if (cbv) {
        if (text) {
            size_t n = 0;
            int w;
            while (n < cbv && r->d[vstart + n]) n++;
            w = b_wstr(o, a2w, (const char *)r->d + vstart, n, 1);
            if (w < 0) return -1;
            b_set16(o, at + 2, (unsigned)w + 1);
        } else {
            b_put(o, r->d + vstart, cbv);
            b_set16(o, at + 2, cbv);
        }
    }
    q = vstart + cbv;
    q = base + ((q - base + 3) & ~(size_t)3);
    while (q + 4 <= node_end) {
        unsigned ccb = rd16(r->d + q);
        if (ccb < 4) break;
        if (conv_ver(r, base, q, node_end, depth + 1,
                     in_sfi || (depth == 1 && key.n == 14 &&
                                !memcmp(key.s, "StringFileInfo", 14)),
                     a2w, o) != 0)
            return -1;
        q = base + ((q + ccb - base + 3) & ~(size_t)3);
    }
    b_set16(o, at, (unsigned)(o->n - at));
    return o->err ? -1 : 0;
}

/* ------------------------------------------------------------------ */
/* real sizes of padded image resources                                */

static size_t dib_size(const u8 *d, size_t n)
{
    unsigned long hs, colors, img, total, bpp, w, stride;
    long h;
    if (n < 16) return n;
    hs = rd32(d);
    if (hs == 12) {
        w = rd16(d + 4); h = (long)rd16(d + 6); bpp = rd16(d + 10);
        colors = bpp <= 8 ? (1UL << bpp) : 0;
        stride = ((w * bpp + 31) / 32) * 4;
        total = 12 + 3 * colors + stride * (unsigned long)h;
    } else if (hs >= 40 && n >= 40) {
        unsigned long comp = rd32(d + 16), used = rd32(d + 32);
        w = rd32(d + 4); h = (long)rd32(d + 8); bpp = rd16(d + 14);
        if (h < 0) h = -h;
        colors = used ? used : (bpp <= 8 ? (1UL << bpp) : 0);
        stride = ((w * bpp + 31) / 32) * 4;
        img = (comp == 0 || comp == 3) ? stride * (unsigned long)h : rd32(d + 20);
        total = hs + (comp == 3 ? 12 : 0) + 4 * colors + img;
    } else {
        return n;
    }
    return (total && total <= n) ? (size_t)total : n;
}

/* ------------------------------------------------------------------ */
/* NE resource table walk                                              */

#define RT_CURSOR_      1
#define RT_BITMAP_      2
#define RT_ICON_        3
#define RT_MENU_        4
#define RT_DIALOG_      5
#define RT_STRING_      6
#define RT_ACCEL_       9
#define RT_GROUP_CURSOR_ 12
#define RT_GROUP_ICON_  14
#define RT_NAMETABLE_   15
#define RT_VERSION_     16

typedef struct { unsigned id; unsigned long bytes; int cursor; } grp_ent;

static void ne_name(const u8 *d, size_t size, size_t tab, unsigned v, ne2pe_id *out)
{
    memset(out, 0, sizeof *out);
    if (v & 0x8000) { out->id = (unsigned short)(v & 0x7FFF); return; }
    out->is_name = 1;
    if (tab + v < size) {
        size_t n = d[tab + v], i;
        if (n >= sizeof out->name) n = sizeof out->name - 1;
        for (i = 0; i < n && tab + v + 1 + i < size; i++) {
            char c = (char)d[tab + v + 1 + i];
            if (c >= 'a' && c <= 'z') c = (char)(c - 32);
            out->name[i] = c;
        }
    }
}

int ne2pe_convert(const u8 *d, size_t size, ne2pe_a2w a2w, ne2pe_list *L)
{
    size_t h, tab, tend, p;
    unsigned shift;
    grp_ent grp[512];
    int ngrp = 0, pass;

    if (ne2pe_bitness(d, size) != 16) { note(L, "not an NE image\n"); return -1; }
    h = rd32(d + 0x3C);
    if (size < 0x40 || h > size - 0x40) return -1;   /* subtraction form */
    tab  = h + rd16(d + h + 0x24);
    tend = h + rd16(d + h + 0x26);
    if (tab == tend) { note(L, "NE image has no resources\n"); return -1; }
    if (tab + 2 > size) return -1;
    shift = rd16(d + tab);
    if (shift > 15) return -1;

    /* pass 0 collects icon/cursor sizes from the groups; pass 1 converts */
    for (pass = 0; pass < 2; pass++) {
        p = tab + 2;
        for (;;) {
            unsigned tid, cnt, k;
            ne2pe_id type;
            if (p + 2 > size) return -1;
            tid = rd16(d + p);
            if (!tid) break;
            if (p + 8 > size) return -1;
            cnt = rd16(d + p + 2);
            ne_name(d, size, tab, tid, &type);
            p += 8;
            for (k = 0; k < cnt; k++, p += 12) {
                size_t off, len;
                ne2pe_id name;
                rd r;
                buf o;
                char tn[80], nn[80];
                int rc = 0;

                if (p + 12 > size) return -1;
                off = (size_t)rd16(d + p) << shift;
                len = (size_t)rd16(d + p + 2) << shift;
                ne_name(d, size, tab, rd16(d + p + 6), &name);
                if (off + len > size) {
                    if (off >= size) return -1;
                    len = size - off;
                }
                r.d = d; r.end = off + len; r.bad = 0;

                if (pass == 0) {
                    if (!type.is_name && (type.id == RT_GROUP_ICON_ ||
                                          type.id == RT_GROUP_CURSOR_) && len >= 6) {
                        unsigned n = rd16(d + off + 4), e;
                        for (e = 0; e < n && 6 + 14 * (e + 1) <= len && ngrp < 512; e++) {
                            const u8 *g = d + off + 6 + 14 * e;
                            grp[ngrp].bytes  = rd32(g + 8);
                            grp[ngrp].id     = rd16(g + 12);
                            grp[ngrp].cursor = type.id == RT_GROUP_CURSOR_;
                            ngrp++;
                        }
                    }
                    continue;
                }

                id_str(&type, tn, sizeof tn); id_str(&name, nn, sizeof nn);
                memset(&o, 0, sizeof o);
                if (type.is_name) {
                    b_put(&o, d + off, len);
                } else switch (type.id) {
                case RT_DIALOG_:  rc = conv_dialog(&r, off, a2w, &o, L, nn); break;
                case RT_STRING_:  rc = conv_strings(&r, off, a2w, &o); break;
                case RT_MENU_:    rc = conv_menu(&r, off, a2w, &o); break;
                case RT_ACCEL_:   rc = conv_accel(&r, off, &o); break;
                case RT_VERSION_: rc = conv_ver(&r, off, off, off + len, 0, 0, a2w, &o); break;
                case RT_BITMAP_:  b_put(&o, d + off, dib_size(d + off, len)); break;
                case RT_ICON_: case RT_CURSOR_: {
                    size_t n = len;
                    int g;
                    for (g = 0; g < ngrp; g++)
                        if (grp[g].id == name.id && !name.is_name &&
                            grp[g].cursor == (type.id == RT_CURSOR_) &&
                            grp[g].bytes && grp[g].bytes <= len)
                            n = grp[g].bytes;
                    b_put(&o, d + off, n);
                    break;
                }
                case RT_GROUP_ICON_: case RT_GROUP_CURSOR_: {
                    size_t n = len >= 6 ? 6 + 14 * (size_t)rd16(d + off + 4) : len;
                    b_put(&o, d + off, n <= len ? n : len);
                    break;
                }
                case RT_NAMETABLE_:
                    note(L, "  %s %s: NAMETABLE has no Win32 form, dropped\n", tn, nn);
                    continue;
                default:
                    b_put(&o, d + off, len);
                    break;
                }
                if (rc != 0 || o.err) {
                    free(o.p);
                    note(L, "resource type %s id %s: conversion failed\n", tn, nn);
                    return -1;
                }
                if (add(L, &type, &name, o.p ? o.p : malloc(1), o.n) != 0) {
                    free(o.p); return -1;
                }
            }
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* PE resource reader (reference DLL)                                  */

typedef struct { const u8 *d; size_t size, base; unsigned long rva;
                 const u8 *sec; int nsec; } pectx;

static size_t pe_off(const pectx *c, unsigned long rva)
{
    int i;
    for (i = 0; i < c->nsec; i++) {
        const u8 *s = c->sec + 40 * i;
        unsigned long va = rd32(s + 12), vs = rd32(s + 8), rs = rd32(s + 16), ro = rd32(s + 20);
        unsigned long ext = vs > rs ? vs : rs;
        if (rva >= va && rva < va + ext) return (size_t)(rva - va + ro);
    }
    return (size_t)-1;
}

static void pe_name(const pectx *c, unsigned long v, ne2pe_id *out)
{
    memset(out, 0, sizeof *out);
    if (!(v & 0x80000000UL)) { out->id = (unsigned short)(v & 0xFFFF); return; }
    out->is_name = 1;
    {
        size_t q = c->base + (v & 0x7FFFFFFFUL), n, i;
        if (q + 2 > c->size) return;
        n = rd16(c->d + q);
        for (i = 0; i < n && i + 1 < sizeof out->name && q + 4 + 2 * i <= c->size; i++) {
            unsigned ch = rd16(c->d + q + 2 + 2 * i);
            char a = ch < 128 ? (char)ch : '?';
            if (a >= 'a' && a <= 'z') a = (char)(a - 32);
            out->name[i] = a;
        }
    }
}

int ne2pe_read_pe(const u8 *d, size_t size, ne2pe_list *L)
{
    pectx c;
    size_t h, opt, root;
    unsigned nt, i;

    if (ne2pe_bitness(d, size) != 32) return -1;
    h = rd32(d + 0x3C);
    if (h + 24 + 0x60 + 8 * 3 > size) return -1;
    c.d = d; c.size = size;
    c.nsec = (int)rd16(d + h + 6);
    opt = rd16(d + h + 20);
    c.sec = d + h + 24 + opt;
    if ((size_t)(c.sec - d) + 40 * (size_t)c.nsec > size) return -1;
    c.rva = rd32(d + h + 24 + 96 + 2 * 8);
    root = pe_off(&c, c.rva);
    if (root == (size_t)-1 || root + 16 > size) return -1;
    c.base = root;

    nt = rd16(d + root + 12) + rd16(d + root + 14);
    for (i = 0; i < nt; i++) {
        size_t te = root + 16 + 8 * i, nd;
        ne2pe_id type;
        unsigned nn, j;
        if (te + 8 > size) return -1;
        pe_name(&c, rd32(d + te), &type);
        nd = root + (rd32(d + te + 4) & 0x7FFFFFFFUL);
        if (nd + 16 > size) return -1;
        nn = rd16(d + nd + 12) + rd16(d + nd + 14);
        for (j = 0; j < nn; j++) {
            size_t ne_ = nd + 16 + 8 * j, ld, de, off;
            ne2pe_id name;
            unsigned long rva, sz;
            u8 *copy;
            if (ne_ + 8 > size) return -1;
            pe_name(&c, rd32(d + ne_), &name);
            ld = root + (rd32(d + ne_ + 4) & 0x7FFFFFFFUL);
            if (ld + 24 > size) return -1;
            de = root + (rd32(d + ld + 16 + 4) & 0x7FFFFFFFUL);   /* first language */
            if (de + 16 > size) return -1;
            rva = rd32(d + de); sz = rd32(d + de + 4);
            off = pe_off(&c, rva);
            if (off == (size_t)-1 || off > size || sz > size - off) return -1;
            copy = malloc(sz ? sz : 1);
            if (!copy) return -1;
            memcpy(copy, d + off, sz);
            if (add(L, &type, &name, copy, sz) != 0) { free(copy); return -1; }
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* PE writer                                                           */

static int id_cmp(const ne2pe_id *a, const ne2pe_id *b)
{
    if (a->is_name != b->is_name) return a->is_name ? -1 : 1;  /* names first */
    if (a->is_name) return strcmp(a->name, b->name);
    return (int)a->id - (int)b->id;
}

static const ne2pe_list *g_sort;
static int res_cmp(const void *x, const void *y)
{
    const ne2pe_res *a = &g_sort->r[*(const int *)x], *b = &g_sort->r[*(const int *)y];
    int c = id_cmp(&a->type, &b->type);
    return c ? c : id_cmp(&a->name, &b->name);
}

/* The DOS stub of the original _isres.dll (MS linker 4.20). */
static const u8 DOS_STUB[64] = {
    0x0E,0x1F,0xBA,0x0E,0x00,0xB4,0x09,0xCD,0x21,0xB8,0x01,0x4C,0xCD,0x21,
    'T','h','i','s',' ','p','r','o','g','r','a','m',' ','c','a','n','n','o','t',
    ' ','b','e',' ','r','u','n',' ','i','n',' ','D','O','S',' ','m','o','d','e',
    '.','\r','\r','\n','$',0,0,0,0,0,0,0
};

#define RSRC_RVA   0x1000UL
#define IMAGE_BASE 0x10000000UL
#define LANG_EN_US 0x0409

int ne2pe_write_dll(const ne2pe_list *L, u8 **out, size_t *out_len)
{
    int *ord, i, ntypes = 0, nnamed_t = 0;
    buf r;
    size_t dirs, dataents, strs, strpos, datapos, rsrc_size, rsrc_raw, reloc_raw = 0x200;
    size_t file_len, img_size, reloc_rva;
    u8 *f;

    *out = NULL; *out_len = 0;
    if (L->count <= 0) return -1;
    ord = malloc((size_t)L->count * sizeof *ord);
    if (!ord) return -1;
    for (i = 0; i < L->count; i++) ord[i] = i;
    g_sort = L;
    qsort(ord, (size_t)L->count, sizeof *ord, res_cmp);

    /* count types */
    for (i = 0; i < L->count; i++)
        if (i == 0 || id_cmp(&L->r[ord[i]].type, &L->r[ord[i - 1]].type)) {
            ntypes++;
            if (L->r[ord[i]].type.is_name) nnamed_t++;
        }

    /* sizes: root + per-type dirs + per-resource language dirs */
    dirs = 16 + 8 * (size_t)ntypes;
    for (i = 0; i < L->count; i++) {
        if (i == 0 || id_cmp(&L->r[ord[i]].type, &L->r[ord[i - 1]].type)) {
            int j = i, n = 0;
            while (j < L->count && !id_cmp(&L->r[ord[j]].type, &L->r[ord[i]].type)) { j++; n++; }
            dirs += 16 + 8 * (size_t)n;
        }
    }
    dirs += (16 + 8) * (size_t)L->count;
    dataents = 16 * (size_t)L->count;
    strs = 0;
    for (i = 0; i < L->count; i++) {
        const ne2pe_res *x = &L->r[ord[i]];
        if (x->type.is_name && (i == 0 || id_cmp(&x->type, &L->r[ord[i - 1]].type)))
            strs += 2 + 2 * strlen(x->type.name);
        if (x->name.is_name) strs += 2 + 2 * strlen(x->name.name);
    }

    memset(&r, 0, sizeof r);
    b_put(&r, NULL, dirs + dataents);
    strpos = r.n;
    b_put(&r, NULL, strs);
    b_align(&r, 8);
    datapos = r.n;
    if (r.err) { free(ord); free(r.p); return -1; }

    {
        size_t tdir = 16 + 8 * (size_t)ntypes;     /* next free directory slot */
        size_t de = dirs, sp = strpos, root_slot = 16;
        int t0 = 0;

        b_set16(&r, 12, (unsigned)nnamed_t);
        b_set16(&r, 14, (unsigned)(ntypes - nnamed_t));

        while (t0 < L->count) {
            const ne2pe_id *ty = &L->r[ord[t0]].type;
            int t1 = t0, nn = 0, nnamed = 0, k;
            size_t ndir, lslot;
            while (t1 < L->count && !id_cmp(&L->r[ord[t1]].type, ty)) {
                if (L->r[ord[t1]].name.is_name) nnamed++;
                t1++; nn++;
            }
            /* root entry */
            if (ty->is_name) {
                size_t n = strlen(ty->name), c;
                b_set32(&r, root_slot, 0x80000000UL | (unsigned long)sp);
                b_set16(&r, sp, (unsigned)n);
                for (c = 0; c < n; c++) b_set16(&r, sp + 2 + 2 * c, (u8)ty->name[c]);
                sp += 2 + 2 * n;
            } else {
                b_set32(&r, root_slot, ty->id);
            }
            ndir = tdir;
            b_set32(&r, root_slot + 4, 0x80000000UL | (unsigned long)ndir);
            root_slot += 8;
            b_set16(&r, ndir + 12, (unsigned)nnamed);
            b_set16(&r, ndir + 14, (unsigned)(nn - nnamed));
            tdir += 16 + 8 * (size_t)nn;
            lslot = ndir + 16;

            for (k = t0; k < t1; k++) {
                const ne2pe_res *x = &L->r[ord[k]];
                size_t ldir = tdir;
                if (x->name.is_name) {
                    size_t n = strlen(x->name.name), c;
                    b_set32(&r, lslot, 0x80000000UL | (unsigned long)sp);
                    b_set16(&r, sp, (unsigned)n);
                    for (c = 0; c < n; c++) b_set16(&r, sp + 2 + 2 * c, (u8)x->name.name[c]);
                    sp += 2 + 2 * n;
                } else {
                    b_set32(&r, lslot, x->name.id);
                }
                b_set32(&r, lslot + 4, 0x80000000UL | (unsigned long)ldir);
                lslot += 8;
                tdir += 16 + 8;
                b_set16(&r, ldir + 14, 1);
                b_set32(&r, ldir + 16, LANG_EN_US);
                b_set32(&r, ldir + 20, (unsigned long)de);
                /* data */
                b_align(&r, 8);
                if (r.err) break;
                b_set32(&r, de, (unsigned long)(RSRC_RVA + r.n));
                b_set32(&r, de + 4, (unsigned long)x->size);
                b_put(&r, x->data, x->size);
                de += 16;
            }
            t0 = t1;
        }
    }
    free(ord);
    if (r.err) { free(r.p); return -1; }
    (void)datapos;

    rsrc_size = r.n;
    rsrc_raw  = (rsrc_size + 0x1FF) & ~(size_t)0x1FF;
    reloc_rva = RSRC_RVA + ((rsrc_size + 0xFFF) & ~(size_t)0xFFF);
    img_size  = reloc_rva + 0x1000;
    file_len  = 0x200 + rsrc_raw + reloc_raw;

    f = calloc(1, file_len);
    if (!f) { free(r.p); return -1; }
    {
        buf b;
        b.p = f; b.n = 0; b.cap = file_len; b.err = 0;
        /* DOS header */
        f[0] = 'M'; f[1] = 'Z';
        b_set16(&b, 0x02, 0x90); b_set16(&b, 0x04, 3); b_set16(&b, 0x08, 4);
        b_set16(&b, 0x0C, 0xFFFF); b_set16(&b, 0x10, 0xB8); b_set16(&b, 0x18, 0x40);
        b_set32(&b, 0x3C, 0x80);
        memcpy(f + 0x40, DOS_STUB, sizeof DOS_STUB);
        /* PE header */
        memcpy(f + 0x80, "PE\0\0", 4);
        b_set16(&b, 0x84, 0x14C);                    /* i386 */
        b_set16(&b, 0x86, 2);                        /* sections */
        b_set32(&b, 0x88, 0);                        /* timestamp: deterministic */
        b_set16(&b, 0x94, 0xE0);
        b_set16(&b, 0x96, 0x210E);                   /* DLL, 32-bit, exe, stripped */
        /* optional header at 0x98 */
        b_set16(&b, 0x98, 0x10B);
        f[0x9A] = 4; f[0x9B] = 20;                   /* linker 4.20 */
        b_set32(&b, 0x98 + 8, (unsigned long)(rsrc_raw + reloc_raw));  /* init data */
        b_set32(&b, 0x98 + 20, 0x1000);              /* BaseOfCode */
        b_set32(&b, 0x98 + 24, 0x1000);              /* BaseOfData */
        b_set32(&b, 0x98 + 28, IMAGE_BASE);
        b_set32(&b, 0x98 + 32, 0x1000);
        b_set32(&b, 0x98 + 36, 0x200);
        b_set16(&b, 0x98 + 40, 4);                   /* OS 4.0 */
        b_set16(&b, 0x98 + 48, 4);                   /* subsystem 4.0 */
        b_set32(&b, 0x98 + 56, (unsigned long)img_size);
        b_set32(&b, 0x98 + 60, 0x200);
        b_set16(&b, 0x98 + 68, 2);                   /* GUI */
        b_set32(&b, 0x98 + 72, 0x100000); b_set32(&b, 0x98 + 76, 0x1000);
        b_set32(&b, 0x98 + 80, 0x100000); b_set32(&b, 0x98 + 84, 0x1000);
        b_set32(&b, 0x98 + 92, 16);
        b_set32(&b, 0x98 + 96 + 2 * 8, RSRC_RVA);
        b_set32(&b, 0x98 + 96 + 2 * 8 + 4, (unsigned long)rsrc_size);
        b_set32(&b, 0x98 + 96 + 5 * 8, (unsigned long)reloc_rva);
        b_set32(&b, 0x98 + 96 + 5 * 8 + 4, 8);
        /* section table at 0x178 */
        memcpy(f + 0x178, ".rsrc", 5);
        b_set32(&b, 0x178 + 8,  (unsigned long)rsrc_size);
        b_set32(&b, 0x178 + 12, RSRC_RVA);
        b_set32(&b, 0x178 + 16, (unsigned long)rsrc_raw);
        b_set32(&b, 0x178 + 20, 0x200);
        b_set32(&b, 0x178 + 36, 0x40000040UL);
        memcpy(f + 0x1A0, ".reloc", 6);
        b_set32(&b, 0x1A0 + 8,  0xC);
        b_set32(&b, 0x1A0 + 12, (unsigned long)reloc_rva);
        b_set32(&b, 0x1A0 + 16, (unsigned long)reloc_raw);
        b_set32(&b, 0x1A0 + 20, (unsigned long)(0x200 + rsrc_raw));
        b_set32(&b, 0x1A0 + 36, 0x42000040UL);
        /* bodies */
        memcpy(f + 0x200, r.p, rsrc_size);
        b_set32(&b, 0x200 + rsrc_raw + 4, 8);        /* empty reloc block */
    }
    free(r.p);
    *out = f; *out_len = file_len;
    return 0;
}
