"""Counters of single counter_percore captures (tilescnt.sh), per tiler job or per <unit>.
usage: python tools/analysis/cnt1.py <regex> <unit counter> <file.json>..."""
import contextlib, io, json, re, sys
args = sys.argv[1:]
import xml.etree.ElementTree as ET
ORDER = ['GPU Front-end', 'Tiler', 'Memory System', 'Shader Core']
names = {b.get('type'): {c.get('name'): int(c.get('index')) for c in b.findall('Counter')}
         for b in ET.parse('tools/references/libGPUCounters-2.5.0/Mali G2.xml').getroot().findall('CounterBlock')}
cols = []
for f in args[2:]:
    a = {}
    for s in json.load(open(f))['samples']:
        for bt, vals in zip(ORDER, s['blocks']):
            for n, i in names[bt].items():
                if i < len(vals): a[n] = a.get(n, 0) + vals[i]
        a['_ms'] = a.get('_ms', 0) + (s['end'] - s['start']) / 1e6
    cols.append(a)
print('%-34s' % ('per ' + args[1]) + ''.join('%14s' % f.replace('\\', '/').rsplit('/', 1)[-1][:13] for f in args[2:]))
for n in sorted(set().union(*cols)):
    if re.search(args[0], n): print('%-34s' % n + ''.join('%14.2f' % (a.get(n, 0) / max(a.get(args[1], 0), 1)) for a in cols))
