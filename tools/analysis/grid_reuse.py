"""Reference output for grid_reuse.comp and the mixed sequence in vulkan_csrun."""
import argparse
from hashlib import sha256
from pathlib import Path
from struct import pack_into, unpack_from


def reference():
    # The primary returns to the 5x3x2 grid after both the indirect dispatch
    # and the secondary command buffer, including after the pipeline switch.
    shapes = ([(4, 1, 1)] * 2 + [(5, 1, 1), (5, 3, 1)] + [(5, 3, 2)] * 2
              + [(3, 4, 3), (5, 3, 2), (2, 2, 4)] + [(5, 3, 2)] * 6 + [(4, 1, 1)])
    out = bytearray(4 << 20)
    for slot, (nx, ny, nz) in enumerate(shapes):
        width = 8 if slot in (8, 12, 13) else 1
        for z in range(nz):
            for y in range(ny):
                for x in range(nx * width):
                    target = 4 if 5 <= slot <= 7 else slot
                    pos = target * 4096 + z * 512 + y * 64 + x
                    value = nx | ny << 8 | nz << 16 | width << 24
                    old, = unpack_from("<I", out, 4 * pos)
                    pack_into("<I", out, 4 * pos, old + value)
    return out


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dump", nargs="?", type=Path, help="optional grid_reuse.spv.out")
    args = parser.parse_args()
    expected = reference()
    print(sha256(expected).hexdigest())
    if args.dump:
        actual = args.dump.read_bytes()
        if len(actual) != len(expected):
            raise SystemExit(f"expected {len(expected)} bytes, got {len(actual)}")
        if actual != expected:
            i = next(i for i, pair in enumerate(zip(expected, actual)) if pair[0] != pair[1])
            raise SystemExit(f"slot {i // 16384}, byte {i}: expected {expected[i]}, got {actual[i]}")
