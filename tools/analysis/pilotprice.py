"""Ceiling of a vertex pilot (uniform-only work once per draw) in a game frame: vertices per frame (VS_PROFILE) times
the uniform-only instructions and uniform reads of each half, at the chain309 prices of a deferred varying shader.
The prices are lower than what the game pays (2.69 section 130).
usage: python tools/analysis/pilotprice.py [profile dir] [GPU cycles per frame] [fps of the profile round]"""
import contextlib, io, sys
D = sys.argv[1] if len(sys.argv) > 1 else 'tools/work/lor-if104/sgtotk/c308/prof'
CYC = float(sys.argv[2]) if len(sys.argv) > 2 else 12.7e6  # 238.74 MHz / 18.82 fps, 2.69 section 127
ALU, LOAD = 0.00303, 0.0244  # cycles per vertex: one scalar operation, one vec4 read at a constant offset
FPS = sys.argv[3] if len(sys.argv) > 3 else '24.45'
sys.argv = ["x", D]
with contextlib.redirect_stdout(io.StringIO()): exec(open('tools/analysis/vsweight.py').read())
F = fr / 1e3 * float(FPS)  # fps of the profile round (c308)
S = [0.0] * 4; big = 0
for r in rows:
    try: w = V.program(str(d / 'panvk-bin' / ('0-%s.bin' % r[2]))); n, l = analyse_cfg(w)
    except Exception: continue
    cut = r[4]
    for k, o in l:
        ld = bool(LD.match(o)); late = k >= cut
        S[2 * late + ld] += r[0] / F * (LOAD if ld else ALU)
for name, v in zip(['position, operations', 'position, reads', 'varying, operations', 'varying, reads'], S):
    print('%-22s %8.0f cycles/frame %5.2f%%' % (name, v, 100 * v / CYC))
print('varying half %.2f%%, both %.2f%% of %.1f M cycles' % (100 * sum(S[2:]) / CYC, 100 * sum(S) / CYC, CYC / 1e6))
