"""Write little-endian inputs and expected RGBA32F output for fsrun_affine."""
import struct
from pathlib import Path


def generate(folder):
    data = [float(x) for x in range(1, 784 * 4 + 1)]
    (folder / "data.bin").write_bytes(struct.pack("<3136f", *data))
    refs = folder / "ref"
    refs.mkdir(exist_ok=True)
    for index in (0, 1, 5, 15, pow(49, -1, 1 << 32)):
        (folder / f"idx{index}.bin").write_bytes(struct.pack("<I", index))
        base = (49 * index + 38) & 0xffffffff
        for bound in ((0, 1424, 1432, 1392, 64) if index == 1 else (0,)):
            words = bound // 4 if bound else len(data)
            color = [0.0] * 4
            for row in range(4):
                for c in range(4):
                    word = (base + row) * 4 + c
                    if word < words:
                        color[c] += data[word] * (1 << row)
            (refs / f"{index}-{bound}.raw").write_bytes(struct.pack("<4f", *color) * 64)


if __name__ == "__main__":
    generate(Path.cwd())
