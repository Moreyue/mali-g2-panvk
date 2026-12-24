"""GPU time of the dispatches, from the `pprofcs` lines of a diagnostics trace (PANVK_G2_PASS_PROF=1), next to the render
passes (`pprof` lines) of the same seconds.

usage: python tools/analysis/pprofcs.py <trace> <fps> [--names <log>] [--spv <dir>] [--frames <n>]
Dispatches overlap: `own ms` is the time from the end of the one before it (or its begin when that is later) to its own
end, so the sum is the time the compute queue had work; `span ms` is begin to end. `alone ms` is the part of `own` with no
fragment job of the same process running. --names reads the lines "panvk mark: compiled <binary> ... from <blake3>" of the
Mesa log, --spv names them by the SPIR-V files with that blake3 (needs the blake3 module). --frames lists the last ones."""
import re, sys, os, glob
from collections import defaultdict


def opt(name):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else None


def union(iv):
    out = []
    for b, e in sorted(iv):
        if out and b <= out[-1][1]:
            out[-1][1] = max(out[-1][1], e)
        else:
            out.append([b, e])
    return out


def overlap(iv, b, e):
    import bisect
    i = max(0, bisect.bisect(iv, [b, float('inf')]) - 1)
    t = 0
    while i < len(iv) and iv[i][0] < e:
        t += max(0, min(e, iv[i][1]) - max(b, iv[i][0]))
        i += 1
    return t


def main():
    path, fps = sys.argv[1], float(sys.argv[2])
    names = {}
    if opt('--names'):
        spv = {}
        if opt('--spv'):
            from blake3 import blake3
            for f in glob.glob(os.path.join(opt('--spv'), '*.spv')):
                spv[blake3(open(f, 'rb').read()).hexdigest()[:8]] = os.path.basename(f)[:-4]
        for m in re.finditer(r'mark: compiled (\w{8}) \((\d+) bytes\) from (\w{8})',
                             open(opt('--names'), errors='replace').read()):
            names[m.group(1)] = spv.get(m.group(3), m.group(3))
    freq, procs = 1e9, defaultdict(lambda: ({}, {}, {}))
    cs, frag, vt = procs[0]
    for line in open(path, errors='replace'):
        m = re.search(r'(?:pid=(\d+) .*)?pprof(?:cs)? begin freq=(\d+)', line)
        if m:
            freq = float(m.group(2))
            cs, frag, vt = procs[m.group(1)]
            continue
        m = re.search(r'^ pprofcs (\d+) (\w+) (\d+) (\S+) (\S+) (\w+) (\d+) (\d+)', line)
        if m:
            g = m.groups()
            if 0 < int(g[6]) <= int(g[7]):
                cs[int(g[0])] = (int(g[6]), int(g[7]), g[1], int(g[2]), g[3], g[4], g[5])
            continue
        m = re.search(r'^ pprof (\d+) \S+ .* (\d+) (\d+) (\d+) (\d+)$', line.rstrip())
        if m:
            i, a, b, c, d = map(int, m.groups())
            if a and b:
                frag[i] = (a, b)
            if c and d:
                vt[i] = (c, d)
    cs, frag, vt = max(procs.values(), key=lambda p: len(p[0]))  # the process with the most dispatches
    if not cs:
        sys.exit('no pprofcs lines')
    # The ring keeps part of the dispatches: count the time of the runs without a missing one.
    runs, last = [], None
    for i in sorted(cs):
        if last is None or i - last > 64 or cs[i][0] - cs[last][0] > 0.1 * freq:
            runs.append([])
        runs[-1].append(cs[i])
        last = i
    runs = [sorted(r, key=lambda x: x[1]) for r in runs if len(r) > 1000]
    total, n = 0, 0
    k = defaultdict(lambda: [0, 0.0, 0.0, 0.0, defaultdict(int)])
    listed, us = [], ([], [], [], [])
    for d in runs:
        lo, hi = d[0][1], d[-1][1]
        clip = lambda src: union([(max(b, lo), min(e, hi)) for b, e in src.values() if e > lo and b < hi])
        fu, vu = clip(frag), clip(vt)
        total += hi - lo
        n += len(d) - 1
        prev = lo
        for b, e, h, size, local, wg, kind in d[1:]:
            s = max(prev, b)
            own = max(0, e - s)
            r = k[(h, size, local, kind)]
            r[0] += 1
            r[1] += own
            r[2] += e - b
            r[3] += own - overlap(fu, s, e) if e > s else 0
            r[4][wg] += 1
            listed.append((b, e, own, h, wg, local, kind))
            prev = max(prev, e)
        cu = union([(max(b, lo), e) for b, e, *_ in d[1:]])
        for u, x in zip(us, (cu, fu, vu, union([tuple(x) for x in cu + fu + vu]))):
            u.extend(x)
    frames = total / freq * fps
    ms = 1e3 / freq / frames
    busy = lambda u: sum(e - b for b, e in u) * ms
    print('%.2f s, %.0f frames; per frame: %.1f dispatches; compute busy %.2f ms, fragment %.2f ms, tiling %.2f ms, '
          'any %.2f of %.2f ms' % (total / freq, frames, n / frames, *map(busy, us), 1e3 / fps))
    print('%-9s %6s %-10s %2s %6s %8s %8s %8s  %s' % ('binary', 'bytes', 'local', '', 'n', 'own ms', 'alone ms', 'span ms', 'workgroups / name'))
    for (h, size, local, kind), r in sorted(k.items(), key=lambda x: -x[1][1]):
        if r[1] * ms < 0.01:
            continue
        print('%-9s %6d %-10s %2s %6.1f %8.3f %8.3f %8.3f  %s  %s' % (h, size, local, kind, r[0] / frames, r[1] * ms, r[3] * ms, r[2] * ms,
              ' '.join(w for w, _ in sorted(r[4].items(), key=lambda x: -x[1])[:3]), names.get(h, '')))
    if opt('--frames'):
        for b, e, own, h, wg, local, kind in listed[-int(opt('--frames')):]:
            print('%10.3f %8.3f own %8.3f %s %-14s %s' % ((b - listed[0][0]) * 1e3 / freq, (e - b) * 1e3 / freq, own * 1e3 / freq, h, wg, names.get(h, '')))


main()
