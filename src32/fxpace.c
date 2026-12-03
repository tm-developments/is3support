/* fxpace.c -- bitmap transitions paced to the time they took on period
 * hardware.  PORT DEVIATION, cosmetic (owner decision 2026-11-14), part
 * of is3x86.dll.
 *
 * What the engines do (re/FINDINGS.md "the background bitmap dissolve",
 * "transitions in every engine"):
 *  - Every engine found, 2.20.908 to 5.10.145, has one random-pixel
 *    dissolve and it is the image's only CreatePatternBrush call: per
 *    step SetPixel adds random white pixels to an 8x8 mono mask,
 *    CreatePatternBrush(mask), BitBlt ROP 0xCA0749 (bitmap where the
 *    mask is white), and the step goes to the screen -- the 3.x engines
 *    copy an off-screen buffer with SRCCOPY (v104 0x464DC3), the 5.x
 *    engines blit straight to the screen (5.0.207 0x417D6E).  18 steps
 *    (24 on a 486) in 3.x, 20 in 5.x; nothing waits between them, so
 *    the effect lasted as long as the CPU and video card took: a visible
 *    dissolve on a 1997 PC, microseconds today, all inside one composed
 *    frame.  The 3.x engines (2.20 .. 3.0.118) have no other transition.
 *  - The 5.x engines' other SetDisplayEffect transitions (stripes,
 *    reveals, scrolls) already wait on the clock (timeGetTime 25 ms per
 *    step, GetTickCount deadlines) while looping without pumping
 *    messages.  Their BitBlt calls can sit in GDI's batch through such a
 *    busy-wait, so a step could reach the screen late, several at once.
 *
 * What this does, in the engine image only (its GDI32 imports):
 *  - CreatePatternBrush marks a dissolve step under way;
 *  - the next BitBlt onto a display DC (not a memory DC) ends the step:
 *    it is flushed, composed (DwmFlush, Vista and later with
 *    composition), and held on the screen for a whole number of the
 *    monitor's refresh frames, the fewest that last at least
 *    FXPACE_STEP_MS -- IS5's own step time -- before the engine draws the
 *    next (fx_hold, "refresh-aware pacing" below), so every dissolve
 *    takes about 18-24 x 25 ms = 0.45-0.6 s, like IS5's transitions;
 *  - every other engine BitBlt onto a display DC is flushed at once, so
 *    the 5.x engines' timed transitions show each step when it is drawn.
 * When the dissolve runs (all engines play it in the order the script
 * asks: the background bitmap inside the PlaceBitmap builtin, v104
 * 0x4195A2 -> 0x464359, so before any later Dialog call; a 5.x effect
 * where the bitmap is first drawn; the 3.x wizard-page bitmap control
 * "2xImageClsName" in its WM_PAINT, v104 0x4514C1) is the engine's; the
 * pacing keeps the engine's own thread at that point, so nothing the
 * script does next -- the first dialog included -- comes before the
 * transition has played.  A step drawn onto a hidden window or a DC
 * clipped to nothing is not paced (on period hardware it cost nothing).
 * Just before a step is shown the hook given to fxpace_on_step runs:
 * is3x86.dll removes a page-change cover there, so a page's bitmap
 * dissolves in view as on Windows 95 rather than under the snapshot.
 * Steps of one run are told apart from a later run by time: a step that
 * ends more than 250 ms after the previous one starts a new run (no
 * wait).  The engine's thread does not pump messages meanwhile, as it
 * did not on period hardware either.  Nothing else changes: the same
 * pixels, the same steps, the same final picture. */
#include "fxpace.h"
#include "w95box.h"                 /* w95_frame_wait */
#define FX_FRAME_MAX_MS 50
#include <mmsystem.h>
#include <string.h>

typedef HBRUSH  (WINAPI *CreatePatternBrush_t)(HBITMAP);
typedef BOOL    (WINAPI *BitBlt_t)(HDC, int, int, int, int, HDC, int, int, DWORD);
typedef HRESULT (WINAPI *DwmIsCompositionEnabled_t)(BOOL *);
typedef HRESULT (WINAPI *DwmFlush_t)(void);
typedef void (*fx_anyfn)(void);

static CreatePatternBrush_t real_CreatePatternBrush;
static BitBlt_t             real_BitBlt;
static DwmIsCompositionEnabled_t fx_dwm_comp;
static DwmFlush_t                fx_dwm_flush;

static DWORD g_step_tid;              /* thread with a dissolve step under way; 0 none */

#define FX_RUN_GAP_MS 250

static void fx_dwm_load(void)
{
    static int tried;
    char p[MAX_PATH];
    UINT n;
    HMODULE d = NULL;
    if (tried) return;
    tried = 1;
    n = GetSystemDirectoryA(p, MAX_PATH - 12);
    if (n && n < MAX_PATH - 12) {
        lstrcatA(p, "\\dwmapi.dll");
        d = LoadLibraryA(p);                  /* absent on XP */
    }
    if (d) {
        fx_dwm_comp  = (DwmIsCompositionEnabled_t)(fx_anyfn)GetProcAddress(d, "DwmIsCompositionEnabled");
        fx_dwm_flush = (DwmFlush_t)(fx_anyfn)GetProcAddress(d, "DwmFlush");
    }
}

/* The step is on its way to the screen: make it visible now. */
static void fx_show(void)
{
    BOOL on = FALSE;
    GdiFlush();
    fx_dwm_load();
    if (fx_dwm_comp && fx_dwm_flush && fx_dwm_comp(&on) == S_OK && on)
        (void)w95_frame_wait(FX_FRAME_MAX_MS);  /* the next composed frame has it (bounded, RC29) */
}

/* ---- refresh-aware pacing (owner request 2026-11-15) -----------------
 * Until 2026-11-15 each step waited with Sleep until 25 ms had passed
 * since the previous one.  A composed frame is 16.7 ms at 60 Hz, 6.9 ms
 * at 144 Hz, so 25 ms is no whole number of frames: steps stayed up one
 * frame, then two (60 Hz: 1, 2, 1, 2 ...), and Sleep's 15.6 ms default
 * granularity stretched some waits a frame further -- an uneven, stepping
 * dissolve.  Now every step is held for the same whole number of
 * refresh frames, N = the fewest whose length is at least FXPACE_STEP_MS
 * (60 Hz: 2 = 33.3 ms; 75 Hz: 2 = 26.7; 120 Hz: 3 = 25.0; 144 Hz: 4 =
 * 27.8; 240 Hz: 6 = 25.0), so a step is never shown for less than the
 * 25 ms of 2026-11-14 and never depends on the CPU's speed:
 *  - progress is driven by wall-clock time (QueryPerformanceCounter):
 *    step k of a run is released at the run's start + k x N frames, so
 *    waits do not add up into drift; a step the engine was late with
 *    (its own drawing took longer) starts the schedule again from there
 *    rather than letting the next steps catch up in a burst;
 *  - with desktop composition (Vista and later, dwmapi.dll loaded
 *    dynamically) the wait is DwmFlush, frame by frame: it blocks until
 *    the next composed frame without using the CPU, so the engine draws
 *    the next step just after a vblank and the compositor puts it up
 *    whole at the next one -- no step bunches into a frame with the next
 *    and none is torn;
 *  - without composition (XP; Vista / 7 with Aero off) GDI draws straight
 *    to the screen and there is nothing to wait on without busy-polling
 *    (DirectDraw's WaitForVerticalBlank spins on most drivers), so the
 *    wait is Sleep at 1 ms timer resolution (timeBeginPeriod, winmm.dll
 *    loaded dynamically) to the same N-frame schedule: even steps, but a
 *    step may still tear as on period hardware.  Untested: no XP here.
 * The refresh rate is that of the monitor the window is on
 * (EnumDisplaySettings, XP and later); when it reports none (0 or 1 Hz,
 * "hardware default") or an implausible one, steps are 25 ms of plain
 * timing as before. */
static LONGLONG g_qpf;                /* QPC ticks per second; 0 until known */
static LONGLONG g_run_base;           /* QPC: the run's step 0 shown */
static LONGLONG g_run_step;           /* QPC: N frames, the hold per step */
static LONGLONG g_run_frame;          /* QPC: one frame; 0 with no compositor to wait on */
static LONGLONG g_last_rel;           /* QPC: the last step released to the engine */
static int      g_run_k;              /* index of the step just shown in its run */
static int      g_have_last;

typedef MMRESULT (WINAPI *timePeriod_t)(UINT);
static timePeriod_t fx_tbegin, fx_tend;

static LONGLONG fx_now(void)
{
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return c.QuadPart;
}

static void fx_winmm_load(void)
{
    static int tried;
    char p[MAX_PATH];
    UINT n;
    HMODULE d = NULL;
    if (tried) return;
    tried = 1;
    n = GetSystemDirectoryA(p, MAX_PATH - 12);
    if (n && n < MAX_PATH - 12) {
        lstrcatA(p, "\\winmm.dll");
        d = LoadLibraryA(p);
    }
    if (d) {
        fx_tbegin = (timePeriod_t)(fx_anyfn)GetProcAddress(d, "timeBeginPeriod");
        fx_tend   = (timePeriod_t)(fx_anyfn)GetProcAddress(d, "timeEndPeriod");
        if (!fx_tbegin || !fx_tend) fx_tbegin = fx_tend = NULL;
    }
}

/* Refresh rate (Hz) of the monitor showing dc's window; 0 if unknown. */
static DWORD fx_refresh_hz(HDC dc)
{
    MONITORINFOEXA mi;
    DEVMODEA dm;
    HWND w = WindowFromDC(dc);
    HMONITOR mon = MonitorFromWindow(w ? w : GetDesktopWindow(), MONITOR_DEFAULTTOPRIMARY);
    const char *dev = NULL;
    memset(&mi, 0, sizeof mi);
    mi.cbSize = sizeof mi;
    if (mon && GetMonitorInfoA(mon, (MONITORINFO *)(void *)&mi)) dev = mi.szDevice;
    memset(&dm, 0, sizeof dm);
    dm.dmSize = sizeof dm;
    if (!EnumDisplaySettingsA(dev, ENUM_CURRENT_SETTINGS, &dm)) return 0;
    if (dm.dmDisplayFrequency < 24 || dm.dmDisplayFrequency > 1000) return 0;
    return dm.dmDisplayFrequency;
}

static int fx_composited(void)
{
    BOOL on = FALSE;
    fx_dwm_load();
    return fx_dwm_comp && fx_dwm_flush && fx_dwm_comp(&on) == S_OK && on;
}

/* Sleeps (never spins) until QPC time t.  frame != 0: by composed frames. */
static void fx_wait_until(LONGLONG t, LONGLONG frame)
{
    int fine = 0;
    for (;;) {
        LONGLONG now = fx_now(), left = t - now, ms;
        if (left <= 0) break;
        if (frame) {
            /* to the next composed frame, at most FX_FRAME_MAX_MS (RC29: an
             * unbounded DwmFlush stalled the copy until a click) */
            if (w95_frame_wait(FX_FRAME_MAX_MS) && fx_now() - now >= g_qpf / 2000) continue;
            frame = 0;                        /* it did not block: plain timing */
        }
        if (!fine) {
            fx_winmm_load();
            fine = fx_tbegin && fx_tbegin(1) == TIMERR_NOERROR ? 1 : -1;
        }
        ms = left * 1000 / g_qpf;
        Sleep(ms > 0 ? (DWORD)ms : 1);
    }
    if (fine == 1) fx_tend(1);
}

/* The step just shown on dc stays N frames before the engine draws the next. */
static void fx_hold(HDC dc)
{
    LONGLONG now, due, lead;
    if (!g_qpf) {
        LARGE_INTEGER f;
        if (!QueryPerformanceFrequency(&f) || f.QuadPart <= 0) return;
        g_qpf = f.QuadPart;
    }
    now = fx_now();
    if (!g_have_last || now - g_last_rel > g_qpf * FX_RUN_GAP_MS / 1000) {
        /* a new run: its schedule starts at this, its first step */
        DWORD hz = fx_refresh_hz(dc);
        if (hz) {
            LONGLONG n = ((LONGLONG)FXPACE_STEP_MS * (LONGLONG)hz + 999) / 1000;   /* frames per step */
            if (n < 1) n = 1;
            g_run_step  = n * g_qpf / (LONGLONG)hz;
            g_run_frame = fx_composited() ? g_qpf / (LONGLONG)hz : 0;
        } else {
            g_run_step  = g_qpf * FXPACE_STEP_MS / 1000;
            g_run_frame = 0;
        }
        g_run_base = now;
        g_run_k = 0;
    } else {
        g_run_k++;
    }
    g_have_last = 1;
    /* The next step is due (k + 1) x N frames after step 0.  Composed:
     * what the engine draws after this wait reaches the screen at the
     * next composed frame, so the wait ends one frame early -- at the
     * first vblank past one and a half frames before the due time, so
     * the frame-by-frame wait ends just after that vblank. */
    if (now - (g_run_base + (LONGLONG)g_run_k * g_run_step) > g_run_frame / 2) {
        /* shown late (the engine's own drawing took longer): the schedule
         * starts again from this step, which is held in full -- never
         * shorter, and no burst of steps to catch up */
        g_run_base = now - (LONGLONG)g_run_k * g_run_step;
    }
    lead = g_run_frame + g_run_frame / 2;
    due = g_run_base + (LONGLONG)(g_run_k + 1) * g_run_step - lead;
    fx_wait_until(due, g_run_frame);
    g_last_rel = fx_now();
}

static void (*g_on_step)(void);

void fxpace_on_step(void (*fn)(void)) { g_on_step = fn; }

static int fx_display_dc(HDC dc)
{
    DWORD t = dc ? GetObjectType(dc) : 0;
    return t == OBJ_DC;                       /* window or screen DC; not OBJ_MEMDC */
}

/* A step that lands on nothing -- the window hidden, or the DC clipped
 * away -- cost no time on period hardware (GDI clips it out) and is not
 * paced. */
static int fx_lands(HDC dc)
{
    RECT r;
    HWND w = WindowFromDC(dc);
    int k = GetClipBox(dc, &r);
    if (k == NULLREGION || k == ERROR) return 0;
    return !w || IsWindowVisible(w);
}

static HBRUSH WINAPI fx_CreatePatternBrush(HBITMAP bm)
{
    g_step_tid = GetCurrentThreadId();
    return real_CreatePatternBrush(bm);
}

/* ---- repaints ---------------------------------------------------------
 * The 3.x background window invalidates itself whole on WM_ACTIVATEAPP
 * (v104 0x401D1D -> 0x401C41: InvalidateRect(hwnd, NULL, FALSE)); its
 * WM_PAINT (0x406CCC) fills the background color (0x46C227) and draws
 * every bitmap again through the dissolve.  Closing Exit Setup with
 * Resume can hand activation to another program for a moment (the
 * engine's windows still disabled), so the background repainted --
 * black, then a fresh dissolve -- which pacing made a half-second
 * flicker (owner, 2026-11-14); even unpaced, the black fill could reach
 * a composed frame before the redraw (harness: the same 3-4 samples with
 * no DLL at all).  So a transition plays once per window, the first time
 * it is shown there (PlaceBitmap's own GetDC draw, or a page bitmap's
 * first WM_PAINT) -- as the 5.x engines themselves play an effect once
 * per bitmap (struct +0x18).  A window that has shown a dissolve is
 * marked; its later WM_PAINTs are drawn into an off-screen copy of the
 * window and put on the screen in one blit at EndPaint, so a repaint
 * lands whole: same pixels, no black frame, no redissolve.  Should the
 * copy fail, the dissolve's in-between screen blits are skipped and
 * nothing is flushed instead. */
typedef HDC  (WINAPI *BeginPaint_t)(HWND, LPPAINTSTRUCT);
typedef BOOL (WINAPI *EndPaint_t)(HWND, const PAINTSTRUCT *);
static BeginPaint_t real_BeginPaint;
static EndPaint_t   real_EndPaint;

#define FX_PS_MAX 8
static struct {
    HWND h;
    int replay;                       /* a repaint of a window that showed a dissolve */
    HDC real, mem;                    /* mem: the off-screen copy, or NULL */
    HBITMAP bm, obm;
} g_ps[FX_PS_MAX];
static int   g_psn;                   /* BeginPaint nesting on g_ps_tid */
static DWORD g_ps_tid;
static ATOM  g_shown;                 /* window property: a dissolve was shown here (marker 1) */

static void fx_mark_shown(HDC d)
{
    HWND w = WindowFromDC(d);
    if (w && g_shown) SetPropA(w, MAKEINTATOM(g_shown), (HANDLE)1);
}

static HDC WINAPI fx_BeginPaint(HWND h, LPPAINTSTRUCT ps)
{
    HDC r = real_BeginPaint(h, ps);
    DWORD tid = GetCurrentThreadId();
    if (g_psn && g_ps_tid != tid) return r;            /* another thread: not tracked */
    g_ps_tid = tid;
    if (g_psn < FX_PS_MAX) {
        int i = g_psn;
        g_ps[i].h = h;
        /* off-screen: a window that showed a dissolve (repaints land
         * whole, no redissolve), and every paint of the engine's own
         * top-level windows -- the background: its fill-then-gradient-
         * then-bitmaps build-up reached composed frames at each repaint
         * (owner 2026-11-14, Reading Blaster's true-fullscreen
         * background "flickers a few times"; fxpace_test case H) */
        g_ps[i].replay = r && ((g_shown && GetPropA(h, MAKEINTATOM(g_shown)) != NULL) ||
                               !(GetWindowLongA(h, GWL_STYLE) & WS_CHILD));
        g_ps[i].real = r;
        g_ps[i].mem = NULL;
        if (g_ps[i].replay && ps) {
            RECT c;
            HDC m = NULL;
            HBITMAP b = NULL;
            if (GetClientRect(h, &c) && c.right > 0 && c.bottom > 0 &&
                (m = CreateCompatibleDC(r)) != NULL &&
                (b = CreateCompatibleBitmap(r, c.right, c.bottom)) != NULL) {
                g_ps[i].obm = (HBITMAP)SelectObject(m, b);
                real_BitBlt(m, 0, 0, c.right, c.bottom, r, 0, 0, SRCCOPY);   /* what is there now */
                IntersectClipRect(m, ps->rcPaint.left, ps->rcPaint.top,
                                  ps->rcPaint.right, ps->rcPaint.bottom);
                g_ps[i].mem = m;
                g_ps[i].bm = b;
                ps->hdc = m;
                r = m;
            } else if (m) {
                DeleteDC(m);
            }
        }
    }
    g_psn++;
    return r;
}

static BOOL WINAPI fx_EndPaint(HWND h, const PAINTSTRUCT *ps)
{
    PAINTSTRUCT p;
    if (ps && g_psn && g_ps_tid == GetCurrentThreadId()) {
        g_psn--;
        if (g_psn < FX_PS_MAX && g_ps[g_psn].h == h) {
            int i = g_psn;
            p = *ps;
            if (g_ps[i].mem) {
                real_BitBlt(g_ps[i].real, p.rcPaint.left, p.rcPaint.top,
                            p.rcPaint.right - p.rcPaint.left, p.rcPaint.bottom - p.rcPaint.top,
                            g_ps[i].mem, p.rcPaint.left, p.rcPaint.top, SRCCOPY);   /* in one go */
                SelectObject(g_ps[i].mem, g_ps[i].obm);
                DeleteObject(g_ps[i].bm);
                DeleteDC(g_ps[i].mem);
                g_ps[i].mem = NULL;
                p.hdc = g_ps[i].real;
            }
            if (g_ps[i].replay) g_step_tid = 0;        /* a step left over from the replay */
            return real_EndPaint(h, &p);
        }
    }
    return real_EndPaint(h, ps);
}

/* Inside a WM_PAINT that replays a window's dissolve. */
static int fx_repaint(void)
{
    int top = g_psn - 1;
    if (!g_psn || g_ps_tid != GetCurrentThreadId()) return 0;
    if (top >= FX_PS_MAX) top = FX_PS_MAX - 1;
    return g_ps[top].replay;
}

static BOOL WINAPI fx_BitBlt(HDC d, int x, int y, int cx, int cy, HDC s, int sx, int sy, DWORD rop)
{
    BOOL r;
    if (!fx_display_dc(d)) return real_BitBlt(d, x, y, cx, cy, s, sx, sy, rop);
    if (fx_repaint()) {                                /* the copy failed: no steps shown */
        if (g_step_tid == GetCurrentThreadId()) {
            g_step_tid = 0;
            return TRUE;
        }
        return real_BitBlt(d, x, y, cx, cy, s, sx, sy, rop);   /* not flushed */
    }
    r = real_BitBlt(d, x, y, cx, cy, s, sx, sy, rop);
    if (g_step_tid && g_step_tid == GetCurrentThreadId()) {
        g_step_tid = 0;
        if (!fx_lands(d)) return r;
        fx_mark_shown(d);
        if (g_on_step) g_on_step();
        fx_show();
        fx_hold(d);
    } else {
        GdiFlush();                           /* a 5.x timed step, or any paint */
    }
    return r;
}

static void fx_set_slot(FARPROC *slot, FARPROC to)
{
    DWORD old;
    if (*slot == to) return;
    if (VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &old)) {
        *slot = to;
        VirtualProtect(slot, sizeof *slot, old, &old);
    }
}

int fxpace_patch(HMODULE m)
{
    BYTE *base = (BYTE *)m;
    IMAGE_DOS_HEADER *dos;
    IMAGE_NT_HEADERS *nt;
    IMAGE_DATA_DIRECTORY *dd;
    IMAGE_IMPORT_DESCRIPTOR *imp;
    HMODULE gdi = GetModuleHandleA("gdi32.dll");
    int n = 0;

    if (!m || !gdi) return 0;
    real_CreatePatternBrush = (CreatePatternBrush_t)(fx_anyfn)GetProcAddress(gdi, "CreatePatternBrush");
    real_BitBlt             = (BitBlt_t)(fx_anyfn)GetProcAddress(gdi, "BitBlt");
    if (!real_CreatePatternBrush || !real_BitBlt) return 0;
    {
        HMODULE u = GetModuleHandleA("user32.dll");
        if (u) {
            real_BeginPaint = (BeginPaint_t)(fx_anyfn)GetProcAddress(u, "BeginPaint");
            real_EndPaint   = (EndPaint_t)(fx_anyfn)GetProcAddress(u, "EndPaint");
        }
        if (!g_shown) g_shown = GlobalAddAtomA("IS3X86_FxShown");
    }

    dos = (IMAGE_DOS_HEADER *)(void *)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    nt = (IMAGE_NT_HEADERS *)(void *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;
    dd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dd->VirtualAddress || !dd->Size) return 0;

    for (imp = (IMAGE_IMPORT_DESCRIPTOR *)(void *)(base + dd->VirtualAddress); imp->Name; imp++) {
        IMAGE_THUNK_DATA *iat;
        const char *dll = (const char *)(base + imp->Name);
        if (!lstrcmpiA(dll, "user32.dll")) {
            /* BeginPaint / EndPaint: which paints are repaints.  Either
             * one missing leaves every paint a "first" paint, as before. */
            for (iat = (IMAGE_THUNK_DATA *)(void *)(base + imp->FirstThunk); iat->u1.Function; iat++) {
                FARPROC *slot = (FARPROC *)(void *)&iat->u1.Function;
                if (real_BeginPaint && *slot == (FARPROC)(fx_anyfn)real_BeginPaint) {
                    fx_set_slot(slot, (FARPROC)(fx_anyfn)fx_BeginPaint);
                    n++;
                } else if (real_EndPaint && *slot == (FARPROC)(fx_anyfn)real_EndPaint) {
                    fx_set_slot(slot, (FARPROC)(fx_anyfn)fx_EndPaint);
                    n++;
                }
            }
            continue;
        }
        if (lstrcmpiA(dll, "gdi32.dll")) continue;
        /* by the resolved address: works with or without a name table */
        for (iat = (IMAGE_THUNK_DATA *)(void *)(base + imp->FirstThunk); iat->u1.Function; iat++) {
            FARPROC *slot = (FARPROC *)(void *)&iat->u1.Function;
            if (*slot == (FARPROC)(fx_anyfn)real_CreatePatternBrush) {
                fx_set_slot(slot, (FARPROC)(fx_anyfn)fx_CreatePatternBrush);
                n++;
            } else if (*slot == (FARPROC)(fx_anyfn)real_BitBlt) {
                fx_set_slot(slot, (FARPROC)(fx_anyfn)fx_BitBlt);
                n++;
            }
        }
    }
    return n;
}
