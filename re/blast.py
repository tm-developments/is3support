"""PKWare DCL 'implode' decompressor (port of Mark Adler's blast.c;
zlib license, Copyright (C) 2003, 2012, 2013 Mark Adler; altered, not the
original -- see NOTICE.txt).

Stream format: byte0 = literal mode (0 = raw 8-bit literals, 1 = Huffman
coded), byte1 = log2 dictionary size (4, 5 or 6).  Then an LSB-first
bitstream of literals and length/distance pairs.  PKWare's Huffman codes
are bit-inverted relative to the usual canonical ordering.
"""

LITLEN = bytes([
    11,124,8,7,28,7,188,13,76,4,10,8,12,10,12,10,8,23,8,9,7,6,7,8,7,6,55,8,
    23,24,12,11,7,9,11,12,6,7,22,5,7,24,6,11,9,6,7,22,7,11,38,7,9,8,25,11,
    8,11,9,12,8,12,5,38,5,38,5,11,7,5,6,21,6,10,53,8,7,24,10,27,44,253,253,
    253,252,252,252,13,12,45,12,45,12,61,12,45,44,173])
LENLEN  = bytes([2,35,36,53,38,23])
DISTLEN = bytes([2,20,53,230,247,151,248])
BASE  = (3,2,4,5,6,7,8,9,10,12,16,24,40,72,136,264)
EXTRA = (0,0,0,0,0,0,0,0,1,2,3,4,5,6,7,8)

class Huffman:
    def __init__(self, rep):
        lengths = []
        for b in rep:
            lengths += [b & 15] * ((b >> 4) + 1)
        self.count = [0] * 16
        for l in lengths:
            self.count[l] += 1
        self.count[0] = 0
        offs = [0] * 16
        for i in range(1, 15):
            offs[i + 1] = offs[i] + self.count[i]
        self.symbol = [0] * len(lengths)
        for sym, l in enumerate(lengths):
            if l:
                self.symbol[offs[l]] = sym
                offs[l] += 1

LITCODE, LENCODE, DISTCODE = Huffman(LITLEN), Huffman(LENLEN), Huffman(DISTLEN)

class Blast:
    def __init__(self, data):
        self.d, self.pos, self.buf, self.cnt = data, 0, 0, 0
    def bits(self, need):
        val = self.buf
        while self.cnt < need:
            if self.pos >= len(self.d): raise EOFError("out of input")
            val |= self.d[self.pos] << self.cnt
            self.pos += 1
            self.cnt += 8
        self.buf = val >> need
        self.cnt -= need
        return val & ((1 << need) - 1)
    def decode(self, h):
        code = first = index = 0
        for length in range(1, 16):
            code |= self.bits(1) ^ 1           # PKWare codes are inverted
            count = h.count[length]
            if code - count < first:
                return h.symbol[index + (code - first)]
            index += count
            first = (first + count) << 1
            code <<= 1
        raise ValueError("bad huffman code")

def decompress(data, expected=None):
    s = Blast(data)
    lit = s.bits(8)
    dictbits = s.bits(8)
    if lit > 1: raise ValueError("bad literal flag %d" % lit)
    if not 4 <= dictbits <= 6: raise ValueError("bad dict size %d" % dictbits)
    out = bytearray()
    while True:
        if s.bits(1):
            sym = s.decode(LENCODE)
            length = BASE[sym] + s.bits(EXTRA[sym])
            if length == 519: break
            shift = 2 if length == 2 else dictbits
            dist = (s.decode(DISTCODE) << shift) + s.bits(shift) + 1
            if dist > len(out): raise ValueError("distance %d past start" % dist)
            for _ in range(length):
                out.append(out[-dist])
        else:
            out.append(s.bits(8) if not lit else s.decode(LITCODE))
        if expected and len(out) > expected: break
    return bytes(out)

if __name__ == "__main__":
    import sys
    sys.stdout.buffer.write(decompress(open(sys.argv[1], "rb").read()))
