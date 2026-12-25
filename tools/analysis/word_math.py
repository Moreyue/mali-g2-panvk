"""CPU reference for word_math.comp, 64 workgroups of 64 invocations."""
from pathlib import Path
import struct
import sys


def reference():
    mask = (1 << 32) - 1
    for i in range(4096):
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


if __name__ == "__main__":
    Path(sys.argv[1]).write_bytes(b"".join(reference()))
