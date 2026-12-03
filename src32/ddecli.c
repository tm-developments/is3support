/* ddecli.c -- a DDE client that does not wait on windows that do not
 * answer.  PORT DEVIATION (owner field report 2026-11-15).  See ddecli.h.
 *
 * Protocol references: the DDE message set (WM_DDE_INITIATE .. _POKE),
 * PackDDElParam / UnpackDDElParam / FreeDDElParam for the packed
 * messages (ACK, DATA, POKE), atom ownership as in the Windows SDK's
 * "Dynamic Data Exchange" rules (the receiver deletes the atoms it gets;
 * a client deletes the atoms of the ACKs answering its INITIATE). */
#include <windows.h>
#include <ddeml.h>
#include <dde.h>
#include <stddef.h>
#include <string.h>
#include "ddecli.h"

#define MAG_HSZ  0x5A534849u   /* "IHSZ" */
#define MAG_DATA 0x41544144u   /* "DATA" */
#define MAG_CONV 0x564E4F43u   /* "CONV" */

typedef struct { DWORD magic; LONG refs; char s[1]; } hsz_t;
typedef struct { DWORD magic; DWORD cb; BYTE b[1]; } data_t;
typedef struct conv_s {
    DWORD magic;
    struct conv_s *next;
    HWND client, server;
    int initiating, dead;
} conv_t;

static CRITICAL_SECTION s_cs;
static volatile LONG s_cs_state;          /* 0 none, 1 initializing, 2 ready */
static DWORD  s_inst_next = 0x49530001u;
static UINT   s_err;
static conv_t *s_convs;
static ATOM   s_class;

#define MAX_SLOW 64
static HWND s_slow[MAX_SLOW];
static int  s_nslow;

static void lock(void)
{
    if (s_cs_state != 2) {
        if (InterlockedCompareExchange(&s_cs_state, 1, 0) == 0) {
            InitializeCriticalSection(&s_cs);
            InterlockedExchange(&s_cs_state, 2);
        } else {
            while (s_cs_state != 2) Sleep(0);
        }
    }
    EnterCriticalSection(&s_cs);
}
static void unlock(void) { LeaveCriticalSection(&s_cs); }

/* ---- handles ---------------------------------------------------------- */

static int ours(const void *p, DWORD magic)
{
    MEMORY_BASIC_INFORMATION mi;
    if ((ULONG_PTR)p < 0x10000) return 0;
    if (!VirtualQuery(p, &mi, sizeof mi) || mi.State != MEM_COMMIT) return 0;
    return *(const DWORD *)p == magic;
}

static const char *hsz_str(HSZ h)
{
    return ours(h, MAG_HSZ) ? ((const hsz_t *)(void *)h)->s : NULL;
}

static data_t *data_new(const void *p, DWORD cb)
{
    data_t *d = (data_t *)HeapAlloc(GetProcessHeap(), 0, offsetof(data_t, b) + cb + 1);
    if (!d) return NULL;
    d->magic = MAG_DATA;
    d->cb = cb;
    if (cb && p) memcpy(d->b, p, cb);
    d->b[cb] = 0;
    return d;
}

static conv_t *conv_of(HCONV h)
{
    conv_t *c = (conv_t *)(void *)h;
    return ours(c, MAG_CONV) ? c : NULL;
}

/* ---- slow windows ------------------------------------------------------ */

static int is_slow(HWND w)
{
    int i, r = 0;
    lock();
    for (i = 0; i < s_nslow; i++) if (s_slow[i] == w) { r = 1; break; }
    unlock();
    return r;
}

static void set_slow(HWND w, int slow)
{
    int i;
    lock();
    for (i = 0; i < s_nslow; i++)
        if (s_slow[i] == w) {
            if (!slow) s_slow[i] = s_slow[--s_nslow];
            unlock();
            return;
        }
    if (slow) {
        if (s_nslow == MAX_SLOW) memmove(s_slow, s_slow + 1, (MAX_SLOW - 1) * sizeof s_slow[0]), s_nslow--;
        s_slow[s_nslow++] = w;
    }
    unlock();
}

void ddecli_reset(void) { lock(); s_nslow = 0; unlock(); }
int ddecli_slow_count(void) { int n; lock(); n = s_nslow; unlock(); return n; }

/* ---- the client window ------------------------------------------------- */

/* A DDE message for the client window that is not the one awaited:
 * release what it carries. */
static void free_stray(conv_t *c, UINT m, WPARAM w, LPARAM l)
{
    UINT_PTR lo, hi;
    switch (m) {
    case WM_DDE_ACK:
        if (UnpackDDElParam(m, l, &lo, &hi)) FreeDDElParam(m, l);
        break;
    case WM_DDE_DATA:
        if (UnpackDDElParam(m, l, &lo, &hi)) {
            HGLOBAL hd = (HGLOBAL)lo;
            DDEDATA *p = hd ? (DDEDATA *)GlobalLock(hd) : NULL;
            int rel = p ? p->fRelease : 0;
            if (p) GlobalUnlock(hd);
            if (rel) GlobalFree(hd);
            if (hi) GlobalDeleteAtom((ATOM)hi);
            FreeDDElParam(m, l);
        }
        break;
    case WM_DDE_TERMINATE:
        if (c && (HWND)w == c->server && !c->dead) {
            c->dead = 1;
            PostMessageA(c->server, WM_DDE_TERMINATE, (WPARAM)c->client, 0);
        }
        break;
    default:
        break;
    }
}

static LRESULT CALLBACK cli_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    conv_t *c = (conv_t *)GetWindowLongPtrA(h, GWLP_USERDATA);
    if (m == WM_DDE_ACK && InSendMessage()) {
        /* A server answering WM_DDE_INITIATE: its atoms are ours to
         * delete; the first server is the conversation, others end. */
        ATOM a1 = LOWORD(l), a2 = HIWORD(l);
        if (a1) GlobalDeleteAtom(a1);
        if (a2) GlobalDeleteAtom(a2);
        if (c && c->initiating && !c->server) c->server = (HWND)w;
        else PostMessageA((HWND)w, WM_DDE_TERMINATE, (WPARAM)h, 0);
        return 0;
    }
    if (m >= WM_DDE_FIRST && m <= WM_DDE_LAST && m != WM_DDE_INITIATE) {
        free_stray(c, m, w, l);           /* dispatched by someone else's loop */
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

static HWND client_new(conv_t *c)
{
    HWND h;
    if (!s_class) {
        WNDCLASSA wc;
        memset(&wc, 0, sizeof wc);
        wc.lpfnWndProc = cli_proc;
        wc.hInstance = GetModuleHandleA(NULL);
        wc.lpszClassName = "IS3DdeClient";
        s_class = RegisterClassA(&wc);
        if (!s_class && GetLastError() == ERROR_CLASS_ALREADY_EXISTS) s_class = 1;
        if (!s_class) return NULL;
    }
    h = CreateWindowExA(0, "IS3DdeClient", "", WS_POPUP, 0, 0, 0, 0,
                        NULL, NULL, GetModuleHandleA(NULL), NULL);
    if (h) SetWindowLongPtrA(h, GWLP_USERDATA, (LONG_PTR)c);
    return h;
}

/* Wait up to ms for a DDE message from the server to the client window;
 * others are released.  1 with *out filled, 0 on timeout. */
static int wait_msg(conv_t *c, DWORD ms, MSG *out)
{
    DWORD t0 = GetTickCount();
    for (;;) {
        MSG m;
        DWORD el, t1, r;
        while (PeekMessageA(&m, c->client, WM_DDE_FIRST, WM_DDE_LAST, PM_REMOVE)) {
            if ((HWND)m.wParam == c->server) { *out = m; return 1; }
            free_stray(c, m.message, m.wParam, m.lParam);
        }
        el = GetTickCount() - t0;
        if (el >= ms) return 0;
        t1 = GetTickCount();
        r = MsgWaitForMultipleObjects(0, NULL, FALSE, ms - el, QS_POSTMESSAGE | QS_SENDMESSAGE);
        if (r == WAIT_OBJECT_0 && GetTickCount() == t1) Sleep(1);  /* other queued input */
    }
}

/* ---- connect ------------------------------------------------------------ */

typedef struct { HWND *v; int n, cap; } wlist_t;

static BOOL CALLBACK collect(HWND w, LPARAM p)
{
    wlist_t *l = (wlist_t *)p;
    if (l->n == l->cap) {
        int cap = l->cap ? l->cap * 2 : 256;
        HWND *v = (HWND *)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)cap * sizeof *v);
        if (!v) return FALSE;
        if (l->v) { memcpy(v, l->v, (size_t)l->n * sizeof *v); HeapFree(GetProcessHeap(), 0, l->v); }
        l->v = v;
        l->cap = cap;
    }
    l->v[l->n++] = w;
    return TRUE;
}

/* 1: answered (whether or not it is a server); 0: timed out / hung;
 * -1: the window is gone. */
static int try_one(conv_t *c, HWND w, ATOM svc, ATOM top, UINT ms)
{
    DWORD_PTR r = 0;
    SetLastError(0);
    if (SendMessageTimeoutA(w, WM_DDE_INITIATE, (WPARAM)c->client, MAKELPARAM(svc, top),
                            SMTO_NORMAL | SMTO_ABORTIFHUNG, ms, &r))
        return 1;
    return (!IsWindow(w) || GetLastError() == ERROR_INVALID_WINDOW_HANDLE) ? -1 : 0;
}

static void initiate(conv_t *c, ATOM svc, ATOM top)
{
    wlist_t all = { NULL, 0, 0 }, later = { NULL, 0, 0 };
    int i;

    EnumWindows(collect, (LPARAM)&all);           /* the broadcast's order */
    c->initiating = 1;
    for (i = 0; i < all.n && !c->server; i++) {
        HWND w = all.v[i];
        int r;
        if (w == c->client) continue;
        if (is_slow(w)) { collect(w, (LPARAM)&later); continue; }
        r = try_one(c, w, svc, top, DDECLI_FIRST_MS);
        if (r == 0) { set_slow(w, 1); collect(w, (LPARAM)&later); }
    }
    if (!c->server && later.n) {                  /* a busy server's second chance */
        DWORD t0 = GetTickCount();
        for (i = 0; i < later.n && !c->server; i++) {
            DWORD el = GetTickCount() - t0;
            int r;
            if (el >= DDECLI_RETRY_TOTAL_MS) break;
            if (!IsWindow(later.v[i])) { set_slow(later.v[i], 0); continue; }
            r = try_one(c, later.v[i], svc, top,
                        DDECLI_RETRY_MS < DDECLI_RETRY_TOTAL_MS - el ? DDECLI_RETRY_MS
                                                                     : DDECLI_RETRY_TOTAL_MS - el);
            if (r != 0) set_slow(later.v[i], 0);
        }
    }
    c->initiating = 0;
    if (all.v) HeapFree(GetProcessHeap(), 0, all.v);
    if (later.v) HeapFree(GetProcessHeap(), 0, later.v);
}

static void conv_free(conv_t *c)
{
    conv_t **pp;
    lock();
    for (pp = &s_convs; *pp; pp = &(*pp)->next)
        if (*pp == c) { *pp = c->next; break; }
    unlock();
    if (c->client) DestroyWindow(c->client);
    c->magic = 0;
    HeapFree(GetProcessHeap(), 0, c);
}

static HCONV WINAPI my_DdeConnect(DWORD inst, HSZ svc, HSZ topic, PCONVCONTEXT cc)
{
    conv_t *c;
    ATOM a1 = 0, a2 = 0;
    const char *s1 = svc ? hsz_str(svc) : NULL, *s2 = topic ? hsz_str(topic) : NULL;
    (void)cc;
    if (!inst) { s_err = DMLERR_DLL_NOT_INITIALIZED; return NULL; }
    if ((svc && !s1) || (topic && !s2)) { s_err = DMLERR_INVALIDPARAMETER; return NULL; }
    c = (conv_t *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *c);
    if (!c) { s_err = DMLERR_MEMORY_ERROR; return NULL; }
    c->magic = MAG_CONV;
    c->client = client_new(c);
    if (!c->client) { HeapFree(GetProcessHeap(), 0, c); s_err = DMLERR_SYS_ERROR; return NULL; }
    if (s1) a1 = GlobalAddAtomA(s1);
    if (s2) a2 = GlobalAddAtomA(s2);
    initiate(c, a1, a2);
    if (a1) GlobalDeleteAtom(a1);
    if (a2) GlobalDeleteAtom(a2);
    if (!c->server) {
        conv_free(c);
        s_err = DMLERR_NO_CONV_ESTABLISHED;
        return NULL;
    }
    lock();
    c->next = s_convs;
    s_convs = c;
    unlock();
    return (HCONV)(void *)c;
}

static BOOL WINAPI my_DdeDisconnect(HCONV h)
{
    conv_t *c = conv_of(h);
    MSG m;
    if (!c) { s_err = DMLERR_INVALIDPARAMETER; return FALSE; }
    if (!c->dead && IsWindow(c->server)
        && PostMessageA(c->server, WM_DDE_TERMINATE, (WPARAM)c->client, 0)) {
        DWORD t0 = GetTickCount();
        while (GetTickCount() - t0 < 1000 && wait_msg(c, 1000 - (GetTickCount() - t0), &m)) {
            if (m.message == WM_DDE_TERMINATE) break;
            free_stray(c, m.message, m.wParam, m.lParam);
        }
    }
    conv_free(c);
    return TRUE;
}

/* ---- transactions ------------------------------------------------------- */

/* Wait for the server's answer to a posted request: 1 with *m, 0 on
 * timeout (s_err = tmo_err), -1 when the server ended the conversation. */
static int await(conv_t *c, DWORD ms, MSG *m, UINT tmo_err)
{
    for (;;) {
        if (!wait_msg(c, ms, m)) { s_err = tmo_err; return 0; }
        if (m->message == WM_DDE_TERMINATE) {
            free_stray(c, m->message, m->wParam, m->lParam);
            s_err = DMLERR_SERVER_DIED;
            return -1;
        }
        return 1;
    }
}

static UINT nack_err(UINT_PTR status)
{
    return (status & 0x4000) ? DMLERR_BUSY : DMLERR_NOTPROCESSED;
}

static HDDEDATA do_execute(conv_t *c, const BYTE *p, DWORD cb, DWORD tmo, LPDWORD res)
{
    HGLOBAL hc = GlobalAlloc(GMEM_MOVEABLE | GMEM_DDESHARE, cb ? cb : 1);
    BYTE *q;
    MSG m;
    UINT_PTR lo, hi;
    if (!hc || !(q = (BYTE *)GlobalLock(hc))) { if (hc) GlobalFree(hc); s_err = DMLERR_MEMORY_ERROR; return NULL; }
    if (cb) memcpy(q, p, cb); else q[0] = 0;
    GlobalUnlock(hc);
    if (!PostMessageA(c->server, WM_DDE_EXECUTE, (WPARAM)c->client, (LPARAM)hc)) {
        GlobalFree(hc);
        s_err = DMLERR_POSTMSG_FAILED;
        return NULL;
    }
    for (;;) {
        int r = await(c, tmo, &m, DMLERR_EXECACKTIMEOUT);
        if (r <= 0) return NULL;          /* hc stays with the server */
        if (m.message != WM_DDE_ACK) { free_stray(c, m.message, m.wParam, m.lParam); continue; }
        if (!UnpackDDElParam(WM_DDE_ACK, m.lParam, &lo, &hi)) { s_err = DMLERR_SYS_ERROR; return NULL; }
        FreeDDElParam(WM_DDE_ACK, m.lParam);
        if (hi) GlobalFree((HGLOBAL)hi);  /* the command block comes back */
        if (res) *res = (DWORD)lo;
        if (lo & 0x8000) return (HDDEDATA)TRUE;
        s_err = nack_err(lo);
        return NULL;
    }
}

static HDDEDATA do_request(conv_t *c, const char *item, UINT fmt, DWORD tmo, LPDWORD res)
{
    ATOM a = GlobalAddAtomA(item ? item : "");
    MSG m;
    UINT_PTR lo, hi;
    if (!PostMessageA(c->server, WM_DDE_REQUEST, (WPARAM)c->client, MAKELPARAM(fmt, a))) {
        if (a) GlobalDeleteAtom(a);
        s_err = DMLERR_POSTMSG_FAILED;
        return NULL;
    }
    for (;;) {
        int r = await(c, tmo, &m, DMLERR_DATAACKTIMEOUT);
        if (r <= 0) return NULL;
        if (m.message == WM_DDE_ACK) {    /* refused */
            if (UnpackDDElParam(WM_DDE_ACK, m.lParam, &lo, &hi)) {
                FreeDDElParam(WM_DDE_ACK, m.lParam);
                if (hi) GlobalDeleteAtom((ATOM)hi);
                if (res) *res = (DWORD)lo;
                s_err = nack_err(lo);
            } else s_err = DMLERR_NOTPROCESSED;
            return NULL;
        }
        if (m.message != WM_DDE_DATA) { free_stray(c, m.message, m.wParam, m.lParam); continue; }
        if (!UnpackDDElParam(WM_DDE_DATA, m.lParam, &lo, &hi)) { s_err = DMLERR_SYS_ERROR; return NULL; }
        FreeDDElParam(WM_DDE_DATA, m.lParam);
        {
            HGLOBAL hd = (HGLOBAL)lo;
            DDEDATA *p = hd ? (DDEDATA *)GlobalLock(hd) : NULL;
            data_t *d = NULL;
            int rel = 0, ackreq = 0;
            if (p) {
                SIZE_T sz = GlobalSize(hd);
                DWORD n = sz > offsetof(DDEDATA, Value) ? (DWORD)(sz - offsetof(DDEDATA, Value)) : 0;
                d = data_new(p->Value, n);
                rel = p->fRelease;
                ackreq = p->fAckReq;
                GlobalUnlock(hd);
            }
            if (ackreq) {
                LPARAM al = PackDDElParam(WM_DDE_ACK, 0x8000, hi);
                if (!PostMessageA(c->server, WM_DDE_ACK, (WPARAM)c->client, al)) {
                    FreeDDElParam(WM_DDE_ACK, al);
                    if (hi) GlobalDeleteAtom((ATOM)hi);
                }
            } else if (hi) GlobalDeleteAtom((ATOM)hi);
            if (rel && hd) GlobalFree(hd);
            if (res) *res = 0;
            if (!d) s_err = DMLERR_MEMORY_ERROR;
            return (HDDEDATA)(void *)d;
        }
    }
}

static HDDEDATA do_poke(conv_t *c, const char *item, UINT fmt, const BYTE *p, DWORD cb,
                        DWORD tmo, LPDWORD res)
{
    HGLOBAL hp = GlobalAlloc(GMEM_MOVEABLE | GMEM_DDESHARE, offsetof(DDEPOKE, Value) + cb + 1);
    DDEPOKE *q;
    ATOM a;
    LPARAM l;
    MSG m;
    UINT_PTR lo, hi;
    if (!hp || !(q = (DDEPOKE *)GlobalLock(hp))) { if (hp) GlobalFree(hp); s_err = DMLERR_MEMORY_ERROR; return NULL; }
    memset(q, 0, offsetof(DDEPOKE, Value));
    q->fRelease = 1;
    q->cfFormat = (short)fmt;
    if (cb) memcpy(q->Value, p, cb);
    GlobalUnlock(hp);
    a = GlobalAddAtomA(item ? item : "");
    l = PackDDElParam(WM_DDE_POKE, (UINT_PTR)hp, a);
    if (!PostMessageA(c->server, WM_DDE_POKE, (WPARAM)c->client, l)) {
        FreeDDElParam(WM_DDE_POKE, l);
        GlobalFree(hp);
        if (a) GlobalDeleteAtom(a);
        s_err = DMLERR_POSTMSG_FAILED;
        return NULL;
    }
    for (;;) {
        int r = await(c, tmo, &m, DMLERR_POKEACKTIMEOUT);
        if (r <= 0) return NULL;
        if (m.message != WM_DDE_ACK) { free_stray(c, m.message, m.wParam, m.lParam); continue; }
        if (!UnpackDDElParam(WM_DDE_ACK, m.lParam, &lo, &hi)) { s_err = DMLERR_SYS_ERROR; return NULL; }
        FreeDDElParam(WM_DDE_ACK, m.lParam);
        if (hi) GlobalDeleteAtom((ATOM)hi);
        if (res) *res = (DWORD)lo;
        if (lo & 0x8000) return (HDDEDATA)TRUE;
        GlobalFree(hp);                   /* refused: still ours */
        s_err = nack_err(lo);
        return NULL;
    }
}

static HDDEDATA WINAPI my_DdeClientTransaction(LPBYTE p, DWORD cb, HCONV h, HSZ item,
                                               UINT fmt, UINT type, DWORD tmo, LPDWORD res)
{
    conv_t *c = conv_of(h);
    const BYTE *data = p;
    DWORD n = cb;
    if (res) *res = 0;
    if (!c) { s_err = DMLERR_INVALIDPARAMETER; return NULL; }
    if (c->dead) { s_err = DMLERR_SERVER_DIED; return NULL; }
    if (tmo == TIMEOUT_ASYNC) { s_err = DMLERR_INVALIDPARAMETER; return NULL; }
    if (p && cb == (DWORD)-1) {           /* p is a data handle */
        const data_t *d = (const data_t *)(void *)p;
        if (!ours(d, MAG_DATA)) { s_err = DMLERR_INVALIDPARAMETER; return NULL; }
        data = d->b;
        n = d->cb;
    }
    switch (type) {
    case XTYP_EXECUTE: return do_execute(c, data, data ? n : 0, tmo, res);
    case XTYP_REQUEST: return do_request(c, hsz_str(item), fmt, tmo, res);
    case XTYP_POKE:    return do_poke(c, hsz_str(item), fmt, data, data ? n : 0, tmo, res);
    default:           s_err = DMLERR_INVALIDPARAMETER; return NULL;
    }
}

/* ---- instance, strings, data ---------------------------------------------- */

static UINT WINAPI my_DdeInitializeA(LPDWORD pid, PFNCALLBACK cb, DWORD cmd, DWORD res)
{
    (void)cb; (void)cmd; (void)res;
    if (!pid) return DMLERR_INVALIDPARAMETER;
    if (*pid) return DMLERR_NO_ERROR;     /* reinitialization */
    lock();
    *pid = s_inst_next++;
    unlock();
    return DMLERR_NO_ERROR;
}

static BOOL WINAPI my_DdeUninitialize(DWORD inst)
{
    (void)inst;
    for (;;) {
        conv_t *c;
        lock();
        c = s_convs;
        unlock();
        if (!c) break;
        my_DdeDisconnect((HCONV)(void *)c);
    }
    return TRUE;
}

static UINT WINAPI my_DdeGetLastError(DWORD inst)
{
    UINT e = s_err;
    (void)inst;
    s_err = DMLERR_NO_ERROR;
    return e;
}

static HSZ WINAPI my_DdeCreateStringHandleA(DWORD inst, LPCSTR s, int cp)
{
    size_t n;
    hsz_t *h;
    (void)inst; (void)cp;
    if (!s || !*s) return NULL;
    n = strlen(s);
    h = (hsz_t *)HeapAlloc(GetProcessHeap(), 0, offsetof(hsz_t, s) + n + 1);
    if (!h) { s_err = DMLERR_MEMORY_ERROR; return NULL; }
    h->magic = MAG_HSZ;
    h->refs = 1;
    memcpy(h->s, s, n + 1);
    return (HSZ)(void *)h;
}

static BOOL WINAPI my_DdeFreeStringHandle(DWORD inst, HSZ h)
{
    hsz_t *s = (hsz_t *)(void *)h;
    (void)inst;
    if (!ours(s, MAG_HSZ)) return FALSE;
    if (InterlockedDecrement(&s->refs) == 0) { s->magic = 0; HeapFree(GetProcessHeap(), 0, s); }
    return TRUE;
}

static BOOL WINAPI my_DdeKeepStringHandle(DWORD inst, HSZ h)
{
    hsz_t *s = (hsz_t *)(void *)h;
    (void)inst;
    if (!ours(s, MAG_HSZ)) return FALSE;
    InterlockedIncrement(&s->refs);
    return TRUE;
}

static DWORD WINAPI my_DdeQueryStringA(DWORD inst, HSZ h, LPSTR p, DWORD cch, int cp)
{
    const char *s = hsz_str(h);
    DWORD n;
    (void)inst; (void)cp;
    if (!s) return 0;
    n = (DWORD)strlen(s);
    if (!p) return n;
    if (!cch) return 0;
    if (n > cch - 1) n = cch - 1;
    memcpy(p, s, n);
    p[n] = 0;
    return n;
}

static int WINAPI my_DdeCmpStringHandles(HSZ a, HSZ b)
{
    const char *s = a ? hsz_str(a) : NULL, *t = b ? hsz_str(b) : NULL;
    int r;
    if (!s || !t) return s == t ? 0 : (s ? 1 : -1);
    r = lstrcmpiA(s, t);
    return r < 0 ? -1 : r > 0;
}

static DWORD WINAPI my_DdeGetData(HDDEDATA h, LPBYTE p, DWORD cb, DWORD off)
{
    const data_t *d = (const data_t *)(void *)h;
    DWORD avail;
    if (!ours(d, MAG_DATA)) { s_err = DMLERR_INVALIDPARAMETER; return 0; }
    if (off > d->cb) return 0;
    avail = d->cb - off;
    if (!p) return avail;
    if (cb < avail) avail = cb;
    memcpy(p, d->b + off, avail);
    return avail;
}

static LPBYTE WINAPI my_DdeAccessData(HDDEDATA h, LPDWORD pcb)
{
    data_t *d = (data_t *)(void *)h;
    if (!ours(d, MAG_DATA)) { s_err = DMLERR_INVALIDPARAMETER; return NULL; }
    if (pcb) *pcb = d->cb;
    return d->b;
}

static BOOL WINAPI my_DdeUnaccessData(HDDEDATA h)
{
    return ours((const void *)h, MAG_DATA);
}

static BOOL WINAPI my_DdeFreeDataHandle(HDDEDATA h)
{
    data_t *d = (data_t *)(void *)h;
    if (!ours(d, MAG_DATA)) return FALSE;
    d->magic = 0;
    HeapFree(GetProcessHeap(), 0, d);
    return TRUE;
}

/* ---- import gate and hook table ---------------------------------------- */

typedef void (*anyfn)(void);
static const struct { const char *name; FARPROC fn; } s_impl[] = {
    { "DdeInitializeA",         (FARPROC)(anyfn)my_DdeInitializeA },
    { "DdeUninitialize",        (FARPROC)(anyfn)my_DdeUninitialize },
    { "DdeGetLastError",        (FARPROC)(anyfn)my_DdeGetLastError },
    { "DdeCreateStringHandleA", (FARPROC)(anyfn)my_DdeCreateStringHandleA },
    { "DdeFreeStringHandle",    (FARPROC)(anyfn)my_DdeFreeStringHandle },
    { "DdeKeepStringHandle",    (FARPROC)(anyfn)my_DdeKeepStringHandle },
    { "DdeQueryStringA",        (FARPROC)(anyfn)my_DdeQueryStringA },
    { "DdeCmpStringHandles",    (FARPROC)(anyfn)my_DdeCmpStringHandles },
    { "DdeConnect",             (FARPROC)(anyfn)my_DdeConnect },
    { "DdeDisconnect",          (FARPROC)(anyfn)my_DdeDisconnect },
    { "DdeClientTransaction",   (FARPROC)(anyfn)my_DdeClientTransaction },
    { "DdeGetData",             (FARPROC)(anyfn)my_DdeGetData },
    { "DdeAccessData",          (FARPROC)(anyfn)my_DdeAccessData },
    { "DdeUnaccessData",        (FARPROC)(anyfn)my_DdeUnaccessData },
    { "DdeFreeDataHandle",      (FARPROC)(anyfn)my_DdeFreeDataHandle },
};

/* Every DDEML export of user32, for imports bound without a name table. */
static const char *const s_ddeml[] = {
    "DdeAbandonTransaction", "DdeAccessData", "DdeAddData", "DdeClientTransaction",
    "DdeCmpStringHandles", "DdeConnect", "DdeConnectList", "DdeCreateDataHandle",
    "DdeCreateStringHandleA", "DdeCreateStringHandleW", "DdeDisconnect",
    "DdeDisconnectList", "DdeEnableCallback", "DdeFreeDataHandle",
    "DdeFreeStringHandle", "DdeGetData", "DdeGetLastError", "DdeImpersonateClient",
    "DdeInitializeA", "DdeInitializeW", "DdeKeepStringHandle", "DdeNameService",
    "DdePostAdvise", "DdeQueryConvInfo", "DdeQueryNextServer", "DdeQueryStringA",
    "DdeQueryStringW", "DdeReconnect", "DdeSetQualityOfService", "DdeSetUserHandle",
    "DdeUnaccessData", "DdeUninitialize",
};

FARPROC ddecli_hook_for(const char *name)
{
    size_t i;
    for (i = 0; i < sizeof s_impl / sizeof s_impl[0]; i++)
        if (!lstrcmpA(name, s_impl[i].name)) return s_impl[i].fn;
    return NULL;
}

/* 0 unsupported DDEML import, 1 supported, 2 DdeConnect, -1 not DDEML. */
static int classify(const char *name)
{
    if (strncmp(name, "Dde", 3)) return -1;
    if (!ddecli_hook_for(name)) return 0;
    return lstrcmpA(name, "DdeConnect") ? 1 : 2;
}

int ddecli_module_ok(HMODULE m)
{
    BYTE *base = (BYTE *)m;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)(void *)base;
    IMAGE_NT_HEADERS *nt;
    IMAGE_DATA_DIRECTORY *dd;
    IMAGE_IMPORT_DESCRIPTOR *imp;
    HMODULE u32 = GetModuleHandleA("user32.dll");
    int connect = 0;

    if (!m || !u32 || dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    nt = (IMAGE_NT_HEADERS *)(void *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;
    dd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dd->VirtualAddress || !dd->Size) return 0;
    for (imp = (IMAGE_IMPORT_DESCRIPTOR *)(void *)(base + dd->VirtualAddress); imp->Name; imp++) {
        IMAGE_THUNK_DATA *iat, *names;
        if (lstrcmpiA((const char *)(base + imp->Name), "user32.dll")) continue;
        iat   = (IMAGE_THUNK_DATA *)(void *)(base + imp->FirstThunk);
        names = imp->OriginalFirstThunk
              ? (IMAGE_THUNK_DATA *)(void *)(base + imp->OriginalFirstThunk) : NULL;
        for (; iat->u1.Function; iat++, names = names ? names + 1 : NULL) {
            int k = -1;
            if (names && !IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) {
                IMAGE_IMPORT_BY_NAME *ibn =
                    (IMAGE_IMPORT_BY_NAME *)(void *)(base + names->u1.AddressOfData);
                k = classify((const char *)ibn->Name);
            } else if (names && IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) {
                FARPROC f = (FARPROC)(ULONG_PTR)iat->u1.Function;
                size_t i;
                for (i = 0; i < sizeof s_ddeml / sizeof s_ddeml[0]; i++)
                    if (f == GetProcAddress(u32, s_ddeml[i])) { k = classify(s_ddeml[i]); break; }
            } else {
                FARPROC f = (FARPROC)(ULONG_PTR)iat->u1.Function;
                size_t i;
                for (i = 0; i < sizeof s_ddeml / sizeof s_ddeml[0]; i++)
                    if (f == GetProcAddress(u32, s_ddeml[i])) { k = classify(s_ddeml[i]); break; }
                if (k < 0)                /* already ours from an earlier patch */
                    for (i = 0; i < sizeof s_impl / sizeof s_impl[0]; i++)
                        if (f == s_impl[i].fn) { k = classify(s_impl[i].name); break; }
            }
            if (k == 0) return 0;
            if (k == 2) connect = 1;
        }
    }
    return connect;
}
