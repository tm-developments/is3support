/* lzwserv.c -- 32-bit replacement for the engine's LZWSERV.EXE.
 *
 * Every _INST32I.EX_ carries LZWSERV.EXE ("Lzw Server Exe" 2.0.050.0,
 * Stirling 1993), a 16-bit NE program.  The 32-bit engine itself starts
 * it, as <tempdir>\_INZ0432._MP <id> /N [/S], to unpack a .Z member that
 * spans disks (FINDINGS "LZWSERV: the disk-spanning server").  64-bit
 * Windows cannot run it, so a spanned install fails mid-copy with
 * "Unsupported 16-Bit Application" and "General file transfer error -32"
 * (field runs 2026-11-12: Abrams, Fontographer).  The launcher writes
 * this program under that name instead.
 *
 * It mirrors the 16-bit server routine by routine; seg1 offsets of the
 * original are given as [xxxx].  The engine side (client) is the same in
 * engines 2.20.908, 3.00.078, 3.00.095 and 3.00.104.
 *
 * Protocol (window messages only; the original crossed 16/32 bits):
 *   server: class "LZWServer", title "LZWServer-<id>" with /N; posts the
 *           registered LZW_SERVER_ACK_SE to HWND_BROADCAST when up.
 *   client: FindWindow, then 0x65C (lParam = client HWND); fields as
 *           0x46F (wParam = field 1..30, lParam = value), strings as
 *           0x471 reset / 0x472|0x473 4-byte chunks / 0x474 end; 0x658 run.
 *   server: same encoding back, 0x65D = "next volume, please",
 *           0x65E = job over; gauge messages 0x6BC/0x6BE/0x6D0/0x6D1 go
 *           straight to engine windows named in the fields.
 *
 * PORT DEVIATIONS (each also in HANDOFF section 5):
 *   - reads stop at the volume's byte limit (field 11) instead of
 *     overshooting by up to one buffer (harmless on real archives, whose
 *     per-volume data are multiples of 4 KB; correct on any others);
 *   - while waiting for the next volume or a resume, it sleeps on its
 *     queue (250 ms) instead of spinning on PeekMessage;
 *   - after the first failed write it stops decoding, where the 16-bit
 *     explode() ignored write_buf's result and ran to the end;
 *   - the compress ("split", field 26 bit 2) path is not ported: such a
 *     job reports -6 at once.  The engines start the server for installs
 *     only with field 26 = 1 or 4.
 * Handles (fields 1, 3, 5, 6, 7, 25) are kept at full width; the 16-bit
 * server held their low words, which WOW widened back to the same HWNDs.
 * Everything sent back is narrowed exactly as the 16-bit server did. */

#include <windows.h>
#include <string.h>
#include "blast.h"
#include "w95box.h"
#include "w95ui.h"

#define MSG_FIELD    0x46F
#define MSG_STRRESET 0x471
#define MSG_STR_SRC  0x472
#define MSG_STR_DST  0x473
#define MSG_STREND   0x474
#define MSG_RUN      0x658
#define MSG_QUIT     0x659
#define MSG_PAUSE    0x65A
#define MSG_RESUME   0x65B
#define MSG_CLIENT   0x65C
#define MSG_NEXTVOL  0x65D      /* to client */
#define MSG_DONE     0x65E      /* to client */
#define MSG_GAUGE_SET 0x6BC     /* to field 6's window  */
#define MSG_GAUGE_GET 0x6BE     /* to field 1's window  */
#define MSG_PCT_FILE  0x6D0     /* to field 7's window  */
#define MSG_PCT_ALL   0x6D1     /* to field 7's window  */

#define ERR_NOMEM   (-6)        /* 0xFFFA */
#define ERR_TARGET  (-3)        /* 0xFFFD */
#define ERR_SOURCE  (-2)        /* 0xFFFE */
#define ERR_GENERAL (-1)
#define ERR_WRITE   (-4)        /* 0xFFFC */
#define ERR_ABORT   (-37)       /* 0xFFDB */
#define ERR_DISK    (-38)       /* 0xFFDA */
#define ERR_INUSE   (-46)       /* 0xFFD2 */
#define PUMP_QUIT   (-40)       /* 0xFFD8 */

#define STRLEN16 0x104

/* Fields as the 16-bit server holds them (its 0x25D-byte block). */
enum { K_HND, K_W16, K_S16, K_B8, K_D32 };
static const unsigned char kind[31] = {
    0,
    K_HND, K_D32, K_HND, K_D32, K_HND, K_HND, K_HND, K_S16,   /* 1-8   */
    K_D32, K_D32, K_D32, K_D32, K_D32, K_D32, K_D32,          /* 9-15  */
    K_W16, K_W16, K_B8,  K_S16, K_S16, K_S16,                 /* 16-21 */
    K_D32, K_S16, K_D32, K_HND, K_S16, K_S16, K_S16,          /* 22-28 */
    K_D32, K_D32                                              /* 29-30 */
};
/* Field numbers the server uses (16-bit offsets in brackets). */
#define F_HGAUGE_GET 1      /* [+00] window asked for the gauge value  */
#define F_HGAUGE_SET 6      /* [+10] window given the gauge value      */
#define F_HPCT       7      /* [+12] window given the percentages      */
#define F_FLAGS      8      /* [+14] 1 new, 2 source open, 4 want volume,
                               0x10 failed, 0x20 done, 0x100 dry run   */
#define F_TOTAL      9      /* [+16] member size: free-space check, % */
#define F_SRCOFS    10      /* [+1A] offset of the data in this volume */
#define F_SRCLIMIT  11      /* [+1E] source bytes, cumulative          */
#define F_DONE      12      /* [+22] source bytes, for 0x6D0           */
#define F_GDIV      13      /* [+26] divisor for the gauge             */
#define F_GACC      14      /* [+2A] source bytes, for the gauge       */
#define F_WRITTEN   15      /* [+2E] bytes written, this volume        */
#define F_ATTR      16      /* [+32] 0x10 = stored, not imploded       */
#define F_GFLAGS    17      /* [+34] 2 = drive the gauge               */
#define F_GLO       19      /* [+37] gauge range                       */
#define F_GHI       20      /* [+39]                                   */
#define F_RESULT    21      /* [+3B]                                   */
#define F_MODE      26      /* [+24B] 2 = split, 1|2 = keep the server */
#define F_ALLACC    29      /* [+251] source bytes, all files          */
#define F_ALLDIV    30      /* [+255]                                  */

typedef struct {
    LONG v[31];
    char src[STRLEN16];     /* [+3D]  */
    char dst[STRLEN16];     /* [+141] */
} job_t;

static LONG narrow(int f, DWORD x)
{
    switch (kind[f]) {
    case K_W16: return (LONG)(x & 0xFFFF);
    case K_S16: return (LONG)(SHORT)(WORD)x;
    case K_B8:  return (LONG)(x & 0xFF);
    default:    return (LONG)x;
    }
}

static DWORD wire(int f, LONG x)
{
    switch (kind[f]) {
    case K_HND: case K_W16: return (DWORD)x & 0xFFFF;
    case K_S16: return (DWORD)(LONG)(SHORT)x;
    case K_B8:  return (DWORD)x & 0xFF;
    default:    return (DWORD)x;
    }
}

/* ---- server state ([DS:xx] of the original) ------------------------- */
static UINT   g_msg_alive, g_msg_ack;   /* [40] [42] */
static job_t  g_job, g_rx;              /* [10] work copy, [14] receive */
static HANDLE g_tgt = INVALID_HANDLE_VALUE, g_src = INVALID_HANDLE_VALUE; /* [18] [1A] */
static int    g_flags;                  /* [1C] */
static int    g_split;                  /* [22] */
static int    g_abort;                  /* [24] */
static int    g_pause;                  /* [26] */
static DWORD  g_rxofs;                  /* [38] */
static int    g_starting = 1;           /* [44] */
static int    g_close = 1;              /* [46] close after the job */
static HWND   g_self;                   /* [BB6] */
static HWND   g_client;                 /* [BC0] */
static char   g_target[STRLEN16];       /* [BC2] */
static DWORD  g_read;                   /* [CC6] source bytes read */
static LONG   g_chunk;                  /* [BB2] */
static int    g_write_failed;           /* port: see the header */

static void report(int code, int success);

/* [1D50] a string to the client: reset, 4-byte chunks, end. */
static int send_string(HWND h, UINT msg, const char *s)
{
    int len = lstrlenA(s), i, n = len / 4;
    if (!IsWindow(h)) return 0;
    SendMessageA(h, MSG_STRRESET, 0, 0);
    for (i = 0; i <= n; i++) {
        int k = (i * 4 <= len - 4) ? 4 : len - i * 4;
        DWORD w = 0;
        int avail = STRLEN16 - i * 4;    /* the original read 4 bytes */
        memcpy(&w, s + i * 4, (size_t)(avail < 4 ? avail : 4));
        if (!IsWindow(h)) return 0;
        SendMessageA(h, msg, (WPARAM)k, (LPARAM)w);
    }
    if (!IsWindow(h)) return 0;
    SendMessageA(h, MSG_STREND, msg, (LPARAM)len);
    return 1;
}

/* [158E] NTSendData. */
static int send_data(HWND h, const job_t *j)
{
    int f;
    if (!IsWindow(h)) return 0;
    for (f = 1; f <= 30; f++) {
        if (g_abort) return 0;
        SendMessageA(h, MSG_FIELD, (WPARAM)f, (LPARAM)wire(f, j->v[f]));
    }
    if (g_abort) return 0;
    if (!send_string(h, MSG_STR_SRC, j->src) || g_abort) return 0;
    return send_string(h, MSG_STR_DST, j->dst);
}

/* [13C4] the work copy to the client. */
static int send_job(void)
{
    if (g_abort) { report(ERR_ABORT, 0); return 0; }
    g_rx = g_job;
    send_data(g_client, &g_rx);
    if (g_abort) { report(ERR_ABORT, 0); return 0; }
    return 1;
}

/* [140E] the received block becomes the work copy. */
static int take_job(void)
{
    if (g_abort) { report(ERR_ABORT, 0); return 0; }
    g_job = g_rx;
    /* both names always end inside their buffers, whatever was sent */
    g_job.src[STRLEN16 - 1] = '\0';
    g_job.dst[STRLEN16 - 1] = '\0';
    return 1;
}

/* [1280] with timeout -1: process what is queued, then return. */
static int pump(void)
{
    MSG m;
    while (PeekMessageA(&m, NULL, 0, 0, PM_NOREMOVE)) {
        if (m.message == WM_QUIT) return PUMP_QUIT;
        GetMessageA(&m, NULL, 0, 0);
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    return 0;
}

static void idle(void)      /* port: no busy wait */
{
    MsgWaitForMultipleObjects(0, NULL, FALSE, 250, QS_ALLINPUT);
}

/* [6F2] finish: close, tell the client, close the window. */
static void report(int code, int success)
{
    if (g_src != INVALID_HANDLE_VALUE) { CloseHandle(g_src); g_src = INVALID_HANDLE_VALUE; }
    if (g_tgt != INVALID_HANDLE_VALUE) {
        CloseHandle(g_tgt);
        if (!success) DeleteFileA(g_target);          /* [1502] */
        g_tgt = INVALID_HANDLE_VALUE;
    }
    if (g_abort) {
        if (IsWindow(g_self)) SendMessageA(g_self, WM_CLOSE, 0, 0);
        return;
    }
    if (success) {
        g_job.v[F_RESULT] = 0;
        g_job.v[F_FLAGS] = g_flags = 0x20;
        if (send_job() && IsWindow(g_self) && g_close)
            PostMessageA(g_self, WM_CLOSE, 0, 0);
    } else {
        g_job.v[F_RESULT] = narrow(F_RESULT, (DWORD)code);
        g_job.v[F_FLAGS] = g_flags = 0x10;
        if (send_job() && IsWindow(g_self))
            PostMessageA(g_self, WM_CLOSE, 0, 0);
    }
}

/* [0FB6] cut a path to its directory, in place or into dst.  Cuts at
 * the last '\' or ':'; a root keeps its separator ("C:\", "\", "C:"). */
static void dir_of(char *dst, const char *src)
{
    int i, cut = 0, seen = 0, count = 0, colon = 0;
    if (dst != src) lstrcpynA(dst, src, STRLEN16);
    for (i = lstrlenA(dst) - 1; i >= 0; i--) {
        if (dst[i] != '\\' && dst[i] != ':') continue;
        if (!seen) cut = i;
        colon = dst[i] == ':';      /* ends as the leftmost separator's */
        count++;
        seen = 1;
    }
    if (!seen) { dst[0] = '\0'; return; }
    if (dst[0] == '\\' || dst[1] == ':' ||
        (dst[0] == '.' && dst[1] == '\\')) {
        if (count == 1 || (count == 2 && colon)) cut++;
    }
    dst[cut] = '\0';
}

/* [109A] free bytes on the drive of a path; 0 when it has no drive
 * letter and the current directory has none either.  DOS reported at
 * most 2 GB; the comparisons below expect that. */
static DWORD free_bytes(const char *path)
{
    char root[4], cwd[MAX_PATH];
    ULARGE_INTEGER avail, tot, fr;
    char d;
    if (!path) return 0;
    if (path[0] && path[1] == ':') d = path[0];
    else {
        if (!GetCurrentDirectoryA(sizeof cwd, cwd) || cwd[1] != ':') return 0;
        d = cwd[0];
    }
    if (!((d >= 'A' && d <= 'Z') || (d >= 'a' && d <= 'z'))) return 0;
    root[0] = d; root[1] = ':'; root[2] = '\\'; root[3] = '\0';
    if (!GetDiskFreeSpaceExA(root, &avail, &tot, &fr)) return 0;
    if (avail.QuadPart > 0x7FFFFFFFu) return 0x7FFFFFFFu;
    return (DWORD)avail.QuadPart;
}

/* [1114] open: 1 = create (with the free-space check), 2 = read,
 * else read/write.  Returns the handle; failures return INVALID and may
 * have set the result field, as the original's negative "handles" did. */
static HANDLE open_file(const char *path, int mode)
{
    HANDLE h;
    if (mode == 1) {
        char dir[STRLEN16];
        dir_of(dir, g_job.dst);
        if (free_bytes(dir) < (DWORD)g_job.v[F_TOTAL]) {
            g_job.v[F_RESULT] = ERR_DISK;
            return INVALID_HANDLE_VALUE;
        }
        h = CreateFileA(path, GENERIC_READ | GENERIC_WRITE,
                        FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h == INVALID_HANDLE_VALUE) {
            HANDLE r = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ |
                                   FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                                   FILE_ATTRIBUTE_NORMAL, NULL);
            if (r != INVALID_HANDLE_VALUE) {
                CloseHandle(r);
                g_job.v[F_RESULT] = ERR_INUSE;
            }
        }
        return h;
    }
    if (mode == 2)
        return CreateFileA(path, GENERIC_READ, FILE_SHARE_READ |
                           FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    return CreateFileA(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ |
                       FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                       FILE_ATTRIBUTE_NORMAL, NULL);
}

/* [0EDC] [0F2C] [0F50] [0F76] gauge messages to the engine's windows. */
static void gauge_set(SHORT v)
{
    HWND h = (HWND)(ULONG_PTR)g_job.v[F_HGAUGE_SET];
    if (IsWindow(h)) SendMessageA(h, MSG_GAUGE_SET, (WPARAM)(WORD)v, 0);
}
static SHORT gauge_get(void)
{
    HWND h = (HWND)(ULONG_PTR)g_job.v[F_HGAUGE_GET];
    return IsWindow(h) ? (SHORT)SendMessageA(h, MSG_GAUGE_GET, 0, 0) : 0;
}
static void pct_all(LONG p)
{
    HWND h = (HWND)(ULONG_PTR)g_job.v[F_HPCT];
    if (IsWindow(h)) SendMessageA(h, MSG_PCT_ALL, (WPARAM)(WORD)p, 0);
}
static void pct_file(LONG p)
{
    HWND h = (HWND)(ULONG_PTR)g_job.v[F_HPCT];
    if (IsWindow(h)) SendMessageA(h, MSG_PCT_FILE, (WPARAM)(WORD)p, 0);
}

/* (a * 100) / b in the C runtime's signed long arithmetic. */
static LONG percent(LONG a, LONG b)
{
    if (b == 0) return 0;               /* the original divided anyway */
    return (LONG)((DWORD)a * 100u) / b;
}

static void open_source(void);

/* PORT FIX (owner, RC42-RC44 Sandbox: Abrams' copy "stalls until I move
 * the mouse"; stallwatch capture 2026-11-20, FINDINGS "LZWSERV": the
 * client's wait).  One pass of the engine's wait, sub_4382F5(hwnd, 0, 1,
 * 0), is GetMessage / Dispatch repeated until GetTickCount has left the
 * tick the pass began in; the job's state is checked only between passes.
 * When 0x65D / 0x65E is dispatched in the same tick as its pass began
 * (another posted message ended the pass before), the pass calls
 * GetMessage again and sleeps: the state is already 4 / 0x20, nothing
 * more is posted, and only input wakes it (or, for 0x65D, never: this
 * server then waits for the client).  The 16-bit server, slower, posted
 * them a tick or more after its last message.  So after each, a few
 * WM_NULLs follow, 20 ms apart: one arrives in a later tick, the pass
 * ends, the engine sees the state.  WM_NULL does nothing in its
 * window procedure. */
static void nudge_client(void)
{
    int i;
    for (i = 0; i < 3; i++) {
        Sleep(20);
        if (IsWindow(g_client)) PostMessageA(g_client, WM_NULL, 0, 0);
    }
}

/* [05F0] ask the client for the next volume and wait for it. */
static void next_volume(void)
{
    if (g_abort) { report(ERR_GENERAL, 0); return; }
    g_job.v[F_FLAGS] |= 4;
    g_flags = (int)g_job.v[F_FLAGS];
    if (!send_job()) return;
    if (IsWindow(g_client)) {
        PostMessageA(g_client, MSG_NEXTVOL, 0, 0);
        nudge_client();                                 /* port fix, see above */
    } else g_abort = 1;
    for (;;) {
        if (!g_pause && (g_flags & 2)) break;
        if (g_job.v[F_HGAUGE_GET] && !IsWindow(g_client)) {
            report(ERR_ABORT, 0);
            return;
        }
        if (pump() == PUMP_QUIT || g_abort || (g_flags & 0x10)) {
            report(ERR_ABORT, 0);
            return;
        }
        if (!g_pause && (g_flags & 2)) break;
        idle();
    }
    if (!take_job()) g_abort = 1;
    if (g_abort) return;
    g_flags = (int)g_job.v[F_FLAGS];
    g_job.v[F_WRITTEN] = 0;
    open_source();
}

/* [0580] open the source volume and seek to the member's data. */
static void open_source(void)
{
    if (g_abort) { report(ERR_GENERAL, 0); return; }
    g_job.v[F_FLAGS] |= 2;
    g_flags = (int)g_job.v[F_FLAGS];
    g_src = open_file(g_job.src, 2);
    if (g_src == INVALID_HANDLE_VALUE) { report(ERR_SOURCE, 0); return; }
    if (!g_split)
        SetFilePointer(g_src, g_job.v[F_SRCOFS], NULL, FILE_BEGIN);
}

/* [09EC] read_buf. */
static unsigned read_cb(void *ctx, unsigned char *buf, unsigned want)
{
    DWORD n = 0;
    (void)ctx;
    if (g_abort) { report(ERR_ABORT, 0); return 0; }
    if (!g_split) {
        DWORD limit = (DWORD)g_job.v[F_SRCLIMIT];
        if (g_read > limit) return 0;
        if (g_read == limit) {
            if (g_src != INVALID_HANDLE_VALUE) CloseHandle(g_src);
            g_src = INVALID_HANDLE_VALUE;
            g_job.v[F_FLAGS] ^= 2;
            g_flags = (int)g_job.v[F_FLAGS];
            next_volume();
            if (g_abort) return 0;
            if (g_job.v[F_RESULT] != 0) return 0;
            limit = (DWORD)g_job.v[F_SRCLIMIT];
        }
        if (limit - g_read < want) want = limit - g_read;   /* port */
    }
    if (g_src == INVALID_HANDLE_VALUE ||
        !ReadFile(g_src, buf, want, &n, NULL) || n == 0)
        return 0;
    g_read += n;
    if (g_abort) { report(ERR_ABORT, 0); return 0; }
    g_job.v[F_ALLACC] += (LONG)n;
    if (g_job.v[F_ALLDIV]) pct_all(percent(g_job.v[F_ALLACC], g_job.v[F_ALLDIV]));
    if (g_abort) { report(ERR_ABORT, 0); return 0; }

    g_chunk += (LONG)n;
    if (g_chunk > 5000) {
        g_job.v[F_DONE] += g_chunk;
        pct_file(percent(g_job.v[F_DONE], g_job.v[F_TOTAL]));
        if (!g_abort) g_chunk = 0;
    }
    if (g_abort) { report(ERR_ABORT, 0); return 0; }
    if (g_job.v[F_GFLAGS] & 2) {
        LONG a, b;
        SHORT p, lo, hi, v;
        g_job.v[F_GACC] += (LONG)n;
        a = g_job.v[F_GACC] / 100;
        b = g_job.v[F_GDIV] / 100;
        p = b ? (SHORT)((LONG)((DWORD)a * 100u) / b) : 0;
        lo = (SHORT)g_job.v[F_GLO];
        hi = (SHORT)g_job.v[F_GHI];
        v = (SHORT)(lo + (SHORT)((SHORT)((hi - lo) * p) / 100));
        if (v > hi) v = hi;
        if (gauge_get() != v) {
            gauge_set(v);
            if (g_abort) { report(ERR_ABORT, 0); return 0; }
        }
    }
    return (unsigned)n;
}

/* [0D60] write_buf. */
static unsigned write_some(const unsigned char *buf, unsigned len)
{
    DWORD n = 0;
    if (g_abort) { report(ERR_ABORT, 0); return 0; }
    do {
        if (!g_split) {
            if (g_job.v[F_HGAUGE_GET] && !IsWindow(g_client)) {
                report(ERR_ABORT, 0); return 0;
            }
            if (pump() == PUMP_QUIT || g_abort || (g_flags & 0x10)) {
                report(ERR_ABORT, 0); return 0;
            }
        }
        if (g_pause) idle();
    } while (g_pause);
    if (g_tgt == INVALID_HANDLE_VALUE ||
        !WriteFile(g_tgt, buf, len, &n, NULL) || n != len) {
        int code;
        dir_of(g_job.dst, g_job.dst);
        code = free_bytes(g_job.dst) < 0x4000 ? ERR_DISK : ERR_WRITE;
        g_job.v[F_RESULT] = code;
        g_write_failed = 1;
        report(code, 0);
        return 0;
    }
    g_job.v[F_WRITTEN] += (LONG)n;
    return (unsigned)n;
}

static int write_cb(void *ctx, const unsigned char *buf, unsigned len)
{
    (void)ctx;
    return write_some(buf, len) == len ? 0 : 1;
}

/* [1330] a stored member: copy F_TOTAL bytes in 4 KB pieces. */
static int copy_stored(void)
{
    static unsigned char buf[0x1000];
    DWORD left = (DWORD)g_job.v[F_TOTAL];
    while (left) {
        unsigned want = left < 0x1000 ? (unsigned)left : 0x1000;
        unsigned n = read_cb(NULL, buf, want);
        if (!n) break;
        if (write_some(buf, n) != n && g_write_failed) break;
        left -= want;
    }
    return left != 0;
}

/* [080A] unpack. */
static void unpack(void)
{
    int dry = (g_flags & 0x100) != 0;
    if (!dry) {
        if (g_job.v[F_ATTR] & 0x10) {
            if (copy_stored() && !g_write_failed)
                g_job.v[F_RESULT] = ERR_ABORT;
        } else {
            int r = dcl_explode_stream(read_cb, NULL, write_cb, NULL);
            if (r != DCL_OK && !g_abort && !g_write_failed)
                g_job.v[F_RESULT] = ERR_ABORT;
        }
    }
    if (g_abort) { report(ERR_ABORT, 0); return; }
    if (g_tgt != INVALID_HANDLE_VALUE) { CloseHandle(g_tgt); g_tgt = INVALID_HANDLE_VALUE; }
    if (g_src != INVALID_HANDLE_VALUE) { CloseHandle(g_src); g_src = INVALID_HANDLE_VALUE; }
    if (g_job.v[F_RESULT] == 0) pct_file(100);
}

/* [044A] one job. */
static void work(void)
{
    if (g_abort) { report(ERR_GENERAL, 0); return; }
    g_split = (int)(g_job.v[F_MODE] & 2);
    if (g_job.v[F_MODE] & 3) g_close = 0;
    lstrcpynA(g_target, g_job.dst, sizeof g_target);
    if (g_split) { report(ERR_NOMEM, 0); return; }     /* port: not ported */
    g_tgt = open_file(g_job.dst, 1);
    if (g_tgt == INVALID_HANDLE_VALUE && g_job.v[F_RESULT] == 0) {
        report(ERR_TARGET, 0);
        return;
    }
    /* [04C1] the original reset these even after a failed create, whose
     * negative "handle" then failed every write: same outcome below. */
    g_job.v[F_DONE] = 0;
    g_job.v[F_RESULT] = 0;
    g_chunk = 0;
    g_read = 0;
    g_write_failed = 0;
    g_abort = 0;
    g_pause = 0;
    g_job.v[F_FLAGS] ^= 1;
    g_flags = (int)g_job.v[F_FLAGS];
    open_source();
    if (g_abort || g_src == INVALID_HANDLE_VALUE) return;
    unpack();
}

static void store_string(char *s, WPARAM n, LPARAM w)
{
    DWORD v = (DWORD)w;
    if (n < 1 || n > 4) return;
    /* subtraction form: g_rxofs + 4 wrapped (security review 2026-11-27) */
    if (g_rxofs <= STRLEN16 - 4) memcpy(s + g_rxofs, &v, 4);  /* [1C9A] */
}

/* [01EE] */
static LRESULT CALLBACK wndproc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == g_msg_alive && g_msg_alive) {
        if (g_starting || IsWindow(g_client)) return 0;
        g_flags = 0x10; g_abort = 1; g_close = 1; g_pause = 0;
        PostQuitMessage(0);
        return 0;
    }
    switch (msg) {
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    case MSG_FIELD:                                     /* [19F4] */
        if (wp >= 1 && wp <= 30) g_rx.v[wp] = narrow((int)wp, (DWORD)lp);
        return 0;
    case MSG_STRRESET:
        g_rxofs = 0;
        return 0;
    case MSG_STR_SRC:
        store_string(g_rx.src, wp, lp);
        if (wp >= 1 && wp <= 4 && g_rxofs <= STRLEN16) g_rxofs += (DWORD)wp;
        return 0;
    case MSG_STR_DST:
        store_string(g_rx.dst, wp, lp);
        if (wp >= 1 && wp <= 4 && g_rxofs <= STRLEN16) g_rxofs += (DWORD)wp;
        return 0;
    case MSG_STREND:
        if ((DWORD)lp < STRLEN16) {
            if (wp == MSG_STR_SRC) g_rx.src[lp] = '\0';
            else if (wp == MSG_STR_DST) g_rx.dst[lp] = '\0';
        }
        g_rxofs = 0;
        return 0;
    case MSG_RUN:                                       /* [027E] */
        if (g_flags & 4) {          /* the next volume has arrived */
            if (!take_job()) { g_job.v[F_RESULT] = ERR_NOMEM; report(ERR_NOMEM, 0); }
            if (g_flags & 4) g_flags = 2;
            return 0;
        }
        if (!take_job()) report(ERR_NOMEM, 0);
        work();
        if (!g_abort && g_job.v[F_RESULT] == 0) report(0, 1);
        if (IsWindow(g_client)) {
            PostMessageA(g_client, MSG_DONE, 0, 0);
            nudge_client();                             /* port fix: see nudge_client */
        }
        return 0;
    case MSG_QUIT:
        g_pause = 0; g_flags = 0x10; g_abort = 1; g_close = 1;
        g_client = NULL;
        PostQuitMessage(0);
        return 0;
    case MSG_PAUSE:  g_pause = 1; return 0;
    case MSG_RESUME: g_pause = 0; return 0;
    case MSG_CLIENT: g_client = (HWND)lp; return 0;
    }
    return DefWindowProcA(h, msg, wp, lp);
}

/* [1456] "<id> /N /S" */
static void parse(const char *p, long *id, int *n, int *s)
{
    *id = 0; *n = *s = 0;
    while (*p == ' ') p++;
    while (*p >= '0' && *p <= '9') *id = *id * 10 + (*p++ - '0');
    for (; *p; p++) {
        if (*p != '/') continue;
        if (p[1] == 'N' || p[1] == 'n') *n = 1;
        else if (p[1] == 'S' || p[1] == 's') *s = 1;
    }
}

static const char *args_after_exe(void)
{
    const char *p = GetCommandLineA();
    if (*p == '"') { p++; while (*p && *p != '"') p++; if (*p) p++; }
    else while (*p && *p != ' ' && *p != '\t') p++;
    return p;
}

/* [0000] WinMain. */
int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    static const char cls[] = "LZWServer";               /* string 1 */
    char title[64];
    WNDCLASSA wc;
    MSG m;
    long id;
    int bn, bs;
    (void)prev; (void)cmd; (void)show;

    /* Windows 95 sounds, cursors and no cursor shadow (w95ui.c). */
    w95ui_init(inst, inst);

    g_msg_alive = RegisterWindowMessageA("LZW_IS_CLIENT_ALIVE_SE");
    g_msg_ack = RegisterWindowMessageA("LZW_SERVER_ACK_SE");
    if (!g_msg_alive || !g_msg_ack) return 0;
    parse(args_after_exe(), &id, &bn, &bs);
    (void)bs;           /* parsed, unused by the original as well */

    if (!GetClassInfoA(inst, cls, &wc)) {
        memset(&wc, 0, sizeof wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = wndproc;
        wc.cbClsExtra = 4;
        wc.cbWndExtra = 4;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(ULONG_PTR)0x11;
        wc.lpszClassName = cls;
        RegisterClassA(&wc);
    }
    if (bn) wsprintfA(title, "%s-%ld", cls, id);
    else lstrcpyA(title, cls);
    g_self = CreateWindowA(cls, title, WS_POPUP, 100, 100, 10, 10,
                           NULL, NULL, inst, NULL);
    if (!g_self) {
        w95_message_box(MessageBoxA, NULL, "#601-Unable to launch isser.ex$.\nIt might not "
                        "have been copied. Please check source disk.",
                        "InstallSHIELD V 2.0", MB_ICONHAND);   /* Windows 95 look */
        return 0;
    }
    PostMessageA(HWND_BROADCAST, g_msg_ack, 0, (LPARAM)g_self);
    g_starting = 0;
    while (GetMessageA(&m, NULL, 0, 0)) {
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    return 0;
}
