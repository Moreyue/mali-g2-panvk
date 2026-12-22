"""Who kept the GPU waiting: long GPU gaps of ksched.sh next to the scheduler trace of the game's threads.

usage: python tools/analysis/gapsched.py <dir>/<label> [submitting thread, default VulkanWorker] [gaps to print, default 8]
For each gap: CPU time of the busiest threads inside it, and the chain of wakeups backwards from the submission that
ended it (thread, when it was woken, by whom, how long it then ran). "irq" as the waker is a timer or an interrupt.
Times are ms after the GPU ran dry. At the end: what the chains start with, over all gaps."""
import bisect, collections, gzip, re, sys

base = sys.argv[1]
SUBMIT = sys.argv[2] if len(sys.argv) > 2 else 'VulkanWorker'
SHOW = int(sys.argv[3]) if len(sys.argv) > 3 else 8
comm = {}
for l in gzip.open(base + '-comm.txt.gz', 'rt', errors='replace'):
    p, c = l.rstrip('\n').split(' ', 1)
    comm[int(p)] = c
head = re.compile(r'^\s*(.*)-(\d+)\s+\[(\d+)\]\s+(\S+)\s+([\d.]+): (\w+): (.*)$')
runs, wakes, on = collections.defaultdict(list), collections.defaultdict(list), {}
where = collections.defaultdict(collections.Counter)
first = last = None
for l in gzip.open(base + '-sched.txt.gz', 'rt', errors='replace'):
    m = head.match(l)
    if not m:
        continue
    t, cpu = float(m[5]) * 1e3, int(m[3])
    first, last = first or t, t
    if m[6] == 'sched_switch':
        a = re.search(r'prev_pid=(\d+) .*prev_state=(\S+) ==> .*next_pid=(\d+)', m[7])
        prev, nxt = int(a[1]), int(a[3])
        if prev in on:
            b = on.pop(prev)
            runs[prev].append((b, t, a[2]))
            where[prev][cpu] += t - b
        on[nxt] = t
    elif m[6] == 'sched_waking':
        a = re.search(r' pid=(\d+) ', m[7])
        irq = 'h' in m[4] or 'H' in m[4] or 's' in m[4] or int(m[2]) == 0
        wakes[int(a[1])].append((t, int(m[2]), irq))
# The GPU's clock (end, start) has its own offset from the CPU's (kick). A submission starts right after it was handed
# over when the GPU has nothing else, so the smallest difference is that offset.
raw = [[int(x) / 1e6 for x in re.findall(r' (?:end|kick|start)=(\d+)', l)] for l in gzip.open(base + '-gaps.txt.gz', 'rt')]
off = min(s - k for _, k, s in raw)
print('handed over to started, ms after the quickest: ' + ' '.join('%.2f' % (s - k - off) for _, k, s in raw))
gaps = [(e - off, k) for e, k, _ in raw if first and e - off > first + 60 and k < last]


def name(p):
    return '%s(%d)' % (comm.get(p, '?'), p)


def chain(t, pid, floor):
    out = []
    for _ in range(12):
        w = wakes[pid]
        i = bisect.bisect_left(w, (t, 0, False)) - 1
        # The wakeup that ended a sleep: the thread ran again after it, and slept just before.
        while i >= 0:
            tw = w[i][0]
            r = runs[pid]
            j = bisect.bisect_left(r, (tw, 0, ''))
            if j == 0 or r[j - 1][2][0] in 'SD':
                break
            i -= 1
        if i < 0 or w[i][0] < floor:
            out.append((pid, None, None, t))
            break
        tw, by, irq = w[i]
        out.append((pid, tw, None if irq else by, t))
        if irq or by not in comm:
            break
        t, pid = tw, by
    return out


roots = collections.Counter()
submit = [p for p, c in comm.items() if c == SUBMIT]
for n, (e, k) in enumerate(gaps):
    inside = collections.Counter()
    for p in comm:
        for a, b, _ in runs[p]:
            if b > e and a < k:
                inside[p] += min(b, k) - max(a, e)
    cand = [p for p in submit if any(a <= k + .05 and b >= k - .05 for a, b, _ in runs[p])] or \
           [p for p in comm if any(a <= k + .02 and b >= k - .02 for a, b, _ in runs[p])]
    ch = chain(k, cand[0], e - 40) if cand else []
    if ch:
        p, tw, by, _ = ch[-1]
        roots[(comm.get(p, '?'), 'irq/timer' if tw and by is None else 'running since before' if tw is None else name(by))] += 1
    if n < SHOW:
        print('gap %d: %.2f ms at %.1f; on CPU: %s' % (n, k - e, e - first, ', '.join(
            '%s %.1f' % (name(p), v) for p, v in inside.most_common(7) if v > .1)))
        for p, tw, by, t in ch:
            print('    %-22s until %7.2f, woken %s' % (name(p), t - e, 'before the window' if tw is None else
                  '%7.2f by %s' % (tw - e, name(by) if by else 'irq')))
g = [k - e for e, k in gaps]
print('%d gaps in %.1f s, mean %.2f ms' % (len(g), ((last or 0) - (first or 0)) / 1e3, sum(g) / max(len(g), 1)))
for (c, r), v in roots.most_common():
    print('  %3d chains start with %s, %s' % (v, c, r))
busy = collections.Counter({p: sum(b - a for a, b, _ in runs[p]) for p in comm})
print('CPU: ' + ', '.join('%s %.0f%%' % (name(p), 100 * v / (last - first)) for p, v in busy.most_common(14)))
for p in submit:
    w = where[p]
    print('%s by CPU: %s' % (name(p), ', '.join('%d %.0f%%' % (c, 100 * v / sum(w.values())) for c, v in sorted(w.items()))))
try:
    f = collections.defaultdict(list)
    for l in gzip.open(base + '-freq.txt.gz', 'rt', errors='replace'):
        m = re.search(r'([\d.]+): cpu_frequency: state=(\d+) cpu_id=(\d+)', l)
        if m:
            f[int(m[3])].append((float(m[1]) * 1e3, int(m[2]) / 1e3))
    for c, v in sorted(f.items()):
        tot = sum((b[0] - a[0]) * a[1] for a, b in zip(v, v[1:]))
        print('cpu%d %.0f MHz on average, %d changes' % (c, tot / max(v[-1][0] - v[0][0], 1e-9), len(v)))
except FileNotFoundError:
    pass
