"""Generate a CPU reference for shift_logic.comp with 64 groups of 64 threads."""
import struct
import sys
from pathlib import Path


def reference():
    mask = (1 << 32) - 1
    for i in range(4096):
        x = (i + 1) * 0x85ebca6b & mask
        y = (i ^ 0xdecafbad) * 0xc2b2ae35 & mask
        n = i % 32
        a = (x >> n) ^ y
        b = (x ^ (y << n)) & mask
        c = (x << n) & y
        d = x & (y >> n)
        signed = x if x < 2**31 else x - 2**32
        words = (a, b, c, d, (a >> 13) | b, a | (b << 17),
                 c ^ (c >> 16), d ^ (d << 7), y >> 5, (y >> 5) ^ x,
                 (signed >> n) ^ y, ~(x >> 11) & y)
        yield struct.pack("<12I", *(v & mask for v in words))


if __name__ == "__main__":
    Path(sys.argv[1]).write_bytes(b"".join(reference()))
