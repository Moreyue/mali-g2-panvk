"""Which fragment shaders hold the attribute-unit messages (LD_PKA, LEA_PKA, ...): static count of each
shader times its full warps per frame, from an FS_PROFILE dump. A rough ranking only: paths not taken
count too, loops count once, the samples are those that passed (occlusion query), not threads, and draws
without a fragment shader are left out. The frame count is the most common draw count of a shader.
usage: python tools/analysis/attrsrc.py <prof dir>"""
import collections, struct, sys
from pathlib import Path
args = sys.argv[1:]; sys.path.insert(0, 'tools/analysis'); sys.argv = ['x']
import vshader as V
d = Path(args[0])
dumps = []; cur = None
for line in open(sorted((d / 'panvk-fsprof').glob('*.txt'))[0], errors='replace'):
    v = line.split()
    if not v: continue
    if v[0] == 'T': cur = (int(v[1]), {}); dumps.append(cur)
    elif cur and len(v) == 5: cur[1][v[0]] = [x + y for x, y in zip(cur[1].get(v[0], [0, 0]), map(int, v[2:4]))]
b = dumps[-1]; a = min(dumps, key=lambda x: abs(x[0] - (b[0] - 20000)))
new = {h: [x - y for x, y in zip(s, a[1].get(h, [0, 0]))] for h, s in b[1].items() if h != '00000000'}
frames = collections.Counter(n for _, n in new.values() if n).most_common(1)[0][0]; k = frames
rows = []; tot = collections.Counter(); frag = 0
for h, (s, _) in new.items():
    w = s / k; p = d / 'panvk-bin' / ('4-%s.bin' % h)
    if w <= 0: continue
    frag += w
    if not p.exists(): tot['no binary: fragments'] += w; continue
    c = collections.Counter()
    for n, m in V.count(V.program(str(p))).items(): c[n.split('.')[0]] += m
    for n in ('LD_PKA', 'LEA_PKA', 'LD_ATTR_IMM', 'TEX_SINGLE', 'LD_VAR_BUF_IMM'): tot[n] += w / 16 * c[n]
    rows.append((w / 16 * (c['LD_PKA'] + c['LEA_PKA']), w, h, c['LD_PKA'], c['LEA_PKA'], sum(c.values())))
print('frames %d, samples per frame %.0f; warps x static count per frame:' % (frames, frag), {n: round(x) for n, x in tot.items()})
for r in sorted(rows, reverse=True)[:14]: print('%7.0f  frags %7.0f  %s LD_PKA %d LEA_PKA %d of %d' % r)
