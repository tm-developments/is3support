"""pecur.py <pe> list | <pe> get <id> <out.cur> | <pe> png <id> <out.png>: cursor groups of a PE."""
import struct, sys
sys.path.insert(0, __file__.rsplit('\\', 1)[0])

def tree(d):
    pe = struct.unpack_from('<I', d, 0x3c)[0]
    opt = pe + 24
    dd = opt + 96
    rva = struct.unpack_from('<I', d, dd + 2 * 8)[0]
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
    def leaf(ptr):
        o = base + (ptr & 0x7fffffff)
        e = entries(o)[0]
        de = base + e[1]
        r, sz = struct.unpack_from('<II', d, de)
        return d[off(r):off(r) + sz]
    types = dict(entries(base))
    def group(t):
        if t not in types: return []
        o = base + (types[t] & 0x7fffffff)
        return [(k, leaf(p)) for k, p in entries(o)]
    return group

d = open(sys.argv[1], 'rb').read()
g = tree(d)
groups = dict(g(12))
curs = dict(g(1))
def build(gid):
    b = groups[gid]
    n = struct.unpack_from('<H', b, 4)[0]
    ents, data = [], b''
    off0 = 6 + 16 * n
    for j in range(n):
        w, h, planes, bc, sz, cid = struct.unpack_from('<HHHHIH', b, 6 + j * 14)
        raw = curs[cid]
        hx, hy = struct.unpack_from('<HH', raw, 0)
        img = raw[4:]
        bh = struct.unpack_from('<i', img, 8)[0]
        ents.append(struct.pack('<BBBBHHII', w & 0xff, (bh // 2) & 0xff, 0, 0, hx, hy, len(img), off0 + len(data)))
        data += img
    return struct.pack('<HHH', 0, 2, n) + b''.join(ents) + data, (hx, hy)
if sys.argv[2] == 'list':
    for k in groups:
        c, hs = build(k)
        print(k, len(c), 'hotspot', hs)
elif sys.argv[2] == 'get':
    key = sys.argv[3]
    key = int(key) if key.isdigit() else key
    c, hs = build(key)
    open(sys.argv[4], 'wb').write(c)
    print('hotspot', hs)
