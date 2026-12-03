/* setupres.h -- the package's own _SETUP.DLL resources (DIALOG 7500,
 * ICON 7001, STRING 7111), read without loading the DLL.
 *
 * The original (sub_389A, 0x392E..0x3990) creates DIALOG 7500 with
 * CreateDialogParam(hSetupDll, 7500, ...), so the dialog text, layout,
 * icon and the minimum-show string all come from the copy in the
 * package, and differ between packages (FINDINGS "Package _SETUP.DLL
 * copies differ").  A 32-bit process cannot LoadLibrary the 16-bit NE
 * DLL, so ne2pe.c converts its resources to Win32 form in memory.
 *
 * Owner decision 2026-11-12 (supersedes the earlier "keep the built-in
 * template" decision of the same day): use the package's copy.  Owner
 * decision 2026-11-13: no built-in DIALOG 7500 / STRING 7111 at all (the
 * original has none); only ICON 7001 falls back to the launcher's own,
 * as the original's does.  A 32-bit (PE) _SETUP.DLL, which the original
 * could not load, is read too (port addition). */
#ifndef IS3_SETUPRES_H
#define IS3_SETUPRES_H

#include <windows.h>

/* Read <dir>\_SETUP.DLL.  Returns 16 or 32 (its image type) when its
 * resources were read, 0 when it is missing or unusable (then: no
 * DIALOG 7500, SETUP.EXE's own icon).  why gets a short reason for the log. */
int is3_setupres_open(const char *dir, char *why, size_t why_cap);

/* The Win32 DLGTEMPLATE of dialog id, or NULL.  Valid until close. */
const DLGTEMPLATE *is3_setupres_dialog(unsigned id);

/* Icon group id, best size for cx x cy; NULL when absent.  The caller
 * owns the icon (DestroyIcon). */
HICON is3_setupres_icon(unsigned id, int cx, int cy);

/* String id in the ANSI code page; returns its length, 0 when absent. */
int is3_setupres_string(unsigned id, char *out, int cap);

void is3_setupres_close(void);

/* PORT (owner decision 2026-11-13): error texts.  The original loads its
 * error-box strings (7061..7068) and caption (7110) from the package's
 * _SETUP.DLL, so a localized _SETUP.DLL localizes them; only Error 103's
 * text (7067) is SETUP.EXE's own.  main.c names the package directory
 * once it is known; is3_setupres_pkgstring then reads string id from that
 * _SETUP.DLL, opening it on first use unless the bootstrap dialog already
 * has (never reopened, so DIALOG 7500's template stays valid).  Returns
 * the length, 0 when there is no directory yet, no usable _SETUP.DLL or
 * no such string: the caller then uses its built-in text. */
void is3_setupres_set_dir(const char *dir);
int  is3_setupres_pkgstring(unsigned id, char *out, int cap);

/* PORT (owner field round 3, 2026-11-16, Magaya): the package's own
 * 16-bit setup program.  The original's icons that _SETUP.DLL lacks come
 * from its own module (sub_5158: LoadIcon(hSetupDll), else
 * LoadIcon(hInstance)), i.e. the package's SETUP.EXE stub, which a
 * vendor may have reiconed (Magaya: the later computer-with-CD icon in
 * the stub and in _SETUP.DLL's SETUP_ICON1/2).  main.c names the stub
 * (the -is3pkg file, else <package>\SETUP.EXE); it is read on first use,
 * NE only.  Returns the icon (caller destroys it) or NULL: the caller
 * then uses the launcher's own. */
void  is3_setupres_set_stub(const char *path);
HICON is3_setupres_stub_icon(unsigned id, int cx, int cy);

#endif /* IS3_SETUPRES_H */
