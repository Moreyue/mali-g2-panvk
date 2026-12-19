"""Storage buffers each stage reads and writes, over a directory of SPIR-V modules (2.69 section 132).
usage: python tools/analysis/bufuse.py tools/work/lor-if104/sgtotk/spv"""
import struct,sys,collections,glob,os
MODEL={0:'VS',4:'FS',5:'CS'}
res=collections.defaultdict(lambda: collections.defaultdict(lambda:[0,0,0])); n=collections.Counter(); bda=collections.Counter(); wr=collections.Counter(); imgw=collections.Counter(); texs=collections.Counter()
per=[]
for f in sorted(glob.glob(sys.argv[1]+'/*.spv')):
    d=open(f,'rb').read()
    if len(d)<20 or struct.unpack('<I',d[:4])[0]!=0x07230203: continue
    w=struct.unpack('<%dI'%(len(d)//4),d[:len(d)//4*4]); i=5
    dec=collections.defaultdict(dict); ptr={}; var={}; root={}; stage=None; blockt=set(); R=collections.Counter(); W=collections.Counter(); b=False; iw=0; tx=0; tptr={}
    while i<len(w):
        op=w[i]&0xffff; l=w[i]>>16
        if l==0: break
        a=w[i+1:i+l]
        if op==15: stage=MODEL.get(a[0],str(a[0]))
        elif op==71: dec[a[0]][a[1]]=a[2] if len(a)>2 else 1
        elif op==32: tptr[a[0]]=(a[1],a[2])
        elif op==59: var[a[1]]=(a[2],a[0])
        elif op in(65,66,67,70): root[a[1]]=root.get(a[2],a[2])
        elif op==83: root[a[1]]=root.get(a[2],a[2])
        elif op==61: R[root.get(a[2],a[2])]+=1
        elif op==62: W[root.get(a[0],a[0])]+=1
        elif 227<=op<=242 and op!=228:
            p=a[2]; R[root.get(p,p)]+=1
            if op!=227: W[root.get(p,p)]+=1
        elif op==228: W[root.get(a[0],a[0])]+=1
        elif op==4448 or op==120 : b=True
        elif op==99: iw+=1
        elif 87<=op<=98: tx+=1
        if op==17 and a[0]==5347: b=True
        i+=l
    n[stage]+=1; bda[stage]+=b; imgw[stage]+=iw>0; texs[stage]+=tx>0
    u={}
    for v,(sc,t) in var.items():
        blk=dec.get(tptr.get(t,(0,0))[1],{})
        ssbo= sc==12 or (sc==2 and 3 in blk)
        if not ssbo: continue
        k=(dec[v].get(34),dec[v].get(33)); r,x=R[v]>0,W[v]>0
        if not r and not x: continue
        c=res[stage][k]; c[0]+=1; c[1]+=r; c[2]+=x; u[k]=(r,x)
    wr[stage]+=any(x for r,x in u.values()); per.append((os.path.basename(f),stage,u))
print('modules',dict(n)); print('phys ptr',dict(bda)); print('writes ssbo',dict(wr),'image write',dict(imgw),'samples/fetches',dict(texs))
for s in res:
    print(s); 
    for k,c in sorted(res[s].items(),key=lambda x:-x[1][0])[:30]: print('   set %s binding %s: modules %d read %d write %d'%(k+tuple(c)))
