#!/usr/bin/env python3
"""Stack loads and stores (spills) in dumped v15 shader binaries, worst first.

usage: python tools/spillscan.py <dir with <stage>-<hash>.bin files> [count]"""
import collections
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / 'driver/src/panfrost/compiler/bifrost/valhall'))
from va_v15_isa import ISA  # noqa: E402

isa = ISA(15)
cache = {}
rows = []
for p in sorted(Path(sys.argv[1]).glob('*.bin')):
    data = p.read_bytes()
    n = struct.unpack_from('<4I', data)[1]
    c = collections.Counter()
    for (w,) in struct.iter_unpack('<Q', data[16:16 + n // 8 * 8]):
        if w not in cache:
            try:
                cache[w] = isa.decode(w)[0].get('name')
            except Exception:
                cache[w] = '?'
        c[cache[w]] += 1
    rows.append((c['LOAD'] + c['STORE'], c['LOAD'], c['STORE'], sum(c.values()), p.stem))
rows.sort(reverse=True)
print('shaders %d, with LOAD/STORE %d; instructions %d, LOAD %d, STORE %d' % (
    len(rows), sum(r[0] > 0 for r in rows), sum(r[3] for r in rows), sum(r[1] for r in rows), sum(r[2] for r in rows)))
for r in rows[:int(sys.argv[2]) if len(sys.argv) > 2 else 20]:
    print('%6d load %6d store  of %6d  %s' % (r[1], r[2], r[3], r[4]))
