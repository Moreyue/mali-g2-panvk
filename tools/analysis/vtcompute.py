"""Vendor VT ring (chain290 capture, local data in tools/work/vsnap290): the compute job before the draws of
each tiling pass, its group count against the number of draws. usage: python tools/analysis/vtcompute.py"""
import gzip,re,collections,struct,sys
import os; os.chdir('tools/work/vsnap290'); sys.path.insert(0,'.'); import jobs as J
def lines(fn):
    try:
        for l in gzip.open(fn+'.txt.gz','rt',errors='replace'): yield l.rstrip()
    except EOFError: return
def R(l): return {int(a):int(b,16) for a,b in re.findall(r'r(\d+)=([0-9a-f]+)',l)}
P=[]; cur=None
for l in lines('ring-vt-head'):
    if '[regs@RUN_COMPUTE' in l: cur=[R(l),[]]; P.append(cur)
    elif '[regs@RUN_IDVS' in l and cur: cur[1].append(R(l))
    elif 'FINISH_TILING' in l and 'regs@' not in l: cur=None
q=lambda r,n:r.get(n,0)|r.get(n+1,0)<<32
if __name__=='__main__':
    c=collections.Counter((p[0].get(37),len(p[1])) for p in P); print(sorted(c.items()))
    for p in P[:60]:
        if len(p[1])<3: continue
        r=p[0]; print('groups',r.get(37),'draws',len(p[1]),'srt',hex(q(r,6)),'spd',hex(q(r,22)),'tsd',hex(q(r,30)))
        for d in p[1][:5]: print('   fau',[hex(q(d,n)) for n in (8,10,12,14)],'srt',[hex(q(d,n)) for n in (0,2,4)])
        for nm,a,n in (('srt',q(r,6)&~63,64),('spd',q(r,22)&~31,64)):
            b=J.rd(a,n); print('   ',nm,b.hex(' ',8) if b else b)
        if P.index(p)>24: break
