/* platform.h -- reimplementation of sub_0C70 and the engine-selection
 * jump table at 0x09DC.
 *
 * The original classifies the host into one of seven selectors and uses
 * a jump table to pick an engine container, falling back to the 16-bit
 * _INST16.EX_ whenever the architecture-specific 32-bit container is
 * absent from the package.
 *
 *   1  Windows 95 or later        _INST32I.EX_
 *   2  Windows NT, x86            _INST32I.EX_
 *   3  Windows NT, Alpha          _INST32A.EX_
 *   4  Windows NT, MIPS           _INST32M.EX_
 *   5  Windows NT, PowerPC        _INST32P.EX_
 *   6  Win 3.1x, no Win32s        _INST16.EX_   (no 32-bit attempt)
 *   7  Win 3.1x + Win32s >= 1.25  _INST32I.EX_
 *
 * Selectors 6 and 7 are unreachable on any host this port can run on,
 * and are retained only as named constants so the mapping stays legible
 * against the disassembly.  Note that selector 7 means Win32s runs the
 * THIRTY-TWO bit engine; Win32s is never a reason to use _INST16.EX_.
 *
 * The selection is driven entirely by the host and by which containers
 * the package ships.  Nothing inspects the application being installed.
 */
#ifndef IS3_PLATFORM_H
#define IS3_PLATFORM_H

#include <stddef.h>

enum {
    IS3_SEL_WIN95     = 1,
    IS3_SEL_NT_X86    = 2,
    IS3_SEL_NT_ALPHA  = 3,
    IS3_SEL_NT_MIPS   = 4,
    IS3_SEL_NT_PPC    = 5,
    IS3_SEL_WIN16     = 6,
    IS3_SEL_WIN32S    = 7
};

/* Classify the host.  Returns one of the IS3_SEL_* values. */
int is3_platform_selector(void);

/* The container the selector asks for, e.g. "_INST32I.EX_", or NULL if
 * the selector has no 32-bit container (selector 6). */
const char *is3_engine_name(int selector);

/* The 16-bit container every 32-bit selector falls back to. */
#define IS3_ENGINE_16 "_INST16.EX_"

typedef enum {
    IS3_ENGINE_FOUND_32 = 0,  /* out holds a 32-bit engine container   */
    IS3_ENGINE_ONLY_16  = 1,  /* only _INST16.EX_ present -> Error 150 */
    IS3_ENGINE_MISSING  = 2   /* nothing present        -> Error 102   */
} is3_engine_result;

/* Resolve the engine container the way sub_09CE does: try the
 * architecture's 32-bit container in srcdir, then _INST16.EX_.
 *
 * The original's probe is a bare FileExists with no version stamp or
 * compatibility check of any kind, and the 32-bit container is tried
 * FIRST.  Dropping a 32-bit engine into an otherwise 16-bit package is
 * therefore enough to make the launcher prefer it.  We reproduce that
 * ordering exactly, but report the 16-bit-only case distinctly instead
 * of launching something we cannot run.
 *
 * out is filled in all three cases, so the caller can name the file it
 * found (or looked for) in the error text. */
is3_engine_result is3_resolve_engine(int selector, const char *srcdir,
                                     char *out, size_t out_cap);

#endif /* IS3_PLATFORM_H */
