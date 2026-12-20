#!/usr/bin/env python3
"""GPU time of every render pass of a frame, from a u_trace CSV (MESA_GPU_TRACES=print_csv, chain391 trace=1).

The fragment queue finishes its passes in order, so a pass gets the time between the end of the pass before it (or its
own begin, when that is later) and its own end. Frames are cut at the longest repeating period of the pass list, or
given with --per N (command buffers of the fragment queue in one frame).
usage: lorpasses.py <trace.csv[.gz]> [--list] [--per N]
"""
import gzip
import re
import sys
from collections import defaultdict

args = [a for a in sys.argv[1:] if not a.startswith('--')]
per = int(sys.argv[sys.argv.index('--per') + 1]) if '--per' in sys.argv else 2
if '--per' in sys.argv:
    args.remove(str(per))
path = args[0]
op = gzip.open if path.endswith('.gz') else open
groups, cur = [], None
for line in op(path, 'rt', errors='replace'):
    p = line.rstrip('\n').split(',', 4)
    if len(p) < 5 or not p[2].isdigit():
        continue
    ev, ns = p[3], int(p[2])
    if ev == 'begin_cmdbuf':
        cur = []
        groups.append(cur)
    if cur is not None:
        cur.append((ev, ns, p[4]))
QN = ['VT', 'FRAG', 'CS']


def queue(g):
    for ev, _, a in g:
        m = re.search(r'flags=0x([0-9a-f]+)', a) if ev == 'end_render' else None
        if m:
            return int(m.group(1), 16) >> 28 & 3
    return 2 if any(ev == 'end_dispatch' or ev == 'end_meta' for ev, _, _ in g) else 9


def field(a, k):
    m = re.search(r'\b%s=([^,]*)' % k, a)
    return m.group(1).strip() if m else '-'


cbs = defaultdict(list)
for g in groups:
    if len(g) > 2:
        cbs[queue(g)].append(g)
print('command buffers by queue', {QN[q] if q < 3 else '?': len(v) for q, v in cbs.items()})
busy = []
for q in (0, 1, 2):
    iv = []
    for g in cbs[q]:
        st = defaultdict(list)
        for ev, ns, a in g:
            k = ev.split('_', 1)[1]
            if k not in ('render', 'meta', 'dispatch', 'dispatch_indirect'):
                continue
            if ev.startswith('begin'):
                st[k].append(ns)
            elif st[k]:
                iv.append((st[k].pop(), ns))
    iv.sort()
    tot, end = 0, 0
    for b, e in iv:
        tot += max(0, e - max(b, end))
        end = max(end, e)
    if iv:
        span = iv[-1][1] - iv[0][0]
        busy.append(f'{QN[q]} {tot / span * 100:.0f}% of {span / 1e6:.0f} ms')
print('busy: ' + ', '.join(busy))
frames, passes = [], []
last = 0
for i, g in enumerate(cbs[1]):
    if i % per == 0:
        passes = []
        frames.append(passes)
    st = []
    for ev, ns, a in g:
        if ev == 'begin_render':
            st.append(ns)
        elif ev == 'end_render' and st:
            b = st.pop()
            t = ns - max(b, last)
            last = max(last, ns)
            passes.append((b, ns, max(t, 0), '%sx%s s%s rt%s %s %s tile%s' % tuple(
                field(a, k).replace('PIPE_FORMAT_', '') for k in ('width', 'height', 'nr_samples', 'rt_count', 'rt0_format', 'zs_format', 'tile_size'))))
full = [f for f in frames[1:-1] if f]
n = len(full)
print(f'{n} frames, {sum(map(len, full)) / n:.0f} passes and {sum(p[2] for f in full for p in f) / n / 1e6:.2f} ms of fragment time a frame')
agg = defaultdict(lambda: [0, 0])
for f in full:
    for p in f:
        agg[p[3]][0] += 1
        agg[p[3]][1] += p[2]
for k, (c, t) in sorted(agg.items(), key=lambda x: -x[1][1])[:40]:
    print(f'{t / n / 1e6:7.3f} ms {c / n:6.1f} passes {t / c / 1e3:8.1f} us each  {k}')
if '--list' in sys.argv:
    f = full[n // 2]
    for i, p in enumerate(f):
        print(f'{i:4} +{(p[0] - f[0][0]) / 1e6:8.3f} .. {(p[1] - f[0][0]) / 1e6:8.3f}  {p[2] / 1e3:8.1f} us  {p[3]}')
