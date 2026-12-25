"""How much the dispatches of a frame could overlap if each only waited for the ones it depends on.
usage: cdep.py <log> [first shader of a frame]   (a PANVK_G2_DIAGNOSTICS=1 PANVK_G2_PASS_PROF=1 log: cdep and pprofcs lines)
Replays runs of dispatches with nothing of the other queues in between: each starts in order, once everything it
depends on has ended. 'now' is the time they took; 'deps' the same durations with real dependencies only, a lower bound:
dispatches that run side by side slow each other down."""
import re, sys, collections
D = {}; prof = {}; order = []
R = lambda t: None if t.startswith('all') else [(int(a, 16), int(a, 16) + int(b, 16)) for a, b in re.findall(r'([0-9a-f]+)/([0-9a-f]+)', t)]
for l in open(sys.argv[1], errors='replace'):
    m = re.match(r' pprofcs (\d+) (\w+) (\d+) (\S+) (\S+) (\w+) (\d+) (\d+)\s*$', l)
    if m:
        if 0 < int(m[7]) <= int(m[8]): prof[int(m[1])] = (int(m[7]), int(m[8]), m[2] + ' ' + m[5])
        continue
    m = re.search(r' cdep (\d+) g=(\d+) w=(\S*) a=(\S*)', l)
    if m: D[int(m[1])] = (R(m[3]), R(m[4]), m[2])
both = sorted(k for k in D if k in prof)
print('dispatches with both: %d of %d logged, %d timed' % (len(both), len(D), len(prof)))
unk = collections.Counter(prof[k][2] + ' g=' + D[k][2] for k in both if D[k][0] is None or D[k][1] is None)
print('not known what they touch: %d' % sum(unk.values()), unk.most_common(12))
hit = lambda x, y: x is None or y is None or any(a < d and c < b for a, b in x for c, d in y)
runs = []; cur = []
for k in both:
    if cur and (k != cur[-1] + 1 or prof[k][0] - max(prof[q][1] for q in cur[-8:]) > 300e3): runs.append(cur); cur = []
    cur.append(k)
runs.append(cur)
now = dep = 0; save = collections.Counter(); crit = collections.Counter()
for r in runs:
    end = {}; st = {}; t0 = 0; last = 0; real_end = prof[r[0]][0]; first = real_end; dur = {}
    for k in r:       # exclusive duration: what it added to the end
        a, b, n = prof[k]; dur[k] = max(b - max(a, real_end), 0)
        real_end = max(real_end, b)
    for i, k in enumerate(r):
        w, a, _ = D[k]; s = last; why = None
        for q in r[:i]:
            if end[q] <= s: continue
            qw, qa, _ = D[q]
            if hit(w, qw) or hit(w, qa) or hit(a, qw): s = end[q]; why = q
        st[k] = s; last = s; end[k] = s + dur[k]
        if why is not None: crit[(prof[why][2], prof[k][2])] += 1
    now += real_end - first; dep += max(end.values()) if end else 0
    save[len(r)] += 1
fr = sum(1 for k in both if prof[k][2].startswith('d17d1580')) or 1
print('frames %d, runs %d: now %.2f ms a frame, deps %.2f ms' % (fr, len(runs), now / fr / 1e6, dep / fr / 1e6))
if len(sys.argv) > 2:
    r = both[len(both) // 3:len(both) // 3 * 2]; big = [k for k in r if prof[k][1] - prof[k][0] > 30e3]
    for k in big:
        w, a, g = D[k]; q = [prof[j][2].split()[0] + ('w' if hit(a, D[j][0]) else '') for j in big if j < k and (hit(w, D[j][0]) or hit(w, D[j][1]) or hit(a, D[j][0]))]
        print('%6d %6.0f us %-26s after %s' % (k, (prof[k][1] - prof[k][0]) / 1e3, prof[k][2], ' '.join(q[-7:])))
