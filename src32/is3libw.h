/* is3libw.h -- WRITER for the InstallShield3 "Z" archive (_SETUP*.LIB).
 *
 * Written for is3conv (Path B, 2026-11-12).  Layout traced from three
 * originals (Barbie's 16-bit _SETUP.LIB, the repo's _setup.lib and
 * Rugrats' _SETUP32.LIB), see FINDINGS "Z archive directory, full
 * layout":
 *
 * Header, 255 bytes, zero except
 *   0x00  8   magic 13 5D 65 8C 3A 01 02 00
 *   0x0C  u16 file count
 *   0x0E  u16 DOS date, 0x10 u16 DOS time
 *   0x12  u32 archive length (= file size)
 *   0x16  u32 total uncompressed size (Rugrats; junk in the other two)
 *   0x1A  u8  0xFF        0x21 u8 0xFF
 *   0x29  u32 folder table offset    0x2D u32 folder table size (11)
 *   0x31  u16 folder count (1)
 *   0x33  u32 file table offset      0x37 u32 file table size
 * Members, back to back from 255, each a DCL stream.
 * Folder record (11 bytes): u16 file count, u16 record size 11,
 *   u16 name length 0, 5 zero bytes.
 * File record: u8 0, u16 folder index, u32 usize, u32 csize, u32 data
 *   offset, u16 date, u16 time, u32 attributes, u16 record size
 *   (= 0x1E + name + 13), u32 0, u8 name length, name, then 13 bytes:
 *   u8 0, u32 file version MS, u32 file version LS, u32 0.
 *
 * is3lib.c's reader starts at the folder record and so reads every file
 * record 11 bytes early; its field offsets are that shifted view, and
 * they land on the right fields.  Archives written here parse with it.
 *
 * Portable: no windows.h. */
#ifndef IS3_LIBW_H
#define IS3_LIBW_H

#include <stddef.h>

typedef struct {
    char                 name[64];
    const unsigned char *data;      /* uncompressed member */
    size_t               size;
    unsigned short       dosdate, dostime;
    unsigned long        attrib;    /* 0x20 = archive */
    unsigned long        ver_ms, ver_ls;
} is3libw_member;

/* Build an archive in a malloc'd buffer (*out, *out_len; caller frees).
 * dosdate/dostime stamp the header.  Returns 0, or -1 on failure. */
int is3libw_build(const is3libw_member *m, int count,
                  unsigned short dosdate, unsigned short dostime,
                  unsigned char **out, size_t *out_len);

#endif /* IS3_LIBW_H */
