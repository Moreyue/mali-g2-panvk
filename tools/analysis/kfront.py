"""Per-frame GPU front-end counters of Kirby runs: time with no iterator running, cache flushes, MCU, jobs, tiles.

usage: python tools/analysis/kfront.py <dir with cnt json> <k*.txt log> [label-glob...]
Cycles in M per frame, counts in thousands per frame; idle = GPU_ACTIVE - GPU_ITER_ACTIVE."""
import glob, json, os, re, sys, xml.etree.ElementTree as ET

XML = os.path.join(os.path.dirname(__file__), '..', 'references', 'libGPUCounters-2.5.0', 'Mali G2.xml')
BLOCKS = ['GPU Front-end', 'Tiler', 'Memory System', 'Shader Core']
CYC = [('GPU_ACTIVE', 'gpu'), ('GPU_ITER_ACTIVE', 'iter'), ('CACHE_FLUSH_CYCLES', 'flush'), ('MCU_ACTIVE', 'mcu'),
       ('ITER_FRAG_ACTIVE', 'frag'), ('ITER_TILER_ACTIVE', 'tiler'), ('ITER_COMP_ACTIVE', 'comp')]
CNT = [('CACHE_FLUSH', 'nflush'), ('MMU_FLUSH_COUNT', 'nmmu'), ('ITER_FRAG_JOB_COMPLETED', 'fjob'),
       ('ITER_COMP_JOB_COMPLETED', 'cjob'), ('ITER_TILER_JOB_COMPLETED', 'tjob')]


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
    fe, sc = names['GPU Front-end'], names['Shader Core']
    fps, cur = {}, None
    for line in open(log, encoding='utf-8', errors='replace'):
        m = re.match(r'#### (\S+)', line)
        cur = m.group(1) if m else cur
        m = re.search(r'averageFPS[=: ]+([0-9.]+)', line)
        if m and cur not in fps:
            fps[cur] = float(m.group(1))
    print('%-12s %6s ' % ('label', 'fps') + ' '.join('%6s' % k for _, k in CYC) + '   idle ' +
          ' '.join('%6s' % k for _, k in CNT) + '  ptile')
    for l in sorted({re.sub(r'-cnt\d\.json$', '', os.path.basename(f))
                     for p in pats for f in glob.glob(os.path.join(d, p + '-cnt1.json'))}):
        tot, ms = {}, 0.0
        for f in glob.glob(os.path.join(d, l + '-cnt*.json')):
            for s in samples(f):
                for n, k in CYC + CNT:
                    tot[k] = tot.get(k, 0) + s['blocks'][0][fe[n]]
                tot['ptile'] = tot.get('ptile', 0) + s['blocks'][3][sc['FRAG_PTILES']]
                ms += (s['end'] - s['start']) / 1e6
        if l not in fps or not ms:
            print('%-12s no fps or no counters' % l)
            continue
        n = ms / 1000 * fps[l]
        v = {k: x / n for k, x in tot.items()}
        print('%-12s %6.2f ' % (l, fps[l]) + ' '.join('%6.2f' % (v[k] / 1e6) for _, k in CYC) +
              ' %6.2f ' % ((v['gpu'] - v['iter']) / 1e6) + ' '.join('%6.3f' % (v[k] / 1e3) for _, k in CNT) +
              ' %6.1f' % (v['ptile'] / 1e3))


main()
