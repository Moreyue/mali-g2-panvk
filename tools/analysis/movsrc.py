"""Classify MOVs in dumped v15 binaries, weighted by FS_PROFILE samples (totkhot.py's window).
usage: python tools/analysis/movsrc.py <prof dir>"""
import sys, struct, collections
from pathlib import Path
sys.path.insert(0, 'driver/src/panfrost/compiler/bifrost/valhall')
from va_v15_isa import ISA
isa = ISA(15)
d = Path(sys.argv[1])
dumps = []; cur = None
for line in open(sorted((d / 'panvk-fsprof').glob('*.txt'))[0], errors='replace'):
    v = line.split()
    if not v: continue
    if v[0] == 'T': cur = {'t': int(v[1]), 's': {}}; dumps.append(cur)
    elif cur is not None and len(v) == 5: cur['s'][v[0]] = cur['s'].get(v[0], 0) + int(v[2])
b = dumps[-1]; a = min(dumps, key=lambda x: abs(x['t'] - (b['t'] - 20000)))
tot = collections.Counter(); allins = 0
for h, s1 in b['s'].items():
    w = s1 - a['s'].get(h, 0)
    p = d / 'panvk-bin' / ('4-%s.bin' % h)
    if w <= 0 or not p.exists(): continue
    data = p.read_bytes(); n = struct.unpack_from('<4I', data)[1]
    ins = []
    for i in range(16, 16 + n, 8):
        try: e, x = isa.decode(struct.unpack_from('<Q', data, i)[0]); ins.append((e.get('name'), x))
        except Exception: ins.append(('?', {}))
    allins += w * len(ins)
    for i, (nm, x) in enumerate(ins):
        if not nm.startswith('MOV'): continue
        dst = x.get('dest_register_index'); kind = 'other'
        for j in range(i + 1, min(i + 6, len(ins))):
            n2, y = ins[j]
            if 'staging_register_index' in y:
                sr = y['staging_register_index']; cnt = y.get('sr_count', 1)
                if sr <= dst < sr + max(cnt, 1):
                    kind = 'staging:' + n2.split('.')[0]
                break
        if nm.startswith('MOV_IMM'): kind = 'imm:' + kind
        if i < 4 and kind.endswith('other'): kind = kind + '(prologue)'
        tot[kind] += w
print('weighted instructions %.0f M' % (allins / 1e6))
for k, v in tot.most_common(): print('%-30s %8.1f M  %.2f%%' % (k, v / 1e6, 100 * v / allins))
