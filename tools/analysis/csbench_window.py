"""Match a saved GPU window to two sets of compile-only vulkan_csbench logs.

Use CSB_R=0 CSB_STATS=1 PANVK_G2_MARK=1 MESA_SHADER_CACHE_DISABLE=true.
Capture stdout and stderr together, one process per file. Pass a file or
a directory of *.txt logs for each build. Durations are baseline spans only.
"""
import argparse
from collections import defaultdict
import json
from pathlib import Path
import re

from frame_capture import read_bytes


def pipelines(path):
    result = {}
    for log in sorted(path.glob("*.txt")) if path.is_dir() else [path]:
        name = binary = None
        for line in log.read_text().splitlines():
            if re.search(r"(SPILL|FLOW)_CHECK[ _]FAIL", line):
                raise ValueError(f"{log}: {line}")
            if start := re.match(r"(.+?\.spv)\s+", line):
                if name is not None:
                    raise ValueError(f"{log}: incomplete compile for {name}")
                if line.endswith(" skipped"):
                    continue
                name = start[1]
                stats = {}
            if name is None:
                continue
            mark = re.search(r"panvk mark: compiled ([0-9a-f]+) \((\d+) bytes\) from ([0-9a-f]+)", line)
            if mark and mark[3] != "00000000":
                if binary is not None:
                    raise ValueError(f"{log}: multiple binaries for {name}")
                binary = (mark[1], int(mark[2]), mark[3])
            if line.startswith("STAT\t"):
                _, index, key, fmt, value = line.split("\t")
                if index != "0" or key in stats:
                    raise ValueError(f"{log}: ambiguous statistics for {name}")
                stats[key] = float(value) if fmt == "3" else int(value)
            if line == "compiled":
                if not binary or stats.get("Code size") != binary[1] or name in result:
                    raise ValueError(f"{log}: missing, inconsistent or duplicate data for {name}")
                result[name] = dict(hash=binary[0], size=binary[1], source=binary[2], stats=stats)
                name = binary = None
        if name is not None:
            raise ValueError(f"{log}: incomplete compile for {name}")
    if not result:
        raise ValueError(f"No compiled shaders in {path}")
    return result


def compare(text, before, after):
    if before.keys() != after.keys():
        raise ValueError("Different shader sets")
    names = defaultdict(list)
    for name, base in before.items():
        if base["source"] != after[name]["source"]:
            raise ValueError(f"Changed shader source for {name}")
        names[base["hash"], base["size"]].append(name)

    ids = set()
    spans = defaultdict(list)
    clocks = set()
    for line in text.splitlines():
        if m := re.search(r"pid=(\d+) .*pprofcs begin freq=(\d+)", line):
            clocks.add((m[1], int(m[2])))
        if not line.startswith(" pprofcs "):
            continue
        _, idx, shader, size, *_, start, end = line.split()
        if idx in ids:
            raise ValueError(f"Repeated pprofcs ID {idx}, split the capture")
        ids.add(idx)
        if 0 < int(start) <= int(end):
            spans[shader, int(size)].append(int(end) - int(start))
    if not spans or len(clocks) != 1 or not next(iter(clocks))[1]:
        raise ValueError("Expected timestamped pprofcs jobs from one process and clock")
    (_, freq), = clocks
    rows = []
    matched = unique = total = 0
    for (shader, size), ticks in sorted(spans.items(), key=lambda item: -sum(item[1])):
        candidates = sorted(names[shader, size])
        row = dict(hash=shader, size=size, candidates=candidates, dispatches=len(ticks),
                   baseline_span_sum_ms=round(1000 * sum(ticks) / freq, 6))
        total += len(ticks)
        if candidates:
            matched += len(ticks)
        if len(candidates) == 1:
            unique += len(ticks)
            name = candidates[0]
            row.update(before=before[name], after=after[name])
        rows.append(row)
    return dict(compiled=len(before), dispatches=total, matched=matched, unique=unique, rows=rows)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("events", "before", "after"):
        parser.add_argument(arg, type=Path)
    args = parser.parse_args()
    print(json.dumps(compare(read_bytes(args.events).decode(), pipelines(args.before),
                             pipelines(args.after)), indent=2))
