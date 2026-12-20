"""TOTK's first cutscene, the cut at app frame ~2496 (MOVE=1400:STICK_UP:60000, chain364/367): the torch-lit side of the
characters in the first frames after the cut. A frame lit with the previous shot's light is brighter (165/121/40 instead
of 152/101/26). Frame 0 is the first frame of the new shot. Needs ffmpeg.

usage: python -I tools/cutflip.py <recording>...
"""
import base64
import subprocess
import sys
import zlib

import numpy as np

W, H = 320, 200
# the pixels that change in a flipped frame (320x200, packed bits)
MASK = (
    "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"
    "FdlFwQ2/4ff/f/8CsUQEEQ==")


def load(v):
    p = subprocess.run(["ffmpeg", "-v", "error", "-i", v, "-vf", f"scale={W}:{H}", "-vsync", "0",
                        "-f", "rawvideo", "-pix_fmt", "rgb24", "-"], capture_output=True).stdout
    return np.frombuffer(p, np.uint8).reshape(-1, H, W, 3).astype(float)


M = np.unpackbits(np.frombuffer(zlib.decompress(base64.b64decode(MASK)), np.uint8)).reshape(H, W).astype(bool)
total = flipped = 0
for v in sys.argv[1:]:
    a = load(v)
    if len(a) < 60:
        print(v, "unreadable, frames", len(a))
        continue
    d = np.abs(a[1:] - a[:-1]).mean((1, 2, 3))
    cut = int(d.argmax()) + 1
    s = a[cut:cut + 20][:, M].mean(1)
    ref = np.median(s[8:], 0) if len(s) > 12 else s[-1]
    # the right cut: a big change, and the settled shot has the known colour
    ok = d[cut - 1] > 20 and abs(ref[0] - 151) < 6 and abs(ref[2] - 26) < 6
    flips = [(i, tuple(int(x) for x in s[i])) for i in range(min(8, len(s)))
             if s[i][0] - ref[0] > 5 and s[i][2] - ref[2] > 6]
    total += ok
    flipped += ok and bool(flips)
    print(v, "frames", len(a), "cut", cut, "settled", tuple(int(x) for x in ref), "first", tuple(int(x) for x in s[0]),
          "" if ok else "NOT THE CUT", "FLIP" if flips else "-", flips or "")
print("recordings", total, "with a flip", flipped)
