#!/usr/bin/env python3
"""Where a game's threads spend a frame, from the scheduler events lorwin.sh records (chain391 sched=1).

usage: lorsched.py <sched.txt.gz> [thread name ...] [--list [MS]]
Per thread (default: LOR's command processor and guest threads): ms a frame running, waiting for a core and asleep, and
who woke it up. A frame is one pair of queue kicks of the command processor (two submissions). --list prints the
command processor's timeline for MS milliseconds (default 20): slices, sleeps with the waker, and submissions.
"""
import gzip
import re
import sys
from collections import defaultdict

args = sys.argv[1:]
span = None
if '--list' in args:
    i = args.index('--list')
    span = float(args[i + 1]) if len(args) > i + 1 and args[i + 1].replace('.', '').isdigit() else 20.0
    del args[i:i + 2 if span != 20.0 or (len(args) > i + 1 and args[i + 1] == '20') else i + 1]
op = gzip.open if args[0].endswith('.gz') else open
CMD = 'GPU CmdProc'
names = args[1:] or [CMD, 'Guest Main', 'Guest 82beca90', 'Guest 82cc4d98', 'Guest 82cc4e60', 'panvk-record', 'kbase']
KICK = 0x40088025
line_re = re.compile(r'^\s*(.+)-(\d+)\s+\[(\d+)\]\s+\S+\s+([\d.]+): (\w+): (.*)$')
sw_re = re.compile(r'prev_comm=(.*) prev_pid=(\d+) prev_prio=\d+ prev_state=(\S+) ==> next_comm=(.*) next_pid=(\d+)')
wk_re = re.compile(r'comm=(.*) pid=(\d+) prio')
comm, ev, kicks = {}, defaultdict(list), []
t0 = t1 = None
for l in op(args[0], 'rt', errors='replace'):
    m = line_re.match(l)
    if not m:
        continue
    who, tid, cpu, ts, name, rest = m.groups()
    ts = float(ts) * 1e3
    t0 = ts if t0 is None else t0
    t1 = ts
    if name == 'sched_switch':
        s = sw_re.search(rest)
        if not s:
            continue
        pc, pp, st, nc, np = s.groups()
        comm[pp], comm[np] = pc, nc
        ev[pp].append((ts, 'out', st, None))
        ev[np].append((ts, 'in', int(cpu), None))
    elif name == 'sched_waking':
        s = wk_re.search(rest)
        if s:
            ev[s.group(2)].append((ts, 'wake', who.strip(), None))
    elif name == 'sys_enter':
        a = re.search(r'\((\w+), (\w+)', rest)
        if a and int(a.group(2), 16) == KICK:
            kicks.append((ts, tid))
cmd = [p for p, c in comm.items() if c == CMD]
cmd = max(cmd, key=lambda p: len(ev[p])) if cmd else None
subs = []
for ts, tid in kicks:  # one submission kicks every queue
    if not subs or ts - subs[-1][0] > 0.3:
        subs.append((ts, tid))
frames = max(len(subs) / 2, 1)
print(f'{(t1 - t0):.0f} ms, {len(subs)} submissions, {frames / (t1 - t0) * 1e3:.1f} frames/s, '
      f'kicked by {sorted({comm.get(t, t) for _, t in kicks})}')


def slices(p):
    """(begin, end, kind, detail): run on a cpu, ready (waits for a core), sleep (detail: waker)."""
    out, state, since, waker = [], None, None, None
    for ts, k, d, _ in ev[p]:
        if k == 'in':
            if state in ('ready', 'sleep'):
                out.append((since, ts, 'ready' if state == 'ready' else 'sleep', waker))
            state, since, cpu = 'run', ts, d
        elif k == 'out':
            if state == 'run':
                out.append((since, ts, 'run', cpu))
            state, since, waker = ('ready' if d.startswith('R') else 'sleep'), ts, None
        elif k == 'wake' and state == 'sleep':
            out.append((since, ts, 'sleep', d))
            state, since, waker = 'ready', ts, None
    return out


for n in names:
    ps = sorted((p for p, c in comm.items() if c.startswith(n)), key=lambda p: -sum(e - b for b, e, k, _ in slices(p) if k == 'run'))
    for p in ps[:2 if n != CMD else 1]:
        sl = slices(p)
        tot = defaultdict(float)
        wk, cpus = defaultdict(lambda: [0.0, 0]), defaultdict(float)
        for b, e, k, d in sl:
            tot[k] += e - b
            if k == 'sleep':
                wk[d][0] += e - b
                wk[d][1] += 1
            if k == 'run':
                cpus[d] += e - b
        if tot['run'] / frames < 0.05:
            continue
        print(f'{comm[p]} ({p}): run {tot["run"] / frames:.2f}  ready {tot["ready"] / frames:.2f}  sleep {tot["sleep"] / frames:.2f} ms a frame; '
              'cores ' + ' '.join(f'{c}:{v / max(tot["run"], 1e-9) * 100:.0f}%' for c, v in sorted(cpus.items(), key=lambda x: -x[1])[:5]))
        for w, (ms, c) in sorted(wk.items(), key=lambda x: -x[1][0])[:6]:
            print(f'    woken by {w}: {ms / frames:.2f} ms, {c / frames:.1f} times a frame')
if span and cmd:
    b0 = subs[len(subs) // 4][0] if subs else t0
    rows = [(b, e, k, d) for b, e, k, d in slices(cmd) if b0 - 1 <= b < b0 + span and (e - b > 0.03 or k == 'run')]
    rows += [(ts, ts, 'submit', '') for ts, _ in subs if b0 - 1 <= ts < b0 + span]
    for b, e, k, d in sorted(rows):
        print(f'{b - b0:9.3f} {e - b0:9.3f} {(e - b) * 1000:8.0f} us  {k:6} {d}')
