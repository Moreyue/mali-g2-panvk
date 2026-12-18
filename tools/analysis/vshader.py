#!/usr/bin/env python3
"""Vendor shader code captured by chain290 (tools/work/vsnap290/exec/<gpu_va>.bin) and our own
panvk-bin dumps, cut into programs and counted by opcode.
usage: python tools/analysis/vshader.py dis <gpu_va|file.bin>   disassemble one program
       python tools/analysis/vshader.py list <gpu_va|file.bin> ...   size and opcode counts"""
import bisect, collections, struct, sys
from pathlib import Path
sys.path.insert(0, 'driver/src/panfrost/compiler/bifrost/valhall'); sys.path.insert(0, 'tools')
sys.argv, args = sys.argv[:1], sys.argv[1:]
import v15_disasm as D
EXEC = Path('tools/work/vsnap290/exec')
pages = {int(p.stem, 16): p.read_bytes() for p in EXEC.glob('*.bin')} if EXEC.exists() else {}
starts = sorted(pages)
def words(a, n):
    out = []
    while len(out) < n:
        i = bisect.bisect_right(starts, a) - 1
        if i < 0 or a >= starts[i] + len(pages[starts[i]]): break
        b = pages[starts[i]]; o = a - starts[i]; nxt = starts[i + 1] if i + 1 < len(starts) else 1 << 62
        e = min(len(b), nxt - starts[i], o + (n - len(out)) * 8)
        out += struct.unpack('<%dQ' % ((e - o) // 8), b[o:e]); a = starts[i] + e
    return out
def program(src):
    """words of one program: up to the first end that no earlier branch jumps past"""
    if src.startswith('0x'): w = words(int(src, 16), 1 << 14)
    else:
        b = Path(src).read_bytes()[16:]; w = struct.unpack('<%dQ' % (len(b) // 8), b)
    far = 0
    for i, x in enumerate(w):
        d = D.dec(x)
        if d is None: 
            if x == 0 and i > far: return list(w[:i])
            continue
        n, f, _ = d
        if n.startswith(('BRANCH', 'JUMP')) and isinstance(f.get('offset'), int):
            o = f['offset']; o -= (1 << 27) if o >= 1 << 26 else 0
            far = max(far, i + 1 + o // 8 if abs(o) < 1 << 17 else 0)
        if f.get('flow') == 15 and i >= far: return list(w[:i + 1])
    return list(w)
def count(w):
    c = collections.Counter()
    for x in w:
        d = D.dec(x); c[d[0] if d else '?'] += 1
    return c
if __name__ == '__main__':
    if args[0] == 'dis': D.show(program(args[1]), args[1])
    else:
        for a in args[1:]:
            c = count(program(a)); print(a, sum(c.values()), c.most_common(16))
