"""Buffer reference for branch_load.comp, vulkan_csrun 32 65536."""
import hashlib
import struct


def word(binding, i):
    x = ((binding + 1) * 0x9e3779b9 ^ i * 0x85ebca6b) & 0xffffffff
    x = ((x ^ (x >> 15)) * 0x2c1b3c6d) & 0xffffffff
    x = ((x ^ (x >> 12)) * 0x297a2d39) & 0xffffffff
    return (x ^ (x >> 15)) & 65535


def reference():
    src, dst = (bytearray(4 * 1024**2) for _ in range(2))
    for i in range(1024**2):
        struct.pack_into("<I", src, 4 * i, word(1, i))
        struct.pack_into("<I", dst, 4 * i, word(0, i))
    for i in range(2048):
        x = word(1, (17 * i + 11) % 2048)
        values = (x * 7 + word(1, i + 1), (x ^ i) + word(1, i + 2),
                  (x - 13) ^ word(1, i + 3), x + 1)
        struct.pack_into("<I", dst, 4 * i, values[word(1, i) % 4] & 0xffffffff)
    return src + dst


if __name__ == "__main__":
    print(hashlib.sha256(reference()).hexdigest())
