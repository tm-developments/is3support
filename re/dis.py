"""Disassemble a 16-bit NE code segment with imported far calls named,
using the chain-resolved relocation map."""
import ne, xref, subprocess, sys, re, os, struct

def build(path):
    n = ne.NE(open(path,'rb').read()); seg = n.segs[0]
    blob = n.d[seg['off']:seg['off']+seg['length']]
    tmp = '/tmp/seg1.bin'; open(tmp,'wb').write(blob)
    site = {}
    for sym, sites, add in xref.chains(n, seg):
        for s in sites: site[s] = sym
    return n, seg, blob, tmp, site

def dis(tmp, site, blob, start, stop):
    out = subprocess.run(['objdump','-D','-b','binary','-m','i386',
        '-M','addr16,data16','--start-address=%d'%start,
        '--stop-address=%d'%stop, tmp], capture_output=True, text=True).stdout
    lines=[]
    for ln in out.splitlines():
        m = re.match(r'\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)', ln)
        if not m: continue
        a = int(m.group(1),16); txt = m.group(3).rstrip()
        note = ''
        for k in range(1, 4):
            if a+k in site:
                note = '   ; -> %s' % site[a+k]; break
        # inline string hint for immediate pushes that look like DS offsets
        lines.append('  %04X  %-34s%s' % (a, txt, note))
    return '\n'.join(lines)

if __name__ == '__main__':
    path, start, stop = sys.argv[1], int(sys.argv[2],16), int(sys.argv[3],16)
    n, seg, blob, tmp, site = build(path)
    print(dis(tmp, site, blob, start, stop))
