/* tbar.h -- Windows 7+ taskbar progress and an About thumbnail button for
 * the engine's main window (owner decisions 2026-11-17).  PORT ADDITION:
 * see tbar.c.  In is3x86.dll, engine image only. */
#ifndef TBAR_H
#define TBAR_H

#include <windows.h>

/* Start the watcher thread.  icon_mod: the module holding the Windows 95
 * Information icon (w95icons.h), NULL for Windows' own.  Once per
 * process; safe in DllMain. */
void tbar_init(HMODULE icon_mod);
/* 4e (ii): the script's own restart is under way (x86redir.c ExitWindowsEx):
 * the shutdown block is lifted for good. */
void tbar_sd_lift(void);
/* RC52q: 1 while setup's copy blocks a shut down (not the uninstaller's
 * removal, not after tbar_sd_lift). */
int tbar_sd_copying(void);
/* RC52x: 1 once the script's own restart lifted the block. */
int tbar_sd_lifted(void);
#ifdef TB_DIAG
/* Scratch diagnostics (make win DIAG=-DTB_DIAG): a line to Desktop\is3diag.log. */
void tb_log(const char *fmt, ...);
#endif

/* The launcher's own gauge: pct (0..100) on h's taskbar button, green;
 * pct < 0 takes it off.  On the caller's thread; nothing before Windows 7. */
void tbar_direct(HWND h, int pct);

/* A message box with these MB_* flags is about to show / has closed:
 * the bar turns red (Critical Stop) or yellow (any other icon) while it
 * is up.  tbar_box returns the state to hand back to tbar_box_end. */
LONG tbar_box(UINT flags);
void tbar_box_end(LONG prev);

/* A file / folder picker the engine opens (Browse, Choose Directory) is
 * up (1) / closed (0): both thumbnail buttons grayed meanwhile, as under
 * a message box, whatever window owns it. */
void tbar_modal(int on);

/* UNINST.EXE (from the look's version.dll): follow its own bar, control
 * 711, when its code shows where the bar's numbers are (tbar.c).  exe:
 * UNINST.EXE's module.  Once per process; safe in DllMain. */
void tbar_init_uninst(HMODULE exe);
/* The look DLL in a host that marks itself look-only (the setup picker,
 * owner 2026-11-27): no "Pin to taskbar" removal, no attention-flash stop. */
void tbar_look_only(void);

/* RC46: t made the foreground even when another program holds it and
 * this process has no right to take it (the foreground lock): restored
 * if minimized, then a zero-pixel mouse move first (the last input is
 * then this process's), SetForegroundWindow; else with this thread's
 * input attached to the foreground thread's; else SwitchToThisWindow
 * (what Alt+Tab calls).  1: t is the foreground now. */
int  tbar_force_front(HWND t);

/* RC49 (owner, host recording 2026-11-21: setup's taskbar button flashed
 * orange as Exit Setup came up): h, a top-level window of this process, is
 * being shown.  Once the show is done (a 0 ms thread timer), if another
 * program holds the front, Windows' "needs attention" flash on h and on its
 * root owner is stopped -- unless h is an alert: a message box with an icon
 * (Question, Warning, Information, Critical Stop).  Call from a
 * WH_CALLWNDPROC hook at WM_SHOWWINDOW (wParam TRUE) on h's own thread. */
void tbar_showing(HWND h);

/* RC52i (owner, Windows 7): "Pin to taskbar" off the jump list of h, a
 * top-level window of setup or the uninstaller (its window property
 * System.AppUserModel.PreventPinning; Windows 7 and later, else nothing).
 * Call at its WM_SHOWWINDOW, on its own thread. */
void tbar_no_pin(HWND h);

/* ---- harness only ---- */
/* Find the bar's structure in code..end; 1 when all three patterns are
 * there (then the watcher would read it). */
int  tbar_uninst_layout(unsigned char *code, unsigned char *end);
/* The thumbnail picture now: 1 if made; its size in *w, *h. */
int  tbar_test_thumb(int max_w, int max_h, int crop, int *w, int *h);
int  tbar_test_peek(int *w, int *h, int x, int y, COLORREF *c);
/* One pass of the UNINST.EXE watcher now (on the caller's thread). */
void tbar_test_tick_uninst(void);
void tbar_test_un_reset(void);     /* RC52z2: as a fresh UNINST.EXE (no splash or dialog seen yet) */
void tbar_test_sd_waiting(int on);  /* RC52z7: as if a shut down waits on our "not now" */
int tbar_test_sd_waiting_get(void); /* RC52z13 */
HWND tbar_test_un_holder(void);   /* RC52z5: makes the holder on this thread, returns it */
/* RC49: start the UNINST.EXE watcher thread (its 250 ms loop, woken by
 * shows) after tbar_uninst_layout. */
void tbar_test_start_uninst(void);
/* RC49: as on XP / Vista, no ITaskbarList3 (call before any pass). */
void tbar_test_no_taskbar(void);
void tbar_test_no_cloak(int on);  /* harness: restores as without a compositor (Vista / 7 Basic, XP) */
void tbar_test_no_statechanged(int on);  /* harness: no SWP_STATECHANGED (Vista sends none) */
/* RC49: 1 when the watcher has subclassed h (main_proc in place). */
int  tbar_test_main_hooked(HWND h);
typedef struct {
    HWND main;          /* the window the bar is on */
    int  state;         /* TBPF_* last set (0 none) */
    int  value;         /* percent last set */
    int  sets;          /* SetProgressState / Value calls made */
    int  button;        /* the About button is on the thumbnail */
    int  taskbar;       /* ITaskbarList3 was created */
    void *un_global;    /* UNINST.EXE: where the bar's structure pointer is */
    int  un_done, un_total, un_flag;    /* its offsets */
    int  cancel_on;     /* the Cancel button is enabled */
    int  cancels;       /* Cancel clicks passed on */
    int  direct;        /* the last thumbnail was the front window drawn by itself */
    int  blits;         /* captures read from the window's surface (no repaint) */
    int  prints;        /* captures by PrintWindow (no compositor) */
    int  out_w, out_h;  /* the last bitmap made */
    RECT drawn;         /* where the picture sits in it */
    int  corner_alpha, centre_alpha;
    int  peek_w, peek_h; /* the last peek bitmap's size */
    int  invals;        /* new pictures asked of DWM */
    int  cancel_close;  /* the last one went to the background's X (SC_CLOSE) */
    int  iconic;        /* the thumbnail is ours (DWM attributes set) */
    int  thumbs;        /* compositions made */
    int  cache_w, cache_h;              /* the last composition's size */
    RECT focus;         /* the foremost window in it */
    RECT crop;          /* the part the last thumbnail showed */
    int  tbc;           /* TaskbarButtonCreated messages acted on */
    int  about_on;      /* the About button is enabled (no About box up) */
    int  full_w, full_h; /* the full-size composition kept for a minimized peek */
    int  kept;          /* pictures the watcher took to keep the cache fresh */
    HWND drew;          /* the window the last thumbnail drew by itself */
    int  wakes;         /* button clicks that woke the watcher at once */
    int  pushes;        /* thumbnails handed to DWM ahead of any request */
    int  cap_w, cap_h;  /* DWM's thumbnail size (learned from a request or tried) */
    int  asked;         /* thumbnail requests from DWM */
    int  restores;      /* restores from minimized shown whole (cloaked) */
    int  forwards;      /* thumbnail clicks that brought setup to the front */
    int  forward_plain; /* ... of them, by a plain SetForegroundWindow */
    unsigned long about_flags, cancel_flags;    /* THUMBBUTTON dwFlags last given */
    int  fwd_retakes;   /* the front taken back by the follow-up after a click */
    int  fwd_escapes;   /* Start closed by an Escape for it */
    int  fwd_done;      /* follow-ups ended (setup held the front, or time up) */
    int  fwd_raises;    /* the opened box raised over another window of setup */
    int  fwd_way;       /* a program under the shell noted at the last click */
    int  fwd_groups;    /* setup stacked under an unowned box (Exit Setup) */
    int  fwd_trays;     /* the taskbar dropped under a monitor-sized background (z-order) */
    int  peek_pushes;   /* the peek handed to DWM before it asked (RC28) */
    int  full_prints;   /* the peek's background by PW_RENDERFULLCONTENT (RC31) */
    int  peek_kept_answers; /* a new peek answered at once with the kept picture (RC32) */
    int  un_held;           /* UNINST.EXE ticks the bar was held until OK (RC43) */
    int  un_lifts;          /* UNINST.EXE prompts / error boxes / closing text brought
                               to the front (RC44) */
    int  un_ends;           /* UNINST.EXE closing texts seen after a removal (RC44) */
    int  un_began;          /* RC52z2: the uninstaller has shown its splash or dialog (shut downs blocked from then) */
    int  un_auto_ok;        /* RC52z7: OK pressed after the Ding for a waiting shut down */
    int  un_hold;           /* RC52z5: the watcher-thread holder: 0 off, 1 "not now", 2 with the sentence */
    int  un_firsts;         /* UNINST.EXE dialogs in front at their first showing,
                               brought there or already (RC47) */
    int  pairs;             /* thumbnails of the directory picker over its page (RC44) */
    int  peek_async;        /* peek pictures composed on the composer thread (RC43) */
    int  peek_min_now;  /* a minimized setup's peek handed over as kept, no copy (RC33) */
    int  front_kept;    /* a composition skipped: the kept front dialog only hidden (RC36) */
    int  bf_skipped;    /* RC24's hand-over skipped: a click or a menu on the main window (RC36) */
    int  rest_fronts;   /* a restore's dialog given the front while still cloaked (RC39) */
    int  rest_waits;    /* ... after waiting, cloaked, for the shell's activation (RC40) */
    int  nc_held;       /* the main window's active caption not drawn after its own box (RC39) */
    int  bd_held;       /* RC51 (XP): a window's activation / raise held for the box's hand-over */
    int  fwd_focus;     /* the box's default control given the focus */
    int  menu_abouts;   /* About chosen from the window menu, followed up */
    int  rest_trays;    /* the taskbar dropped after a restore (restore_whole) */
    int  opens;         /* restores without SC_RESTORE cloaked (Win+D: open_begin) */
    int  settle_kept;   /* compositions skipped, the picture kept, after a restore */
    int  ba_ups;        /* main window brought up under an activated message box */
    int  ba_trays;      /* ... and the taskbar dropped behind it */
    int  tray_backs;    /* a dropped taskbar made topmost again (another program in front, or exit) */
    int  bd_boxes;      /* a disabled main window activated: its unowned box raised */
    int  bd_under;      /* RC53: a disabled main window raised: placed under its unowned box at once */
    int  bd_kept;       /* RC52z11 (XP): a page's rise over its unowned box kept under it */
    int  no_pin;        /* RC52i: windows whose jump list lost "Pin to taskbar" */
    int  bc_boxes;      /* a disabled main window clicked (left / right): its unowned box raised (RC48) */
    int  bf_dialogs;    /* an enabled main window activated (not clicked): its dialog given the front */
    int  ub_restores;   /* unowned boxes restored / raised with the main window (rest_show) */
    int  ub_plain;      /* RC53: ... at a restore with no cloak (no compositor / before Windows 8) */
    int  ub_painted;    /* RC53: ... the main window painted first at such a restore */
    int  ub_leads;      /* an unowned box's own restore brought the main window back first */
    int  deferred;      /* RC49: a thumbnail click's command held until setup had the front */
    int  defer_front;   /* ... posted once setup had it */
    int  defer_late;    /* ... posted at the time limit without it */
    int  attn_stops;    /* RC49: Windows' attention flash stopped for a non-alert window */
    int  attn_kept;     /* ... left on: an alert message box (an icon) */
    int  jl_closes;     /* the jump list's Close window held until setup had the front */
    int  jl_pass;       /* the last SC_CLOSE: 0 held, 1 setup in front, 2 a hold on, 3 our repost */
    int  sd_state;      /* 4e (ii): the shutdown block is on (1) / off (0) */
    int  sd_ons, sd_offs; /* reasons set / taken off (on the windows' threads) */
    int  sd_blocks;     /* WM_QUERYENDSESSION answered "not now" */
    int  sd_imes;       /* RC52l / RC52o: windows answering "not now" with no reason (all but the main one) */
    int  sd_clients;    /* RC52m: WM_CLIENTSHUTDOWN answered through DefWindowProc while blocking */
    int  sd_moves;      /* RC52z3: the reason taken by a newly chosen window (sd_front) */
    int  sd_page_cancels; /* RC52z9: Vista's page gone with no WM_ENDSESSION, taken as Cancel */
    int  sd_yes;        /* RC52p: the main window's "yes" to a shut down outside the copy */
    int  sd_pauses;     /* RC52v: the copy held while Windows' page waited */
    int  sd_lifts;      /* tbar_sd_lift calls (the script's own restart) */
    int  sd_backs;      /* RC52g: the front taken back from the taskbar after Show Desktop (Vista) */
    int  rest_desk;     /* RC52z16: the front taken back from the desktop after a restore (Win+Shift+M) */
    int  takeovers;     /* 2026-11-28: the engine's background in front and on top after its first show */
} tbar_probe;
const tbar_probe *tbar_test_probe(void);
/* End a click's hold now (a harness whose clicks open nothing). */
void tbar_test_unhold(void);
/* Hold (1) / release (0) the composition lock, as the watcher does while
 * it composes (call both on the same thread). */
void tbar_test_cache_hold(int on);
/* Look for the main window by this class instead of ISINSTALLSCLASS. */
void tbar_test_class(const char *cls);
/* One pass of the watcher now (on the caller's thread). */
void tbar_test_tick(void);
void tbar_test_sd_update(int on, int uninst);   /* harness: the shutdown block's decision */
void tbar_test_no_sd_api(int on);               /* harness: as on XP (no ShutdownBlockReason*) */
void tbar_test_copy_reset(void);                /* harness: as before any copy (a fresh engine) */

#endif
