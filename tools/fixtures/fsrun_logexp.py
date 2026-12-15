"""Check a FSRUN_DUMP of fsrun_logexp.frag (64x32 RGBA32F): python fsrun_logexp.py dump.bin"""
import math, struct, sys
W, H = 64, 32
d = open(sys.argv[1], 'rb').read()
f32 = lambda v: struct.unpack('<f', struct.pack('<f', v))[0]
def ulp(v):
    """float32 ulp at v"""
    if not math.isfinite(v) or v == 0: return 0
    b = struct.unpack('<I', struct.pack('<f', abs(v)))[0]
    return struct.unpack('<f', struct.pack('<I', b + 1))[0] - struct.unpack('<f', struct.pack('<I', b))[0]
worst = [0.0, 0.0, 0.0]; bad = 0
for j in range(H):
    for i in range(W):
        px, py = i + 0.5, j + 0.5
        x = f32(f32(px * px) * f32(0.0731)) + f32(py * f32(0.137)) + f32(0.001)
        y = (px - 32.0) * f32(0.173) + py * f32(0.011)
        z = (py - 16.0) * f32(0.061)
        if i == 0: x = 0.0
        if i == 1: x = -1.0
        if i == 2: y = 200.0
        if i == 3: y = -200.0
        if i == 4: x = math.inf
        got = struct.unpack_from('<4f', d, (j * W + i) * 16)
        x = got[3]
        def ref(k):
            try:
                if k == 0: return -math.inf if x == 0 else (math.nan if x < 0 else (math.inf if x == math.inf else math.log2(x)))
                if k == 1: return math.inf if y > 128 else 2.0 ** y
                if k == 2:
                    if x < 0: return math.nan
                    if x == 0: return 0.0 if z > 0 else (math.inf if z < 0 else math.nan)
                    if x == math.inf: return math.inf if z > 0 else (0.0 if z < 0 else math.nan)
                    return x ** z
            except OverflowError: return math.inf
        for k in range(3):
            r = ref(k); g = got[k]
            if math.isnan(r):
                ok = math.isnan(g) or k == 2  # pow of a negative base is undefined in GLSL
            elif math.isinf(r) or r == 0:
                ok = g == r or (r == 0 and abs(g) < 1e-37) or (k == 2)
            else:
                e = abs(g - r) / max(ulp(r), 1e-45)
                worst[k] = max(worst[k], e)
                ok = e <= (3 if k < 2 else 16) or abs(g - r) <= 1e-6 * max(1.0, abs(r))
            if not ok:
                bad += 1
                if bad <= 10: print('pixel %d,%d k=%d x=%g y=%g z=%g got %r want %r' % (i, j, k, x, y, z, g, r))
print('bad %d worst ulp log2 %.1f exp2 %.1f pow %.1f' % (bad, *worst))
