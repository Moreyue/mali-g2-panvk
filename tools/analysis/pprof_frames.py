#!/usr/bin/env python3
"""How much the GPU time of a frame varies: PANVK_G2_PASS_PROF lines grouped into frames by the pass to the window.

usage: pprof_frames.py <ev.log> [width x height of the window, default 3408x2272]
busy: time with any tiling or fragment job running, span: from the first job's start to the window pass' end, late: end of
the window pass against a steady cadence. Then the late frames (interval over 1.2 of the median): how much of the interval
the GPU was busy, which tells a frame too heavy for the clock (near 100%) from one that came late from the CPU."""
import re
import sys

win = sys.argv[2] if len(sys.argv) > 2 else '3408x2272'
runs, jobs = [], []
for line in open(sys.argv[1], encoding='utf-8', errors='replace'):
    if 'pprof begin' in line:
        if jobs:
            runs.append(jobs)
        jobs = []
        continue
    m = re.search(r' pprof (\d+) (\S+) .* (\d{12,}) (\d{12,}) (\d{12,}) (\d{12,})$', line)
    if m:
        jobs.append((m[2],) + tuple(int(x) for x in m.groups()[2:]))
if jobs:
    runs.append(jobs)


def union(iv):
    t, end = 0, 0
    for a, b in sorted(iv):
        if b > end:
            t += b - max(a, end)
            end = b
    return t


busy, span, gap = [], [], []
for jobs in runs:
    cur, last = [], None
    for name, fs, fe, ts, te in jobs:
        cur += [(fs, fe)] + ([(ts, te)] if te > ts else [])
        if name == win and (not last or fe - last > 3e6): # the emulator may draw to it twice
            if last:
                busy.append(union(cur) / 1e6)
                span.append((fe - min(a for a, b in cur)) / 1e6)
                gap.append((fe - last) / 1e6)
            last, cur = fe, []
for n, v in (('busy', busy), ('span', span), ('interval', gap)):
    if not v:
        sys.exit('no frames')
    s = sorted(v)
    q = [s[min(len(s) - 1, int(len(s) * p))] for p in (0.05, 0.5, 0.9, 0.95, 0.99)]
    print('%-8s n %d mean %6.2f ms  5%% %6.2f  50%% %6.2f  90%% %6.2f  95%% %6.2f  99%% %6.2f  max %6.2f' % ((n, len(v), sum(v) / len(v)) + tuple(q) + (s[-1],)))
mid = sorted(gap)[len(gap) // 2]
late = [(g, b) for g, b in zip(gap, busy) if g > 1.2 * mid]
rest = [b / g for g, b in zip(gap, busy) if g <= 1.2 * mid]
print('late     n %d of %d: busy share %s; the others %.0f%%' % (
    len(late), len(gap), ' '.join('%.0f%%/%.1fms' % (100 * b / g, g) for g, b in late[:40]), 100 * sum(rest) / max(1, len(rest))))
