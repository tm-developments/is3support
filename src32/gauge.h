/* gauge.h -- ISBarCls, the original's classic progress gauge.
 *
 * setup.exe v116 seg1 0x6046-0x67B6.  A private window class, not a
 * common control: a sunken 2-pixel edge, a navy bar, a white remainder
 * and a bold "%d %%" drawn in inverted colors across the split.  The
 * bootstrap dialog lays one over its SS_BLACKFRAME control 7250 (see
 * statusdlg.c, sub_3DC4).
 */
#ifndef IS3_GAUGE_H
#define IS3_GAUGE_H

#include <windows.h>

#define IS3_GAUGE_CLASS    "ISBarCls"        /* ds:0x0F1E */
#define IS3_GAUGE_TITLE    "LgoStatusWin"    /* ds:0x0E68 */
#define IS3_ID_GAUGE       7301              /* 0x1C85 */

/* Private messages (WM_USER + 0x91..0x95). */
#define IS3_GM_SETPOS      0x0491   /* wParam = percent, clamped 0..100   */
#define IS3_GM_GETPOS      0x0492   /* returns the percent                */
#define IS3_GM_SETBARCLR   0x0493   /* lParam = COLORREF of the bar       */
#define IS3_GM_SETTEXTCLR  0x0494   /* lParam = COLORREF of the text      */
#define IS3_GM_SHOWTEXT    0x0495   /* lParam != 0: draw "%d %%"          */

/* sub_6046: register once per process.  Returns 1 if registered. */
int is3_gauge_register(HINSTANCE inst);

/* Windows 95 face #C0C0C0 / shadow #808080 for DIALOG 7500 and the gauge
 * (owner request 2026-11-13); the system colors under High Contrast. */
COLORREF is3_w95_face(void);
COLORREF is3_w95_shadow(void);

#endif /* IS3_GAUGE_H */
