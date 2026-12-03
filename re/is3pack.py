#!/usr/bin/env python3
"""
Parser/splitter for the InstallShield3 "_INST32I.EX_" container
(Stirling Technologies, 1990-1995).  Magic 0x D8 79 AB 2A.

Layout, verified byte-exact against a 320704-byte sample:

  0x00  u32   magic            2A AB 79 D8   (LE 0xD879AB2A)
  0x04  u16   version          0x0100
  0x06  u16   reserved         0
  0x08  char* copyright, NOT length-prefixed, NOT NUL-terminated.
              Runs until the first non-printable byte.  69 bytes in
              the sample, ending ...'All Rights Reserve' (sic, truncated).
  +0    u16   member count
  +2    u16   reserved
  then `count` records, each:
        u32   offset of member data, absolute from start of file
        u32   compressed size
        u32   uncompressed size
        u32   reserved (0)
        u32   reserved (0)
        u16   len, char[len]   source name   (e.g. "INSTALL.EXE")
        u16   len, char[len]   extracted-as  (e.g. "_INS0432._MP")
  member data follows immediately after the last record.

NOTE the geometry comes BEFORE the two names in each record.  Parsing
names-first desynchronizes on record 2 and dumps garbage.

Members are stored back-to-back with no padding: record[n].offset +
record[n].csize == record[n+1].offset, and the last member ends exactly
at EOF.  Use that as your parse check.

Compression of the member payloads is NOT identified here.  The sibling
LZWSERV.EXE member ("LZW server") suggests LZW rather than the PKWare
DCL implode used by InstallShield .Z archives -- confirm before
assuming.  This tool only splits; it does not decompress.
"""
import struct, sys, os

MAGIC = 0xD879AB2A

class Member:
    __slots__ = ("src", "dst", "offset", "csize", "usize")
    def __init__(self, src, dst, offset, csize, usize):
        self.src, self.dst = src, dst
        self.offset, self.csize, self.usize = offset, csize, usize
    def __repr__(self):
        return ("<%s -> %s @%d c=%d u=%d>"
                % (self.src, self.dst, self.offset, self.csize, self.usize))

def parse(data):
    magic, ver = struct.unpack_from("<IH", data, 0)
    if magic != MAGIC:
        raise ValueError("bad magic %08X (expected %08X)" % (magic, MAGIC))
    p = 8
    while p < len(data) and 32 <= data[p] < 127:
        p += 1
    copyright_ = data[8:p].decode("latin1")
    count, _ = struct.unpack_from("<HH", data, p)
    p += 4
    members = []
    for _ in range(count):
        off, csz, usz, r1, r2 = struct.unpack_from("<5I", data, p)
        p += 20
        n = struct.unpack_from("<H", data, p)[0]; p += 2
        src = data[p:p+n].decode("latin1"); p += n
        n = struct.unpack_from("<H", data, p)[0]; p += 2
        dst = data[p:p+n].decode("latin1"); p += n
        members.append(Member(src, dst, off, csz, usz))
    return ver, copyright_, members, p

def check(members, dir_end, total):
    errs = []
    if members and members[0].offset != dir_end:
        errs.append("first member at %d but directory ends at %d"
                    % (members[0].offset, dir_end))
    for a, b in zip(members, members[1:]):
        if a.offset + a.csize != b.offset:
            errs.append("gap/overlap: %s ends %d, %s starts %d"
                        % (a.src, a.offset + a.csize, b.src, b.offset))
    if members:
        end = members[-1].offset + members[-1].csize
        if end != total:
            errs.append("last member ends %d, file is %d" % (end, total))
    return errs

def main(argv):
    if len(argv) < 2:
        print(__doc__); print("usage: is3pack.py <_INST32I.EX_> [outdir]")
        return 2
    data = open(argv[1], "rb").read()
    ver, cr, members, dir_end = parse(data)
    print("version    : 0x%04X" % ver)
    print("copyright  : %s" % cr)
    print("members    : %d, directory ends at 0x%X" % (len(members), dir_end))
    print()
    print("%-14s %-14s %9s %9s %9s %6s"
          % ("member", "extracts as", "offset", "csize", "usize", "ratio"))
    for m in members:
        print("%-14s %-14s %9d %9d %9d %5.2fx"
              % (m.src, m.dst, m.offset, m.csize, m.usize,
                 m.usize / m.csize if m.csize else 0))
    errs = check(members, dir_end, len(data))
    print()
    print("layout check: OK, %d bytes fully accounted for" % len(data)
          if not errs else "layout check FAILED:\n  " + "\n  ".join(errs))
    if len(argv) > 2:
        out = argv[2]
        os.makedirs(out, exist_ok=True)
        for m in members:
            path = os.path.join(out, m.src + ".bin")
            with open(path, "wb") as f:
                f.write(data[m.offset:m.offset + m.csize])
            print("wrote %s (%d bytes, still compressed)" % (path, m.csize))
    return 0

if __name__ == "__main__":
    sys.exit(main(sys.argv))
