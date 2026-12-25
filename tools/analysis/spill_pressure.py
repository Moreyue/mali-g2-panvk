"""Check vulkan_csrun dumps for <WORDS>.spv (spill_pressure.comp) or spill_loop.spv.

Example: python tools/analysis/spill_pressure.py --groups 8 dump/72.spv.out
"""
import argparse
from pathlib import Path
import struct


def check(path, groups, branch=False, half=False, reloads=False):
    loop = path.name == "spill_loop.spv.out"
    if loop and half:
        raise ValueError("spill_loop uses full words")
    branch = branch or half or loop
    if branch and reloads:
        raise ValueError("SPILL_RELOAD is a straight-line check")
    words = 60 if loop else int(path.name.removesuffix(".spv.out"))
    count = groups * 32
    if not 0 < count * words <= 1024**2:
        raise ValueError("Input must fit in the 4 MiB csrun buffer")
    with path.open("rb") as data:
        inputs = struct.unpack(f"<{count * words}I", data.read(count * words * 4))
        data.seek(4 * 1024**2)
        outputs = struct.unpack(f"<{count}I", data.read(count * 4))
    for lane, result in enumerate(outputs):
        state = lane
        for iteration in range(3 if loop else 1):
            taps = []
            state += iteration
            for i in range(words):
                x = inputs[lane * words + i]
                state = (((state + x) ^ (i * 1777)) * (i + 11)) & 0xffffffff
                taps.append(state)
            for step in range(1 + (lane & 3) if branch else 1):
                if reloads:
                    for x in taps:
                        state = (x - state) & 0xffffffff
                elif branch and (step + lane) & 1:
                    for x in reversed(taps):
                        if half:
                            x = (x >> 16) | ((state & 0xffff) << 16)
                        state = ((state + x) * 2246822519) & 0xffffffff
                else:
                    for x in taps:
                        if half:
                            x = (state >> 16) | ((x & 0xffff) << 16)
                        state = ((state ^ x) * 2654435769) & 0xffffffff
        if result != state:
            raise ValueError(f"{path} lane {lane}: got {result:#x}, expected {state:#x}")
    return count


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--groups", type=int, required=True)
    parser.add_argument("--branch", action="store_true", help="check the SPILL_BRANCH variant")
    parser.add_argument("--half", action="store_true", help="check the SPILL_HALF branch variant")
    parser.add_argument("--reloads", action="store_true", help="check SPILL_RELOAD subtraction")
    parser.add_argument("dumps", type=Path, nargs="+")
    args = parser.parse_args()
    total = sum(check(path, args.groups, args.branch, args.half, args.reloads) for path in args.dumps)
    print(f"{len(args.dumps)} shaders, {total} outputs OK")
