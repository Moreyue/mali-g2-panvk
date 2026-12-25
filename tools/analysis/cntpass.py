"""All counters of one kind of pass, per frame: the samples of tools/counter_timeline.c that lie wholly inside
the exclusive time of the passes whose name matches. usage: cntpass.py <out.bin> <pprof log> <offset ns> <regex>...
The offset is what cnttl.py prints. Several expressions give several columns."""
import os, re, sys
import numpy as np
import xml.etree.ElementTree as ET
XML = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'references', 'libGPUCounters-2.5.0', 'Mali G2.xml')
B = ['GPU Front-end', 'Tiler', 'Memory System', 'Shader Core']
N = {}
for b in ET.parse(XML).getroot().findall('CounterBlock'):
    if b.get('type') in B:
        for c in b.findall('Counter'):
            N[c.get('name')] = 2 + B.index(b.get('type')) * 128 + int(c.get('index'))
d = np.fromfile(sys.argv[1], dtype='<u8'); d = d[:len(d) // 514 * 514].reshape(-1, 514)
off = int(sys.argv[3]); S = d[:, 0].astype(np.int64) + off; E = d[:, 1].astype(np.int64) + off
ev = []
for l in open(sys.argv[2], errors='replace'):
    m = re.match(r' pprofcs (\d+) (\w+) (\d+) (\S+) (\S+) (\w+) (\d+) (\d+)\s*$', l)
    if m and 0 < int(m[7]) <= int(m[8]):
        ev.append((int(m[7]), int(m[8]), m[2])); continue
    m = re.match(r' pprof (\d+) (\S+) .*?d(\d+) p\d+ w\d+ (\d+) (\d+) (\d+) (\d+)\s*$', l)
    if m:
        a = [int(x) for x in m.groups()[3:]]
        if 0 < a[0] <= a[1]: ev.append((a[0], a[1], 'F' + m[2] + 'd' + m[3]))
        if 0 < a[2] <= a[3]: ev.append((a[2], a[3], 'V' + m[2] + 'd' + m[3]))
cols = []
for rx in sys.argv[4:]:
    iv = [(a, b) for a, b, k in ev if re.match(rx, k)]
    use = np.zeros(len(S), bool); hit = 0; T = 0
    for a, b in iv:
        if a < S[0] or b > E[-1]: continue
        i, j = np.searchsorted(S, a), np.searchsorted(E, b, 'right')
        if j > i: use[i:j] = True
        hit += 1; T += b - a
    f = T / max((E - S)[use].sum(), 1)      # what the partial samples at the ends miss
    cols.append((rx, hit, d[use].sum(0).astype(float) * f / max(hit, 1), T / max(hit, 1) / 1e6))
print('%-40s' % 'pass', *['%14s' % c[0][:14] for c in cols])
print('%-40s' % 'count', *['%14d' % c[1] for c in cols]); print('%-40s' % 'ms each', *['%14.3f' % c[3] for c in cols])
for n, i in N.items():
    v = [c[2][i] for c in cols]
    if max(v) > 0: print('%-40s' % n, *['%14.4g' % x for x in v])
