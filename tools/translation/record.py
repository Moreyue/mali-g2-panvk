"""Check ARM64 vkd3d-proton and Vulkan command recording under QEMU + fakekbase."""
import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess


WIDE = "m=1 b=0 i=0 rp=0 M:4000000880>4000000880:60>60"
NARROW = "m=0 b=1 i=0 rp=0 B:800>800:40>60"
RUNNER = Path(__file__).resolve().parents[1] / "fakekbase/run.sh"


def summarize(text, events, api, mode, shared=False, groups=1):
    lines = text.splitlines()
    header = (f"record-only api={api} abi=linux-arm64 mode={mode} "
              f"groups={groups} dispatches=128 samples=1 warmup=3" + (" shared=1" if shared else ""))
    if len(lines) != 3 or lines[0] != header or lines[2] != "recorded batches=4 dispatches=512":
        raise ValueError("wrong workload or incomplete recording")
    adapter = re.fullmatch(r"adapter=([0-9a-f]{32})", lines[1])
    if not adapter or not int(adapter[1], 16):
        raise ValueError("missing adapter identity")
    counts = {kind: Counter() for kind in ("barrier", "dispatch", "lazywait")}
    for line in events.splitlines():
        fields = line.split(maxsplit=5)
        if len(fields) != 6 or fields[0] != "PANVK_G2_V1":
            continue
        if fields[4] == "wls_wait":
            counts.setdefault("wls_wait", Counter())[fields[5]] += 1
        elif fields[4] in counts:
            counts[fields[4]][fields[5]] += 1
    expected = 4 if mode == "split" else 512
    key, other = (NARROW, WIDE) if api == "vulkan" else (WIDE, NARROW)
    if counts["barrier"][key] != expected or counts["barrier"][other]:
        raise ValueError(f"unexpected {api} {mode} barrier scopes, inspect the trace")
    # The runtime may record separate dispatches for initialization.
    main = [s for s, n in counts["dispatch"].items()
            if n == 512 and s.startswith(f"{groups}x1x1 ") and " wg=64x1x1 " in s]
    if len(main) != 1:
        raise ValueError(f"incomplete {api} {mode} dispatch trace")
    wls = re.search(r"\bwls=(\d+)\b", main[0])
    if not wls or bool(int(wls[1])) != shared:
        raise ValueError(f"unexpected {api} {mode} shared memory usage")
    return adapter[1], counts


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("driver", type=Path, help="Linux ARM64 libvulkan_panfrost.so")
    p.add_argument("out", type=Path, help="new directory for recording logs")
    p.add_argument("--bin", type=Path, required=True, help="vk-arm64 and dx-arm64 directory")
    p.add_argument("--vkd3d", type=Path, help="ARM64 shared libraries, defaults to --bin")
    p.add_argument("--shared", action="store_true", help="record the cross-lane shared memory shader")
    p.add_argument("--groups", type=int, choices=(1, 256), default=1)
    p.add_argument("--allocations", action="store_true",
                   help="use sparse MC16 IDs and count fakekbase allocation requests")
    args = p.parse_args()
    libs = (args.vkd3d or args.bin).resolve()
    files = [args.driver, args.bin / "vk-arm64", args.bin / "dx-arm64",
             libs / "libvkd3d-proton-d3d12.so", libs / "libvkd3d-proton-d3d12core.so"]
    hashes = {f.name: hashlib.sha256(f.read_bytes()).hexdigest() for f in files}
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    cases = {}
    adapters = set()
    for exe, mode in (("vk", "chain"), ("vk", "chain-uav"), ("dx", "chain"),
                      ("vk", "split"), ("dx", "split")):
        stem = out / f"{exe}-{mode}"
        events = stem.with_suffix(".events")
        events.touch(exist_ok=False)
        env = dict(os.environ, NOFAKE="", BUILD=str(out / "fake"), VKD3D_SHADER_CACHE_PATH="0",
                   PANVK_G2_DIAGNOSTICS="1", PANVK_G2_TRACE="1", PANVK_G2_TRACE_WINDOW="0",
                   PANVK_G2_TRACE_AFTER_S="0", PANVK_G2_TRACE_FILE=str(events))
        cmd = ["sh", str(RUNNER), str(args.driver), "-E", f"LD_LIBRARY_PATH={libs}",
               str((args.bin / f"{exe}-arm64").resolve()), mode, str(args.groups), "128", "1", "--record-only"]
        if args.allocations:
            env.update(FAKEKBASE_XRING_MASK="1", FAKEKBASE_LOG="1")
        if args.shared:
            cmd.append("--shared")
        with stem.with_suffix(".log").open("xb") as log, stem.with_suffix(".txt").open("xb") as text:
            subprocess.run(cmd, env=env, stdout=text, stderr=log, check=True, timeout=90)
        api = "d3d12" if exe == "dx" else "vulkan-uav" if mode == "chain-uav" else "vulkan"
        adapter, cases[stem.name] = summarize(stem.with_suffix(".txt").read_text(),
                                              events.read_text(), api, mode.split("-")[0], args.shared, args.groups)
        if args.allocations:
            log = stem.with_suffix(".log").read_text(errors="replace")
            sizes = Counter(re.findall(r"fakekbase: MEM_ALLOC bytes=(\d+) flags=", log))
            if not sizes:
                raise ValueError("no fakekbase allocation records")
            cases[stem.name]["mem_alloc_bytes"] = sizes
        adapters.add(adapter)
    if len(adapters) != 1:
        raise ValueError("mixed adapters")
    report = dict(kind="record-only", shared=args.shared, adapter=adapters.pop(), sha256=hashes, cases=cases)
    if args.allocations:
        report["shader_present"] = "0x4770777"
    if args.groups != 1:
        report["groups"] = args.groups
    summary = json.dumps(report, indent=2, sort_keys=True)
    (out / "record.json").write_text(summary + "\n")
    print(summary)


if __name__ == "__main__":
    main()
