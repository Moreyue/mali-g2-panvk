"""Command stream load/store time (LSU_ACTIVE) against the tiler iterator's idle part (ITER_TILER_ACTIVE -
TILER_ACTIVE), per 1000 triangles, over the TOTK rounds on disk (2.69 section 122). usage: python tools/analysis/lsuidle.py"""
import glob,re,json,os,sys,collections
import xml.etree.ElementTree as ET
ORDER=['GPU Front-end','Tiler','Memory System','Shader Core']
names={b.get('type'):{c.get('name'):int(c.get('index')) for c in b.findall('Counter')} for b in ET.parse('tools/references/libGPUCounters-2.5.0/Mali G2.xml').getroot().findall('CounterBlock')}
R='tools/work/lor-if104/sgtotk/'; rows=[]
for d in ('c259','c279','c280','c281','c283','c284','c285','c286','c289','c291','c292','c293','c297'):
    g=collections.defaultdict(list)
    for f in glob.glob(R+d+'/*-cnt*.json'): g[re.sub(r'-cnt\d*\.json','',os.path.basename(f))].append(f)
    for lab,fs in sorted(g.items()):
        a=collections.Counter()
        for f in fs:
            try: J=json.load(open(f))['samples']
            except Exception: continue
            for s in J:
                for bt,vals in zip(ORDER,s['blocks']):
                    for n,i in names[bt].items():
                        if i<len(vals) and n in('LSU_ACTIVE','ITER_TILER_ACTIVE','TILER_ACTIVE','TRIANGLES','GPU_ACTIVE','ATTR_ISSUE','PRIMASSY_POS_SHADER_WAIT','ITER_FRAG_ACTIVE','GPU_ITER_ACTIVE','ITER_COMP_ACTIVE'): a[n]+=vals[i]
        t=a['TRIANGLES']/1000
        if t: rows.append((d,lab,a['LSU_ACTIVE']/t,(a['ITER_TILER_ACTIVE']-a['TILER_ACTIVE'])/t,a['TILER_ACTIVE']/t,a['ATTR_ISSUE']/t,(a['ITER_TILER_ACTIVE']+a['ITER_FRAG_ACTIVE']+a['ITER_COMP_ACTIVE']-a['GPU_ITER_ACTIVE'])/t,a['GPU_ACTIVE']/t))
print('per 1000 tri: chain round LSU idle(ITER_TILER-TILER) TILER ATTR overlap GPU_ACTIVE')
for r in rows: print('%s %-4s %6.0f %6.0f %6.0f %6.0f %6.0f %7.0f'%r)
