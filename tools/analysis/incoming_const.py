"""Reference output of incoming_const.comp for 32 groups of 64 invocations."""
import hashlib
import struct


def reference():
    buf = bytearray(4 * 1024**2)
    mask = 0xffffffff
    tag = 0x8040802
    for lane in range(32 * 64):
        base = 16 * 16 * lane
        x = lane + 11
        for i in range(min(12, (lane & 15) + 1)):
            x = (x * 1664525 + 1013904223) & mask
            struct.pack_into("<4I", buf, base + 16 * i, x, tag, i, 0)
        even = int(x % 2 == 0)
        struct.pack_into("<4I", buf, base + 16 * 12, x, tag + even, lane, even)
        struct.pack_into("<4I", buf, base + 16 * 13, x, tag, lane + 1, 0)
        if lane % 4:
            last = (lane % 4) - 1
            struct.pack_into("<4I", buf, base + 16 * 14, last, tag, (x + last) & mask, 0)
    return buf


if __name__ == "__main__":
    print(hashlib.sha256(reference()).hexdigest())
