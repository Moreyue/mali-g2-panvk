"""chain309: cycles per pass and per vertex of fixtures/tiles_vcost.vert for a deferred (l), early (e) and vendor (v)
varying shader. usage: python tools/analysis/vcost.py [dir, default c309]"""
import glob, os, sys
d = 'tools/work/lor-if104/sgtotk/%s/' % (sys.argv[1] if len(sys.argv) > 1 else 'c309')
sys.argv = ['x']; sys.path.insert(0, 'tools/analysis')
import tileridle as T
K = ['GPU_ACTIVE', 'ITER_FRAG_ACTIVE', 'ITER_TILER_ACTIVE', 'TILER_ACTIVE', 'EXEC_ISSUE_SLOT_ANY']
TRI = 13824 / 3
print('%-10s' % 'cycles/pass' + ' '.join('%12s' % k[:12] for k in K) + '   DVS%   issue/vertex')
for v in 'a0 a128 a256 a512 a1024 a2048 d16 d32 d64 s16 s32 s64 a512d32 a512s32'.split():
    for m in 'lev':
        f = d + '%s-%s-cnt.json' % (m, v)
        if not os.path.exists(f) or not os.path.getsize(f): continue
        a = T.load(f); p = a['TRIANGLES'] / TRI
        if not p: print(m, v, 'no triangles'); continue
        print('%-10s' % (m + ' ' + v) + ' '.join('%12.0f' % (a[k] / p) for k in K) +
              ' %6.1f %10.1f' % (100 * a['PRIM_VISIBLE_DVS'] / max(a['PRIM_VISIBLE'], 1), a['EXEC_ISSUE_SLOT_ANY'] / p / 13824))
