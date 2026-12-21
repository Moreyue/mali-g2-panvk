#!/usr/bin/env python3
"""Summarize a MALI_G2_REPLAY_PROF sample file (tools/replay_nir.c): self and inclusive share per function.
usage: python3 tools/ctprof.py <samples> [top N] [--callers <function regex>]"""
import collections, re, subprocess, sys

path = sys.argv[1]
top = int(sys.argv[2]) if len(sys.argv) > 2 and sys.argv[2].isdigit() else 40
callers = sys.argv[sys.argv.index('--callers') + 1] if '--callers' in sys.argv else None
samples = [l.split() for l in open(path) if l.strip()]
addrs = collections.defaultdict(set)
for s in samples:
    for f in s:
        mod, off = f.rsplit('+', 1)
        addrs[mod].add(off)
name = {}
for mod, offs in addrs.items():
    offs = sorted(offs)
    out = subprocess.run(['addr2line', '-f', '-C', '-e', mod] + ['0x' + o for o in offs],
                         capture_output=True, text=True).stdout.split('\n')
    for i, o in enumerate(offs):
        name[mod + '+' + o] = out[2 * i] if 2 * i < len(out) else '?'
selfc, incl = collections.Counter(), collections.Counter()
edges = collections.Counter()
for s in samples:
    fns = [name.get(f, '?') for f in s]
    if not fns:
        continue
    selfc[fns[0]] += 1
    for fn in set(fns):
        incl[fn] += 1
    if callers:
        for i, fn in enumerate(fns):
            if re.search(callers, fn) and i + 1 < len(fns):
                edges[fns[i + 1]] += 1
                break
n = len(samples)
print(f'samples {n}')
print('-- self')
for fn, c in selfc.most_common(top):
    print(f'{100 * c / n:6.1f}% {fn}')
print('-- inclusive')
for fn, c in incl.most_common(top):
    print(f'{100 * c / n:6.1f}% {fn}')
if callers:
    print(f'-- callers of {callers}')
    for fn, c in edges.most_common(top):
        print(f'{100 * c / n:6.1f}% {fn}')
