"""Instructions of our shader binaries that depend on nothing but FAU words and constants (what the
vendor driver moves into a pilot program that runs once per draw), found by a linear data flow over the
machine code: a register is uniform while its last writer was. At a branch target the registers written
on the skipped path count as varying, at a loop head those written in the loop, so this is a lower bound.
Moves are not counted. analyse_cfg (used by the command line) follows loops and joins instead and is
the better estimate. usage: python tools/analysis/uniops.py <panvk-bin dir>"""
import collections, contextlib, io, re, struct, sys
from pathlib import Path
args = sys.argv[1:]; sys.path.insert(0, 'tools/analysis'); sys.argv = ['x']
import vshader as V, v15_disasm as D
LD = re.compile(r'^(LD_PKA|LEA_PKA|LOAD)')
def text(w):
    b = io.StringIO()
    with contextlib.redirect_stdout(b): D.show(list(w), '')
    return [re.match(r'\s*(\d+)\s+(?:(\w+)\s+)?(\S+)\s*(.*)', l) for l in b.getvalue().split('\n')[1:] if l.strip()]
def wide(op): return 2 if re.search(r'(64|\.i48)$', op.split()[0]) else 1
def decode(w):
    ins = []
    for m in text(w):
        unit, op, rest = m[2], m[3], m[4]
        off = re.search(r'offset=(-?\d+)', rest); dst = set(); msg = unit == 'msg'
        body = re.split(r'\s{2,}', rest.split('  ')[0] if not msg else rest)[0] if rest else ''
        if '<-' in rest:
            d, s = rest.split('<-', 1); dst = {int(x) + k for x in re.findall(r'\br(\d+)', d) for k in range(wide(op))}; src = s.split('  ')[0]
        else: src = body
        sr = re.search(r'sr_count=(\d+)', rest); si = re.search(r'staging_register_index=(\d+)', rest)
        stag = set(range(int(si[1]) if si else 0, (int(si[1]) if si else 0) + int(sr[1]))) if sr and msg else set()
        rd = {int(x) + k for x in re.findall(r'\br(\d+)', src) for k in range(2 if (msg and 'PKA' not in op and 'CHECKED' not in op or wide(op) == 2) else 1)}
        fau = [int(x) for x in re.findall(r'\bu(\d+)', src)]
        ins.append((unit, op, dst, rd, fau, stag, msg, int(off[1]) if off and op.startswith('BRANCH') else None))
    return ins
def analyse(w):
    """linear version (see analyse_cfg)"""
    ins = decode(w); n = len(w); kill = collections.defaultdict(set)
    wr = [i[2] | (i[5] if i[6] else set()) for i in ins]
    for k, i in enumerate(ins):
        if i[7] is None: continue
        t = k + 1 + i[7] // 8
        if 0 <= t < n:
            lo, hi = (k + 1, t) if t > k else (t, k + 1)
            kill[t].update(*wr[lo:hi] or [set()])
    uni = set(); out = []
    for k, (unit, op, dst, rd, fau, stag, msg, off) in enumerate(ins):
        uni -= kill[k]; u = rd <= uni and all(f < 224 for f in fau)
        if msg:
            ok = u and bool(LD.match(op)) and not op.startswith('LOAD') and bool(rd or fau)
            (uni.update if ok else uni.difference_update)(stag)
            if ok: out.append((k, op))
        elif dst:
            ok = u and unit in ('cvt', 'fma', 'sfu')
            (uni.update if ok else uni.difference_update)(dst)
            if ok and not op.startswith('MOV'): out.append((k, op))
    return len(w), out
def analyse_cfg(w):
    """same question over the control flow graph: loops and joins included. A join after a varying branch
    makes the registers written on its arms varying."""
    ins = decode(w); n = len(ins); T = text(w); LDS = re.compile(r'^(LD_PKA|LEA_PKA|LD_CHECKED|LOAD)')
    tgt = lambda k: k + 1 + ins[k][7] // 8
    always = lambda k: 'u192' in T[k][4].split('offset')[0] or 'u193' in T[k][4].split('offset')[0]
    end = lambda k: 'flow=15' in T[k][4] or ins[k][1].startswith('BLEND') and 'offset' not in T[k][4]
    lead = sorted({0} | {t for k in range(n) if ins[k][7] is not None for t in (tgt(k), k + 1) if 0 <= t < n} | {k + 1 for k in range(n - 1) if end(k)})
    B = [(a, b) for a, b in zip(lead, lead[1:] + [n])]; at = {a: i for i, (a, b) in enumerate(B)}; m = len(B)
    suc = []
    for a, b in B:
        k = b - 1; o = []
        if ins[k][7] is not None:
            if 0 <= tgt(k) < n: o.append(at[tgt(k)])
            if not always(k) and b < n: o.append(at[b])
        elif b < n and not end(k): o.append(at[b])
        suc.append(o)
    full = (1 << (m + 1)) - 1; pd = [full] * m + [1 << m]   # post-dominators, m = exit
    ch = True
    while ch:
        ch = False
        for i in range(m - 1, -1, -1):
            x = full
            for q in (suc[i] or [m]): x &= pd[q]
            x |= 1 << i
            if x != pd[i]: pd[i] = x; ch = True
    def region(i):   # blocks between a branch and its nearest common post-dominator
        stop = pd[i] & ~(1 << i); seen = set(); st = list(suc[i])
        while st:
            q = st.pop()
            if q in seen or stop >> q & 1: continue
            seen.add(q); st += suc[q]
        ex = {q for p in seen | {i} for q in suc[p] if stop >> q & 1}
        return seen, ex
    ALL = frozenset(range(64)); inn = [None] * m; inn[0] = set(); kill = [set() for _ in B]; div = set()
    def run(i, uni, out=None):
        for k in range(*B[i]):
            unit, op, dst, rd, fau, stag, msg, off = ins[k]; u = rd <= uni and all(f < 224 for f in fau)
            if off is not None:
                if not u and not always(k): return uni, True
            elif msg:
                ok = u and bool(LDS.match(op)) and bool(rd or fau)
                if not op.startswith('ST'): (uni.update if ok else uni.difference_update)(stag)
                if ok and out is not None: out.append((k, op))
            elif dst:
                ok = u and unit in ('cvt', 'fma', 'sfu'); (uni.update if ok else uni.difference_update)(dst)
                if ok and out is not None and not op.startswith('MOV'): out.append((k, op))
        return uni, False
    work = [0]
    while work:
        i = work.pop(); o, d = run(i, set(inn[i]) - kill[i])
        if d and i not in div:
            div.add(i); R, ex = region(i); wr = set().union(*[ins[k][2] | (ins[k][5] if ins[k][6] else set()) for q in R for k in range(*B[q])] or [set()])
            for q in ex | ({i} if i in R else set()):
                if wr - kill[q]: kill[q] |= wr; work.append(q) if inn[q] is not None else None
        for q in suc[i]:
            x = set(o) if inn[q] is None else inn[q] & o
            if inn[q] is None or x != inn[q]: inn[q] = x; work.append(q)
    out = []
    for i in range(m):
        if inn[i] is not None: run(i, set(inn[i]) - kill[i], out)
    return n, sorted(out)
if __name__ == '__main__':
    R = {}
    for p in sorted(Path(args[0]).glob('*.bin')): R[p.stem] = analyse_cfg(V.program(str(p)))
    for s, nm in (('0', 'vertex'), ('4', 'fragment'), ('5', 'compute')):
        q = [v for k, v in R.items() if k[0] == s]; t = sum(n for n, _ in q); u = [o for _, l in q for _, o in l]
        c = collections.Counter('load' if LD.match(o) else 'alu' for o in u)
        print('%-9s %4d shaders %6d instr  uniform alu %5d (%.1f%%)  uniform loads %4d (%.1f%%)' % (nm, len(q), t, c['alu'], 100 * c['alu'] / t, c['load'], 100 * c['load'] / t))
        for k, (n, l) in sorted(((k, v) for k, v in R.items() if k[0] == s), key=lambda x: -len(x[1][1]))[:6]: print('     ', k, n, 'uniform', len(l), collections.Counter(o.split('.')[0] for _, o in l).most_common(5))
