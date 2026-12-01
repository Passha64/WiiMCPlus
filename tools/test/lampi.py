# one-frame flashes in a recording: a frame unlike both its neighbours
# while the neighbours are alike
import subprocess, sys, numpy as np
f=sys.argv[1]; W,H=320,240
p=subprocess.Popen(['ffmpeg','-v','error','-i',f,'-vf',f'scale={W}:{H}','-f','rawvideo','-pix_fmt','gray','-'],stdout=subprocess.PIPE)
fr=[]
while True:
    b=p.stdout.read(W*H)
    if len(b)<W*H: break
    fr.append(np.frombuffer(b,np.uint8).reshape(H,W).astype(np.int16))
print(len(fr),'frames')
for i in range(1,len(fr)-1):
    a,b,c=fr[i-1],fr[i],fr[i+1]
    dab=np.abs(a-b); dbc=np.abs(b-c); dac=np.abs(a-c)
    # cells of 16x16
    def cells(d): return d.reshape(H//16,16,W//16,16).mean(axis=(1,3))
    m=np.minimum(cells(dab),cells(dbc))-cells(dac)
    if m.max()>15:
        r,cc=np.unravel_index(m.argmax(),m.shape)
        print('frame %d (%.2fs) cell y%d x%d score %.1f'%(i,i/60,r*16*2,cc*16*2,m.max()))
