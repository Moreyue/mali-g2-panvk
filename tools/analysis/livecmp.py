"""One picture, one live setting (PANVK_G2_LIVE) switched back and forth: period and whole-GPU counters per frame.
usage: python tools/analysis/livecmp.py <dir with the files livecmp.dev.sh packed>"""
import sys; DIR = sys.argv[1]
import re,os,collections,numpy as np,statistics as st,xml.etree.ElementTree as ET
B={'GPU Front-end':0,'Tiler':1,'Memory System':2,'Shader Core':3}; N={}
for b in ET.parse(__file__.replace('\\','/').rsplit('/',1)[0]+'/../references/libGPUCounters-2.5.0/Mali G2.xml').getroot().findall('CounterBlock'):
    k=B.get(b.get('type'))
    if k is not None:
        for c in b.findall('Counter'): N[c.get('name')]=2+k*128+int(c.get('index'))
who={};done={};mk=[]
for l in open(DIR+'/fence',errors='replace'):
    m=re.match(r'\s*(.+)-(\d+)\s+\[(\d+)\] \S+ (\d+\.\d+): (\w+): (.*)',l)
    if not m: continue
    t=float(m[4])*1e3; q=re.search(r'live (\S+)',m[6])
    if m[5]=='tracing_mark_write' and q: mk.append((t,q[1])); continue
    q=re.search(r'timeline=0-(\d+)_\d+-(\d+)-kcpu.*seqno=(\d+)',m[6])
    if not q: continue
    k=(q[1],q[2],int(q[3]))
    if m[5].endswith('init'): who[k]=(m[1].strip(),t)
    else: done[k]=t
c=collections.Counter(k[0] for k,w in who.items() if w[0]=='game'); g=c.most_common(1)[0][0]
D=sorted(done[k] for k in done if k in who and k[0]==g and done[k]-who[k][1]>3)
fr=[]
for t in D:
    if fr and t-fr[-1]<5: fr[-1]=t
    else: fr.append(t)
R=collections.defaultdict(lambda: collections.defaultdict(list)); cnt=collections.Counter()
for (a,v),(b,e) in zip(mk,mk[1:]):
    if v=='end': continue
    r=cnt[v]; cnt[v]+=1
    f=[x for x in fr if a<=x<=b]
    d=np.fromfile(DIR+'/%d.%s'%(r,v),dtype='<u8'); d=d[:len(d)//514*514].reshape(-1,514).astype(float)
    if len(d)<3 or len(f)<5: continue
    P=(f[-1]-f[0])/(len(f)-1); W=(d[-1,1]-d[0,0])/1e6; n=W/P; s=d.sum(0); G=lambda x:s[N[x]]
    clk=G('GPU_ACTIVE')/1e3
    X=R[v]; X['period ms'].append(P); X['GPU_ACTIVE Mcyc'].append(clk/n/1e3)
    X['avg MHz while window']. append(clk/W)
    for x in ('GPU_ITER_ACTIVE','ITER_FRAG_ACTIVE','ITER_TILER_ACTIVE','ITER_COMP_ACTIVE','MCU_ACTIVE'):
        if x in N: X[x+' Mcyc'].append(G(x)/n/1e6)
    X['ext read MB'].append(G('L2_EXT_READ_BEATS')*32/n/1e6); X['ext write MB'].append(G('L2_EXT_WRITE_BEATS')*32/n/1e6)
    X['frag threads M'].append(G('FRAG_SHADER_THREADS')/n/1e6 if 'FRAG_SHADER_THREADS' in N else 0)
vs=list(R); print('%-26s'%'per frame'+''.join('%18s'%v for v in vs))
for x in R[vs[0]]: print('%-26s'%x+''.join('%11.2f ±%-5.2f'%(st.mean(R[v][x]),st.stdev(R[v][x])/len(R[v][x])**.5 if len(R[v][x])>1 else 0) for v in vs))
