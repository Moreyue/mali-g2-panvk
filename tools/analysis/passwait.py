"""What the shader cores wait for, by pass and compute shader. usage: passwait.py <out.bin> <pprof log> <offset ns> [rows]
Counters are divided over the passes by time (see passbw.py). Percentages are of SHADER_CORE_ACTIVE, or of EXEC_CORE_ACTIVE
for issue (instruction issue slots used, of 4), icache (no instruction), occ25/50 (cycles with that few warps in flight)."""
import os, sys, io, contextlib
sys.argv = [sys.argv[0]] + sys.argv[1:4] + ['1', '0'] + sys.argv[4:]
src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'passbw.py'), encoding='utf-8').read()
with contextlib.redirect_stdout(io.StringIO()): exec(compile(src, 'passbw.py', 'exec'))
rows = int(sys.argv[6]) if len(sys.argv) > 6 else 40
c = lambda i, n: acc[i][N[n]]
print('%-30s %6s %6s %6s %6s %6s %6s %6s %6s %6s %6s' % ('pass', 'share%', 'util%', 'issue%', 'icache%', 'occ25%', 'occ50%', 'tfch%', 'stTEX%', 'stLSC%', 'stATTR%'))
tot = T[:-1].sum()
for i in np.argsort(-T[:-1])[:rows]:
    sc, ex = max(c(i, 'SHADER_CORE_ACTIVE'), 1), max(c(i, 'EXEC_CORE_ACTIVE'), 1)
    print('%-30s %6.1f %6.0f %6.0f %6.0f %6.0f %6.0f %6.0f %6.0f %6.0f %6.0f' % (names[i][:30], T[i] / tot * 100, ex / sc * 100,
          c(i, 'EXEC_ISSUE_SLOT_ANY') / ex / 4 * 100, c(i, 'EXEC_STARVE_ICACHE') / ex * 100, c(i, 'EXEC_CORE_OCCUPANCY_25') / ex * 100,
          c(i, 'EXEC_CORE_OCCUPANCY_50') / ex * 100, c(i, 'TEX_TFCH_STARVED_PENDING_DATA_FETCH') / sc * 100,
          c(i, 'EXEC_MSG_STALLED_TEX') / ex * 100, c(i, 'EXEC_MSG_STALLED_LSC') / ex * 100, c(i, 'EXEC_MSG_STALLED_ATTR') / ex * 100))
