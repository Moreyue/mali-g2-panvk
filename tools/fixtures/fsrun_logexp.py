"""Check a FSRUN_DUMP of fsrun_logexp.frag (64x32 RGBA32F): python fsrun_logexp.py dump.bin"""
import math, struct, sys
W, H = 64, 32
d = open(sys.argv[1], 'rb').read()
def ulp(v):
    """float32 ulp at v"""
    if not math.isfinite(v) or v == 0: return 0
    b = struct.unpack('<I', struct.pack('<f', abs(v)))[0]
    return struct.unpack('<f', struct.pack('<I', b + 1))[0] - struct.unpack('<f', struct.pack('<I', b))[0]
def ref(k, x, y, z):
    if k == 0:
        return -math.inf if x == 0 else (math.nan if x < 0 else (math.inf if x == math.inf else math.log2(x)))
    if k == 1:
        return math.inf if y > 128 else 2.0 ** y
    if k == 2:
        if x < 0: return None  # undefined in GLSL
        if x == 0: return 0.0 if z > 0 else (math.inf if z < 0 else None)
        if x == math.inf: return math.inf if z > 0 else (0.0 if z < 0 else None)
        try: return x ** z
        except OverflowError: return math.inf
    return math.nan if x < 0 else math.sqrt(x)
LIMIT = [3, 3, 16, 1]
worst = [0.0] * 4; bad = 0
for j in range(H):
    for i in range(W):
        x = (i + j * 64 + 1) * 0.03125
        y = (i - 32) * 0.25 + j * 0.0078125
        z = (j - 16) * 0.0625
        if i == 0: x = 0.0
        if i == 1: x = -1.0
        if i == 2: y = 200.0
        if i == 3: y = -200.0
        if i == 4: x = math.inf
        got = struct.unpack_from('<4f', d, (j * W + i) * 16)
        for k in range(4):
            r = ref(k, x, y, z); g = got[k]
            if r is None: continue
            if math.isnan(r): ok = math.isnan(g)
            elif math.isinf(r) or r == 0: ok = g == r or (r == 0 and abs(g) < 1e-37)
            else:
                e = abs(g - r) / ulp(r)
                worst[k] = max(worst[k], e)
                ok = e <= LIMIT[k]
            if not ok:
                bad += 1
                if bad <= 10: print('pixel %d,%d k=%d x=%g y=%g z=%g got %r want %r' % (i, j, k, x, y, z, g, r))
print('bad %d worst ulp log2 %.1f exp2 %.1f pow %.1f sqrt %.1f' % (bad, *worst))
