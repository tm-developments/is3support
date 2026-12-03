import itertools, sys

DATA = open('members/BOOT16.EXE.bin','rb').read()
TARGET_LEN = 7168

class Bits:
    def __init__(self, d, msb):
        self.d, self.msb, self.pos = d, msb, 0
    def read(self, n):
        if self.pos + n > len(self.d)*8: raise EOFError
        v = 0
        if self.msb:
            for _ in range(n):
                byte = self.d[self.pos >> 3]
                bit  = (byte >> (7 - (self.pos & 7))) & 1
                v = (v << 1) | bit
                self.pos += 1
        else:
            for i in range(n):
                byte = self.d[self.pos >> 3]
                bit  = (byte >> (self.pos & 7)) & 1
                v |= bit << i
                self.pos += 1
        return v

def lzw(data, msb, minb, maxb, has_ctrl, early, skip, limit):
    bs = Bits(data[skip:], msb)
    CLEAR, END = (256, 257) if has_ctrl else (-1, -2)
    first = 258 if has_ctrl else 256
    def reset():
        return {i: bytes([i]) for i in range(256)}, first, minb
    table, nxt, width = reset()
    out = bytearray(); prev = None
    while len(out) < limit:
        try: code = bs.read(width)
        except EOFError: break
        if code == CLEAR:
            table, nxt, width = reset(); prev = None; continue
        if code == END: break
        if code in table: entry = table[code]
        elif code == nxt and prev is not None: entry = prev + prev[:1]
        else: return None
        out += entry
        if prev is not None:
            table[nxt] = prev + entry[:1]; nxt += 1
        prev = entry
        lim = nxt + (1 if early else 0)
        while width < maxb and lim >= (1 << width):
            width += 1
            lim = nxt + (1 if early else 0)
    return bytes(out)

hits, near = [], []
for msb, maxb, has_ctrl, early, skip in itertools.product(
        (True, False), (12,13,14,16), (True, False), (True, False), range(0,17)):
    try: out = lzw(DATA, msb, 9, maxb, has_ctrl, early, skip, TARGET_LEN+64)
    except Exception: continue
    if not out: continue
    tag = (msb, maxb, has_ctrl, early, skip, len(out))
    if out[:2] == b'MZ':
        hits.append((tag, out))
    elif len(out) >= TARGET_LEN:
        near.append(tag)

print("MZ hits:", len(hits))
for tag, out in hits[:10]:
    print("  msb=%s maxb=%d ctrl=%s early=%s skip=%d  outlen=%d" % tag)
print()
print("full-length but wrong magic:", len(near))
for t in near[:12]:
    print("  msb=%s maxb=%d ctrl=%s early=%s skip=%d outlen=%d" % t)
