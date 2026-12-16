#!/usr/bin/env python3
"""Per-queue GPU timeline from chain272's interval files (2.69 §94).

Input lines: "<subqueue> <tracepoint> <ns>", subqueue 0 = vertex/tiler, 1 = fragment,
2 = compute, 9 = unknown. begin_X / end_X pairs on one subqueue make an interval.
usage: utrace_overlap.py <label>-iv.txt [fps]
"""
import sys
from collections import defaultdict

NAMES = {0: "VT", 1: "FRAG", 2: "CS"}


def load(path):
    stacks = defaultdict(list)
    iv = defaultdict(list)  # (q, kind) -> [(b, e)]
    for line in open(path):
        p = line.split()
        if len(p) != 3:
            continue
        q, tp, ns = int(p[0]), p[1], int(p[2])
        if tp.startswith("begin_"):
            stacks[(q, tp[6:])].append(ns)
        elif tp.startswith("end_"):
            s = stacks[(q, tp[4:])]
            if s:
                b = s.pop()
                if ns >= b:
                    iv[(q, tp[4:])].append((b, ns))
    return iv


def union(ivs):
    out = []
    for b, e in sorted(ivs):
        if out and b <= out[-1][1]:
            out[-1][1] = max(out[-1][1], e)
        else:
            out.append([b, e])
    return out


def total(u):
    return sum(e - b for b, e in u)


def intersect(a, b):
    i = j = 0
    out = []
    while i < len(a) and j < len(b):
        lo = max(a[i][0], b[j][0])
        hi = min(a[i][1], b[j][1])
        if lo < hi:
            out.append([lo, hi])
        if a[i][1] < b[j][1]:
            i += 1
        else:
            j += 1
    return out


def pct(v, n):
    v = sorted(v)
    return v[min(len(v) - 1, int(n * len(v)))] if v else 0


def main():
    iv = load(sys.argv[1])
    fps = float(sys.argv[2]) if len(sys.argv) > 2 else 0
    allb = [b for v in iv.values() for b, _ in v]
    alle = [e for v in iv.values() for _, e in v]
    span = max(alle) - min(allb)
    frames = fps * span / 1e9 if fps else 1
    unit = "ms/frame" if fps else "ms total"
    print(f"span {span / 1e9:.2f} s, frames {frames:.0f}")
    kinds = sorted(set(k for _, k in iv))
    for (q, k), v in sorted(iv.items()):
        d = [e - b for b, e in v]
        print(f"  {NAMES.get(q, q):4} {k:18} n={len(v):6} sum={sum(d) / 1e6 / frames:7.2f} {unit}"
              f"  median={pct(d, .5) / 1e3:7.1f} us  p90={pct(d, .9) / 1e3:7.1f} us")
    busy = {}
    for q in (0, 1):
        busy[q] = union(iv.get((q, "render"), []))
    busy[2] = union(iv.get((2, "dispatch"), []) + iv.get((2, "dispatch_indirect"), []))
    for q in (0, 1, 2):
        print(f"busy {NAMES[q]:4} {total(busy[q]) / 1e6 / frames:7.2f} {unit}")
    allu = union(busy[0] + busy[1] + busy[2])
    print(f"union          {total(allu) / 1e6 / frames:7.2f} {unit}  (span/frame {span / 1e6 / frames:.2f})")
    for a, b in ((0, 1), (0, 2), (1, 2)):
        print(f"overlap {NAMES[a]}&{NAMES[b]:4} {total(intersect(busy[a], busy[b])) / 1e6 / frames:7.2f} {unit}")
    # what runs while the fragment queue is idle
    gaps = []
    fb = busy[1]
    for (b0, e0), (b1, e1) in zip(fb, fb[1:]):
        gaps.append([e0, b1])
    g = total(gaps)
    print(f"FRAG idle gaps {g / 1e6 / frames:7.2f} {unit}, of which VT busy "
          f"{total(intersect(gaps, busy[0])) / 1e6 / frames:.2f}, CS busy "
          f"{total(intersect(gaps, busy[2])) / 1e6 / frames:.2f}, nothing "
          f"{(g - total(intersect(gaps, union(busy[0] + busy[2])))) / 1e6 / frames:.2f}")
    vt = iv.get((0, "render"), [])
    fr = iv.get((1, "render"), [])
    print(f"passes VT {len(vt)} FRAG {len(fr)}")
    if len(vt) == len(fr) and vt:
        lag = [f[0] - v[1] for v, f in zip(sorted(vt), sorted(fr))]
        print(f"FRAG begin - VT end: median {pct(lag, .5) / 1e3:.1f} us, p10 {pct(lag, .1) / 1e3:.1f}, p90 {pct(lag, .9) / 1e3:.1f}")


if __name__ == "__main__":
    main()
