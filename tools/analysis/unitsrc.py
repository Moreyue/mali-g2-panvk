"""Share of each opcode per execution unit in dumped v15 fragment binaries, weighted by
FS_PROFILE samples (each shader's static mix times its share of samples).
usage: python tools/analysis/unitsrc.py <prof dir> [unit]"""
import sys, struct, collections
from pathlib import Path
sys.path.insert(0, 'driver/src/panfrost/compiler/bifrost/valhall')
from va_v15_isa import ISA
isa = ISA(15)
unit = {(e.attrib['name'], e.attrib.get('variant', '')): e.attrib.get('exec_unit', '?') for e in isa.instructions.values()}
d = Path(sys.argv[1]); want = sys.argv[2] if len(sys.argv) > 2 else None
dumps = []; cur = None
for line in open(sorted((d / 'panvk-fsprof').glob('*.txt'))[0], errors='replace'):
    v = line.split()
    if not v: continue
    if v[0] == 'T': cur = {'t': int(v[1]), 's': {}}; dumps.append(cur)
    elif cur is not None and len(v) == 5: cur['s'][v[0]] = cur['s'].get(v[0], 0) + int(v[2])
b = dumps[-1]; a = min(dumps, key=lambda x: abs(x['t'] - (b['t'] - 20000)))
per = collections.Counter(); units = collections.Counter(); W = 0
for h, s1 in b['s'].items():
    w = s1 - a['s'].get(h, 0)
    p = d / 'panvk-bin' / ('4-%s.bin' % h)
    if w <= 0 or not p.exists(): continue
    data = p.read_bytes(); n = struct.unpack_from('<4I', data)[1]
    ins = []
    for i in range(16, 16 + n, 8):
        try: e, x = isa.decode(struct.unpack_from('<Q', data, i)[0]); ins.append((e.attrib['name'], e.attrib.get('variant', '')))
        except Exception: ins.append(('?', ''))
    if not ins: continue
    W += w
    for k in ins:
        u = unit.get(k, '?'); units[u] += w / len(ins)
        if want is None or u == want: per[(u, k[0] + ('.' + k[1] if k[1] else ''))] += w / len(ins)
print('unit shares:', ' '.join('%s %.1f%%' % (u, 100 * c / W) for u, c in units.most_common()))
for (u, k), c in per.most_common(40): print('%-6s %-28s %5.2f%%' % (u, k, 100 * c / W))
