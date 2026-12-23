"""GPU time of the tiling and fragment jobs of the render passes of a frame, from the `pprof` lines of a diagnostics
trace (PANVK_G2_PASS_PROF=1, kdiag2.sh <label> g2.pass.prof=1).

usage: python tools/analysis/pprof.py <label>-ev.log <fps> [--list N]
The fragment subqueue finishes its jobs in order, so a job gets the time from the end of the job before it, or its own
begin when that is later, to its own end; the same for tiling. `gap` is the time without a job in between. Per frame, by
kind of pass: jobs, passes merged into them, draws, ms of fragment and tiling work; why a job ended (enum
panvk_g2_pm_why; s = divided, n = never held)."""
import re, sys
from collections import defaultdict

WHY = 'key vt cs barrier builder cmd end tex buf store tile pv query'.split()
NO = 'cmdbuf info att empty self query size ok unknown'.split()


def why(w):
    return ('n:' + NO[w - 64] if w >= 64 else 's:' + WHY[w - 32] if w >= 32 else WHY[w])


def main():
    path, fps = sys.argv[1], float(sys.argv[2])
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
            dumps[-1].append([int(x) for x in g[:6]] + [int(g[6], 16), int(g[7], 16)] + [int(x) for x in g[8:]])
    kinds = defaultdict(lambda: [0, 0, 0, 0.0, 0.0, 0.0, defaultdict(int)])
    span = fgap = vgap = 0
    listed = []
    for d in dumps:
        d = [j for j in d if j[12] and j[13]]
        if len(d) < 100:
            continue
        d.sort(key=lambda j: j[13])
        fprev = d[0][13]
        span += (d[-1][13] - d[0][13]) / freq
        ft = {}
        for j in d[1:]:
            b = max(fprev, j[12])
            fgap += max(0, j[12] - fprev) / freq
            ft[j[0]] = (j[13] - b) / freq
            fprev = j[13]
        vt = {}
        v = sorted((j for j in d if j[14] and j[15]), key=lambda j: j[15])
        vprev = v[0][15] if v else 0
        for j in v[1:]:
            vgap += max(0, j[14] - vprev) / freq
            vt[j[0]] = (j[15] - max(vprev, j[14])) / freq
            vprev = j[15]
        for j in d[1:]:
            k = kinds['%4dx%-4d t%-5d rt%d z%d ld%-2x st%-2x f%d' % (j[1], j[2], j[3], j[4], j[5], j[6], j[7], j[8])]
            k[0] += 1
            k[1] += j[10]
            k[2] += j[9]
            k[3] += ft[j[0]]
            k[4] += vt.get(j[0], 0)
            k[5] = max(k[5], ft[j[0]])
            k[6][why(j[11])] += 1
            listed.append((j, ft[j[0]], vt.get(j[0], 0)))
    fr = span * fps
    if not fr:
        sys.exit('no pprof lines')
    print('%.2f s, %.0f frames; per frame: jobs %.1f, fragment %.2f ms + gap %.2f ms, tiling %.2f ms + gap %.2f ms' % (
        span, fr, sum(k[0] for k in kinds.values()) / fr, 1e3 * sum(k[3] for k in kinds.values()) / fr, 1e3 * fgap / fr,
        1e3 * sum(k[4] for k in kinds.values()) / fr, 1e3 * vgap / fr))
    print('%-46s %6s %6s %7s %8s %8s %7s  why' % ('pass', 'jobs', 'passes', 'draws', 'frag ms', 'tile ms', 'max ms'))
    for n, k in sorted(kinds.items(), key=lambda x: -x[1][3] - x[1][4]):
        if (k[3] + k[4]) * 1e3 / fr < 0.02:
            continue
        print('%-46s %6.1f %6.1f %7.1f %8.3f %8.3f %7.3f  %s' % (
            n, k[0] / fr, k[1] / fr, k[2] / fr, 1e3 * k[3] / fr, 1e3 * k[4] / fr, 1e3 * k[5],
            ' '.join('%s=%.1f' % (a, c / fr) for a, c in sorted(k[6].items(), key=lambda x: -x[1])[:5])))
    if '--list' in sys.argv:
        for j, f, v in listed[:int(sys.argv[sys.argv.index('--list') + 1])]:
            print('%6d %4dx%-4d rt%d z%d ld%-2x st%-2x f%-4d draws %4d passes %2d %-9s frag %6.3f tile %6.3f' % (
                j[0], j[1], j[2], j[4], j[5], j[6], j[7], j[8], j[9], j[10], why(j[11]), f * 1e3, v * 1e3))


main()
