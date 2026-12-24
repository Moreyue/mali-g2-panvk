"""Counters per pass: tools/counter_timeline.c samples matched with the GPU times of a PANVK_G2_PASS_PROF=1 log.
usage: python tools/analysis/cnttl.py <out.bin> <pprof log> [clock offset ns]
The two clocks differ by a constant; it is found by matching tiler activity with the vertex parts of the passes.
Where passes overlap, a moment belongs to the one that keeps the GPU busy last (as in the exclusive times).
A sample across a boundary is divided by time, so passes shorter than the sampling period are only roughly right."""
import bisect, collections, os, re, sys
import numpy as np
import xml.etree.ElementTree as ET
XML = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'references', 'libGPUCounters-2.5.0', 'Mali G2.xml')
N = {}
for b in ET.parse(XML).getroot().findall('CounterBlock'):
    k = ['GPU Front-end', 'Tiler', 'Memory System', 'Shader Core'].index(b.get('type')) if b.get('type') in (
        'GPU Front-end', 'Tiler', 'Memory System', 'Shader Core') else None
    if k is not None:
        for c in b.findall('Counter'):
            N[c.get('name')] = 2 + k * 128 + int(c.get('index'))
d = np.fromfile(sys.argv[1], dtype='<u8'); d = d[:len(d) // 514 * 514].reshape(-1, 514)
S, E = d[:, 0].astype(np.int64), d[:, 1].astype(np.int64)
ev = []
for l in open(sys.argv[2], errors='replace'):
    m = re.match(r' pprofcs (\d+) (\w+) (\d+) (\S+) (\S+) (\w+) (\d+) (\d+)\s*$', l)
    if m and 0 < int(m[7]) <= int(m[8]):
        ev.append((int(m[7]), int(m[8]), m[2] + ' ' + m[5]))
        continue
    m = re.match(r' pprof (\d+) (\S+) .*?d(\d+) p\d+ w\d+ (\d+) (\d+) (\d+) (\d+)\s*$', l)
    if m:
        a = [int(x) for x in m.groups()[3:]]
        if 0 < a[0] <= a[1]: ev.append((a[0], a[1], 'F' + m[2] + 'd' + m[3]))
        if 0 < a[2] <= a[3]: ev.append((a[2], a[3], 'V' + m[2] + 'd' + m[3]))
ev.sort()
print('log %.3f s from %d; samples %.3f s from %d' % ((ev[-1][1] - ev[0][0]) / 1e9, ev[0][0], (E[-1] - S[0]) / 1e9, S[0]))
STEP = 50000
tl = d[:, N['TILER_ACTIVE']] / np.maximum(E - S, 1)
g = np.interp(np.arange(S[0], E[-1], STEP), (S + E) / 2, tl); g = g - g.mean()
T0 = ev[0][0]; v = np.zeros((ev[-1][1] - T0) // STEP + 2)
for a, b, k in ev:
    if k[0] == 'V' and 'x' in k: v[(a - T0) // STEP:(b - T0) // STEP + 1] = 1
if len(sys.argv) > 3:
    off = int(sys.argv[3])
else:
    n = len(v) + len(g); c = np.fft.irfft(np.fft.rfft(v - v.mean(), 2 * n) * np.conj(np.fft.rfft(g, 2 * n)), 2 * n)[:len(v) - len(g)]
    i = int(c.argmax()); off = T0 + i * STEP - int(S[0])
    w = v[i:i + len(g)]; print('offset %d, correlation %.2f' % (off, np.corrcoef(w, g)[0, 1]))
S += off; E += off
# exclusive intervals
iv = []; end = 0
for a, b, k in ev:
    x = max(a, end)
    if b > x: iv.append((x, b, k.split()[0])); end = b
C = [N[x] for x in ('GPU_ACTIVE', 'L2_EXT_READ_BEATS', 'L2_EXT_WRITE_BEATS', 'EXEC_CORE_ACTIVE', 'L2_READ_LOOKUP', 'L2_EXT_AR_STALL')]
P = collections.defaultdict(lambda: np.zeros(len(C) + 1)); j = 0
tot = d[:, C].astype(float)
used = np.zeros(len(S))
for a, b, k in iv:
    if b <= S[0] or a >= E[-1]: continue
    i = max(0, bisect.bisect_right(S, a) - 1)
    while i < len(S) and S[i] < b:
        o = min(b, E[i]) - max(a, S[i])
        if o > 0:
            f = o / (E[i] - S[i]); used[i] += f; P[k][0] += o; P[k][1:] += f * tot[i]
        i += 1
fr = max(1, sum(1 for a, b, k in ev if k.endswith('14720x1x1') and S[0] <= a < E[-1]))
rest = ((1 - np.clip(used, 0, 1))[:, None] * tot).sum(0)
print('%d frames; between passes: read %.1f write %.1f MB/frame' % (fr, rest[1] * 32 / 1e6 / fr, rest[2] * 32 / 1e6 / fr))
print('%-18s %7s %8s %8s %7s %6s %9s' % ('pass', 'ms', 'read MB', 'writ MB', 'GB/s', 'cores', 'L2 miss'))
t = np.zeros(len(C) + 1)
for k, x in sorted(P.items(), key=lambda q: -(q[1][2] + q[1][3])):
    t += x
    if x[0] / fr < 40e3: continue
    print('%-18s %7.3f %8.2f %8.2f %7.1f %5.0f%% %8.0f%%' % (k, x[0] / 1e6 / fr, x[2] * 32 / 1e6 / fr, x[3] * 32 / 1e6 / fr,
          (x[2] + x[3]) * 32 / x[0], 100 * x[4] / 16 / max(x[1], 1), 100 * x[2] / 2 / max(x[5], 1)))
print('%-18s %7.3f %8.2f %8.2f' % ('all', t[0] / 1e6 / fr, t[2] * 32 / 1e6 / fr, t[3] * 32 / 1e6 / fr))
