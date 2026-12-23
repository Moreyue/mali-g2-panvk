"""Frames around a change of the screen's rate, from the files of tools/device/eden/swprobe.sh.
usage: python swprobe.py [-v] <file.lat>...
Merges the dumps, finds where the refresh goes from 8 to 16 ms, and prints for the second around it the frames that stayed longer or shorter
than a frame does, and the gaps in the times asked for (frames that were never shown)."""
import sys
args = [a for a in sys.argv[1:] if a != '-v']; verbose = '-v' in sys.argv
for path in args:
    rows, period, change = {}, None, None
    for line in open(path):
        p = line.split()
        if len(p) == 1 and p[0].isdigit():
            if period and period < 12e6 <= int(p[0]) and change is None:
                change = max(rows) if rows else None
            period = int(p[0])
        elif len(p) == 3 and 0 < int(p[1]) < 1 << 62:
            rows[int(p[1])] = (int(p[0]), int(p[2]))
    t = sorted(rows)
    if not t:
        print(path, 'no frames'); continue
    d = [(b - a) / 1e6 for a, b in zip(t, t[1:])]
    long_ = sum(x > 20 for x in d); short = sum(x < 13 for x in d); lost = sum(max(0, round(x / 16.67) - 1) for x in d)
    print(f'{path}: {len(t)} frames in {(t[-1] - t[0]) / 1e9:.2f} s, longer than a frame {long_}, shorter {short}, refreshes without a new frame {lost}, '
          f'to screen from ready {sum(a - rows[a][1] for a in t) / len(t) / 1e6:.1f} ms')
    if verbose:
        for i, x in enumerate(d):
            if x > 20 or x < 13:
                a = t[i + 1]
                print(f'   {(a - t[0]) / 1e9:7.3f} s  {x:5.1f} ms   asked {(rows[a][0] - rows[t[i]][0]) / 1e6:6.1f} after the one before, shown {(a - rows[a][0]) / 1e6:5.1f} after asked, {(a - rows[a][1]) / 1e6:5.1f} after ready')
