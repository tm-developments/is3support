/* statusdlg.h -- the "preparing the wizard" bootstrap dialog.
 *
 * This is DIALOG 7500, recovered from the original 16-bit _setup.dll and
 * compiled into launcher.rc with its original control IDs:
 *
 *   101   the explanatory LTEXT
 *   7001  SS_ICON, the setup icon
 *   7250  SS_BLACKFRAME, the frame the progress gauge is laid over
 *         (gauge.c, ISBarCls id 7301, created at WM_INITDIALOG)
 *   IDOK / IDCANCEL  present for message handling, positioned outside
 *                    the client area so they never appear
 *
 * The gauge draws STRING 11146 ("%d %%"), as the original does.  There
 * is no status text: the original has none.
 *
 * The dialog is modeless: the launcher does its work on the same thread
 * and calls is3_status_pump() between steps, which is how a 1996-era
 * single-threaded installer behaved and keeps the window responsive
 * without introducing threads.
 */
#ifndef IS3_STATUSDLG_H
#define IS3_STATUSDLG_H

#define IS3_DLG_BOOTSTRAP 7500
#define IS3_ID_STATUS     7250
#define IS3_ID_ICON       7001
#define IS3_STR_PERCENT   11146

/* sub_389A.  create = 0 ("-s") does nothing, and every other call
 * becomes a no-op, so the caller needs no conditionals.  Otherwise the
 * package's setup.bmp / setup16.bmp in pkg_dir is shown centered if
 * present, and the dialog is created: visible (show = EnableStatusDlg)
 * in the bottom-right corner when there is a bitmap, centered when not;
 * hidden when only the bitmap is shown; not at all when neither.
 * tray_aware is the original's [0x134A] == 1 || [0x12E0] (Win95, or the
 * shell is EXPLORER.EXE): the corner then keeps clear of the taskbar. */
void is3_status_show(int create, int show, const char *app_name,
                     const char *pkg_dir, int tray_aware);

/* sub_3A62: the progress total, 2 * size(_SETUP*.LIB) + the sum of every
 * container member's compressed size (sub_25EC). */
void is3_status_set_total(unsigned long total);

/* sub_3A86 -> sub_42E0: add delta (compressed bytes) to the progress
 * count and move the gauge.  The engine's LOGO_MSG_LOGOSTATUS_30
 * broadcasts feed the same count. */
void is3_status_step(unsigned long delta);

/* Process pending messages so the window paints and stays responsive.
 * Returns 1 if the user asked to cancel. */
int  is3_status_pump(void);

/* Returns 1 if cancel was requested at any point. */
int  is3_status_cancelled(void);

/* 1 while the dialog exists.  This is the original's [0x12F0] != 0
 * test, which selects -cx (dialog up) over -c. */
int  is3_status_active(void);

/* The engine has been started: from now on Esc / close just dismisses
 * the dialog (original sub_3A46(1) -> [0xDDC]). */
void is3_status_engine_started(void);

/* Keep the dialog up and responsive until it closes -- normally on the
 * engine's LOGO_MSG_LOGOCLOSE_30 broadcast, see statusdlg.c -- or the
 * engine process exits, or timeout_ms (may be INFINITE) passes. */
#define IS3_WAIT_CLOSED  0
#define IS3_WAIT_EXITED  1
#define IS3_WAIT_TIMEOUT 2
int  is3_status_wait_engine(void *process_handle, unsigned long timeout_ms);

void is3_status_hide(void);

#endif /* IS3_STATUSDLG_H */
