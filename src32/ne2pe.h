/* ne2pe.h -- convert a 16-bit (NE) resource DLL into a 32-bit (PE)
 * resource-only DLL with the same resource types and IDs.
 *
 * Path B (HANDOFF section 7, owner decision 2026-11-12): a pure 16-bit
 * package carries its whole wizard UI in an NE _ISRES.DLL, which the
 * 32-bit engine cannot load.  is3conv uses this module to rebuild it.
 *
 * What InstallShield itself did (traced 2026-11-12, FINDINGS "Path B:
 * 16- vs 32-bit _ISRES.DLL"): its own 32-bit _isres.dll has the same 50
 * dialogs, 23 bitmaps, icon, group icon, version and string tables as
 * the 16-bit one, with the SAME dialog units and fonts.  So the faithful
 * conversion is a format conversion only -- no relayout.
 *
 * Per type:
 *   DIALOG       Win16 DLGTEMPLATE -> Win32 DLGTEMPLATE (exstyle 0, wide
 *                strings, 0xFFFF ordinals, DWORD-aligned items).  The
 *                Borland BWCC class "BorShade" becomes an etched STATIC
 *                (deviation: Win32 refuses a dialog with an unregistered
 *                class, and the 32-bit engine never loads BWCC32.DLL).
 *   STRING       Pascal ANSI strings -> counted UTF-16 strings.
 *   MENU, ACCELERATOR, VERSION   structural conversion (ANSI -> UTF-16).
 *   BITMAP, ICON, GROUP_ICON, CURSOR, GROUP_CURSOR   same bytes, trimmed
 *                to their real size (NE lengths are rounded up to the
 *                alignment unit, 512 bytes in _ISRES.DLL).
 *   anything else   copied as is (padded length kept).
 *
 * The PE written mirrors the original 32-bit _isres.dll: image base
 * 0x10000000, no entry point, sections .rsrc and an 8-byte .reloc,
 * language 1033 (0x0409), linker 4.20, subsystem 4.0 GUI.
 *
 * Portable: no windows.h.  ANSI -> UTF-16 goes through a caller-supplied
 * callback (is3conv passes MultiByteToWideChar(CP_ACP); the host harness
 * a Windows-1252 table). */
#ifndef IS3_NE2PE_H
#define IS3_NE2PE_H

#include <stddef.h>

/* Convert n ANSI bytes to UTF-16 (no terminator added).  Returns the
 * number of UTF-16 units written (<= cap), or -1. */
typedef int (*ne2pe_a2w)(const char *s, size_t n, unsigned short *out, size_t cap);

typedef struct {
    int            is_name;
    unsigned short id;
    char           name[64];        /* uppercase, when is_name */
} ne2pe_id;

typedef struct {
    ne2pe_id       type, name;
    unsigned char *data;            /* malloc'd, Win32 format */
    size_t         size;
} ne2pe_res;

typedef struct {
    ne2pe_res *r;
    int        count, cap;
    char       log[2048];           /* human-readable notes: deviations, drops */
} ne2pe_list;

/* Parse the NE image and convert every resource.  Returns 0 or -1 (with
 * a reason in out->log). */
int  ne2pe_convert(const unsigned char *ne, size_t size, ne2pe_a2w a2w,
                   ne2pe_list *out);

/* Read every resource of a PE image (raw bytes, no conversion).  Used to
 * fill resources the 16-bit DLL lacks from a reference 32-bit DLL. */
int  ne2pe_read_pe(const unsigned char *pe, size_t size, ne2pe_list *out);

/* Find by type/id; NULL when absent. */
const ne2pe_res *ne2pe_find(const ne2pe_list *l, const ne2pe_id *type,
                            const ne2pe_id *name);

/* Append a copy of r (deep copy of the data). */
int  ne2pe_add_copy(ne2pe_list *l, const ne2pe_res *r);

/* Write a resource-only PE DLL holding the list.  *out is malloc'd. */
int  ne2pe_write_dll(const ne2pe_list *l, unsigned char **out, size_t *out_len);

/* Image type of a DOS/Windows executable: 16 (NE), 32 (PE), 0 neither. */
int  ne2pe_bitness(const unsigned char *d, size_t n);

void ne2pe_free(ne2pe_list *l);

#endif /* IS3_NE2PE_H */
