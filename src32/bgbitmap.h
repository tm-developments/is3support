/* bgbitmap.h -- the package's SETUP.BMP / SETUP16.BMP background bitmap.
 *
 * setup.exe v116 seg1: sub_4458 (which file), sub_5586 / sub_57A0 (load,
 * palette), sub_483E (class LgoBitmapCls), sub_475C (window), wndproc
 * 0x48C0 (LOGOBWNDPROC).  The bootstrap dialog (statusdlg.c) owns the
 * window's lifetime and placement, as sub_389A / sub_3AB8 / sub_3AEC and
 * the dialog's WM_DESTROY do in the original.  See re/FINDINGS.md, "the
 * background bitmap".
 */
#ifndef IS3_BGBITMAP_H
#define IS3_BGBITMAP_H

#include <windows.h>

#define IS3_BGBMP_CLASS  "LgoBitmapCls"     /* ds:0x0ED9 */
#define IS3_BGBMP_TITLE  "LgoBitmapWin"     /* ds:0x0EBF */

/* sub_483E: register the class once per process.  Returns 1 if it is
 * registered (now or before). */
int is3_bgbmp_register(HINSTANCE inst);

/* sub_4458: look for the bitmap in dir and load the first that exists.
 * Returns 0 on success (the caller still checks *hbm, as the original
 * does: a failed CreateDIBitmap returns 0 with no bitmap), else the
 * original's negative code (-2 none / unreadable, -1 no memory, -8 not a
 * usable BMP, -16 compressed).  *used receives the path tried, or "". */
int is3_bgbmp_load(const char *dir, HBITMAP *hbm, HPALETTE *hpal,
                   char *used, size_t usedcap);

/* sub_475C: create the (hidden) popup at the screen center, sized to the
 * bitmap.  The window owns hbm / hpal from here on and deletes them in
 * its WM_DESTROY.  Escape on it is posted to dlg as IDCANCEL.  Returns
 * NULL on failure, in which case the caller still owns the objects. */
HWND is3_bgbmp_create(HINSTANCE inst, HBITMAP hbm, HPALETTE hpal, HWND dlg);

/* The same class as the bootstrap dialog's animated icon (sub_3DC4 /
 * sub_4250 / sub_42E0 / sub_4B4E): an icon-kind block of up to 20 frames
 * (icons 7001..), a WS_CHILD window 7201 of SM_CXICON x SM_CYICON at
 * (x, y) in dlg's client area.  The window owns icons[0..count-1] from
 * here on; owned[i] != 0 marks one it may DestroyIcon (NULL: none).
 * Returns NULL on failure, in which case the caller still owns them. */
#define IS3_LGO_MAXICONS 20                 /* sub_4250: cmp $0x14 */
#define IS3_ID_LGOICON   7201               /* 0x1C21 */
HWND is3_lgoicon_create(HINSTANCE inst, HWND dlg, int x, int y,
                        const HICON *icons, const unsigned char *owned,
                        int count);

/* sub_42E0's icon half: once more than 90 ms have passed since the last
 * frame, show the next one (wrapping) and repaint the original's
 * (22,20)-(30,25) patch only (sub_4B4E). */
void is3_lgoicon_step(HWND h);

#endif /* IS3_BGBITMAP_H */
