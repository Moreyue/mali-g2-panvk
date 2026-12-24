# atomic_slots.py <dump file> <threads> <local size>: check what tools/shaders/atomic_slots.comp wrote
import struct, sys
d, n, local = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
D = open(d, 'rb').read()
def rd(b, k):
    return struct.unpack_from('<%dI' % k, D, (b ^ 1 if b < 2 else b) * 4 << 20)  # csrun's order
def h(x):
    x = x * 0x9e3779b9 & 0xffffffff
    return x ^ x >> 15
R = [h(i) for i in range(n)]
c = rd(0, 8); bad = 0
def check(name, got, want):
    global bad
    ok = got == want; bad += not ok
    print('%-6s %s' % (name, 'ok' if ok else 'WRONG'))
a = [i + 1 for i in range(n) if R[i] & 3]
check('one', (c[0], sorted(rd(1, len(a) + 64))), (len(a), [0] * 64 + a))
m = [i + 1 for i in range(n) for _ in range(R[i] >> 4 & 7)]
g = rd(2, len(m) + 64)
runs = 1 + sum(x != y for x, y in zip(g[:len(m)], g[1:len(m)]))
check('many', (c[1], sorted(g), runs), (len(m), [0] * 64 + m, len(set(m))))
check('max', c[2], max(x >> 1 for x in R)); check('count', c[3], n)
l = sorted(i * 8 + k + 1 for i in range(n) for k in range(i % 5))
check('loops', (c[4], sorted(rd(3, len(l) + 64))), (len(l), [0] * 64 + l))
check('down', (c[5], sorted(rd(4, n + 64))), (-n & 0xffffffff, [0] * 64 + list(range(1, n + 1))))
o = x = 0
for r in R:
    x ^= r
    if r & 64: o |= 1 << (r >> 8 & 15)
check('or', c[6], o); check('xor', c[7], x)
if local > 16:
    g = rd(5, n)
    check('shared', [sorted(g[i:i + local]) for i in range(0, n, local)], [list(range(i + 1, i + local + 1)) for i in range(0, n, local)])
sys.exit(bad != 0)
