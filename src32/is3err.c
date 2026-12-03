#include "is3err.h"

/* Built-in texts.  Since 2026-11-13 (owner) these are the fallback: the
 * launcher shows the package's own _SETUP.DLL strings (main.c fail,
 * handoff.c), as the original does, and uses these only before the
 * package directory is known or when that DLL is unusable.  Error 103's
 * text is SETUP.EXE's own STRING 7067 in the original, so it is always
 * this one. */

const char *is3_error_text(is3_error e)
{
    switch (e) {
    case IS3E_NO_TEMP:
        return "Setup is unable to find a hard disk location to store "
               "temporary files.\n\nMake at least %dKB free disk space "
               "available and then try running Setup again.\n\nError 101.";
    case IS3E_BAD_PLATFORM:
        return "Setup requires a different version of Windows.  Check to "
               "make sure that you are running Setup on the Windows "
               "platform for which it is intended.\n\nError 102.";
    case IS3E_NO_SETUP_DLL:
        return "Setup is unable to find _SETUP.DLL, which is needed to "
               "complete the installation.\n\nError 103";
    case IS3E_EXEC_FAILED:
        return "Setup is unable to run a program needed to proceed with "
               "the installation. Restart your system and try again.\n\n"
               "Error 105.";
    case IS3E_NO_SCRIPT:
        return "Setup is unable to locate the script file <%s> which is "
               "needed to complete the installation. \n\nError 107.";
    case IS3E_BAD_QUOTE:
        return "Setup was started with a command line argument that "
               "contained an incomplete parameter quote '%s'. \n\nError 110.";
    case IS3E_NO_MEMORY:
        return "Insufficient memory available to run Setup. Close all "
               "other applications to make more memory available and try "
               "to run Setup again.\n\nError 111.";
    case IS3E_EXTRACT_FAILED:
        return "Setup is unable to decompress and copy all of the program "
               "files needed to proceed with the installation.  Contact "
               "your software vendor.\n\nError 112.";

    /* This condition has no counterpart in the original, which would
     * simply have run the 16-bit engine.  A 32-bit launcher cannot, so
     * say precisely that rather than reusing Error 102, whose text
     * blames the Windows version and would send the user hunting for
     * the wrong problem. */
    case IS3E_ENGINE_IS_16BIT:
        return "This installation package contains only a 16-bit setup "
               "engine (%s). A 16-bit engine cannot run on this version "
               "of Windows, and this launcher cannot substitute for it.\n\n"
               "Error 150.";

    case IS3E_NONE:
    default:
        return "";
    }
}

/* Error 150 on 32-bit Windows (owner 2026-11-15).  There the package's
 * own 16-bit SETUP.EXE runs (NTVDM), so the box says so instead of
 * blaming the Windows version.  64-bit Windows -- every system the x64
 * MSI installs on -- keeps the text above. */
const char *is3_error_text_16bit_native32(void)
{
    return "This installation package contains only a 16-bit setup "
           "engine (%s), which this 32-bit launcher cannot run.\n\n"
           "This version of Windows is 32-bit and can run the package's "
           "own 16-bit setup: run SETUP.EXE from the package folder "
           "instead of this launcher.\n\nError 150.";
}

/* _setup.dll STRING 7110, the caption of the original's error boxes. */
const char *is3_error_title(void)
{
    return "Setup Initialization Error";
}

int is3_error_strid(is3_error e)
{
    switch (e) {
    case IS3E_NO_TEMP:        return 7063;
    case IS3E_BAD_PLATFORM:   return 7065;
    case IS3E_NO_SETUP_DLL:   return 7067;
    case IS3E_EXEC_FAILED:    return 7062;
    case IS3E_NO_SCRIPT:      return 7061;
    case IS3E_BAD_QUOTE:      return 7066;
    case IS3E_NO_MEMORY:      return 7068;
    case IS3E_EXTRACT_FAILED: return 7064;
    default:                  return 0;   /* port addition */
    }
}
