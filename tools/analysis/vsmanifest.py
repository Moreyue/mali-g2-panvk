"""Interface of captured vertex modules for tools/vulkan_vscompile.c: writes <out>/<name>.txt (descriptor bindings,
vertex inputs, push constant bytes) and <out>/<name>.frag, a fragment shader that reads every generic output, so
that the varyings stay alive when both stages are compiled together.
usage: python tools/analysis/vsmanifest.py <spv dir> <out dir> [glob, default 0-*.spv]"""
import struct, sys
from pathlib import Path
src, out = Path(sys.argv[1]), Path(sys.argv[2]); out.mkdir(parents=True, exist_ok=True)
for p in sorted(src.glob(sys.argv[3] if len(sys.argv) > 3 else '0-*.spv')):
    w = struct.unpack('<%dI' % (p.stat().st_size // 4), p.read_bytes())
    T, C, V, dec, mdec, i, entry = {}, {}, [], {}, {}, 5, None
    while i < len(w):
        op, n = w[i] & 0xffff, w[i] >> 16; a = w[i + 1:i + n]; i += n
        if op == 15 and entry is None: entry = struct.pack('<%dI' % (len(a) - 2), *a[2:]).split(b'\0')[0].decode()
        elif op == 71: dec.setdefault(a[0], {})[a[1]] = a[2] if len(a) > 2 else 1
        elif op == 72: mdec.setdefault((a[0], a[1]), {})[a[2]] = a[3] if len(a) > 3 else 1
        elif 19 <= op <= 39: T[a[0]] = (op, a[1:])
        elif op in (43, 50): C[a[1]] = a[2]
        elif op == 59: V.append((a[1], a[0], a[2]))
    def size(t):
        op, a = T[t]
        if op in (21, 22): return a[0] // 8
        if op in (23, 24): return size(a[0]) * a[1]
        if op == 28: return size(a[0]) * C[a[1]]
        if op == 30: return max((mdec.get((t, k), {}).get(35, 0) + size(m) for k, m in enumerate(a)), default=0)
        return 8
    def scalar(t):
        op, a = T[t]
        return scalar(a[0]) + (a[1],) if op == 23 else (('float', a[0]) if op == 22 else ('int' if a[1] else 'uint', a[0]))
    lines, fin, n_in = [], [], 0
    lines.append('e %s' % entry)
    for v, pt, sc in V:
        t = T[pt][1][1]; d = dec.get(v, {}); cnt = 1
        if sc == 9: lines.append('p %d' % ((size(t) + 3) & ~3)); continue
        if 34 in d or 33 in d:
            while T[t][0] in (28, 29): cnt *= C[T[t][1][1]] if T[t][0] == 28 else 1; t = T[t][1][0]
            op, a = T[t]
            ty = {26: 0, 27: 1}.get(op)
            if op == 25: ty = (4 if a[1] == 5 else 2) if a[5] == 1 else (5 if a[1] == 5 else 3)
            if op == 30: ty = 7 if sc == 12 or 3 in dec.get(t, {}) else 6
            lines.append('d %d %d %d %d' % (d.get(34, 0), d.get(33, 0), ty, cnt)); continue
        if sc == 1 and 30 in d and 11 not in d:
            s = scalar(t); lines.append('i %d %s %d' % (d[30], s[0], s[2] if len(s) > 2 else 1))
        if sc == 3 and 30 in d and 11 not in d:
            arr = 1
            if T[t][0] == 28: arr = C[T[t][1][1]]; t = T[t][1][0]
            if T[t][0] == 30: print(p.name, 'struct output skipped'); continue
            s = scalar(t); c = s[2] if len(s) > 2 else 1; base = {'float': 'vec', 'int': 'ivec', 'uint': 'uvec'}[s[0]]
            ty = s[0] if c == 1 else base + str(c)
            for k in range(arr):
                fin.append((d[30] + k, d.get(31, 0), ('flat ' if s[0] != 'float' or 14 in d else '') + 'in ' + ty, c))
    (out / (p.stem + '.txt')).write_text('\n'.join(lines) + '\n', newline='\n')
    g = ['#version 450', 'layout(location=0) out vec4 o;']
    g += ['layout(location=%d%s) %s v%d_%d;' % (l, ', component=%d' % c if c else '', t, l, c) for l, c, t, _ in fin]
    g += ['void main(){ vec4 s = vec4(0);'] + [' s.%s += vec%s(v%d_%d);' % ('xyzw'[:n], n, l, c) if n > 1 else ' s.x += float(v%d_%d);' % (l, c) for l, c, _, n in fin] + [' o = s; }']
    (out / (p.stem + '.frag')).write_text('\n'.join(g) + '\n', newline='\n')
