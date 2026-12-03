"""peico.py: icon groups of a PE (Windows 95's SHELL32.DLL, EXPLORER.EXE ...).

  peico.py <pe> list                 group ids and their images (w x h, bpp)
  peico.py <pe> get <id> <out.ico>   one group as an .ico file (all its images)
  peico.py <pe> sheet <out.png>      every group's 32 px image on a labeled sheet (PIL)
  peico.py <pe> bmp <id> <out.bmp>   bitmap resource <id> as a .bmp file

Added 2026-11-28 for the setup tool's Windows 95 file-type icons (picker.c
w95_icons); the owner's copies in the repo root are the sources."""
import struct, sys, io

def resources(d):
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
    def group(t):
        types = dict(entries(base))
        if t not in types: return {}
        res = {}
        for k, p in entries(base + (types[t] & 0x7fffffff)):
            lang, p2 = entries(base + (p & 0x7fffffff))[0]
            r, sz = struct.unpack_from('<II', d, base + p2)
            res[k] = d[off(r):off(r) + sz]
        return res
    return group

def build(groups, icons, gid):
    g = groups[gid]
    n = struct.unpack_from('<H', g, 4)[0]
    ents, data, info = [], b'', []
    off0 = 6 + 16 * n
    for j in range(n):
        w, h, cc, r, planes, bc, sz, iid = struct.unpack_from('<BBBBHHIH', g, 6 + j * 14)
        img = icons[iid]
        ents.append(struct.pack('<BBBBHHII', w, h, cc, r, planes, bc, len(img), off0 + len(data)))
        data += img
        info.append((w or 256, h or 256, bc))
    return struct.pack('<HHH', 0, 1, n) + b''.join(ents) + data, info

def main():
    d = open(sys.argv[1], 'rb').read()
    g = resources(d)
    groups, icons = g(14), g(3)
    if sys.argv[2] == 'list':
        for k in groups:
            print(k, build(groups, icons, k)[1])
    elif sys.argv[2] == 'get':
        k = sys.argv[3]
        k = int(k) if k.lstrip('-').isdigit() else k
        open(sys.argv[4], 'wb').write(build(groups, icons, k)[0])
    elif sys.argv[2] == 'bmp':
        # 2026-11-29: Windows 95's COMCTL32.DLL view toolbar (124) for the
        # setup tool's Browse... toolbar (picker.c tb_w95)
        v = g(2)[int(sys.argv[3])]
        hs, bc, cu = struct.unpack_from('<I', v, 0)[0], struct.unpack_from('<H', v, 14)[0], struct.unpack_from('<I', v, 32)[0]
        ncol = cu or (1 << bc if bc <= 8 else 0)
        off = 14 + hs + 4 * ncol
        open(sys.argv[4], 'wb').write(b'BM' + struct.pack('<IHHI', 14 + len(v), 0, 0, off) + v)
    elif sys.argv[2] == 'sheet':
        from PIL import Image, ImageDraw
        keys = list(groups)
        cols = 10
        rows = (len(keys) + cols - 1) // cols
        sheet = Image.new('RGB', (cols * 80, rows * 64), (192, 192, 192))
        dr = ImageDraw.Draw(sheet)
        for i, k in enumerate(keys):
            ico, info = build(groups, icons, k)
            try:
                im = Image.open(io.BytesIO(ico))
                im.size = (32, 32) if (32, 32) in im.info.get('sizes', [(32, 32)]) else im.size
                im = im.convert('RGBA')
            except Exception:
                continue
            x, y = (i % cols) * 80, (i // cols) * 64
            sheet.paste(im, (x + 24, y + 4), im)
            dr.text((x + 4, y + 46), str(k), fill=(0, 0, 0))
        sheet.save(sys.argv[3])

main()
