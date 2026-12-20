# usage: python stillflip.py <video>...: one-frame changes while the picture stands still. Blocks of 12x12 pixels (at 852x568)
# where a frame differs from both neighbours and the neighbours agree; frames in camera motion (neighbours differ by more
# than 2.5 on average) are only counted, not judged, and hits next to other hits are dropped. flips.py judges them all.
import subprocess,sys,numpy as np
W,H=852//12,568//12
for v in sys.argv[1:]:
    p=subprocess.run(['ffmpeg','-v','quiet','-i',v,'-fps_mode','passthrough','-vf',f'scale={W}:{H}:flags=area','-f','rawvideo','-pix_fmt','rgb24','-'],capture_output=True).stdout
    a=np.frombuffer(p,np.uint8).reshape(-1,H,W,3).astype(np.int16)
    raw=np.nonzero(np.r_[True,np.abs(a[1:]-a[:-1]).mean((1,2,3))>=.1])[0]; a=a[raw] # screenrecord repeats frames
    l,c,r=a[:-2],a[1:-1],a[2:]
    d=(np.minimum(np.abs(c-l),np.abs(c-r))*((c-l)*(c-r)>0)).max(3); n=np.abs(l-r)
    s=((d>6)&(d>2.5*n.max(3))).sum((1,2)); n=n.mean((1,2,3)); q=np.pad(s,4)
    near=np.max([q[4+j:len(s)+4+j] for j in (-4,-3,-2,2,3,4)],0)
    hit=np.nonzero((s>=8)&(n<2.5)&(s>3*near))[0]
    print(v,'frames',len(a),'judged',int((n<2.5).sum()),'hits (frame, blocks)',[(int(raw[i+1]),int(s[i])) for i in hit])
