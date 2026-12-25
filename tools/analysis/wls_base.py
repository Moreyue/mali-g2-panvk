"""Generate the full vulkan_csrun buffer digest for wls_base.comp, 32 groups."""
import hashlib
import struct


def reference():
    buf = bytearray(4 * 1024**2)
    mask = 0xffffffff
    for group in range(32):
        tile = []
        for lane in range(32):
            s = ((group * 32 + lane + 11) * 2654435769) & mask
            tile.append([x & mask for x in (s, s + 17, s ^ 0xfedcba98, s + 33,
                                             s * 3, s - 55, s ^ 0x76543210, s - 77, ~s,
                                             s * 11, s + 101, s - 111, s ^ 0x89abcdef)])
        for lane, row in enumerate(tile):
            peer = tile[(lane + 7) % 32]
            col = 2 + (row[0] >> 23) % 7
            acc = peer[col + 4]
            for i in range(1 + lane % 4):
                j = (col + i) % 8
                if (lane + i) % 2:
                    acc ^= row[j + 1] + peer[j]
                else:
                    acc += row[j] ^ peer[j + 1]
            struct.pack_into("<4I", buf, 16 * (group * 32 + lane),
                             peer[col - 2], peer[col], peer[col + 2], acc & mask)
    return buf


if __name__ == "__main__":
    print(hashlib.sha256(reference()).hexdigest())
