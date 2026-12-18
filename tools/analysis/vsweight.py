"""Vertex shaders weighted by the vertices of a PANVK_G2_VS_PROFILE round (chain295): static instructions of the
position part, how many depend only on uniforms (uniops.py). usage: python tools/analysis/vsweight.py <prof dir>"""
import sys
prof=sys.argv[1]; sys.argv=['x']; sys.path.insert(0,'tools/analysis')
exec(open('tools/analysis/uniops.py').read().split("if __name__")[0])
d=Path(prof); dumps=[];cur=None
for line in open(sorted((d/'panvk-fsprof').glob('vs-*.txt'))[0]):
    v=line.split()
    if v[0]=='T': cur=(int(v[1]),{}); dumps.append(cur)
    else: cur[1][v[0]]=[int(x) for x in v[1:]]
b=dumps[-1]; a=min(dumps,key=lambda x:abs(x[0]-(b[0]-20000))); print('window ms',b[0]-a[0],'shaders',len(b[1]))
rows=[]
for h,x in b[1].items():
    y=a[1].get(h,[0]*6); dr,ve=x[3]-y[3],x[4]-y[4]
    if dr<=0: continue
    p=d/'panvk-bin'/('0-%s.bin'%h)
    if not p.exists(): print('no bin',h,dr,ve); continue
    w=V.program(str(p)); n,l=analyse_cfg(w); T=text(w)
    # position half: up to the second test of the output mask
    m=[k for k,t in enumerate(T) if 'u232' in t[4]]; cut=m[1] if len(m)>1 else n
    pu=[o for k,o in l if k<cut]; br=sum(1 for t in T[:cut] if t[3].startswith('BRANCH')); bk=sum(1 for t in T[:cut] if t[3].startswith('BRANCH') and 'offset=-' in t[4])
    rows.append((ve,dr,h,n,cut,len(pu),sum(1 for o in pu if LD.match(o)),br,bk,sum(1 for t in T[:cut] if t[3].startswith('LD_PKA')),sum(1 for t in T[:cut] if t[3].startswith(('STORE','ATOM')))))
TV=sum(r[0] for r in rows); TD=sum(r[1] for r in rows); I=sum(r[0]*r[4] for r in rows); U=sum(r[0]*r[5] for r in rows); UL=sum(r[0]*r[6] for r in rows)
fr=b[0]-a[0]; print('verts/s %.2fM draws/s %.0f mean position instr %.0f uniform %.1f (%.1f%%) of which loads %.2f'%(TV/fr/1e3,TD/fr*1e3,I/TV,U/TV,100*U/I,UL/TV))
print('  share  draws hash       n  pos uni(ld) br(loops) ldpka st')
for r in sorted(rows,key=lambda r:-r[0]*r[4])[:24]: print('%5.1f%% %6d %s %4d %4d %3d(%d) %3d(%d) %3d %3d  verts %.1f%%'%(100*r[0]*r[4]/I,r[1],r[2],r[3],r[4],r[5],r[6],r[7],r[8],r[9],r[10],100*r[0]/TV))
F=fr/1e3*22.53
print('per frame (k, static, loops once): vertices %.0f  LD_PKA %.0f  stores %.0f'%(TV/F/1e3,sum(r[0]*r[9] for r in rows)/F/1e3,sum(r[0]*r[10] for r in rows)/F/1e3))
for r in sorted(rows,key=lambda r:-r[0]*r[9])[:8]: print('  %s LD_PKA %.0fk (%d x %.0fk vertices)'%(r[2],r[0]*r[9]/F/1e3,r[9],r[0]/F/1e3))
