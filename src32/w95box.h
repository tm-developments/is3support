/* w95box.h -- Windows 95 push buttons and message boxes, shared by
 * is3x86.dll (the engine's windows) and the launcher's own processes
 * (setup32.exe, lzwserv.exe).  PORT DEVIATION, cosmetic (owner
 * decisions 2026-11-13 / 2026-11-14): see w95box.c. */
#ifndef W95BOX_H
#define W95BOX_H

#include <windows.h>

/* Window property holding a subclassed push button's previous procedure
 * (the harnesses look for it). */
#define W95_BTN_PROP "IS3X86_BtnProc"
/* Window property holding a subclassed message box's previous procedure. */
#define W95_MB_PROP  "IS3X86_MsgBoxProc"
#define W95_MB_ICON_PROP "IS3X86_MsgBoxIcon"   /* the box's MB_ICON* bits + 1 */

typedef int (WINAPI *w95_msgbox_fn)(HWND, LPCSTR, LPCSTR, UINT);

/* Per-window values (previous window procedures, caches) kept in this
 * process, never in window properties: any program on the desktop can
 * set a window property, and a pointer read back from one and called
 * would run its code in the elevated launcher or engine (security,
 * owner decision 2026-11-14).  The window still gets the property, as
 * a marker with the value 1, so tools and harnesses can see which
 * windows are hooked; its value is never read.  set returns 0 when out
 * of memory; get returns NULL when absent; del also drops the marker. */
int    w95_prop_set(HWND h, const char *name, void *value);
void  *w95_prop_get(HWND h, const char *name);
void   w95_prop_del(HWND h, const char *name);

/* 0 under High Contrast, where the user's own colors apply. */
int    w95_classic_ok(void);
/* The Windows 95 face #C0C0C0 as a brush (shared, never freed). */
HBRUSH w95_face_brush(void);
/* Bold MS Sans Serif 8, the Windows 95 caption font (shared, never freed). */
HFONT  w95_caption_font(void);

void   w95_hline(HDC dc, int x0, int x1, int y, COLORREF c);
void   w95_vline(HDC dc, int x, int y0, int y1, COLORREF c);
/* One-pixel frame: top/left in tl, bottom/right in br; r shrinks by 1. */
void   w95_frame1(HDC dc, RECT *r, COLORREF tl, COLORREF br);

/* 1 for a text push button (not BS_BITMAP / BS_ICON). */
int    w95_btn_is_push(HWND b);
/* Subclasses a push button so it is drawn the Windows 95 way. */
void   w95_btn_hook(HWND b);
void   w95_chk_hook(HWND b);     /* check box / option button: Windows 95 focus dots when scaled */

/* Turns off the compositor's fade-in / fade-out of a top-level window
 * (Windows 7 on; nothing on XP). */
void   w95_no_fade(HWND h);
/* The compositor's next frame, waited for at most max_ms (DwmFlush on a
 * thread of its own: it can block until the next screen change); 1 if a
 * frame came, 0 if not.  RC29. */
int    w95_frame_wait(DWORD max_ms);
int    w95_taskbar_button(HWND h, RECT *r, DWORD *ms);   /* harness: the minimize target */
/* 1 if a WM_CHANGEUISTATE wParam would hide focus rectangles or
 * shortcut underlines (Windows 95 always showed them). */
int    w95_cues_hide(WPARAM w);

/* The window drawn with classic user32 parts, no visual styles:
 * SetWindowTheme(h, L"", L"").  The project's one wide call (owner-
 * approved exception, moved here from x86redir.c 2026-11-14). */
void   w95_untheme(HWND h);
/* A top-level window with a caption gets the Windows 95 frame and title
 * bar: navy (inactive #808080) caption, bold MS Sans Serif 8 title,
 * Windows 95 caption buttons, the gray bevelled frame (owner decision
 * 2026-11-14).  The compositor's frame drawing is turned off for it.
 * Nothing under High Contrast or for a window without WS_CAPTION. */
void   w95_retheme_foreign(HWND h);   /* no compositor: Windows' own window keeps its themed frame */
/* no compositor: fn runs with frame theming on (a script DLL's own dialog) */
typedef INT_PTR (*w95_rt_fn)(void *ctx);
INT_PTR w95_rt_themed(w95_rt_fn fn, void *ctx);
void   w95_frame_hook(HWND h);
/* 1 when root, a top-level window of this process, is one of setup's own:
 * framed by us, a menu window, or not of a Windows module and not one of
 * Windows' own re-themed windows (w95ui.c: the cursor shadow over it). */
int    w95_window_is_setups(HWND root);
/* Called on a thread of Windows' own as one of its windows is made there
 * (set by the host: the user's cursors on that thread). */
extern void (*w95_on_foreign_thread)(void);
/* The setup tool (owner 2026-11-29): every menu on a thread of ours is
 * drawn the Windows 95 way, also those no window relays (a drop menu). */
void   w95_menus_all_ours(void);
/* 1 when h is (in) a dialog of Windows' own on a thread of ours: one a
 * Windows dialog owns, in the tool (Confirm File Delete). */
#define W95_FOREIGN_PROP "IS3ForeignDlg"
int    w95_window_is_foreign(HWND h);
int    w95_window_is_windows_own(HWND h);
/* The screen itself, unscaled, from here to w95_dpi_leave (Windows 10 1607
 * and later; nothing before): see w95box.c. */
void  *w95_dpi_enter(void);
void   w95_dpi_leave(void *was);
#define W95_FRAME_PROP "IS3X86_FrameProc"
/* The same frame for a captioned child window (the engine's "Setup"
 * status window and its MDI-style ISTWinCls children): Windows 95
 * caption height, buttons and border, always drawn active (owner,
 * 2026-11-15).  The client area keeps its size. */
void   w95_frame_hook_child(HWND h);

/* The popup menus a window shows (its context menu) are drawn the
 * Windows 95 way while open; framed windows (w95_frame_hook) get it for
 * their window menu without this. */
void   w95_menu_attach(HWND h);

/* A top-level window with no icon at all gets the Windows flag (title
 * bar, taskbar, Alt+Tab), when the owner's icon is built in. */
void   w95_default_icon(HWND h);
/* A window with no icon in a process whose EXE has one gets the EXE's
 * icon (thumbnail header, taskbar, Alt+Tab; larger sizes scaled up by
 * nearest neighbor).  Such an icon is not drawn on the Windows 95
 * caption: this tells it apart. */
int    w95_icon_injected(HICON ic);
int    w95_icon_placeholder(HICON ic);      /* a class icon set by w95_class_icon */
void   w95_class_icon(HWND h);              /* the window's icon as its class's (thumbnail) */
/* A window just shown with a taskbar button of its own: answer the
 * taskbar's icon request (sent messages only) for up to max_ms.  Once
 * per window.  Returns 1 if the window's icon was asked for (RC45). */
int    w95_serve_icon_asks(HWND h, DWORD max_ms);

/* MessageBoxA through `real`, with the box drawn Windows 95 style:
 * one flat #C0C0C0 face (no white text panel) and Windows 95 push
 * buttons.  The box's icons and font are Windows' own.  Under High
 * Contrast, or if the hook cannot be set, it is `real` unchanged. */
int    w95_message_box(w95_msgbox_fn real, HWND owner, LPCSTR text, LPCSTR caption,
                       UINT flags);

/* Called on the box's thread whenever one of those boxes becomes the
 * active window (tbar.c: the program's main window brought up with it). */
typedef void (*w95_box_active_fn)(HWND box);
void   w95_on_box_active(w95_box_active_fn fn);

/* RC51 (tbar.c, XP): while hold(h) answers 1, a framed window that is
 * being activated draws an inactive caption and does not rise in the
 * z-order (setup is about to hand the front to its unowned box).
 * w95_nc_release redraws h's caption as its real activation state. */
typedef int (*w95_nc_hold_fn)(HWND h);
void   w95_on_nc_hold(w95_nc_hold_fn fn);
void   w95_nc_release(HWND h);

#endif
