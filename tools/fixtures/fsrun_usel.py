"""Constants for fsrun_usel.frag: 24 files u00.bin ... with texture words (sign modes, swizzles), flags and factors.
usage: python fsrun_usel.py <output directory>; push them with the compiled shader (usel.spv) to usel/ on the tablet and
run tools/device/usel.sh <tag>."""
import os
import random
import struct
import sys

random.seed(274)


def word(i, t):
    if i == 1:
        signs, swizzle = [3, 3, 3, 0], 0x688  # sRGB colour
    elif i == 2:
        signs, swizzle = [2, 2, 2, 2], 0x688  # signed normal map
    elif i == 3:
        signs, swizzle = [0] * 4, 0x688 if t % 2 else (2 | 1 << 3 | 0 << 6 | 5 << 9)
    elif i == 0:
        signs, swizzle = [0] * 4, 0x688
    else:
        signs = [random.choice([0, 0, 1, 2, 3]) for _ in range(4)]
        swizzle = sum(random.choice([0, 1, 2, 3, 0, 1, 2, 3, 4, 5]) << (3 * c) for c in range(4))
    return sum(v << (2 * c) for c, v in enumerate(signs)) | swizzle << 8 | (random.getrandbits(12) << 20 if i > 3 else 0)


os.makedirs(sys.argv[1], exist_ok=True)
for i in range(24):
    words = [word(i, t) for t in range(8)]
    flags = [0, 1, 16, 4, 8, 17][i % 6] | (random.getrandbits(3) << 5)
    data = struct.pack('<8IIf2I', *words, flags, random.choice([0.3, 0.5, 0.6]), 0, 0)
    data += b''.join(struct.pack('<4f', *[random.uniform(0.1, 1.4) for _ in range(4)]) for _ in range(8))
    with open(os.path.join(sys.argv[1], 'u%02d.bin' % i), 'wb') as f:
        f.write(data)
