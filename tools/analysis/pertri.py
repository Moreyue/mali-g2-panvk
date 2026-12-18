"""Counters per 1000 triangles for groups of rounds (b1 b2 b3 = group b), with the change against the first group.
usage: python tools/analysis/pertri.py <dir under tools/work/lor-if104/sgtotk> <groups, e.g. bach> [rounds, default 123] [counter ...]"""
import sys
sys.path.insert(0, 'tools/analysis')
import tileridle as T
K = ['GPU_ACTIVE', 'ITER_FRAG_ACTIVE', 'ITER_TILER_ACTIVE', 'tiler_idle', 'nonDVS', 'COMPUTE_ACTIVE', 'EXEC_ISSUE_SLOT_ANY']
d, groups = sys.argv[1], sys.argv[2]
rounds = sys.argv[3] if len(sys.argv) > 3 else '123'
K += sys.argv[4:]
base = None
print('%-8s' % '' + ' '.join('%19s' % k[:19] for k in K))
for g in groups:
    rows = []
    for r in rounds:
        a = T.load('tools/work/lor-if104/sgtotk/%s/%s%s-cnt*.json' % (d, g, r))
        if not a['_t']: print(g + r, 'missing'); continue
        a['tiler_idle'] = a['ITER_TILER_ACTIVE'] - a['TILER_ACTIVE']; a['nonDVS'] = a['PRIM_VISIBLE'] - a['PRIM_VISIBLE_DVS']
        rows.append([a[k] / (a['TRIANGLES'] / 1e3) for k in K])
        print('%-8s' % (g + r) + ' '.join('%19.1f' % v for v in rows[-1]))
    m = [sum(c) / len(c) for c in zip(*rows)]
    base = base or m
    print('%-8s' % ('mean ' + g) + ' '.join('%11.1f %+6.1f%%' % (v, 100 * (v / b - 1) if b else 0) for v, b in zip(m, base)))
