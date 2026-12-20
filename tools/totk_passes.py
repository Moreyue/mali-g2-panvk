#!/usr/bin/env python3
"""The most expensive passes of one TOTKDroid GPU profile (LARECOMP_GPUPROF_AT=<frame>), side by side for several logs.

usage: python tools/totk_passes.py [-n 25] name=<game log> ...
Passes are matched by kind, size, format, first fragment shader and how many of the same came before. The time of a
pass is what the app measured with the GPU idle before and after it, the mean over the profiled frames."""
import collections
import re
import sys


def frames(path):
    out, cur = [], None
    for line in open(path, errors='replace'):
        m = re.match(r'\[gpuprof\] (\d+) marks', line)
        if m:
            cur = []
            if int(m[1]) > 100:
                out.append(cur)
            continue
        m = re.match(r'\[gpuprof\]\s+([\d.]+) ms\s+[\d.]+%\s+(.*)', line)
        if m and cur is not None:
            cur.append((float(m[1]), m[2]))
    return out


args = sys.argv[1:]
top = 25
if args[0] == '-n':
    top = int(args[1])
    args = args[2:]
runs, info = {}, {}
for a in args:
    name, path = a.split('=', 1)
    fr = frames(path)
    t, c = collections.Counter(), collections.Counter()
    for rows in fr:
        seen = collections.Counter()
        for i, (ms, what) in enumerate(rows):
            if what.startswith('('):
                continue
            # the last row of a submission runs until the next one starts
            tail = i + 1 < len(rows) and rows[i + 1][1].startswith('(')
            key = re.sub(r'(, \d+ draws| cs [0-9a-f]+.*)', '', what)
            k = (key, seen[key])
            seen[key] += 1
            t[k] += ms
            c[k] += 1
            info.setdefault(k, what)
            if tail:
                info[k] = info[k] if info[k].endswith('*') else info[k] + ' *'
    runs[name] = {k: t[k] / c[k] for k in t}
    print(f'{name}: {len(fr)} frames, {sum(runs[name].values()):.1f} ms')
names = list(runs)
keys = sorted({k for r in runs.values() for k in r}, key=lambda k: -max(r.get(k, 0) for r in runs.values()))
print(' '.join('%9s' % n for n in names), ' pass (* = last of its submission, includes idle)')
for k in keys[:top]:
    print(' '.join('%9.3f' % runs[n].get(k, float('nan')) for n in names), '', info[k])
