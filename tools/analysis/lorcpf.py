"""GPU cycles per frame of LOR counter captures (counter_percore JSON from chain391's counter mode).
Frames come from FRAG_PTILES (126.8 K tiles per frame) and TRIANGLES (323 K per frame), both measured on the
1080p save of chain391 (16:9 window, 60% buffers); the two agree within 0.3%. At a pinned GPU clock a sample under
Xiaomi's 60 fps cap gives the same cycles per frame as an uncapped one (within 0.7%, 2.70 §3). A game setting can
change the tile or triangle count per frame (with depth_of_field=0 or shadow_resolution=1 the tile estimate is about
16% lower than the triangle one, 2.70 §9); lines where the two differ by more than 3% end in TILES!=TRIS, and then
neither is safe: check against the frame= counter in the run's .log.
usage: python tools/analysis/lorcpf.py <file.json>...
       python tools/analysis/lorcpf.py --ratio <a.json> <b.json> [min per-frame value]: b / a per frame for every
       counter that moved more than 3%, over the samples above 90 fps."""
import json, os, sys
import xml.etree.ElementTree as ET

ORDER = ['GPU Front-end', 'Tiler', 'Memory System', 'Shader Core']
XML = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'references', 'libGPUCounters-2.5.0', 'Mali G2.xml')
NAMES = {b.get('type'): {c.get('name'): int(c.get('index')) for c in b.findall('Counter')}
         for b in ET.parse(XML).getroot().findall('CounterBlock')}
TILES, TRIS = 126.8e3, 323e3


def samples(path):
    for s in json.load(open(path))['samples']:
        t = (s['end'] - s['start']) / 1e9
        a = {}
        for bt, vals in zip(ORDER, s['blocks']):
            for n, i in NAMES[bt].items():
                if i < len(vals):
                    a[n] = vals[i]
        yield t, a


def per_frame(path):
    acc, n = {}, 0
    for t, a in samples(path):
        frames = a['FRAG_PTILES'] / TILES
        if frames / t < 90:
            continue
        n += 1
        for k, v in a.items():
            acc[k] = acc.get(k, 0) + v / frames
    return {k: v / n for k, v in acc.items()} if n else {}


if len(sys.argv) > 1 and sys.argv[1] == '--ratio':
    A, B = per_frame(sys.argv[2]), per_frame(sys.argv[3])
    th = float(sys.argv[4]) if len(sys.argv) > 4 else 1e5
    rows = [(B[k] / A[k], k, A[k], B[k]) for k in A if A[k] > th and k in B and abs(B[k] / A[k] - 1) > 0.03]
    for r, k, a, b in sorted(rows, key=lambda x: -abs(x[0] - 1))[:45]:
        print('%6.3f %-40s %12.3fM %12.3fM' % (r, k, a / 1e6, b / 1e6))
    sys.exit(0)

for path in sys.argv[1:]:
    for t, a in samples(path):
        fps_t, fps_r = a['FRAG_PTILES'] / TILES / t, a['TRIANGLES'] / TRIS / t
        print('%-40s fps(tiles)=%6.1f fps(tri)=%6.1f GPU_ACTIVE=%6.1fM/s cyc/frame=%5.2fM cyc/frame(tri)=%5.2fM '
              'frag/frame=%6.1fM starve/frame=%6.1fM l2rd/frame=%5.2fM%s' % (
                  os.path.basename(path)[-40:], fps_t, fps_r, a['GPU_ACTIVE'] / t / 1e6,
                  a['GPU_ACTIVE'] / t / fps_t / 1e6, a['GPU_ACTIVE'] / t / fps_r / 1e6,
                  a.get('FRAG_ACTIVE', 0) / t / fps_t / 1e6,
                  a.get('EXEC_STARVE_ARITH', 0) / t / fps_t / 1e6, a.get('L2_EXT_READ_BEATS', 0) / t / fps_t / 1e6,
                  '  TILES!=TRIS' if abs(fps_t / fps_r - 1) > 0.03 else ''))
