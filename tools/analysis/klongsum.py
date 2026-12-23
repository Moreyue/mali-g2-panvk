#!/usr/bin/env python3
"""What the lines of klong.sh / esoak.sh say about frame pacing.

usage: klongsum.py <file>...      (their output; '-' for standard input)
For every minute and file: presents a second from the intervals themselves (averageFPS of timestats counts a
16.67 ms frame as 16 ms, so 60 reads as 62.5), the share of intervals that are late (over 20 ms: at 120 Hz a frame one
refresh late shows as 24 and 8 ms), 'lost' the late ones less the short ones (under 12 ms: a pair of the two is only uneven),
those over 30 ms a minute, and the average GPU clock. Newer output has one part for each refresh rate of the screen (120 Hz
while a stick is moved), then the parts are listed first; older output only had the first part."""
import re
import sys


def real(ms, hz=120):
    n = max(1, round((ms + 0.5) * hz / 1000))
    return n * 1000 / hz


def summary(hist):
    n = sum(hist.values())
    t = sum(real(k) * v for k, v in hist.items())
    late = sum(v for k, v in hist.items() if k > 20)
    lost = late - sum(v for k, v in hist.items() if k < 12)
    return 1000 * n / t, 100 * late / n, 100 * lost / n, sum(v for k, v in hist.items() if k > 30) * 60000 / t


for f in sys.argv[1:]:
    text = (sys.stdin if f == '-' else open(f, encoding='utf-8', errors='replace')).read()
    every, clocks, rates = {}, [], {}
    print(f)
    for line in text.splitlines():
        m = re.match(r'min (\d+): (.*?)\| gpu (\d+)', line)
        if not m:
            continue
        minute = {}
        for part in m[2].split('; '):
            hz = re.match(r'(\d+)Hz', part)
            extra = re.search(r'dropped (\d+), to screen ([\d.]+)', part)
            for a, b in re.findall(r'(\d+)ms=(\d+)', part):
                minute[int(a)] = minute.get(int(a), 0) + int(b)
                if hz:
                    r = rates.setdefault(int(hz[1]), [{}, 0, []])
                    r[0][int(a)] = r[0].get(int(a), 0) + int(b)
            if hz and extra and int(hz[1]) in rates:
                rates[int(hz[1])][1] += int(extra[1])
                rates[int(hz[1])][2].append(float(extra[2]))
        if not minute:
            continue
        for k, v in minute.items():
            every[k] = every.get(k, 0) + v
        clocks.append(int(m[3]))
        print('  min %2s  %5.2f/s  late %4.1f%%  lost %4.1f%%  over 30 ms %4.1f/min  gpu %s MHz' % ((m[1],) + summary(minute) + (m[3],)))
    for hz, (hist, dropped, screen) in sorted(rates.items()):
        if sum(hist.values()) > 60:
            print('  %3d Hz  %5.2f/s  late %4.1f%%  lost %4.1f%%  over 30 ms %4.1f/min  %d frames, dropped %d, present to screen %.1f ms' % (
                (hz,) + summary(hist) + (sum(hist.values()), dropped, sum(screen) / max(1, len(screen)))))
    if clocks:
        print('  all     %5.2f/s  late %4.1f%%  lost %4.1f%%  over 30 ms %4.1f/min  gpu %.0f MHz' % (summary(every) + (sum(clocks) / len(clocks),)))
