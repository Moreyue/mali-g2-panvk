"""Every frame of tools/device/eden/wprobe.sh: how even they are on screen, and at which pad step the long ones are.
usage: python latsteps.py [-v] <label>...   reads <label>.lat (dumpsys SurfaceFlinger --latency, merged) and <label>.steps
A long frame three seconds after the last input, whatever the stick does then, is the screen going from 120 to 60 Hz."""
import sys
from collections import Counter
for label in [a for a in sys.argv[1:] if a != '-v']:
    rows = {}
    for line in open(label + '.lat'):
        p = line.split()
        if len(p) == 3 and 0 < int(p[1]) < 1 << 62:
            rows[int(p[1])] = (int(p[0]), int(p[2]))
    steps, off = [], 0
    for line in open(label + '.steps'):
        p = line.split()
        if p[-1] == 'clock':
            off = float(p[0]) - int(p[1]) / 1e9  # /proc/uptime counts time asleep, the frames' clock does not
        else:
            steps.append((float(p[0]), p[1]))
    t = [x for x in sorted(rows) if steps[0][0] <= x / 1e9 + off <= steps[-1][0]]
    d = [((b - a) / 1e6, b) for a, b in zip(t, t[1:])]
    n = Counter(round(x / 8.333) for x, _ in d)
    span = (t[-1] - t[0]) / 1e9
    print(f'{label}: {len(d) / span:.2f} frames/s in {span:.0f} s, not two refreshes of 120 Hz {(len(d) - n[2]) / len(d):.2%}, over 30 ms {sum(x > 30 for x, _ in d) * 60 / span:.1f}/min, '
          f'ready to screen {sum(x - rows[x][1] for x in t) / len(t) / 1e6:.1f} ms, by refreshes {dict(sorted(n.items()))}')
    if '-v' in sys.argv:
        for x, b in d:
            if x > 30:
                at = b / 1e9 + off
                s = [s for s in steps if s[0] <= at][-1]
                print(f'   {x:5.1f} ms, {at - s[0]:.2f} s into {s[1]}')
