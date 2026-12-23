#!/usr/bin/env python3
"""What the lines of klong.sh / esoak.sh say about frame pacing.

usage: klongsum.py <file>...      (their output; '-' for standard input)
For every minute and file: presents a second from the intervals themselves (averageFPS of timestats counts a
16.67 ms frame as 16 ms, so 60 reads as 62.5), the share of intervals that are late (over 20 ms: at 120 Hz a frame one
refresh late shows as 24 and 8 ms), those over 30 ms a minute, and the average GPU clock."""
import re
import sys


def real(ms, hz=120):
    n = max(1, round((ms + 0.5) * hz / 1000))
    return n * 1000 / hz


def summary(hist):
    n = sum(hist.values())
    t = sum(real(k) * v for k, v in hist.items())
    late = sum(v for k, v in hist.items() if k > 20)
    return 1000 * n / t, 100 * late / n, sum(v for k, v in hist.items() if k > 30) * 60000 / t


for f in sys.argv[1:]:
    text = (sys.stdin if f == '-' else open(f, encoding='utf-8', errors='replace')).read()
    every, clocks = {}, []
    print(f)
    for line in text.splitlines():
        m = re.match(r'min (\d+): fps ([\d.]+)(.*?)\| gpu (\d+)', line)
        if not m:
            continue
        hist = {int(a): int(b) for a, b in re.findall(r'(\d+)ms=(\d+)', m[3])}
        if not hist:
            continue
        for k, v in hist.items():
            every[k] = every.get(k, 0) + v
        clocks.append(int(m[4]))
        print('  min %2s  %5.2f/s  late %4.1f%%  over 30 ms %4.1f/min  gpu %s MHz' % ((m[1],) + summary(hist) + (m[4],)))
    if clocks:
        print('  all     %5.2f/s  late %4.1f%%  over 30 ms %4.1f/min  gpu %.0f MHz' % (summary(every) + (sum(clocks) / len(clocks),)))
