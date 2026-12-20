#!/usr/bin/env python3
"""Serial memory round trips of v15 vertex programs (2.69 section 140). Time is counted in round trips: a message takes
one, everything else nothing, loops run once, both sides of a branch are walked.
  now   with the waits the program has
  dep   only data dependences (what a latency-aware order could reach without changing the code)
Both for the position part (up to the second test of u232) and the rest.
usage: python tools/analysis/trips.py <panvk-bin dir> [<vs-*.txt of PANVK_G2_VS_PROFILE>] [-n 30]
       python tools/analysis/trips.py <file.bin>"""
import struct, sys
from pathlib import Path
sys.path.insert(0, 'tools')
args = sys.argv[1:]; top = 30
if '-n' in args: i = args.index('-n'); top = int(args[i + 1]); del args[i:i + 2]
sys.argv = sys.argv[:1]
import v15_disasm as D

READS = ('LD_', 'LOAD', 'TEX', 'ATOM', 'LEA_', 'VAR_TEX', 'ACMPXCHG', 'AXCHG')


def program(b):
    w = list(struct.unpack('<%dQ' % ((len(b) - 16) // 8), b[16:16 + (len(b) - 16) // 8 * 8]))
    while w and w[-1] == 0: w.pop()
    return [(D.dec(x) or ('?', {}, None)) for x in w]


def regs(n, f):
    """registers read, registers written"""
    r, w = [], []
    wide = '64' in n.split('.')[-1] if '.' in n else False
    msg = f.get('staging_register_index') is not None or 'sr_count' in f or 'message_slot_index' in f
    for k in range(4):
        v = f.get(f'src{k}_lo')
        if v is None: continue
        v |= f.get(f'src{k}_hi', 0) << 8
        if v >= 256: continue
        v &= 63; r.append(v)
        if wide or (n.startswith(('STORE', 'LOAD', 'ATOM')) and k == 0): r.append(v + 1)
    s = f.get('staging_register_index') or 0; c = f.get('sr_count') or 0
    if msg and c:
        (r if n.startswith('STORE') else w).extend(range(s, s + c))
        if n.startswith('TEX'): pass
    d = f.get('dest_register_index')
    if d is not None and not msg:
        w.append(d)
        if wide: w.append(d + 1)
    return r, w


def trips(p):
    now = 0; slot = {}; dep = {}; end = 0; n = 0
    for n_, f, u in p:
        r, w = regs(n_, f)
        t = max([dep.get(x, 0) for x in r] + [0])
        if u == 'msg':
            n += 1; s = f.get('message_slot_index') or 0
            slot[s] = max(slot.get(s, 0), now + 1); t += 1
            end = max(end, t)
        for x in w: dep[x] = t
        fl = f.get('flow') or 0
        if fl <= 7: m = [s for s in range(3) if fl >> s & 1]
        elif fl in (8, 9, 15): m = list(slot)
        else: m = []
        for s in m: now = max(now, slot.get(s, 0))
    return max([now] + list(slot.values())), end, n


def halves(p):
    tests = [i for i, (n, f, u) in enumerate(p) for k in range(4)
             if f.get(f'src{k}_lo') is not None and (f[f'src{k}_lo'] | f.get(f'src{k}_hi', 0) << 8) == 256 + 232]
    cut = tests[1] if len(tests) > 1 else len(p)
    return p[:cut], p[cut:]


if __name__ == '__main__':
    P = Path(args[0])
    if P.is_file():
        for h, q in zip(('position', 'varying'), halves(program(P.read_bytes()))): print(h, 'now %d dep %d messages %d instructions %d' % (*trips(q), len(q)))
        sys.exit()
    W = {}
    if len(args) > 1:
        d, c = [], None
        for l in open(args[1]):
            v = l.split()
            if v and v[0] == 'T': c = (int(v[1]), {}); d.append(c)
            elif len(v) == 7: c[1][v[0]] = [int(x) for x in v[1:]]
        b = d[-1]; a = min(d, key=lambda x: abs(x[0] - (b[0] - 20000))); s = (b[0] - a[0]) / 1000
        for h, x in b[1].items():
            y = a[1].get(h, [0] * 6); dr, ve = (x[3] - y[3]) / s, (x[4] - y[4]) / s
            # about 0.47 shaded vertices per index outdoors, 16 in a warp, at least one warp per draw
            if dr > 0: W[h] = (dr, max(dr, ve * 0.47 / 16))
    rows = []
    for f in P.glob('0-*.bin'):
        h = f.stem[2:]
        if W and h not in W: continue
        a, b = halves(program(f.read_bytes())); dr, wa = W.get(h, (0, 1))
        rows.append((wa, h, dr, len(a), *trips(a), len(b), *trips(b)))
    tot = sum(r[0] for r in rows); S = lambda k: sum(r[0] * r[k] for r in rows) / tot
    print('%d programs, position: now %.2f dep %.2f round trips per warp, %.0f instructions; varying: now %.2f dep %.2f' % (len(rows), S(4), S(5), S(3), S(8), S(9)))
    print('   share of time  warps  draws/s  instr  now dep msgs | varying instr now dep msgs')
    T = sum(r[0] * r[4] for r in rows)
    for r in sorted(rows, key=lambda r: -r[0] * r[4])[:top]:
        print('%s  %5.1f%%  %5.1f%%  %6.0f  %5d  %3d %3d %3d | %5d %3d %3d %3d' % (r[1], 100 * r[0] * r[4] / T, 100 * r[0] / tot, r[2], *r[3:]))
