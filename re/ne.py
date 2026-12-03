"""Minimal NE (Windows 3.x New Executable) reader: header, segments,
relocations, entry/resident names.  Relocation records are the useful
part -- every imported call is named there by module + ordinal."""
import struct, sys

ADDR_T = {0:'lobyte',2:'segment',3:'far_ptr32',5:'offset16',11:'ptr48',13:'offset32'}
REL_T  = {0:'internal',1:'import_ord',2:'import_name',3:'osfixup'}

class NE:
    def __init__(self, data):
        self.d = data
        self.h = struct.unpack_from('<I', data, 0x3C)[0]
        if data[self.h:self.h+2] != b'NE': raise ValueError('not NE')
        g = lambda o, f='<H': struct.unpack_from(f, data, self.h+o)[0]
        self.flags      = g(0x0C)
        self.autodata   = g(0x0E)
        self.heap       = g(0x10); self.stack = g(0x12)
        self.cs_ip      = g(0x14,'<I'); self.ss_sp = g(0x18,'<I')
        self.nsegs      = g(0x1C); self.nmods = g(0x1E)
        self.segtab     = g(0x22); self.restab = g(0x26)
        self.modtab     = g(0x28); self.imptab = g(0x2A)
        self.align      = g(0x32) or 9
        self.target     = data[self.h+0x36]
        self.expver     = g(0x3E)
        self.mods = []
        for i in range(self.nmods):
            no = struct.unpack_from('<H', data, self.h+self.modtab+i*2)[0]
            p = self.h + self.imptab + no
            self.mods.append(data[p+1:p+1+data[p]].decode('latin1'))
        self.segs = []
        for i in range(self.nsegs):
            o = self.h + self.segtab + i*8
            sec, ln, fl, ma = struct.unpack_from('<4H', data, o)
            self.segs.append(dict(idx=i+1, off=sec << self.align,
                                  length=ln or 0x10000, flags=fl, minalloc=ma,
                                  code=not (fl & 1), reloc=bool(fl & 0x0100)))
    def impname(self, off):
        p = self.h + self.imptab + off
        return self.d[p+1:p+1+self.d[p]].decode('latin1')
    def relocs(self, seg):
        if not seg['reloc']: return []
        p = seg['off'] + seg['length']
        n = struct.unpack_from('<H', self.d, p)[0]; p += 2
        out = []
        for _ in range(n):
            at, rt, off, a, b = struct.unpack_from('<BBHHH', self.d, p); p += 8
            additive = bool(rt & 4); rt &= 3
            if rt == 1:   tgt = '%s.%d' % (self.mods[a-1] if a-1 < len(self.mods) else '?%d'%a, b)
            elif rt == 2: tgt = '%s.%s' % (self.mods[a-1] if a-1 < len(self.mods) else '?%d'%a, self.impname(b))
            elif rt == 0: tgt = 'seg%d:%04X' % (a & 0xFF, b) if (a & 0xFF) != 0xFF else 'movable_entry#%d' % b
            else:         tgt = 'osfixup(%d,%d)' % (a, b)
            out.append(dict(off=off, type=ADDR_T.get(at, str(at)),
                            kind=REL_T[rt], target=tgt, additive=additive))
        return out
    def resident_names(self):
        p = self.h + self.restab; out = []
        while self.d[p]:
            l = self.d[p]
            out.append((self.d[p+1:p+1+l].decode('latin1'),
                        struct.unpack_from('<H', self.d, p+1+l)[0]))
            p += 1 + l + 2
        return out

def report(path):
    ne = NE(open(path,'rb').read())
    print('=== %s ===' % path)
    print('flags 0x%04X  segs %d  CS:IP %d:%04X  SS:SP %d:%04X  heap %d stack %d'
          % (ne.flags, ne.nsegs, ne.cs_ip>>16, ne.cs_ip&0xFFFF,
             ne.ss_sp>>16, ne.ss_sp&0xFFFF, ne.heap, ne.stack))
    print('expected win ver %d.%d   modules: %s'
          % (ne.expver>>8, ne.expver&0xFF, ', '.join(ne.mods)))
    print('resident names:', ', '.join('%s@%d' % r for r in ne.resident_names()))
    allr = {}
    for s in ne.segs:
        r = ne.relocs(s)
        print('\nseg%d  %s  file@0x%06X len %d  flags 0x%04X  %d relocs'
              % (s['idx'], 'CODE' if s['code'] else 'DATA', s['off'],
                 s['length'], s['flags'], len(r)))
        for x in r:
            if x['kind'].startswith('import'):
                allr.setdefault(x['target'], []).append((s['idx'], x['off']))
    print('\n--- distinct imported symbols (%d) ---' % len(allr))
    for t in sorted(allr, key=lambda k: (k.split('.')[0], int(k.split('.')[1]) if k.split('.')[1].isdigit() else 0)):
        print('  %-14s  x%-3d  at %s' % (t, len(allr[t]),
              ', '.join('seg%d:%04X' % p for p in allr[t][:6])))

if __name__ == '__main__':
    for p in sys.argv[1:]: report(p); print()

def nonresident_names(ne):
    import struct
    off = struct.unpack_from('<I', ne.d, ne.h+0x2C)[0]
    ln  = struct.unpack_from('<H', ne.d, ne.h+0x20)[0]
    p, end, out = off, off+ln, []
    while p < end and ne.d[p]:
        l = ne.d[p]
        out.append((ne.d[p+1:p+1+l].decode('latin1'),
                    struct.unpack_from('<H', ne.d, p+1+l)[0]))
        p += 1 + l + 2
    return out

def entry_table(ne):
    import struct
    p = ne.h + struct.unpack_from('<H', ne.d, ne.h+0x04)[0]
    ordn, out = 1, []
    while True:
        cnt = ne.d[p]
        if cnt == 0: break
        typ = ne.d[p+1]; p += 2
        for _ in range(cnt):
            if typ == 0:
                out.append((ordn, None, None, 'unused'))
            elif typ == 0xFF:
                fl = ne.d[p]; seg = ne.d[p+3]
                off = struct.unpack_from('<H', ne.d, p+4)[0]; p += 6
                out.append((ordn, seg, off, 'movable%s' % (' EXPORTED' if fl & 1 else '')))
            else:
                fl = ne.d[p]
                off = struct.unpack_from('<H', ne.d, p+1)[0]; p += 3
                out.append((ordn, typ, off, 'fixed%s' % (' EXPORTED' if fl & 1 else '')))
            ordn += 1
    return out

RT = {1:'CURSOR',2:'BITMAP',3:'ICON',4:'MENU',5:'DIALOG',6:'STRING',7:'FONTDIR',
      8:'FONT',9:'ACCELERATOR',10:'RCDATA',11:'MESSAGETABLE',12:'GROUP_CURSOR',
      14:'GROUP_ICON',16:'VERSION'}

def resources(ne):
    import struct
    base = ne.h + struct.unpack_from('<H', ne.d, ne.h+0x24)[0]
    if base == ne.h + struct.unpack_from('<H', ne.d, ne.h+0x26)[0]: return []
    shift = struct.unpack_from('<H', ne.d, base)[0]
    p = base + 2
    def nm(v):
        if v & 0x8000: return v & 0x7FFF
        q = base + v
        return ne.d[q+1:q+1+ne.d[q]].decode('latin1')
    out = []
    while True:
        tid = struct.unpack_from('<H', ne.d, p)[0]
        if tid == 0: break
        cnt = struct.unpack_from('<H', ne.d, p+2)[0]; p += 8
        t = nm(tid); tname = RT.get(t, str(t)) if isinstance(t, int) else repr(t)
        for _ in range(cnt):
            off, ln, fl, rid = struct.unpack_from('<4H', ne.d, p); p += 12
            out.append((tname, nm(rid), off << shift, ln << shift, fl))
    return out
