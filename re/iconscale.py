#!/usr/bin/env python3
"""iconscale.py -- large sizes for the launcher's setup icon.

Owner decision 2026-11-17: setup32.exe's icon 7001 (the original
SETUP.EXE's one image, 32x32 in 16 colors) gets 48, 64, 128 and 256 px
images for Explorer's large views.  Owner 2026-11-17 (later): the xBR
images discarded; the large sizes are the original scaled up by nearest
neighbor (hard pixels, no new colors).  The original image is copied into the output byte for byte and
stays the first entry, so every place that loads the icon at 32 px (or
lets Windows shrink it to 16 px) looks exactly as before.

    iconscale.py <in.ico> <out.ico> [<preview dir>]

Method: nearest neighbor from the 32 px original (each output pixel
the source pixel under its center): 64, 128 and 256 px are exact 2x,
4x and 8x blocks; 48 px (1.5x) alternates 2 and 1 px wide columns and
rows.  Every pixel is fully opaque or fully clear, in the original's
16 colors.  Pure Python, deterministic: the same input gives the same
bytes.  256 px is
stored as PNG (Vista and later; XP uses the BMP sizes up to 48).
"""
import struct
import sys
import zlib
SUB16 = 1



# ---------------------------------------------------------------- ICO in
def read_ico(path):
    d = open(path, 'rb').read()
    _, typ, n = struct.unpack('<HHH', d[:6])
    if typ != 1:
        sys.exit('%s: not an icon file' % path)
    out = []
    for i in range(n):
        ent = d[6 + 16 * i:22 + 16 * i]
        size, off = struct.unpack('<II', ent[8:16])
        out.append((ent, d[off:off + size]))
    return out


def decode_dib(img):
    """Paletted DIB icon image -> (w, h, premultiplied RGBA ints, inverts)."""
    hsz, w, h2, _, bpp, comp = struct.unpack('<IiiHHI', img[:20])
    if comp != 0 or bpp not in (1, 4, 8):
        sys.exit('iconscale: expected a paletted icon image (got %d bpp)' % bpp)
    h = h2 // 2
    ncol = struct.unpack('<I', img[32:36])[0] or (1 << bpp)
    pal = [img[hsz + 4 * i:hsz + 4 * i + 3] for i in range(ncol)]
    xstride = ((w * bpp + 31) // 32) * 4
    astride = ((w + 31) // 32) * 4
    xo = hsz + 4 * ncol
    ao = xo + xstride * h
    px, inverts = [], 0
    for y in range(h):
        row = h - 1 - y
        xr = img[xo + row * xstride:xo + (row + 1) * xstride]
        ar = img[ao + row * astride:ao + (row + 1) * astride]
        for x in range(w):
            if bpp == 4:
                idx = (xr[x >> 1] >> (0 if x & 1 else 4)) & 15
            elif bpp == 8:
                idx = xr[x]
            else:
                idx = (xr[x >> 3] >> (7 - (x & 7))) & 1
            b, g, r = pal[idx]
            if (ar[x >> 3] >> (7 - (x & 7))) & 1:
                if r or g or b:
                    inverts += 1      # screen-inverting pixel: shown clear
                px.append((0, 0, 0, 0))
            else:
                px.append((r, g, b, 255))
    return w, h, px, inverts


# ---------------------------------------------------------------- nearest
def nearest(w, h, px, n):
    """Nearest-neighbor scale of a w x h image to n x n: each output
    pixel takes the source pixel under its center (32 -> 64 / 128 / 256
    whole 2 / 4 / 8 px blocks; 48 alternates 2 and 1 px columns / rows)."""
    out = []
    for oy in range(n):
        sy = min(h - 1, ((2 * oy + 1) * h) // (2 * n))
        for ox in range(n):
            sx = min(w - 1, ((2 * ox + 1) * w) // (2 * n))
            out.append(px[sy * w + sx])
    return out


# ---------------------------------------------------------------- out
def _straight(p):
    r, g, b, a = p
    if a == 0:
        return 0, 0, 0, 0
    return (min(255, round(r * 255 / a)), min(255, round(g * 255 / a)),
            min(255, round(b * 255 / a)), a)


def bmp_image(n, px):
    xor = bytearray()
    astride = ((n + 31) // 32) * 4
    andm = bytearray()
    for y in range(n - 1, -1, -1):
        mrow = bytearray(astride)
        for x in range(n):
            r, g, b, a = _straight(px[y * n + x])
            xor += bytes((b, g, r, a))
            if a == 0:
                mrow[x >> 3] |= 0x80 >> (x & 7)
        andm += mrow
    hdr = struct.pack('<IiiHHIIiiII', 40, n, 2 * n, 1, 32, 0,
                      len(xor) + len(andm), 0, 0, 0, 0)
    return hdr + bytes(xor) + bytes(andm)


def png_image(n, px):
    raw = bytearray()
    for y in range(n):
        raw.append(0)
        for x in range(n):
            raw += bytes(_straight(px[y * n + x]))

    def chunk(t, data):
        c = t + data
        return struct.pack('>I', len(data)) + c + struct.pack('>I', zlib.crc32(c))
    return (b'\x89PNG\r\n\x1a\n' +
            chunk(b'IHDR', struct.pack('>IIBBBBB', n, n, 8, 6, 0, 0, 0)) +
            chunk(b'IDAT', zlib.compress(bytes(raw), 9)) +
            chunk(b'IEND', b''))


def main():
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    src = read_ico(sys.argv[1])
    pick = [i for i, (ent, img) in enumerate(src) if ent[0] == 32 and ent[1] == 32]
    if len(src) != 1 or not pick:
        sys.exit('iconscale: expected the original one-image 32x32 icon')
    ent0, img0 = src[0]
    w, h, px, inv = decode_dib(img0)
    if inv:
        print('iconscale: %d screen-inverting pixel(s) drawn clear' % inv)

    sizes = {n: nearest(w, h, px, n) for n in (48, 64, 128, 256)}

    # The original's own pixels again at 32 bpp: Windows ranks color depth
    # above size, so without it a 32-bit display would get the 48 px image
    # shrunk for every 32 and 16 px load (re/bigicon_test.c B, C).
    sizes[32] = px
    # And 16 px as Windows drew the original there, else a 32-bpp source
    # is shrunk smoothly.  Measured (bigicon_test C): the color is the
    # pixel at (2x+1, 2y+1); the mask shrinks BLACKONWHITE (AND), so a
    # pixel is opaque when any of its 2x2 block is, and an opaque pixel
    # whose sample is clear shows the clear pixel's color: black.
    small = []
    for y in range(16):
        for x in range(16):
            blk = [px[(2 * y + j) * w + 2 * x + i] for j in (0, 1) for i in (0, 1)]
            if all(p[3] == 0 for p in blk):
                small.append((0, 0, 0, 0))
            else:
                r, g, b, _ = px[(2 * y + 1) * w + 2 * x + 1]
                small.append((r, g, b, 255))
    sizes[16] = small
    images = [(ent0, img0)]
    for n in (16, 32, 48, 64, 128, 256):
        img = png_image(n, sizes[n]) if n == 256 else bmp_image(n, sizes[n])
        ent = struct.pack('<BBBBHHII', n & 255, n & 255, 0, 0, 1, 32, len(img), 0)
        images.append((ent, img))

    off = 6 + 16 * len(images)
    hdr = struct.pack('<HHH', 0, 1, len(images))
    dirs, body = b'', b''
    for ent, img in images:
        dirs += ent[:12] + struct.pack('<I', off + len(body))
        body += img
    open(sys.argv[2], 'wb').write(hdr + dirs + body)

    if len(sys.argv) == 4:
        import os
        os.makedirs(sys.argv[3], exist_ok=True)
        for n in (32, 48, 64, 128, 256):
            p = px if n == 32 else sizes[n]
            open(os.path.join(sys.argv[3], 'setup_%d.png' % n), 'wb').write(png_image(n, p))


if __name__ == '__main__':
    main()
