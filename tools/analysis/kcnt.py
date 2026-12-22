"""Per-frame GPU counters of Kirby runs (krun.sh: <label>-cnt{1,2,3}.json), with the standing fps from the k*.txt log.

usage: python tools/analysis/kcnt.py <dir with cnt json> <k*.txt log> [label-glob...]
Prints, per label: standing fps, GPU active cycles per second (M), and per frame (M): GPU_ACTIVE, fragment and tiler iterator cycles,
visible primitives (all / deferred vertex shading), fragment threads, texture read beats."""
import glob, json, os, re, sys, xml.etree.ElementTree as ET

XML = os.path.join(os.path.dirname(__file__), '..', 'references', 'libGPUCounters-2.5.0', 'Mali G2.xml')
BLOCKS = ['GPU Front-end', 'Tiler', 'Memory System', 'Shader Core']
COLS = [('GPU Front-end', 'GPU_ACTIVE', 'gpu'), ('GPU Front-end', 'ITER_FRAG_ACTIVE', 'frag'),
        ('GPU Front-end', 'ITER_TILER_ACTIVE', 'tiler'), ('Tiler', 'PRIM_VISIBLE', 'prim'),
        ('Tiler', 'PRIM_VISIBLE_DVS', 'dvs'), ('Shader Core', 'FRAG_SHADER_THREADS', 'fthr'),
        ('Shader Core', 'BEATS_RD_TEX', 'texrd')]


def samples(f):  # a sampler that got no counters leaves a file cut off after "samples":[
    try:
        return json.load(open(f))['samples']
    except json.JSONDecodeError:
        return []


def main():
    d, log = sys.argv[1], sys.argv[2]
    pats = sys.argv[3:] or ['*']
    names = {b.get('type'): {c.get('name'): int(c.get('index')) for c in b.findall('Counter')}
             for b in ET.parse(XML).getroot().findall('CounterBlock')}
    fps = {}
    for line in open(log, encoding='utf-8', errors='replace'):
        m = re.match(r'#### (\S+)', line)
        if m:
            cur = m.group(1)
        m = re.search(r'averageFPS[=: ]+([0-9.]+)', line)
        if m and cur not in fps:
            fps[cur] = float(m.group(1))
    labels = sorted({re.sub(r'-cnt\d\.json$', '', os.path.basename(f))
                     for p in pats for f in glob.glob(os.path.join(d, p + '-cnt1.json'))})
    print('%-14s %6s %5s ' % ('label', 'fps', 'actM') + ' '.join('%6s' % c[2] for c in COLS))
    for l in labels:
        tot, ms, cyc = {}, 0.0, 0.0
        for f in sorted(glob.glob(os.path.join(d, l + '-cnt*.json'))):
            for s in samples(f):
                for blk, n, k in COLS:
                    if n in names[blk]:
                        tot[k] = tot.get(k, 0) + s['blocks'][BLOCKS.index(blk)][names[blk][n]]
                ms += (s['end'] - s['start']) / 1e6
        f = fps.get(l)
        if not f or not ms:
            print('%-14s no fps or no counters' % l)
            continue
        mhz = tot['gpu'] / (ms / 1000) / 1e6
        print('%-14s %6.2f %5.0f ' % (l, f, mhz) +
              ' '.join('%6.2f' % (tot.get(k, 0) / (ms / 1000) / f / 1e6) for _, _, k in COLS))


main()
