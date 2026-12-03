"""Resolve NE relocation chains into a complete fixup-site map.

A single NE relocation record is the HEAD of a linked list. For a
non-additive fixup the word stored at the target location holds the
offset of the next site needing the same fixup; the chain ends at
0xFFFF. So one record can stand for dozens of call sites, and the raw
record count badly understates how often a symbol is used."""
import ne, ordmap, struct, sys

def chains(n, seg):
    d, base = n.d, seg['off']
    out = []
    for r in n.relocs(seg):
        if not r['kind'].startswith('import'): continue
        sym = ordmap.name(r['target'])
        if r['additive']:
            out.append((sym, [r['off']], True)); continue
        sites, off, guard = [], r['off'], 0
        while off != 0xFFFF and guard < 20000:
            if off + 2 > seg['length']: break
            sites.append(off)
            nxt = struct.unpack_from('<H', d, base + off)[0]
            if nxt == off: break
            off = nxt; guard += 1
        out.append((sym, sites, False))
    return out

if __name__ == '__main__':
    n = ne.NE(open(sys.argv[1], 'rb').read())
    seg = n.segs[0]
    res = chains(n, seg)
    res.sort(key=lambda x: -len(x[1]))
    total = sum(len(s) for _, s, _ in res)
    print('%s seg1: %d relocation records -> %d actual fixup sites\n'
          % (sys.argv[1], len(res), total))
    want = sys.argv[2:] 
    for sym, sites, add in res:
        if want and not any(w.lower() in sym.lower() for w in want): continue
        head = ', '.join('%04X' % s for s in sites[:14])
        more = '' if len(sites) <= 14 else ' ...+%d' % (len(sites)-14)
        print('%-34s %3d  %s%s' % (sym, len(sites), head, more))
