"""Hottest fragment shaders of a profiling run (PANVK_G2_FS_PROFILE + PANVK_G2_DUMP_BIN): samples a second times static
instructions, per shader and execution unit. Branches count as if both sides ran, so this is an upper bound for shaders
with long skipped parts. usage: python tools/analysis/fshot.py <prof dir> [rows]; the directory holds panvk-fsprof,
panvk-bin and, if dumped, panvk-vsdump (fs-<n>-bin<bytes>-<hash>.nir)."""
import collections
import struct
import sys
from pathlib import Path

sys.path.insert(0, 'driver/src/panfrost/compiler/bifrost/valhall')
from va_v15_isa import ISA

isa = ISA(15)
unit = {(e.attrib['name'], e.attrib.get('variant', '')): e.attrib.get('exec_unit', '?') for e in isa.instructions.values()}
d = Path(sys.argv[1])
rows = int(sys.argv[2]) if len(sys.argv) > 2 else 30
dumps, cur = [], None
for f in (d / 'panvk-fsprof').glob('*.txt'):
    if f.name.startswith('vs-'):
        continue
    for line in open(f, errors='replace'):
        v = line.split()
        if not v:
            continue
        if v[0] == 'T':
            cur = {'t': int(v[1]), 's': {}, 'd': {}, 'b': {}}
            dumps.append(cur)
        elif cur is not None and len(v) == 5:
            cur['s'][v[0]] = cur['s'].get(v[0], 0) + int(v[2])
            cur['d'][v[0]] = cur['d'].get(v[0], 0) + int(v[3])
            cur['b'][v[0]] = int(v[1])
b = dumps[-1]
a = min(dumps, key=lambda x: abs(x['t'] - (b['t'] - 20000)))
secs = max(b['t'] - a['t'], 1) / 1000
nirs = {f.stem.rsplit('-', 1)[1]: f.name for f in (d / 'panvk-vsdump').glob('fs-*-*-*.nir')} if (d / 'panvk-vsdump').exists() else {}
out, total = [], collections.Counter()
for h, s1 in b['s'].items():
    s = (s1 - a['s'].get(h, 0)) / secs
    p = d / 'panvk-bin' / ('4-%s.bin' % h)
    if s <= 0 or not p.exists():
        if s > 0:
            total['missing'] += s
        continue
    data = p.read_bytes()
    n = struct.unpack_from('<4I', data)[1]
    u = collections.Counter()
    for i in range(16, 16 + n, 8):
        try:
            e, _ = isa.decode(struct.unpack_from('<Q', data, i)[0])
            name = e.attrib['name']
            u['tex' if name.startswith('TEX') else 'nop' if name == 'NOP' else unit.get((name, e.attrib.get('variant', '')), '?')] += 1
        except Exception:
            u['?'] += 1
    k = sum(u.values()) - u['nop']
    out.append((s * k, s, k, u, h, (b['d'][h] - a['d'].get(h, 0)) / secs))
    total['w'] += s * k
    total['s'] += s
    for x, c in u.items():
        total[x] += s * c
out.sort(key=lambda x: -x[0])
print('window %.1f s, %d shaders, %.1f M samples/s, missing %.1f M/s' % (secs, len(out), total['s'] / 1e6, total['missing'] / 1e6))
print('share  M samples/s draws/s instrs   fma  cvt  sfu  msg  tex  hash')
for w, s, k, u, h, dr in out[:rows]:
    print('%5.1f%% %8.2f %8.0f %6d %5d %4d %4d %4d %4d  %s %s' % (100 * w / total['w'], s / 1e6, dr, k, u['fma'], u['cvt'], u['sfu'], u['msg'], u['tex'], h, nirs.get(h, '')))
print('per sample: ' + ' '.join('%s %.1f' % (x, total[x] / total['s']) for x in ('fma', 'cvt', 'sfu', 'msg', 'tex')))
