#!/usr/bin/env python3
"""Per-frame counters from totkab2 captures (label-cnt1..5.json).
usage: python tools/work/lor-if104/perframe.py <regex> label=dir/prefix@fps ...
Prints counter / seconds / fps (in thousands). GPU_CYCLES-type counters also give the
effective GPU clock (GPU_ACTIVE per second is a lower bound of it)."""
import json, re, sys, xml.etree.ElementTree as ET
ORDER = ['GPU Front-end', 'Tiler', 'Memory System', 'Shader Core']
names = {}
for b in ET.parse('tools/references/libGPUCounters-2.5.0/Mali G2.xml').getroot().findall('CounterBlock'):
    names[b.get('type')] = {c.get('name'): int(c.get('index')) for c in b.findall('Counter')}
def acc(prefix):
    a = {}
    for k in range(1, 6):
        try: d = json.load(open('%s-cnt%d.json' % (prefix, k)))
        except FileNotFoundError: continue
        for s in d['samples']:
            for bt, vals in zip(ORDER, s['blocks']):
                for n, i in names[bt].items():
                    if i < len(vals): a[n] = a.get(n, 0) + vals[i]
            a['_t'] = a.get('_t', 0) + (s['end'] - s['start']) / 1e9
    return a
rx = re.compile(sys.argv[1])
runs = []
for x in sys.argv[2:]:
    l, p = x.split('=', 1); p, f = p.split('@'); runs.append((l, acc(p), float(f)))
keys = sorted({k for _, a, _ in runs for k in a if rx.search(k)})
print('%-34s' % 'per frame (k)' + ''.join('%10s' % l for l, _, _ in runs))
for k in keys:
    v = [a.get(k, 0) / a['_t'] / f / 1e3 for _, a, f in runs]
    if max(v) > 0.05: print('%-34s' % k + ''.join('%10.1f' % x for x in v))
print('%-34s' % 'GPU_ACTIVE MHz' + ''.join('%10.1f' % (a.get('GPU_ACTIVE', 0) / a['_t'] / 1e6) for _, a, _ in runs))
