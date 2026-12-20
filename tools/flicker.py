"""Find one-frame flicker in a game recording: places where a frame differs from the one before and the one after while
those two agree. Works with a moving camera too (there the neighbours differ more than the middle frame does).

usage: python tools/flicker.py <video> [out dir] [top n]
Prints the worst frames with the block they are in; with an out dir, writes before/frame/after crops of each.
"""
import subprocess,sys,json,os,numpy as np
v=sys.argv[1]; out=sys.argv[2] if len(sys.argv)>2 else None; top=int(sys.argv[3]) if len(sys.argv)>3 else 12
W,H=852,568; B=12
p=subprocess.Popen(['ffmpeg','-v','error','-i',v,'-fps_mode','passthrough','-vf',f'scale={W}:{H}:flags=area','-f','rawvideo','-pix_fmt','rgb24','-'],stdout=subprocess.PIPE)
fr=[]; idx=[]; n=0; last=None
def rd():
    b=p.stdout.read(W*H*3)
    return np.frombuffer(b,np.uint8).reshape(H,W,3) if len(b)==W*H*3 else None
hits=[]; win=[]; tot=0; lum=[]
while True:
    f=rd()
    if f is None: break
    n+=1; g=f.astype(np.int16)
    if win and np.abs(g-win[-1][1]).mean()<0.15: continue      # the same picture shown again
    win.append((n-1,g)); lum.append((n-1,float(g.mean())))
    if len(win)<3: continue
    a,b,c=win[-3][1],win[-2][1],win[-1][1]
    d=np.minimum(np.abs(b-a),np.abs(b-c)).max(2)-np.abs(a-c).max(2)*1.5
    same=((b-a)*(b-c)).max(2)>0
    d=np.where(same,np.maximum(d,0),0)[:H//B*B,:W//B*B]
    bl=d.reshape(H//B,B,W//B,B).mean((1,3))
    y,x=np.unravel_index(bl.argmax(),bl.shape)
    hits.append((float(bl.max()),win[-2][0],int(x*B),int(y*B),int((bl>6).sum())))
    win=win[-2:]
print(f'{v}: {n} frames, {len(lum)} different, mean flicker block {np.mean([h[0] for h in hits]):.2f}, frames with a block > 12: {sum(h[0]>12 for h in hits)}, > 25: {sum(h[0]>25 for h in hits)}')
# dark frames
l=np.array([x for _,x in lum])
for i in range(5,len(l)-5):
    m=np.median(np.r_[l[i-5:i],l[i+1:i+6]])
    if l[i]<m*0.9 or l[i]>m*1.1: print('  brightness jump at frame',lum[i][0],round(l[i],1),'against',round(m,1))
hits.sort(reverse=True); sel=[]
for h in hits:
    if all(abs(h[1]-s[1])>3 for s in sel): sel.append(h)
    if len(sel)>=top: break
for h in sel: print('  block %.1f frame %d at %d,%d (of %dx%d), %d blocks'%(h[0],h[1],h[2],h[3],W,H,h[4]))
if out:
    os.makedirs(out,exist_ok=True); base=os.path.splitext(os.path.basename(v))[0]
    for k,h in enumerate(sel):
        f0=max(h[1]-2,0)
        subprocess.run(['ffmpeg','-v','error','-y','-i',v,'-vf',f"select='between(n,{f0},{h[1]+2})',scale={W}:{H},crop=300:240:{min(max(h[2]-144,0),W-300)}:{min(max(h[3]-114,0),H-240)},tile=5x1",'-frames:v','1','-fps_mode','passthrough',f'{out}/{base}-{k:02d}-f{h[1]}.png'])
