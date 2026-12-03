/* is3err.h -- the launcher's error taxonomy.
 *
 * Codes 101-112 are the original's, recovered from the string table in
 * _setup.dll (ids 7060-7068) and from setup.exe's own table (id 7067).
 * The numeric code appears in the message text the user sees, so the
 * numbering is part of the observable behavior and is preserved.
 *
 * Codes 150+ are additions by this port, for conditions the original
 * could not distinguish.  They are deliberately outside the original
 * range so a support log never confuses the two.
 */
#ifndef IS3_ERR_H
#define IS3_ERR_H

typedef enum {
    IS3E_NONE            = 0,
    IS3E_NO_TEMP         = 101,  /* no temp location with enough room   */
    IS3E_BAD_PLATFORM    = 102,  /* engine for this platform not found  */
    IS3E_NO_SETUP_DLL    = 103,  /* _SETUP.DLL missing                  */
    IS3E_EXEC_FAILED     = 105,  /* engine failed to launch             */
    IS3E_NO_SCRIPT       = 107,  /* script file not found               */
    IS3E_BAD_QUOTE       = 110,  /* unterminated quote in command line  */
    IS3E_NO_MEMORY       = 111,  /* insufficient memory                 */
    IS3E_EXTRACT_FAILED  = 112,  /* decompress / copy failure           */

    /* --- additions by this port --- */
    IS3E_ENGINE_IS_16BIT = 150   /* only a 16-bit engine is available   */
} is3_error;

/* Message text for a code.  %s / %d placeholders match the original's
 * wherever the original had them. */
const char *is3_error_text(is3_error e);

/* Error 150's text on 32-bit Windows, where the package's own 16-bit
 * SETUP.EXE can run (one %s: the engine container's name). */
const char *is3_error_text_16bit_native32(void);

/* The original's string-table id for a code, or 0 for port additions.
 * Useful if you later load the text from _setup.dll instead. */
int is3_error_strid(is3_error e);

/* _setup.dll STRING 7110 "Setup Initialization Error": the error-box
 * caption, and one of the four [SharedErrors] entries in _iserr31.ini. */
const char *is3_error_title(void);

#endif /* IS3_ERR_H */
