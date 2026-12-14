#!/usr/bin/env python3
"""Share of the GPU clock per counter, from totkab2 counter captures (label-cnt1..5.json).
usage: python tools/work/lor-if104/busy.py <mhz> label=dir/prefix ...   e.g. b1=sgtotk/c236/b1
Shares move with the frame rate: divide by fps before comparing runs (HANDOFF 2.69 §58)."""
import json, sys, xml.etree.ElementTree as ET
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
hz = float(sys.argv[1]) * 1e6
runs = [(x.split('=')[0], acc(x.split('=')[1])) for x in sys.argv[2:]]
runs = [(l, a) for l, a in runs if a.get('_t')]
print('%-22s' % '% of clock' + ''.join('%9s' % l for l, _ in runs))
for k in ['GPU_ACTIVE', 'GPU_ITER_ACTIVE', 'ITER_FRAG_ACTIVE', 'ITER_TILER_ACTIVE', 'ITER_COMP_ACTIVE', 'TILER_ACTIVE', 'MCU_ACTIVE']:
    print('%-22s' % k + ''.join('%9.2f' % (100 * a.get(k, 0) / (hz * a['_t'])) for _, a in runs))
for k in ['TRIANGLES', 'FRAG_SHADER_THREADS', 'EXEC_ISSUE_SLOT_ANY', 'COMPUTE_WARPS']:
    print('%-22s' % (k[:16] + ' M/s') + ''.join('%9.2f' % (a.get(k, 0) / a['_t'] / 1e6) for _, a in runs))
print('%-22s' % 'seconds' + ''.join('%9.0f' % a['_t'] for _, a in runs))
