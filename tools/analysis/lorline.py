#!/usr/bin/env python3
"""Queue timeline of a u_trace CSV (chain391 trace=1, best with win=1): how much of a frame only the vertex queue, only
the fragment queue, both or neither work, and where in the frame the gaps are.

usage: lorline.py <trace.csv[.gz]> [--per N] [--list]   N: command buffers of the fragment queue in one frame (2)
"""
import gzip
import re
import sys
from collections import defaultdict

args = [a for a in sys.argv[1:] if not a.startswith('--')]
per = 2
if '--per' in sys.argv:
    per = int(sys.argv[sys.argv.index('--per') + 1])
    args.remove(str(per))
op = gzip.open if args[0].endswith('.gz') else open
groups, cur = [], None
for line in op(args[0], 'rt', errors='replace'):
    p = line.rstrip('\n').split(',', 4)
    if len(p) < 5 or not p[2].isdigit():
        continue
    if p[3] == 'begin_cmdbuf':
        cur = []
        groups.append(cur)
    if cur is not None:
        cur.append((p[3], int(p[2]), p[4]))


def queue(g):
    for ev, _, a in g:
        m = re.search(r'flags=0x([0-9a-f]+)', a) if ev == 'end_render' else None
        if m:
            return int(m.group(1), 16) >> 28 & 3
    return 2 if any(ev in ('end_dispatch', 'end_meta') for ev, _, _ in g) else 9


def union(iv):
    out = []
    for b, e in sorted(iv):
        if out and b <= out[-1][1]:
            out[-1][1] = max(out[-1][1], e)
        else:
            out.append([b, e])
    return out


def clip(iv, lo, hi):
    return [(max(b, lo), min(e, hi)) for b, e in iv if e > lo and b < hi]


def total(iv):
    return sum(e - b for b, e in iv)


def inter(a, b):
    return [(max(x[0], y[0]), min(x[1], y[1])) for x in a for y in b if x[0] < y[1] and y[0] < x[1]]


busy = defaultdict(list)
cbs = defaultdict(list)
for g in groups:
    q = queue(g)
    cbs[q].append(g)
    st = defaultdict(list)
    for ev, ns, a in g:
        k = ev.split('_', 1)[1]
        if k not in ('render', 'meta', 'dispatch', 'dispatch_indirect'):
            continue
        if ev.startswith('begin'):
            st[k].append(ns)
        elif st[k]:
            busy[q].append((st[k].pop(), ns))
vt, fr = union(busy[0]), union(busy[1])
start = []
for i, g in enumerate(cbs[1]):
    if i % per == 0:
        b = [ns for ev, ns, _ in g if ev == 'begin_render']
        if b:
            start.append(b[0])
start = start[1:-1]
s = defaultdict(float)
rows = []
for lo, hi in zip(start, start[1:]):
    v, f = clip(vt, lo, hi), clip(fr, lo, hi)
    both = total(inter(v, f))
    any_ = total(union(v + f))
    r = {'frame': hi - lo, 'vt': total(v), 'frag': total(f), 'both': both, 'vt only': total(v) - both, 'frag only': total(f) - both, 'idle': hi - lo - any_}
    rows.append((lo, hi, r))
    for k, x in r.items():
        s[k] += x
n = len(rows)
if not n:
    sys.exit('no whole frame')
print(f'{n} frames, {1e9 * n / s["frame"]:.1f} fps; ms a frame: ' + '  '.join(f'{k} {x / n / 1e6:.2f}' for k, x in s.items()))
if '--list' in sys.argv:
    lo, hi, _ = rows[n // 2]
    ev = [(b, e, 'VT  ') for b, e in clip(vt, lo, hi)] + [(b, e, 'FRAG') for b, e in clip(fr, lo, hi)]
    for q, name in ((0, 'VT  '), (1, 'FRAG')):
        for g in cbs[q]:
            if lo <= g[0][1] < hi:
                ev.append((g[0][1], g[-1][1], name + ' command buffer'))
    for b, e, k in sorted(ev):
        if e - b > 20000:
            print(f'{(b - lo) / 1e6:8.3f} .. {(e - lo) / 1e6:8.3f}  {(e - b) / 1e3:8.1f} us  {k}')
