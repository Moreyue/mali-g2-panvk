"""Compare what the vendor driver and ours make of the same vertex module (tools/vulkan_vscompile.c caches in
tools/work/vscomp/out-vendor and out-<tag>). Vendor code 0 is the vertex program (position and varyings share one
body, the output mask u232 only selects the stores), code 1 the per-draw pilot program, the last one the fragment
shader. Ours has one body per half, cut at the second test of u232.
usage: python tools/analysis/vscompare.py <tag> [min size, default 300]"""
import struct, sys
from pathlib import Path
cli = sys.argv[1:]; sys.path.insert(0, 'tools/analysis'); sys.argv = ['x']
import mbs
exec(open('tools/analysis/uniops.py').read().split("if __name__")[0])
R = Path('tools/work/vscomp'); lim = int(cli[1]) if len(cli) > 1 else 300
W = lambda c: list(struct.unpack('<%dQ' % (len(c) // 8), c[:len(c) // 8 * 8]))
tot = [0] * 8
print('module      ours  pos  var  uni.pos uni.var ubo.pos ubo.var | vendor main pilot loads')
L = []
for p in (R / 'out-vendor').glob('*.bin'):
    try: L.append((p, [W(c) for c in mbs.code(p.read_bytes())], W(mbs.code((R / ('out-' + cli[0]) / p.name).read_bytes())[0])))
    except IndexError: print(p.stem, 'no code found')
for p, v, o in sorted(L, key=lambda x: -len(x[2])):
    T = text(o); m = [k for k, t in enumerate(T) if 'u232' in t[4]]; cut = m[1] if len(m) > 1 else len(o)
    try: n, l = analyse_cfg(o)
    except Exception as e: print(p.stem, 'analysis failed', e); continue
    up = sum(1 for k, _ in l if k < cut); uv = len(l) - up
    ld = [k for k, t in enumerate(T) if t[3].startswith('LD_PKA')]; lp = sum(1 for k in ld if k < cut)
    vl = sum(1 for t in text(v[0] if v else []) if t[3].startswith(('LOAD', 'LD_CHECKED', 'LD_PKA')))
    if not v: continue
    row = [len(o), cut, len(o) - cut, up, uv, lp, len(ld) - lp, len(v[0]), len(v[1]) if len(v) > 2 else 0]
    for k in range(8): tot[k] += row[k]
    if len(o) >= lim: print('%s %5d %4d %4d  %6d %6d %7d %7d | %6d %5d %5d' % (p.stem[2:], *row, vl))
print('all modules: ours pos %d var %d, vendor main %d' % (tot[1], tot[2], tot[7]))
