"""Tiler iterator idle time (ITER_TILER_ACTIVE - TILER_ACTIVE) per frame and per draw, with the counters around it.
ITER_TILER_JOB_COMPLETED counts draws, not render passes (2.69 section 123).
usage: python tools/analysis/tileridle.py <dir under tools/work/lor-if104/sgtotk> label=fps ..."""
import glob, json, collections, sys
import xml.etree.ElementTree as ET
ORDER = ['GPU Front-end', 'Tiler', 'Memory System', 'Shader Core']
blk = {b.get('type'): {c.get('name'): int(c.get('index')) for c in b.findall('Counter')}
       for b in ET.parse('tools/references/libGPUCounters-2.5.0/Mali G2.xml').getroot().findall('CounterBlock')}

def load(pat):
    a = collections.Counter()
    for f in glob.glob(pat):
        for s in json.load(open(f))['samples']:
            a['_t'] += (s['end'] - s['start']) / 1e9
            for bt, v in zip(ORDER, s['blocks']):
                for n, i in blk[bt].items():
                    if i < len(v): a[n] += v[i]
    return a

if __name__ == '__main__':
    d = 'tools/work/lor-if104/sgtotk/' + sys.argv[1]
    print('per frame       idle_k tiler_k  gpu_k  tri_k  draws nonDVS_k VARwarp POSwarp POSwait_k VARstall_k idle/draw')
    for x in sys.argv[2:]:
        lab, fps = x.split('='); a = load('%s/%s-cnt*.json' % (d, lab))
        if not a['_t']: continue
        n = a['_t'] * float(fps); idle = a['ITER_TILER_ACTIVE'] - a['TILER_ACTIVE']
        print('%-14s %7.0f %7.0f %6.0f %6.0f %6.0f %8.2f %7.0f %7.0f %9.0f %10.1f %9.0f' % (
            lab, idle / n / 1e3, a['TILER_ACTIVE'] / n / 1e3, a['GPU_ACTIVE'] / n / 1e3, a['TRIANGLES'] / n / 1e3,
            a['ITER_TILER_JOB_COMPLETED'] / n, (a['PRIM_VISIBLE'] - a['PRIM_VISIBLE_DVS']) / n / 1e3,
            a['VAR_SHADER_WARPS'] / n, a['POS_SHADER_WARPS'] / n, a['PRIMASSY_POS_SHADER_WAIT'] / n / 1e3,
            a['VAR_SHADER_STALL'] / n / 1e3, idle / max(a['ITER_TILER_JOB_COMPLETED'], 1)))
