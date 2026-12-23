#!/usr/bin/env python3
"""What the CPU side of a late frame waited for: PANVK_G2_PASS_PROF log (exp385 or later) next to a scheduler trace.

usage: python tools/analysis/lateframes.py <dir>/<label> [late frames to print, default 6]
reads <dir>/<label>-ev.log and, from SCHED=<s> kdiag2.sh, <dir>/<label>-{sched,comm,freq}.txt.gz.
A frame is the time between two presents (cpu mark R). From each present the wakeups are followed backwards to the one
before: the thread that was running or waiting for a CPU on that path, or the wait for an interrupt (timer, GPU), gets the
time. The table compares frames on time with late ones (over 1.25 of the median interval)."""
import bisect, collections, gzip, os, re, sys

base, show = sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 6
marks, jobs = collections.defaultdict(list), []
for l in open(base + '-ev.log', errors='replace'):
    if ' pprof cpu ' in l:
        m = re.search(r' pprof cpu (\w) (\d+) (\d+) (\d+) (\d+)$', l)
        if m and int(m[4]) >= int(m[3]) > 0:
            marks[m[1]].append((int(m[3]) / 1e6, int(m[4]) / 1e6, int(m[2]), int(m[5])))
    else:
        m = re.search(r' pprof \d+ (\S+) .* (\d{12,}) (\d{12,}) (\d+) (\d+)$', l)
        if m:
            a = [int(x) / 1e6 for x in m.groups()[1:]]
            jobs += [(a[0], a[1])] + ([(a[2], a[3])] if a[3] > a[2] > 0 else [])
for v in marks.values():
    v.sort()
jobs.sort()
starts = [a for a, b in jobs]


def busy(t0, t1):
    t, end = 0, t0
    for a, b in jobs[max(0, bisect.bisect_left(starts, t0) - 200):bisect.bisect_left(starts, t1)]:
        a, b = max(a, end), min(b, t1)
        if b > a:
            t, end = t + b - a, b
    return t


R = marks['R']
gap = sorted(b[0] - a[0] for a, b in zip(R, R[1:]))
if not gap:
    sys.exit('no presents')
mid = gap[len(gap) // 2]
print('%d presents, %.2f/s, median %.2f ms, over %.1f ms: %d, over 30 ms: %d' % (len(R), 1e3 * len(gap) / sum(gap), mid, 1.25 * mid,
      sum(g > 1.25 * mid for g in gap), sum(g > 30 for g in gap)))
for k in 'SWA':
    if marks[k]:
        d = sorted(b - a for a, b, _, _ in marks[k])
        print('%s: %d, %.1f a frame, %.2f ms a frame, longest %.1f ms, threads %s' % (k, len(d), len(d) / len(gap), sum(d) / len(gap), d[-1],
              ' '.join('%d:%d' % x for x in collections.Counter(x[2] for x in marks[k]).most_common(5))))
if not os.path.exists(base + '-sched.txt.gz'):
    sys.exit()

comm = {}
for l in gzip.open(base + '-comm.txt.gz', 'rt', errors='replace'):
    p, c = l.rstrip('\n').split(' ', 1)
    comm[int(p)] = c
head = re.compile(r'^\s*(.*)-(\d+)\s+\[(\d+)\]\s+(\S+)\s+([\d.]+): (\w+): (.*)$')
runs, wakes, on, where = collections.defaultdict(list), collections.defaultdict(list), {}, collections.defaultdict(collections.Counter)
first = last = None
per = {}
for l in gzip.open(base + '-sched.txt.gz', 'rt', errors='replace'):
    m = head.match(l)
    if not m:
        continue
    t, cpu = float(m[5]) * 1e3, int(m[3])
    last = t
    per.setdefault(cpu, [t, 0])[1] += 1
    if m[6] == 'sched_switch':
        a = re.search(r'prev_pid=(\d+) .*prev_state=(\S+) ==> .*next_pid=(\d+)', m[7])
        prev, nxt = int(a[1]), int(a[3])
        if prev in on:
            b = on.pop(prev)
            runs[prev].append((b, t, a[2]))
            where[prev][cpu] += t - b
        on[nxt] = t
    elif m[6] == 'sched_waking':
        a = re.search(r'comm=(.*) pid=(\d+) ', m[7])
        irq = 'h' in m[4] or 'H' in m[4] or 's' in m[4] or int(m[2]) == 0
        wakes[int(a[2])].append((t, int(m[2]), irq, m[1]))
# The buffers are per CPU: a busy one only holds the last seconds. Use the time all busy ones cover.
first = max(t for t, n in per.values() if n > .05 * sum(n for _, n in per.values()))
name = lambda p: '%s(%d)' % (comm.get(p, '?'), p)


def path(t, pid, floor):
    """(what, ms, from, to) backwards from t."""
    out = []
    while t > floor and len(out) < 400:
        r = runs[pid]
        j = bisect.bisect_right(r, (t, 1e18, '')) - 1
        if j < 0:
            break
        a, b, _ = r[j]
        if b < t:  # not on a CPU at t although it did something then: a hole in the trace
            t = b
            continue
        out.append(('run ' + name(pid), t - max(a, floor), max(a, floor), t))
        if a <= floor or not j:
            break
        pb, state = r[j - 1][1], r[j - 1][2]
        w = wakes[pid]
        i = bisect.bisect_right(w, (a, 1 << 60)) - 1
        if state[0] == 'R' or i < 0 or w[i][0] < pb:
            out.append(('ready ' + name(pid), a - max(pb, floor), max(pb, floor), a))
            t = pb
            continue
        # The first wakeup after it slept is the one that ended the sleep.
        i = bisect.bisect_left(w, (pb, 0))
        tw, by, irq, who = w[i]
        out.append(('ready ' + name(pid), a - max(tw, floor), max(tw, floor), a))
        if tw <= floor:
            break
        if irq or by not in comm:
            what = 'interrupt' if irq else 'other process ' + who
            out.append(('wait of %s for %s' % (name(pid), what), tw - max(pb, floor), max(pb, floor), tw))
            t = pb
            continue
        t, pid = tw, by
    return out


frames = [(a[0], b[0], b[2]) for a, b in zip(R, R[1:]) if a[0] > first + 5 and b[0] < last - 5]
sums, count, cpu, gpu = [collections.Counter(), collections.Counter()], [0, 0], [collections.Counter(), collections.Counter()], [0, 0]
printed = 0
for t0, t1, tid in frames:
    k = int(t1 - t0 > 1.25 * mid)
    count[k] += 1
    p = path(t1, tid, t0)
    for what, ms, _, _ in p:
        sums[k][what] += ms
    gpu[k] += busy(t0, t1)
    for q in comm:
        r = runs[q]
        for a, b, _ in r[max(0, bisect.bisect_left(r, (t0,)) - 1):bisect.bisect_left(r, (t1,))]:
            if b > t0:
                cpu[k][q] += min(b, t1) - max(a, t0)
    if k and printed < show:
        printed += 1
        print('late frame of %.1f ms at %.1f, GPU busy %.1f ms; path, newest first:' % (t1 - t0, t1 - first, busy(t0, t1)))
        for what, ms, a, b in p:
            if ms > .4:
                print('   %6.2f ms  %-50s %6.2f .. %6.2f' % (ms, what, a - t0, b - t0))
print('%d frames on time, %d late in %.1f s; ms a frame on the path: on time | late' % (count[0], count[1], (last - first) / 1e3))
for what in sorted(set(sums[0]) | set(sums[1]), key=lambda w: -(sums[1][w] / max(1, count[1]) + sums[0][w] / max(1, count[0])))[:22]:
    print('   %6.2f | %6.2f  %s' % (sums[0][what] / max(1, count[0]), sums[1][what] / max(1, count[1]), what))
print('GPU busy %.2f | %.2f ms; CPU time of the threads, ms a frame:' % (gpu[0] / max(1, count[0]), gpu[1] / max(1, count[1])))
for q in sorted(comm, key=lambda q: -cpu[0][q])[:14]:
    w = where[q]
    tot = sum(w.values()) or 1
    print('   %6.2f | %6.2f  %-26s by CPU %s' % (cpu[0][q] / max(1, count[0]), cpu[1][q] / max(1, count[1]), name(q),
          ' '.join('%d:%.0f%%' % (c, 100 * v / tot) for c, v in sorted(w.items()) if v > .03 * tot)))
f = collections.defaultdict(list)
for l in gzip.open(base + '-freq.txt.gz', 'rt', errors='replace'):
    m = re.search(r'([\d.]+): cpu_frequency: state=(\d+) cpu_id=(\d+)', l)
    if m:
        f[int(m[3])].append((float(m[1]) * 1e3, int(m[2]) / 1e3))
print('CPU MHz on average: ' + ' '.join('cpu%d %.0f' % (c, sum((b[0] - a[0]) * a[1] for a, b in zip(v, v[1:])) / max(v[-1][0] - v[0][0], 1e-9))
      for c, v in sorted(f.items()) if len(v) > 1))
