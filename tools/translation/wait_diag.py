"""Read optional DX_BENCH_WAIT_DIAG=1 stderr logs alongside unchanged probe stdout.

Usage: python3 wait_diag.py result-directory [another-directory-or-log ...]
Each .log needs its matching .txt. Directory inputs include all D3D12 probes;
missing or incomplete diagnostics are errors. Output keeps each process separate.
"""
import argparse
import json
from pathlib import Path
import re
import statistics

from measure import parse as parse_probe


PREFIX = "dx_wait_diag "
HEADER = re.compile(
    r"dx_wait_diag v=1 mode=(chain|split) groups=(\d+) dispatches=(\d+) "
    r"samples=(\d+) warmup=(\d+) shared=([01]) fast_iterations=(\d+) fast_warmup=(\d+)")
ROW = re.compile(
    r"dx_wait_diag sample=(\d+) execute_enqueue_ns=(\d+) "
    r"signal_enqueue_ns=(\d+) null_wait_ns=(\d+)")
FAST = re.compile(r"dx_wait_diag fast_iterations=(\d+) fast_elapsed_ns=(\d+)")
FIELDS = ("execute_enqueue", "signal_enqueue", "null_wait")


def parse(log, stdout):
    key, api, original, _ = parse_probe(stdout)
    if api != "d3d12":
        raise ValueError("wait diagnostics require D3D12 probe stdout")
    lines = [line for line in log.splitlines() if line.startswith(PREFIX)]
    header = HEADER.fullmatch(lines[0]) if lines else None
    if not header:
        raise ValueError("missing or unsupported wait diagnostic header")
    mode = header[1]
    groups, dispatches, count, warmup, shared, iterations, fast_warmup = map(int, header.groups()[1:])
    if (mode, groups, dispatches, count, warmup, bool(shared)) != (*key[1:6], key[-1]):
        raise ValueError("wait diagnostic workload differs from stdout")
    if len(lines) != count + 2 or not iterations:
        raise ValueError("incomplete or duplicated wait diagnostics")
    rows = []
    for i, line in enumerate(lines[1:-1]):
        match = ROW.fullmatch(line)
        if not match or int(match[1]) != i:
            raise ValueError("missing or reordered wait diagnostic row")
        execute, signal, wait = map(int, match.groups()[1:])
        if execute + signal != original[i][1] or wait != original[i][2]:
            raise ValueError("wait diagnostic timing differs from stdout")
        rows.append((execute, signal, wait))
    fast = FAST.fullmatch(lines[-1])
    if not fast or int(fast[1]) != iterations or not int(fast[2]):
        raise ValueError("invalid or incomplete completed-fence measurement")
    return dict(abi=key[0], mode=mode, groups=groups, dispatches=dispatches,
                samples=count, warmup=warmup, shared=bool(shared), hash=key[6],
                adapter=key[7], rows=rows, fast_iterations=iterations,
                fast_warmup=fast_warmup, fast_elapsed_ns=int(fast[2]))


def summarize(run):
    result = {key: value for key, value in run.items() if key != "rows"}
    for i, field in enumerate(FIELDS):
        values = sorted(row[i] for row in run["rows"])
        result[field] = dict(
            median_us=round(statistics.median(values) / 1000, 6),
            p95_us=round(values[(95 * len(values) - 1) // 100] / 1000, 6),
            mean_us=round(statistics.mean(values) / 1000, 6))
    result["completed_null_mean_us"] = round(run["fast_elapsed_ns"] / run["fast_iterations"] / 1000, 6)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("paths", type=Path, nargs="+")
    args = parser.parse_args()
    logs = []
    for path in args.paths:
        if path.is_dir():
            found = []
            candidates = set(path.glob("*.log"))
            candidates.update(p.with_suffix(".log") for p in path.glob("*-dx*.txt"))
            for candidate in sorted(candidates):
                stdout = candidate.with_suffix(".txt")
                if re.search(r"-dx\d*$", candidate.stem):
                    if not stdout.is_file() or not candidate.is_file():
                        raise ValueError(f"incomplete D3D12 probe pair for {candidate}")
                    found.append(candidate)
                elif stdout.is_file() and parse_probe(stdout.read_text())[1] == "d3d12":
                    found.append(candidate)
            if not found:
                raise ValueError(f"no D3D12 probe logs in {path}")
            logs.extend(found)
        else:
            logs.append(path)
    runs = []
    for log in logs:
        try:
            run = parse(log.read_text(errors="replace"), log.with_suffix(".txt").read_text())
            runs.append(dict(log=log.as_posix(), **summarize(run)))
        except (ValueError, OSError) as exc:
            raise ValueError(f"{log}: {exc}") from exc
    print(json.dumps(dict(schema=1, units="microseconds", runs=runs), separators=(",", ":")))


if __name__ == "__main__":
    main()
