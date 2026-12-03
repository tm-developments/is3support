"""pemenu.py <pe> [id]: dump the RT_MENU resources of a PE (standard menu templates).

Prints each menu's items, indented by popup depth, with ids and flags.
Used 2026-11-28 to read Windows 95's SHELL32.DLL / COMDLG32.DLL 4.00.950
context menus (owner's copies, repo root)."""
import struct, sys

def resources(d, rtype):
    pe = struct.unpack_from('<I', d, 0x3c)[0]
    opt = pe + 24
    rva = struct.unpack_from('<I', d, opt + 96 + 2 * 8)[0]
    ns = struct.unpack_from('<H', d, pe + 6)[0]
    so = opt + struct.unpack_from('<H', d, pe + 20)[0]
    secs = [struct.unpack_from('<8sIIII', d, so + i * 40) for i in range(ns)]
    def off(r):
        for n, vs, va, rs, ra in secs:
            if va <= r < va + max(vs, rs): return ra + r - va
        raise ValueError(hex(r))
    base = off(rva)
    def entries(o):
        nn, ni = struct.unpack_from('<HH', d, o + 12)
        out = []
        for i in range(nn + ni):
            name, ptr = struct.unpack_from('<II', d, o + 16 + i * 8)
            if name & 0x80000000:
                s2 = base + (name & 0x7fffffff)
                ln = struct.unpack_from('<H', d, s2)[0]
                key = d[s2 + 2:s2 + 2 + ln * 2].decode('utf-16le')
            else:
                key = name
            out.append((key, ptr))
        return out
    types = dict(entries(base))
    if rtype not in types: return []
    res = []
    for k, p in entries(base + (types[rtype] & 0x7fffffff)):
        for lang, p2 in entries(base + (p & 0x7fffffff)):
            r, sz = struct.unpack_from('<II', d, base + p2)
            res.append((k, d[off(r):off(r) + sz]))
    return res

FL = [(0x10, 'POPUP'), (0x80, 'END'), (0x08, 'CHECKED'), (0x01, 'GRAYED'), (0x02, 'INACTIVE'),
      (0x20, 'MENUBREAK'), (0x40, 'BARBREAK'), (0x800, 'SEP?')]

def wstr(b, o):
    e = o
    while b[e:e + 2] != b'\0\0': e += 2
    return b[o:e].decode('utf-16le'), e + 2

def dump(b):
    ver, hdr = struct.unpack_from('<HH', b, 0)
    if ver != 0:
        return dumpex(b, hdr)
    o = 4 + hdr
    depth = 0
    stack = []
    while o < len(b) and (depth >= 0):
        fl = struct.unpack_from('<H', b, o)[0]; o += 2
        if fl & 0x10:
            t, o = wstr(b, o)
            print('  ' * (depth + 1) + 'POPUP "%s"%s' % (t, ' END' if fl & 0x80 else ''))
            stack.append(fl & 0x80)
            depth += 1
            continue
        iid = struct.unpack_from('<H', b, o)[0]; o += 2
        t, o = wstr(b, o)
        fs = ' '.join(n for v, n in FL if fl & v and v not in (0x10, 0x80))
        if not t and iid == 0 and not fs:
            print('  ' * (depth + 1) + 'SEPARATOR')
        else:
            print('  ' * (depth + 1) + '0x%04X "%s" %s' % (iid, t, fs))
        if fl & 0x80:
            while True:
                depth -= 1
                if depth < 0 or not stack: depth = -1; break
                if not stack.pop(): break
    return

def dumpex(b, hdr):
    o = 4 + hdr
    def items(o, depth):
        while True:
            typ, st, iid, wf = struct.unpack_from('<IIIH', b, o); o += 14
            t, o = wstr(b, o)
            o = (o + 3) & ~3
            ind = '  ' * (depth + 1)
            fs = []
            if typ & 0x800: fs.append('SEPARATOR')
            if typ & 0x100: fs.append('OWNERDRAW')
            if typ & 0x200: fs.append('RADIO')
            if st & 0x3: fs.append('GRAYED')
            if st & 0x8: fs.append('CHECKED')
            if st & 0x1000: fs.append('DEFAULT')
            if wf & 1:
                print(ind + 'POPUP 0x%04X "%s" %s' % (iid, t, ' '.join(fs)))
                o += 4
                o = items(o, depth + 1)
            elif typ & 0x800:
                print(ind + 'SEPARATOR')
            else:
                print(ind + '0x%04X "%s" %s' % (iid, t, ' '.join(fs)))
            if wf & 0x80: return o
    items(o, 0)

d = open(sys.argv[1], 'rb').read()
want = sys.argv[2] if len(sys.argv) > 2 else None
for k, b in resources(d, 4):
    if want and str(k) != want: continue
    print('MENU', k)
    dump(b)
