import subprocess,numpy as np,sys
# frames where a large area changes for one frame only (lighting flips), judged on 12x12 blocks of mean colour
W,H,B=852,568,12
for v in sys.argv[1:]:
    p=subprocess.Popen(['ffmpeg','-v','quiet','-i',v,'-fps_mode','passthrough','-vf',f'scale={W//B}:{H//B}:flags=area','-f','rawvideo','-pix_fmt','rgb24','-'],stdout=subprocess.PIPE)
    n=(W//B)*(H//B)*3; fr=[]; idx=[]; k=-1
    while True:
        b=p.stdout.read(n)
        if len(b)<n: break
        k+=1; f=np.frombuffer(b,np.uint8).astype(np.int16).reshape(H//B,W//B,3)
        if fr and np.abs(f-fr[-1]).mean()<0.1: continue
        fr.append(f); idx.append(k)
    hits=[]
    for i in range(1,len(fr)-1):
        a,b,c=fr[i-1],fr[i],fr[i+1]
        d=np.minimum(np.abs(b-a),np.abs(b-c)); same=((b-a)*(b-c))>0
        m=((d*same).max(2)-np.abs(a-c).max(2)*1.5)>5
        if m.sum()>60: hits.append((idx[i],int(m.sum())))
    print(v,len(fr),'flips',len(hits),hits[:16],flush=True)
