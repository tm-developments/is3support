/* w95ui.h -- Windows 95 sounds, cursors and no cursor shadow in the
 * port's processes (owner decisions 2026-11-16 / 2026-11-17).
 * PORT DEVIATION, cosmetic: see w95ui.c.  Shared by setup32.exe,
 * lzwserv.exe and is3x86.dll (the engine; UNINST.EXE through the
 * look's version.dll). */
#ifndef W95UI_H
#define W95UI_H

#include <windows.h>

/* The sounds' resource ids: w95icons.h (W95_SND_CHORD / W95_SND_DING). */
#include "w95icons.h"

/* Start for this process.  res: the module holding the WAVE resources
 * (NULL: none).  patch: a module whose own imports of RegisterClassA /
 * RegisterClassExA get the cursor swap (NULL: none; is3x86.dll wraps the
 * engine's itself through w95ui_cursor).  Once per process; later calls
 * do nothing.  Safe in DllMain (patches import slots, starts a thread). */
void    w95ui_init(HMODULE res, HMODULE patch);

/* The Windows 95 ("(None)" scheme) cursor for one of Windows' standard
 * cursors as LoadCursor(NULL, IDC_*) returns them today; any other
 * handle, or before the swap is ready, comes back unchanged. */
HCURSOR w95ui_cursor(HCURSOR c);

/* RegisterClassA / RegisterClassExA with the class cursor swapped. */
ATOM WINAPI w95ui_RegisterClassA(const WNDCLASSA *wc);
ATOM WINAPI w95ui_RegisterClassExA(const WNDCLASSEXA *wc);
/* Their next link (the real functions until set). */
void    w95ui_set_next(FARPROC reg, FARPROC regex);

/* The cursor shadow back as it was, if this process turned it off and
 * no other of our processes is in front.  Idempotent; also run at exit
 * (atexit for an EXE, DLL_PROCESS_DETACH for is3x86.dll). */
void    w95ui_exit(void);

/* ---- harness only ---- */
typedef struct {
    int last_sound;         /* W95_SND_* played, 0 silent, -1 Windows' own */
    int plays;              /* sounds handled since start */
    int clicks;             /* clicks on a disabled window answered */
    int native_direct;      /* Windows' own window, client area: the user's cursor set directly */
    int native_fixups;      /* ... or after DefWindowProc had set the Windows 95 one */
    int cls_user;           /* the system classes carry the user's cursors (Windows' own in front) */
    int own_direct;         /* ... and one of setup's own windows set Windows 95's directly meanwhile */
    int refronts;           /* the front judged again (refront_check) */
    int nc_cursors;         /* title bar / frame cursors set */
    unsigned long fnid;     /* DefWindowProc's FNID in use before win32u */
} w95ui_probe;
const w95ui_probe *w95ui_test_probe(void);
/* Our sound streams ended early by a newer sound (RC44). */
long    w95ui_test_cuts(void);
/* Read the sound scheme under HKCU\<root> instead of HKCU\AppEvents\Schemes
 * (no trailing backslash) and do not really play. */
void    w95ui_test_scheme(const char *root);
/* Shadow: use these instead of SystemParametersInfo; decide as if the
 * foreground window belonged to process fg. */
void    w95ui_test_shadow(BOOL (*get)(void), void (*set)(BOOL));
void    w95ui_test_decide(DWORD fg);
void    w95ui_test_front(HWND h);
/* The calling thread (one of Windows' own, e.g. the shell's Properties
 * thread in the setup tool) keeps the user's cursors (owner 2026-11-29). */
void    w95ui_native_cursors_here(void);
/* Windows of this process that keep the user's cursors, by window. */
void    w95ui_set_native_test(int (*fn)(HWND));
/* As a process by the pointer (w95ui_shadow_by_pointer): the pointer over
 * (1) or not (0) one of its setup windows; the 50 ms poll stops. */
void    w95ui_test_over(int over);
/* Before w95ui_init, the setup tool only (owner 2026-11-29): the cursor
 * shadow goes by the pointer, off only while it is over a top-level
 * window of this process that setup_window calls setup's. */
void    w95ui_shadow_by_pointer(int (*setup_window)(HWND));
/* 1 once the cursor table and system classes are done (the thread). */
int     w95ui_ready(DWORD ms);

#endif
