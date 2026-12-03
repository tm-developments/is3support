#include "is3util.h"
#include <string.h>

int is3_ensure_sep(char *dir, size_t cap)
{
    size_t n = strlen(dir);
    if (n == 0) return 1;                   /* original leaves "" alone */
    if (dir[n - 1] == '\\' || dir[n - 1] == '/') return 1;
    if (n + 2 > cap) return 0;
    dir[n]     = '\\';
    dir[n + 1] = '\0';
    return 1;
}

int is3_path_join(char *dst, size_t cap, const char *dir, const char *leaf)
{
    size_t n;
    if (!dst || !cap) return 0;
    n = strlen(dir);
    if (n + 1 > cap) return 0;
    memcpy(dst, dir, n + 1);
    if (!is3_ensure_sep(dst, cap)) return 0;
    n = strlen(dst);
    if (n + strlen(leaf) + 1 > cap) return 0;
    memcpy(dst + n, leaf, strlen(leaf) + 1);
    return 1;
}

int is3_quote_if_spaces(char *s, size_t cap)
{
    size_t n, i;
    int has_space = 0;

    if (!s) return 0;
    if (s[0] == '"') return 1;              /* already quoted */

    for (n = 0; s[n]; n++)
        if (s[n] == ' ') has_space = 1;
    if (!has_space) return 1;               /* nothing to do */

    if (n + 3 > cap) return 0;              /* two quotes + NUL */
    for (i = n; i > 0; i--) s[i] = s[i - 1];
    s[0] = '"';
    s[n + 1] = '"';
    s[n + 2] = '\0';
    return 1;
}

static int blank(char c) { return c == ' ' || c == '\t'; }

static int lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c;
}

/* Length of the prefix of cmd that equals name[0..n-1] and is followed by
 * a blank or the end; 0 if none. */
static size_t name_prefix(const char *cmd, const char *name, size_t n)
{
    size_t i;
    int a, b;

    if (n == 0) return 0;
    for (i = 0; i < n; i++) {
        a = lower(cmd[i]);
        b = lower(name[i]);
        if (a == '/') a = '\\';
        if (b == '/') b = '\\';
        if (a == '\0' || a != b) return 0;
    }
    return (cmd[n] == '\0' || blank(cmd[n])) ? n : 0;
}

const char *is3_skip_argv0(const char *cmd, const char *const *self,
                           int nself)
{
    const char *p = cmd;
    int k;

    if (!p) return p;
    if (*p == '"') {
        p++;
        while (*p && *p != '"') p++;
        if (*p == '"') p++;
    } else {
        size_t skip = 0, n;
        for (k = 0; k < nself && !skip; k++) {
            if (!self || !self[k]) continue;
            n = strlen(self[k]);
            skip = name_prefix(p, self[k], n);
            if (!skip && n > 4 && self[k][n - 4] == '.' &&
                lower(self[k][n - 3]) == 'e' && lower(self[k][n - 2]) == 'x' &&
                lower(self[k][n - 1]) == 'e')
                skip = name_prefix(p, self[k], n - 4);
        }
        if (skip) p += skip;
        else while (*p && !blank(*p)) p++;
    }
    while (blank(*p)) p++;
    return p;
}

int is3_pkg_switch_file(const char *args, char *file, size_t cap)
{
    const char *name = IS3_PKG_SWITCH;
    size_t nlen = strlen(name), i, vlen;
    const char *p, *v, *end;
    char delim;

    if (file && cap) file[0] = '\0';
    if (!args || !file || !cap) return 0;
    p = args;
    while (blank(*p)) p++;
    if (*p != '-' && *p != '/') return 0;
    for (i = 0; i < nlen; i++)
        if (lower(p[1 + i]) != name[i]) return 0;
    v = p + 1 + nlen;
    delim = 0;
    if (*v == '"') delim = *v++;
    end = v;
    while (*end && (delim ? *end != delim : !blank(*end))) end++;
    vlen = (size_t)(end - v);
    if (!vlen || v[vlen - 1] == '\\' || v[vlen - 1] == '/' || vlen + 1 > cap) return 0;
    memcpy(file, v, vlen);
    file[vlen] = '\0';
    return 1;
}

int is3_take_pkg_switch(char *args, char *dir, size_t cap)
{
    const char *name = IS3_PKG_SWITCH;
    size_t nlen = strlen(name), i, vlen, keep;
    char *p, *v, *end, *rest;
    char delim;
    int ok;

    if (dir && cap) dir[0] = '\0';
    if (!args) return 0;

    p = args;
    while (blank(*p)) p++;
    if (*p != '-' && *p != '/') return 0;
    for (i = 0; i < nlen; i++)
        if (lower(p[1 + i]) != name[i]) return 0;
    v = p + 1 + nlen;

    /* The value: quoted, or up to the next blank. */
    delim = 0;
    if (*v == '"') delim = *v++;
    end = v;
    while (*end && (delim ? *end != delim : !blank(*end))) end++;
    vlen = (size_t)(end - v);
    rest = (delim && *end == delim) ? end + 1 : end;
    while (blank(*rest)) rest++;

    /* Directory part: through the last separator. */
    keep = vlen;
    while (keep > 0 && v[keep - 1] != '\\' &&v[keep - 1] != '/') keep--;

    ok = keep > 0 && dir && keep + 1 <= cap;
    if (ok) {
        memcpy(dir, v, keep);
        dir[keep] = '\0';
    }

    /* Remove the token (and leading blanks) from args. */
    memmove(args, rest, strlen(rest) + 1);
    return ok ? 1 : -1;
}
