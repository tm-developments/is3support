"""Extract NE resources into modern, portable form: .ico files and an .rc
script carrying the dialog template and string tables."""
import ne, struct, os, sys

def icons(n, outdir):
    d, res = n.d, ne.resources(n)
    byid = {i: (o, l) for t, i, o, l, f in res if t == 'ICON'}
    made = []
    for t, gid, go, gl, f in res:
        if t != 'GROUP_ICON': continue
        cnt = struct.unpack_from('<H', d, go+4)[0]
        ents, blobs, p = [], [], go+6
        for _ in range(cnt):
            w, h, cc, rsv = d[p], d[p+1], d[p+2], d[p+3]
            planes, bits, nbytes, rid = struct.unpack_from('<HHIH', d, p+4)
            p += 14
            if rid not in byid: continue
            io, il = byid[rid]
            ents.append([w, h, cc, rsv, planes, bits, nbytes])
            blobs.append(d[io:io+min(nbytes, il)])
        if not ents: continue
        off = 6 + 16*len(ents)
        out = bytearray(struct.pack('<HHH', 0, 1, len(ents)))
        for e, b in zip(ents, blobs):
            out += struct.pack('<BBBBHHII', e[0], e[1], e[2], e[3], e[4], e[5], len(b), off)
            off += len(b)
        for b in blobs: out += b
        name = (gid if isinstance(gid, str) else 'icon_%d' % gid) + '.ico'
        path = os.path.join(outdir, name)
        open(path, 'wb').write(out)
        made.append((path, len(out), len(ents), ents[0][0], ents[0][1], ents[0][5]))
    return made

CC = {0x80:'BUTTON',0x81:'EDIT',0x82:'STATIC',0x83:'LISTBOX',0x84:'SCROLLBAR',0x85:'COMBOBOX'}

def dialog_rc(n, rid, o):
    d = n.d
    p = o
    style, = struct.unpack_from('<I', d, p); nitems = d[p+4]
    x, y, cx, cy = struct.unpack_from('<4h', d, p+5); p += 13
    def sz(p):
        if d[p] == 0xFF: return '#%d' % struct.unpack_from('<H', d, p+1)[0], p+3
        e = d.index(0, p); return d[p:e].decode('latin1'), e+1
    menu, p = sz(p); cls, p = sz(p); cap, p = sz(p)
    L = ['%d DIALOG %d, %d, %d, %d' % (rid, x, y, cx, cy),
         'STYLE 0x%08X' % style, 'CAPTION "%s"' % cap]
    if style & 0x40:
        pt, = struct.unpack_from('<H', d, p); p += 2
        e = d.index(0, p); face = d[p:e].decode('latin1'); p = e+1
        L.append('FONT %d, "%s"' % (pt, face))
    L.append('BEGIN')
    for _ in range(nitems):
        ix, iy, icx, icy, iid = struct.unpack_from('<5h', d, p)
        st, = struct.unpack_from('<I', d, p+10); p += 14
        if d[p] & 0x80: ccls = CC.get(d[p], '0x%02X' % d[p]); p += 1
        else: ccls, p = sz(p)
        txt, p = sz(p)
        p += 1 + d[p]
        L.append('    CONTROL "%s", %d, "%s", 0x%08X, %d, %d, %d, %d'
                 % (txt.replace('"', '""'), iid, ccls, st, ix, iy, icx, icy))
    L.append('END')
    return '\n'.join(L)

def strings_rc(n):
    d, L = n.d, []
    for t, i, o, l, f in ne.resources(n):
        if t != 'STRING': continue
        p, end, idx, rows = o, o+l, (i-1)*16, []
        while p < end:
            ln = d[p]; p += 1
            if ln: rows.append((idx, d[p:p+ln].decode('latin1', 'replace')))
            p += ln; idx += 1
        if rows:
            L.append('STRINGTABLE  // NE resource %d\nBEGIN' % i)
            for sid, s in rows:
                s = s.replace('"', '""').replace('\r\n', '\\r\\n').replace('\n', '\\n')
                L.append('    %-6d "%s"' % (sid, s))
            L.append('END\n')
    return '\n'.join(L)

if __name__ == '__main__':
    src, outdir = sys.argv[1], sys.argv[2]
    os.makedirs(outdir, exist_ok=True)
    n = ne.NE(open(src, 'rb').read())
    for path, sz, cnt, w, h, bits in icons(n, outdir):
        print('icon  %-28s %6d bytes  %d image(s)  %dx%d %dbpp'
              % (os.path.basename(path), sz, cnt, w or 256, h or 256, bits))
    rc = ['// extracted from %s' % os.path.basename(src), '']
    for t, i, o, l, f in ne.resources(n):
        if t == 'DIALOG': rc.append(dialog_rc(n, i, o) + '\n')
    rc.append(strings_rc(n))
    out = os.path.join(outdir, os.path.basename(src).replace('.', '_') + '.rc')
    open(out, 'w').write('\n'.join(rc))
    print('rc    %-28s %6d bytes' % (os.path.basename(out), os.path.getsize(out)))
