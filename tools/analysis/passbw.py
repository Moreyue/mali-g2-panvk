"""Where the time and the memory traffic of a frame go, by pass and by compute shader: counter samples divided by
time over the passes (as cnttl.py does). usage: passbw.py <out.bin> <pprof log> <offset ns> <frames per second> [rows]
MB columns per frame: ext = everything between L2 and memory; tex / lsc / ftc = what the texture unit, the load/store
unit and the fragment front end read from outside L2."""
import os, re, sys
import numpy as np
import xml.etree.ElementTree as ET
XML = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'references', 'libGPUCounters-2.5.0', 'Mali G2.xml')
B = ['GPU Front-end', 'Tiler', 'Memory System', 'Shader Core']; N = {}
for b in ET.parse(XML).getroot().findall('CounterBlock'):
    if b.get('type') in B:
        for c in b.findall('Counter'): N[c.get('name')] = 2 + B.index(b.get('type')) * 128 + int(c.get('index'))
d = np.fromfile(sys.argv[1], dtype='<u8'); d = d[:len(d) // 514 * 514].reshape(-1, 514)
off = int(sys.argv[3]); S = d[:, 0].astype(np.int64) + off; E = d[:, 1].astype(np.int64) + off
fps = float(sys.argv[4]); rows = int(sys.argv[5]) if len(sys.argv) > 5 else 30
ev = []
for l in open(sys.argv[2], errors='replace'):
    m = re.match(r' pprofcs (\d+) (\w+) (\d+) (\S+) (\S+) (\w+) (\d+) (\d+)\s*$', l)
    if m and 0 < int(m[7]) <= int(m[8]): ev.append((int(m[7]), int(m[8]), m[2] + ' ' + m[5])); continue
    m = re.match(r' pprof (\d+) (\S+) .*?d(\d+) p\d+ w\d+ (\d+) (\d+) (\d+) (\d+)\s*$', l)
    if m:
        a = [int(x) for x in m.groups()[3:]]
        if 0 < a[0] <= a[1]: ev.append((a[0], a[1], 'F' + m[2] + 'd' + m[3]))
        if 0 < a[2] <= a[3]: ev.append((a[2], a[3], 'V' + m[2] + 'd' + m[3]))
# the log keeps so many records every 5 s, dispatches run out first: leave out the samples of the frames without
c = np.sort(np.array([t for e in ev for t in e[:2] if e[2][0] not in 'FV'])); k = np.searchsorted(c, S)
ok = (k > 0) & (k < len(c)); ok[ok] = (c[k[ok]] - c[k[ok] - 1]) < 12e6; d, S, E = d[ok], S[ok], E[ok]
ev = sorted(e for e in ev if e[1] > S[0] and e[0] < E[-1])
# exclusive time: a moment belongs to the pass that began last among those running
pts = sorted({t for e in ev for t in e[:2]}); seg = []; act = []; k = 0
for a, b in zip(pts, pts[1:]):
    while k < len(ev) and ev[k][0] <= a: act.append(ev[k]); k += 1
    act = [e for e in act if e[1] > a]
    if act: seg.append((a, b, act[-1][2]))
names = sorted({s[2] for s in seg}); ix = {n: i for i, n in enumerate(names)}
acc = np.zeros((len(names) + 1, 514)); T = np.zeros(len(names) + 1); j = 0
for s, e, row in zip(S, E, d.astype(float)):
    left = 1.0
    while j < len(seg) and seg[j][1] <= s: j += 1
    q = j
    while q < len(seg) and seg[q][0] < e:
        f = (min(e, seg[q][1]) - max(s, seg[q][0])) / (e - s)
        if f > 0: acc[ix[seg[q][2]]] += row * f; T[ix[seg[q][2]]] += f * (e - s); left -= f
        q += 1
    acc[-1] += row * max(left, 0); T[-1] += max(left, 0) * (e - s)
fr = (E - S).sum() / 1e9 * fps; names.append('(none)'); BT = 32
g = lambda i, n: acc[i][N[n]] / fr
print('frames %.1f' % fr); print('%-34s %6s %6s %7s %7s %7s %7s %7s %6s' % ('pass', 'ms', 'Mcyc', 'extR', 'extW', 'tex', 'lsc', 'ftc', 'cthr M',))
def line(n, i):
    mb = lambda c, b: g(i, c) * b / 1e6
    print('%-34s %6.2f %6.2f %7.1f %7.1f %7.1f %7.1f %7.1f %6.2f' % (n[:34], T[i] / fr / 1e6, g(i, 'GPU_ACTIVE') / 1e6,
          mb('L2_EXT_READ_BEATS', BT), mb('L2_EXT_WRITE_BEATS', BT), mb('BEATS_RD_TEX_EXT', 16), mb('BEATS_RD_LSC_EXT', 16),
          mb('BEATS_RD_FTC_EXT', 16), g(i, 'COMPUTE_THREADS' if 'COMPUTE_THREADS' in N else 'GPU_ACTIVE') / 1e6))
for i in np.argsort(-T)[:rows]: line(names[i], i)
acc = np.vstack([acc, acc.sum(0)]); T = np.append(T, T.sum()); line('sum', len(T) - 1)
