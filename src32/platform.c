#include "platform.h"
#include "is3util.h"

#include <windows.h>
#include <string.h>

int is3_platform_selector(void)
{
    SYSTEM_INFO si;

    /* The original asks GetVersion first and takes selector 1 when the
     * reported version is >= 3.95, which under Win16 meant Windows 95.
     * That test cannot be reproduced meaningfully from Win32, and it is
     * moot: both it and the NT branch below resolve to _INST32I.EX_ on
     * x86.  We therefore take the NT branch, which is what every host
     * this port supports actually is, and read the architecture the
     * same way the original does.
     *
     * Under WOW64 a 32-bit process sees PROCESSOR_ARCHITECTURE = "x86",
     * which is the answer we want: the engine is a 32-bit x86 binary. */
    memset(&si, 0, sizeof si);
    GetSystemInfo(&si);

    switch (si.wProcessorArchitecture) {
    case PROCESSOR_ARCHITECTURE_INTEL: return IS3_SEL_NT_X86;
    case PROCESSOR_ARCHITECTURE_MIPS:  return IS3_SEL_NT_MIPS;
    case PROCESSOR_ARCHITECTURE_ALPHA: return IS3_SEL_NT_ALPHA;
    case PROCESSOR_ARCHITECTURE_PPC:   return IS3_SEL_NT_PPC;
    default:
        /* The original defaults to 2 for an unrecognized value rather
         * than failing, and so do we.  An ARM64 host running this as an
         * emulated x86 process still wants the x86 engine. */
        return IS3_SEL_NT_X86;
    }
}

const char *is3_engine_name(int selector)
{
    switch (selector) {
    case IS3_SEL_WIN95:
    case IS3_SEL_NT_X86:
    case IS3_SEL_WIN32S:   return "_INST32I.EX_";
    case IS3_SEL_NT_ALPHA: return "_INST32A.EX_";
    case IS3_SEL_NT_MIPS:  return "_INST32M.EX_";
    case IS3_SEL_NT_PPC:   return "_INST32P.EX_";
    case IS3_SEL_WIN16:    return NULL;
    default:               return NULL;
    }
}

static int exists(const char *path)
{
    DWORD a = GetFileAttributesA(path);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

is3_engine_result is3_resolve_engine(int selector, const char *srcdir,
                                     char *out, size_t out_cap)
{
    const char *name = is3_engine_name(selector);

    /* 32-bit container first -- this ordering is what makes a dropped-in
     * _INST32I.EX_ win over an existing _INST16.EX_. */
    if (name) {
        if (!is3_path_join(out, out_cap, srcdir, name))
            return IS3_ENGINE_MISSING;
        if (exists(out)) return IS3_ENGINE_FOUND_32;
    }

    /* The original falls back here and runs the 16-bit engine.  We
     * resolve it too, but only so the caller can name the file: a
     * 32-bit launcher has no way to execute an NE binary. */
    if (!is3_path_join(out, out_cap, srcdir, IS3_ENGINE_16))
        return IS3_ENGINE_MISSING;
    if (exists(out)) return IS3_ENGINE_ONLY_16;      /* Error 150 */

    out[0] = '\0';
    return IS3_ENGINE_MISSING;                       /* Error 102 */
}
