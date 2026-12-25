"""Summarize labeled FSRUN_WINDOW runs and a Mali G2 counter_timeline stream."""
import argparse
import json
import re
import statistics
import struct
from collections import defaultdict
from pathlib import Path


# Two timestamps followed by four 128-counter blocks, Mali G2.xml order.
COUNTERS = {
    "GPU_ACTIVE": 6, "ITER_COMP_ACTIVE": 34, "EXEC_CORE_ACTIVE": 412,
    "TEX_TFCH_STARVED_PENDING_DATA_FETCH": 424, "BEATS_RD_TEX": 444,
    "BEATS_RD_TEX_EXT": 445, "EXEC_MSG_STALLED_TEX": 498,
}
RECORD = struct.Struct("<514Q")


def windows(lines, skip):
    pending = None
    last = 0
    hashes = {}
    runs = []
    for line in lines:
        if "FSRUN_WINDOW" in line:
            match = re.fullmatch(r"(?:(\S+) )?(\S+) FSRUN_WINDOW start_ns=(\d+) end_ns=(\d+)", line.strip())
            if pending or not match:
                raise ValueError(f"Invalid or unpaired window: {line.strip()}")
            case, mode, start, end = match.groups()
            pending = case or "default", mode, int(start), int(end)
        elif line.startswith("FSRUN_RESULT "):
            if not pending:
                raise ValueError("Result without window")
            case, mode, start, end = pending
            pending = None
            if start < last or start >= end:
                raise ValueError("Out-of-order or overlapping windows")
            last = end
            fields = dict(re.findall(r"(\w+)=(\S+)", line))
            frames, passes = int(fields["frames"]), int(fields["passes"])
            if frames < 1 or passes < 1 or fields["rt"] != "0":
                raise ValueError("Expected a nonempty compute run")
            if skip:
                skip -= 1
                continue
            if hashes.setdefault(case, fields["hash"]) != fields["hash"]:
                raise ValueError(f"Output hash mismatch for {case} {mode}")
            runs.append(dict(case=case, mode=mode, start=start, end=end,
                             hash=fields["hash"], submit_us=int(fields["frame_us"]),
                             dispatches=frames * passes, samples=0,
                             totals=dict.fromkeys(COUNTERS, 0)))
    if pending or not runs:
        raise ValueError("Incomplete log or no measured runs")
    return runs


def summarize(lines, stream, skip=0):
    runs = windows(lines, skip)
    index = samples = 0
    previous = None
    while data := stream.read(RECORD.size):
        if len(data) != RECORD.size:
            raise ValueError("Truncated counter record")
        row = RECORD.unpack(data)
        start, end = row[:2]
        if end <= start or (previous is not None and previous != start):
            raise ValueError(f"Discontinuous counter timestamps at sample {samples}")
        if not samples and start > runs[0]["start"]:
            raise ValueError("Sampling started too late")
        previous = end
        samples += 1
        mid = start + end
        while index < len(runs) and mid >= 2 * runs[index]["end"]:
            index += 1
        if index == len(runs) or mid <= 2 * runs[index]["start"]:
            continue
        run = runs[index]
        run["samples"] += 1
        for name, offset in COUNTERS.items():
            run["totals"][name] += row[offset]
    if previous is None or previous < runs[-1]["end"]:
        raise ValueError("Sampling ended too early")

    groups = defaultdict(list)
    for run in runs:
        if not run["samples"]:
            raise ValueError(f"No samples in window starting at {run['start']}")
        groups[run["case"], run["mode"]].append(run)
    results = []
    for (case, mode), group in sorted(groups.items()):
        counts = {key: round(statistics.median(r["totals"][key] / r["dispatches"]
                                               for r in group), 2) for key in COUNTERS}
        results.append(dict(case=case, mode=mode, hash=group[0]["hash"], runs=len(group),
                            submit_us=statistics.median(r["submit_us"] for r in group),
                            per_dispatch=counts))
    return dict(samples=samples, medians=results)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path, help="prefix FSRUN_WINDOW lines with '[case] mode '")
    parser.add_argument("counters", type=Path)
    parser.add_argument("--skip", type=int, default=0, help="discard leading warmup runs")
    args = parser.parse_args()
    if args.skip < 0:
        parser.error("--skip must be nonnegative")
    try:
        with args.log.open(encoding="utf-8") as log, args.counters.open("rb") as stream:
            print(json.dumps(summarize(log, stream, args.skip), indent=2))
    except (ValueError, KeyError, OSError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
