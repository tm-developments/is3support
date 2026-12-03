/* is3lib.h -- reader for the InstallShield3 "Z" archive, used by
 * _SETUP.LIB / _SETUP32.LIB / _SETUP3<arch>.LIB and by the DATA.* payload
 * archives.
 *
 * Header (first 255 bytes):
 *   0x00  8    magic 13 5D 65 8C 3A 01 02 00
 *   0x0C  u16  file count
 *   0x12  u32  total archive length (equals the file size)
 *   0x29  u32  directory offset
 *
 * Directory entry, variable length:
 *   +0x00  40   fixed fields, including
 *            +0x0E u32 uncompressed size
 *            +0x12 u32 compressed size
 *            +0x1A u32 DOS date/time
 *            +0x1E u32 attributes
 *            +0x22 u16 record length (= 43 + name length)
 *   +0x28  u8   name length
 *   +0x29  ..   name, not NUL-terminated, followed by 2 bytes padding
 *
 * Members are stored back to back starting at 255, so the reader
 * accumulates compressed sizes to find each one.
 * CORRECTION 2026-11-12: there IS a per-entry data offset, and the
 * offsets above are a shifted view: 0x29 points at an 11-byte folder
 * record, and the file records start after it, so every field here is
 * the real one + 11.  The fields read still land right; the full layout
 * is in is3libw.h.  Member data is PKWare DCL imploded; see blast.h.
 */
#ifndef IS3_LIB_H
#define IS3_LIB_H

#include <stddef.h>

#define IS3LIB_DATA_START   255
#define IS3LIB_MAX_FILES    256
#define IS3LIB_MAX_NAME     64

enum {
    IS3LIB_OK            =  0,
    IS3LIB_ERR_MAGIC     = -1,
    IS3LIB_ERR_TRUNCATED = -2,
    IS3LIB_ERR_COUNT     = -3,
    IS3LIB_ERR_LAYOUT    = -4
};

typedef struct {
    char          name[IS3LIB_MAX_NAME];
    unsigned long offset;      /* computed, not stored */
    unsigned long csize;
    unsigned long usize;
    unsigned long dostime;     /* low word DOS date, high word DOS time */
    unsigned long attrib;
    unsigned long ver_ms;      /* file version from the record's tail  */
    unsigned long ver_ls;      /* (Path B, 2026-11-12; see is3libw.h)  */
    int           stored;      /* kept uncompressed: flag 0x10 at +0x24
                                  (InstallShield Express libraries,
                                  2026-11-14), csize == usize */
} is3lib_entry;

typedef struct {
    int           count;
    unsigned long archive_len;
    unsigned long dir_offset;
    is3lib_entry  file[IS3LIB_MAX_FILES];
} is3lib_archive;

int is3lib_parse(const unsigned char *data, size_t size, is3lib_archive *out);

/* Case-insensitive lookup; returns NULL when absent. */
const is3lib_entry *is3lib_find(const is3lib_archive *a, const char *name);

/* Decompress one member.  out must have room for entry->usize bytes. */
int is3lib_extract(const unsigned char *data, size_t size,
                   const is3lib_entry *e, unsigned char *out, size_t out_cap);

/* ---- engine compatibility pre-flight ----
 *
 * The 32-bit engine resolves the support library itself, using the same
 * _SETUP.LIB -> _SETUP32.LIB -> _SETUP3<arch>.LIB chain as the launcher,
 * and requires _ISUSER.DLL and _ISRES.DLL from it.  When they are absent,
 * or present but 16-bit, it fails with its own dialog:
 *
 *   "Setup requires _SETUP.DLL and _ISRES.DLL (located in _SETUP.LIB) in
 *    order to operate properly.  Please ensure these files are located
 *    with SETUP.EXE."
 *
 * That dialog appears after the engine has started, so the launcher sees
 * a successful exec and reports nothing.  Checking up front converts it
 * into a clear refusal.  The test is the member's image type, not its
 * name: names are identical between 16- and 32-bit packages. */
typedef enum {
    IS3LIB_COMPAT_OK       = 0,  /* _ISRES.DLL present and 32-bit (PE)  */
    IS3LIB_COMPAT_16BIT    = 1,  /* present but 16-bit (NE)             */
    IS3LIB_COMPAT_MISSING  = 2,  /* _ISRES.DLL not in this library      */
    IS3LIB_COMPAT_UNKNOWN  = 3   /* could not decompress or classify    */
} is3lib_compat;

/* Classify the member named `name` (e.g. "_ISRES.DLL") inside the
 * archive.  data/size are the whole archive image. */
is3lib_compat is3lib_member_bitness(const unsigned char *data, size_t size,
                                    const is3lib_archive *a, const char *name);

/* Convenience: classify the library as a whole by testing _ISRES.DLL. */
is3lib_compat is3lib_engine_compat(const unsigned char *data, size_t size,
                                   const is3lib_archive *a);

/* The _SETUP*.LIB fallback chain, in the order both the launcher and the
 * engine try it.  selector is an IS3_SEL_* value from platform.h; pass 0
 * for the generic chain only.  Returns a NULL-terminated static list. */
const char *const *is3lib_chain(int selector);

const char *is3lib_strerror(int err);

#endif /* IS3_LIB_H */
