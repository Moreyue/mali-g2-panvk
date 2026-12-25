"""CPU references for word_math.comp and word_mix.comp, 64 threads per group."""
import argparse
from pathlib import Path
import struct


def reference(groups=64):
    mask = (1 << 32) - 1
    for i in range(groups * 64):
        x = ((i ^ 0x5a5a) * 0x9e3779b9 & mask) ^ 0xb9e16a53
        y = ((i + 17) * 0x85ebca6b & mask) ^ 0xa61b433b
        a, b, c, d = x % 65536, x // 65536, y % 65536, y // 65536
        e, f, g, h = x % 256, y // 256 % 256, b % 256, d // 256
        signed_b = b if b < 32768 else b - 65536
        signed_h = h if h < 128 else h - 256
        z, w = x ^ y, (x + y) & mask
        zb, wb = z.to_bytes(4, "little"), w.to_bytes(4, "little")
        values = (a * c, b * d, b * y, x * d, a + d, b + c, b + y, x + c,
                  e * f, g * h, f + x, y + g, x * 9, y * 32769, x * 0x80000001,
                  y * (1 + 2**(i % 32)), y * 512, y * 513, x + y * 8, -127 * x,
                  signed_b * c, signed_h + a, x * 1025, x * 33 * y * 129,
                  (z // 65536) * (w % 65536), z % 65536 + w // 65536,
                  zb[0] * wb[1], zb[2] + wb[3], zb[1] + 0x81234567,
                  wb[0] + x, wb[2] * y, zb[3] ** 2)
        yield struct.pack("<32I", *(value & mask for value in values))


def mix(groups=64):
    mask = (1 << 32) - 1
    for i in range(groups * 64):
        x = (i * 1664525 ^ 0x97c8af31) & mask
        y = (i * 22695477 ^ 0xe42b7815) & mask
        for _ in range(64):
            a, b = x * 1025 & mask, y * 9 & mask
            a ^= a >> 6
            b ^= b >> 11
            c = (a % 65536) * (b // 65536)
            d = (b % 65536) + (a // 65536)
            x = (a * 32769 ^ (c + d)) & mask
            y = (b * 129 ^ (c - d)) & mask
        yield struct.pack("<2I", x, y)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--mix", action="store_true")
    parser.add_argument("--groups", type=int, default=64)
    args = parser.parse_args()
    if args.groups < 1:
        parser.error("--groups must be positive")
    generate = mix if args.mix else reference
    args.output.write_bytes(b"".join(generate(args.groups)))
