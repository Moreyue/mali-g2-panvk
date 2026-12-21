"""GPU cycles per frame of LOR counter captures (counter_percore JSON from chain391's counter mode).
Frames come from FRAG_PTILES (126.8 K tiles per frame) and TRIANGLES (323 K per frame), both measured on the
1080p save of chain391 (16:9 window, 60% buffers); the two agree within 0.3%. At a pinned GPU clock a sample under
Xiaomi's 60 fps cap gives the same cycles per frame as an uncapped one (within 0.7%, 2.70 §3). A game setting can
change the tile or triangle count per frame (with depth_of_field=0 or shadow_resolution=1 the tile estimate is about
16% lower than the triangle one, 2.70 §9); lines where the two differ by more than 3% end in TILES!=TRIS, and then
neither is safe: check against the frame= counter in the run's .log.
usage: python tools/analysis/lorcpf.py <file.json>...
       With <label>.log next to <label>-cnt.json (chain391 copies both), a game line follows: LOR's own frame rate
       (frame= counter) for every 10 s log interval 30-125 s after the map loads. The capture cannot be placed in
       that clock, and Xiaomi's cap switches on and off every 10-30 s, so cyc/frame(game) divides the GPU_ACTIVE rate
       of the uncapped samples (90 fps and up by triangles) by the fastest interval. It only means something when the
       GPU is busy all the time (GPU_ACTIVE near the clock) and the game stays below its own 120 fps limit. On the base
       save the game count is about 1.6% above the counter estimates (2.70 §10).
       python tools/analysis/lorcpf.py --ratio <a.json> <b.json> [min per-frame value]: b / a per frame for every
       counter that moved more than 3%, over the samples above 90 fps."""
import json, os, re, sys
import xml.etree.ElementTree as ET

ORDER = ['GPU Front-end', 'Tiler', 'Memory System', 'Shader Core']
XML = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'references', 'libGPUCounters-2.5.0', 'Mali G2.xml')
NAMES = {b.get('type'): {c.get('name'): int(c.get('index')) for c in b.findall('Counter')}
         for b in ET.parse(XML).getroot().findall('CounterBlock')}
TILES, TRIS = 126.8e3, 323e3


def samples(path):
    try:
        data = json.load(open(path))
    except ValueError:  # a capture cut short by the end of the run
        print('%-40s capture unreadable' % os.path.basename(path)[-40:])
        return
    for s in data['samples']:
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

def game_fps(path):
    log = path[:-len('-cnt.json')] + '.log' if path.endswith('-cnt.json') else None
    if not log or not os.path.exists(log):
        return None
    mapts, pts = None, []
    for line in open(log, errors='replace'):
        m = re.match(r'\[ *([0-9.]+) ', line)
        if not m:
            continue
        if mapts is None and 'scene load: map' in line:
            mapts = float(m.group(1))
        f = re.search(r' frame=([0-9]+) ', line)
        if f:
            pts.append((float(m.group(1)), int(f.group(1))))
    if mapts is None:
        return None
    return [(t0 - mapts, (f1 - f0) / (t1 - t0)) for (t0, f0), (t1, f1) in zip(pts, pts[1:])
            if t0 >= mapts + 30 and t1 <= mapts + 125 and t1 > t0]


for path in sys.argv[1:]:
    act = []
    for t, a in samples(path):
        if a['TRIANGLES'] / TRIS / t >= 90:  # uncapped samples only
            act.append(a['GPU_ACTIVE'] / t)
        fps_t, fps_r = a['FRAG_PTILES'] / TILES / t, a['TRIANGLES'] / TRIS / t
        print('%-40s fps(tiles)=%6.1f fps(tri)=%6.1f GPU_ACTIVE=%6.1fM/s cyc/frame=%5.2fM cyc/frame(tri)=%5.2fM '
              'frag/frame=%6.1fM starve/frame=%6.1fM l2rd/frame=%5.2fM%s' % (
                  os.path.basename(path)[-40:], fps_t, fps_r, a['GPU_ACTIVE'] / t / 1e6,
                  a['GPU_ACTIVE'] / t / fps_t / 1e6, a['GPU_ACTIVE'] / t / fps_r / 1e6,
                  a.get('FRAG_ACTIVE', 0) / t / fps_t / 1e6,
                  a.get('EXEC_STARVE_ARITH', 0) / t / fps_t / 1e6, a.get('L2_EXT_READ_BEATS', 0) / t / fps_t / 1e6,
                  '  TILES!=TRIS' if abs(fps_t / fps_r - 1) > 0.03 else ''))
    g = game_fps(path)
    if g:
        best = max(f for _, f in g)
        print('%-40s game fps %s cyc/frame(game)=%s' % (
            os.path.basename(path)[-40:], ' '.join('%.0fs:%.1f' % x for x in g),
            '%5.2fM' % (sum(act) / len(act) / best / 1e6) if act else '- (no uncapped sample)'))
