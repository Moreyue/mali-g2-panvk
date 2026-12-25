"""Compare adjacent old/new recording runs at matching CPU frequency endpoints."""
import argparse
import re
from collections import defaultdict
from pathlib import Path
from statistics import median


ROW = re.compile(r"FSRUN_RECORD pass=(\d+) draws=(\d+) thread_ns=(\d+) start_khz=(\d+) end_khz=(\d+)")


def summarize(lines, passes, skip, min_samples=4):
    if not 0 <= skip < passes or min_samples <= 0:
        raise ValueError("Invalid warmup, pass count or sample threshold")
    runs = []
    draws = None
    for line in lines:
        line = line.strip()
        if line in ("old", "new"):
            runs.append((line, []))
            continue
        match = ROW.fullmatch(line)
        if not match or not runs:
            raise ValueError(f"Expected a run label or recording sample, got {line!r}")
        p, count, ns, start, end = map(int, match.groups())
        samples = runs[-1][1]
        if p != len(samples) or not count or not ns or min(start, end) <= 0:
            raise ValueError(f"Invalid pass or missing frequency data in {line!r}")
        if draws is not None and count != draws:
            raise ValueError("Draw count changed")
        draws = count
        samples.append((start, end, ns / count))
    if not runs or len(runs) % 2 or any(len(rows) != passes for _, rows in runs):
        raise ValueError("Incomplete runs or pairs")

    groups = defaultdict(lambda: {"old": [], "new": [], "pairs": []})
    for i in range(0, len(runs), 2):
        pair = dict(runs[i:i + 2])
        if len(pair) != 2:
            raise ValueError("Each adjacent pair needs one old and one new run")
        by_freq = defaultdict(lambda: {"old": [], "new": []})
        for label, rows in pair.items():
            for start, end, ns in rows[skip:]:
                if start == end:
                    by_freq[start][label].append(ns)
                    groups[start][label].append(ns)
        for khz, modes in by_freq.items():
            if min(map(len, modes.values())) >= min_samples:
                groups[khz]["pairs"].append(100 * (median(modes["new"]) / median(modes["old"]) - 1))

    rows = []
    for khz, group in groups.items():
        a, b, pairs = group["old"], group["new"], group["pairs"]
        if not a or not b:
            continue
        rows.append((khz, len(a), len(b), median(a), median(b), 100 * (median(b) / median(a) - 1),
                     len(pairs), median(pairs) if pairs else float("nan"), sum(x < 0 for x in pairs)))
    if not rows:
        raise ValueError("No common CPU frequency")
    return sorted(rows, key=lambda r: -min(r[1], r[2]))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("--passes", type=int, required=True)
    parser.add_argument("--skip", type=int, default=0)
    parser.add_argument("--min-samples", type=int, default=4)
    args = parser.parse_args()
    with args.log.open() as stream:
        rows = summarize(stream, args.passes, args.skip, args.min_samples)
    print("kHz old_n new_n old_ns/draw new_ns/draw delta_% pairs paired_% faster")
    for row in rows:
        print("%d %d %d %.2f %.2f %.2f %d %.2f %d" % row)
