"""Timeline of the tiling and fragment jobs of one frame, from the `pprof` lines of a diagnostics trace
(PANVK_G2_PASS_PROF=1): where does one of the two queues stand still, and behind which job?

usage: python tools/analysis/passline.py <label>-ev.log <fps> [--frame N] [--min MS]
Prints the jobs in the order of their fragment work with begin and end of tiling and fragment work in ms from the start of
the frame, then the time in which both, one or none of the queues had a job, averaged over all dumps, and the longest
stretches of tiling without fragment work and the other way round, by the job that was running."""
import re, sys
from collections import defaultdict


def union(iv):
    out = []
    for a, b in sorted(iv):
        if out and a <= out[-1][1]:
            out[-1][1] = max(out[-1][1], b)
        else:
            out.append([a, b])
    return out


def overlap(x, y):
    i = j = 0
    t = 0
    while i < len(x) and j < len(y):
        a, b = max(x[i][0], y[j][0]), min(x[i][1], y[j][1])
        t += max(0, b - a)
        if x[i][1] < y[j][1]:
            i += 1
        else:
            j += 1
    return t


def main():
    path, fps = sys.argv[1], float(sys.argv[2])
    want = int(sys.argv[sys.argv.index('--frame') + 1]) if '--frame' in sys.argv else 0
    least = float(sys.argv[sys.argv.index('--min') + 1]) if '--min' in sys.argv else 0.05
    dumps, freq = [], 1e9
    for line in open(path, errors='replace'):
        m = re.search(r'pprof begin freq=(\d+)', line)
        if m:
            freq = float(m.group(1))
            dumps.append([])
            continue
        m = re.search(r'pprof (\d+) (\d+)x(\d+) t(\d+) rt(\d+) z(\d+) ld(\w+) st(\w+) f(\d+) d(\d+) p(\d+) w(\d+) '
                      r'(\d+) (\d+) (\d+) (\d+)', line)
        if m and dumps:
            g = m.groups()
            fb, fe, vb, ve = (int(x) for x in g[12:])
            if fb and fe:
                dumps[-1].append((int(g[0]), '%sx%s rt%s z%s ld%s st%s d%s' % (g[1], g[2], g[4], g[5], g[6], g[7], g[9]),
                                  fb, fe, vb, ve, '%sx%s rt%s st%s' % (g[1], g[2], g[4], g[7])))
    span = both = vonly = fonly = 0
    who = defaultdict(lambda: [0.0, 0.0])
    ms = 1e3 / freq
    shown = False
    for d in dumps:
        if len(d) < 300:
            continue
        d.sort(key=lambda j: j[3])
        # A job's own time: the queue takes them one after the other.
        f, v, p = [], [], 0
        for j in d:
            f.append((max(j[2], p), j[3], j))
            p = j[3]
        p = 0
        for j in sorted((j for j in d if j[4] and j[5]), key=lambda j: j[5]):
            if j[5] > max(j[4], p):
                v.append((max(j[4], p), j[5], j))
            p = max(p, j[5])
        fu, vu = union([x[:2] for x in f]), union([x[:2] for x in v])
        span += (max(fu[-1][1], vu[-1][1]) - min(fu[0][0], vu[0][0]))
        ov = overlap(fu, vu)
        both += ov
        fonly += sum(b - a for a, b in fu) - ov
        vonly += sum(b - a for a, b in vu) - ov
        for a, b, j in v:
            who[j[6]][0] += b - a - overlap([[a, b]], fu)
        for a, b, j in f:
            who[j[6]][1] += b - a - overlap([[a, b]], vu)
        if not shown:
            shown = True
            # A frame begins after the pass on the image of the window.
            ends = [i for i, j in enumerate(d) if j[1].startswith('3408x') or j[1].startswith('1280x720 rt1 z0')]
            lo, hi = (ends[want] + 1, ends[want + 1] + 1) if len(ends) > want + 1 else (0, 160)
            t0 = min(x for j in d[lo:hi] for x in (j[2], j[4]) if x)
            pf = pv = 0
            print('%7s %-44s %17s %17s  waits' % ('job', 'pass', 'tiling', 'fragment'))
            fe = {id(j): (a, b) for a, b, j in f}
            ve = {id(j): (a, b) for a, b, j in v}
            for j in d[lo:hi]:
                a, b = fe[id(j)]
                c, e = ve.get(id(j), (0, 0))
                note = ''
                if pf and (a - pf) * ms > least:
                    note += ' frag idle %.2f' % ((a - pf) * ms)
                if c and pv and (c - pv) * ms > least:
                    note += ' tiler idle %.2f' % ((c - pv) * ms)
                    near = [k[0] for k in d[lo:hi] if 0 <= (c - k[3]) * ms < 0.03]
                    if near:
                        note += ' (right after the fragment job %d)' % near[-1]
                if note or max(b - a, e - c) * ms > least:
                    print('%7d %-44s %8.3f %8.3f %8.3f %8.3f %s' % (
                        j[0], j[1], (c - t0) * ms if c else 0, (e - t0) * ms if c else 0, (a - t0) * ms, (b - t0) * ms, note))
                pf, pv = b, max(pv, e)
    fr = span / freq * fps
    print('\nper frame, ms: both %.2f, only tiling %.2f, only fragment %.2f, neither %.2f, of %.2f' % (
        both * ms / fr, vonly * ms / fr, fonly * ms / fr, (span - both - vonly - fonly) * ms / fr, span * ms / fr))
    for i, n in ((0, 'tiling without fragment work'), (1, 'fragment work without tiling')):
        print(n + ': ' + ', '.join('%s %.2f' % (k, w[i] * ms / fr) for k, w in sorted(who.items(), key=lambda x: -x[1][i])[:10]))


main()
