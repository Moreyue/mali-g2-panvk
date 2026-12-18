#!/usr/bin/env python3
"""Split the GPU_ACTIVE gap between two groups of rounds into iterator work, overlap and no-iterator
time (2.69 §68 / §96), per thousand triangles so that scene drift between rounds cancels.
usage: python tools/analysis/gapsplit.py A=dir/b1,dir/b2,... B=dir/v1,dir/v2,...
Prints counts per 1000 triangles for every round, the group means, and A - B."""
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
            a['_ms'] = a.get('_ms', 0) + (s['end'] - s['start']) / 1e6
    return a
def rows(a):
    t = a['TRIANGLES'] / 1e3; g = lambda n: a.get(n, 0) / t
    it = [g('ITER_FRAG_ACTIVE'), g('ITER_TILER_ACTIVE'), g('ITER_COMP_ACTIVE')]
    r = [('GPU_ACTIVE', g('GPU_ACTIVE')), ('  iter frag', it[0]), ('  iter tiler', it[1]), ('  iter comp', it[2]),
         ('  - overlap', -(sum(it) - g('GPU_ITER_ACTIVE'))), ('  no iterator', g('GPU_ACTIVE') - g('GPU_ITER_ACTIVE'))]
    for n in ['FRAG_ACTIVE', 'COMPUTE_ACTIVE', 'EXEC_ISSUE_SLOT_ANY', 'EXEC_INSTR_CVT', 'EXEC_INSTR_FMA', 'ATTR_ISSUE', 'EXEC_STARVE_ICACHE',
              'CACHE_FLUSH_CYCLES', 'LSU_ACTIVE', 'PRIMASSY_POS_SHADER_WAIT', 'VARY_SLOT_32', 'FRAG_SHADER_THREADS', 'LS_MEM_READ_SHORT', 'LS_MEM_WRITE_FULL']:
        r.append((n, g(n)))
    r.append(('GPU_ACTIVE MHz', a['GPU_ACTIVE'] / a['_ms'] / 1e3)); r.append(('Mtri/s', a['TRIANGLES'] / a['_ms'] / 1e3))
    return r
groups = []
for x in sys.argv[1:3]:
    l, p = x.split('=', 1); groups.append((l, [(q.rsplit('/', 1)[-1], rows(acc(q))) for q in p.split(',')]))
hdr = [n for _, rs in groups for n, _ in rs]
print('%-26s' % 'per 1000 triangles' + ''.join('%9s' % h for h in hdr) + ''.join('%9s' % l for l, _ in groups) + '    A-B      %')
for i, (n, _) in enumerate(groups[0][1][0][1]):
    v = [[r[i][1] for _, r in rs] for _, rs in groups]; m = [sum(x) / len(x) for x in v]
    print('%-26s' % n + ''.join('%9.3f' % y for x in v for y in x) + ''.join('%9.3f' % y for y in m) + '%8.3f %+6.1f%%' % (m[0] - m[1], (m[0] / m[1] - 1) * 100 if m[1] else 0))
