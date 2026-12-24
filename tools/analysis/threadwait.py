"""Per thread and frame: time running, time waiting for a CPU, wake-ups, on which CPUs, woken by whom.

usage: threadwait.py <sched trace .txt.gz (sched_switch and sched_waking, as kdiag2.sh saves it)> [frames per second, 60] [threads, 16]
Stretches without events longer than 2 ms, or a CPU whose events do not fit together, are lost trace buffers: nothing is
counted across them.
"""
import collections, gzip, re, sys

SWITCH = re.compile(r'\[(\d+)\].* ([\d.]+): sched_switch: prev_comm=(.*) prev_pid=(\d+) prev_prio=\d+ prev_state=(\S+) ==> next_comm=(.*) next_pid=(\d+)')
WAKING = re.compile(r' ([\d.]+): sched_waking: comm=.* pid=(\d+) prio')
fps = float(sys.argv[2]) if len(sys.argv) > 2 else 60
top = int(sys.argv[3]) if len(sys.argv) > 3 else 16
on, ready, slept, name, current = {}, {}, {}, {}, {}
run = collections.defaultdict(lambda: collections.defaultdict(float))
wait = collections.defaultdict(float)
scheduled, short, preempted = collections.Counter(), collections.Counter(), collections.Counter()
wakers = collections.defaultdict(collections.Counter)
sleeps = collections.defaultdict(list)
last, covered, holes = None, 0, 0
for line in gzip.open(sys.argv[1], 'rt', errors='replace'):
    m = SWITCH.search(line)
    if m:
        cpu, t, prev_name, prev, state, next_name, nxt = m.groups()
        cpu, t, prev, nxt = int(cpu), float(t), int(prev), int(nxt)
        if last is not None:
            if t - last > 2e-3 or t < last:
                on.clear(), ready.clear(), slept.clear(), current.clear()
                holes += 1
            else:
                covered += t - last
        last = t
        name[prev], name[nxt] = prev_name, next_name
        if current.get(cpu, prev) != prev:  # this CPU's own buffer lost events
            on.pop(current[cpu], None)
            on.pop(prev, None)
        current[cpu] = nxt
        if prev in on:
            d = t - on.pop(prev)
            run[prev][cpu] += d
            short[prev] += d < 20e-6
        if state.startswith('R'):
            ready[prev] = t
            preempted[prev] += 1
        else:
            ready.pop(prev, None)
            slept[prev] = t
        if nxt in ready:
            wait[nxt] += t - ready.pop(nxt)
        on[nxt] = t
        scheduled[nxt] += 1
        continue
    m = WAKING.search(line)
    if m:
        t, p = float(m[1]), int(m[2])
        if p not in on and p not in ready:
            ready[p] = t
            if p in slept:
                sleeps[p].append(t - slept[p])
        wakers[p][line.split('-')[0].strip()] += 1
frames = covered * fps
if not frames:
    sys.exit('no sched_switch events')
print('%.2f s covered, %d holes, per frame at %g a second:' % (covered, holes, fps))
for p in sorted((p for p in run if p), key=lambda p: -sum(run[p].values()))[:top]:
    r = sum(run[p].values())
    print('%-16s run %5.2f ms  waits for a CPU %5.2f ms  scheduled %6.1f (%5.1f under 20 us)  preempted %4.1f  sleeps under 50 us %3.0f%%  cpu %s | woken by %s' % (
        name[p], r / frames * 1e3, wait[p] / frames * 1e3, scheduled[p] / frames, short[p] / frames, preempted[p] / frames,
        100 * sum(x < 50e-6 for x in sleeps[p]) / max(1, len(sleeps[p])),
        ' '.join('%d:%d%%' % (c, 100 * v / r) for c, v in sorted(run[p].items()) if v / r > .03),
        ', '.join('%s %.0f' % (k, v / frames) for k, v in wakers[p].most_common(3))))
