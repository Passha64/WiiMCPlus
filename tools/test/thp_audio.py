#!/usr/bin/env python3
"""The sound of a THP decoded in Python, to check the player against it:
    python3 thp_audio.py file.thp out.wav
Packet: channel size, samples, two coefficient tables, two histories (80
bytes, also in a mono file, whose channel size is 0), then each channel."""
import struct, sys, wave
def s16(v): return v-65536 if v>32767 else v
d=open(sys.argv[1],'rb').read()
comp=struct.unpack('>I',d[0x20:0x24])[0]
first=struct.unpack('>I',d[0x28:0x2c])[0]; n=struct.unpack('>I',d[0x14:0x18])[0]
ncomp=struct.unpack('>I',d[comp:comp+4])[0]; ty=list(d[comp+4:comp+4+ncomp])
p=comp+4+16; ch=rate=0
for t in ty:
    if t==0: p+=8+(4 if struct.unpack('>I',d[4:8])[0]==0x11000 else 0)
    elif t==1: ch,rate=struct.unpack('>II',d[p:p+8]); p+=12+(4 if struct.unpack('>I',d[4:8])[0]==0x11000 else 0)
out=[[] for _ in range(ch)]; hist=None
pos=first; size=struct.unpack('>I',d[0x18:0x1c])[0]
for i in range(n):
    nx,pr,img,aud=struct.unpack('>IIII',d[pos:pos+16])
    a=pos+16+img
    chsize,ns=struct.unpack('>II',d[a:a+8])
    if ch==1: chsize=aud-80
    tab=[[s16(x) for x in struct.unpack('>16H',d[a+8+32*c:a+40+32*c])] for c in range(2)]
    h=[list(struct.unpack('>2h',d[a+72+4*c:a+76+4*c])) for c in range(2)]
    if hist is None: hist=h
    for c in range(ch):
        cp=a+80+c*chsize; s1,s2=hist[c]; k=0
        while k<ns:
            b=d[cp]; idx=(b>>4)&7; ex=b&15; f1,f2=tab[c][2*idx],tab[c][2*idx+1]
            for j in range(14):
                if k>=ns: break
                bb=d[cp+1+j//2]; nib=(bb>>4) if j%2==0 else (bb&15)
                if nib>7: nib-=16
                v=((s1*f1+s2*f2)>>11)+(nib<<ex); v=max(-32768,min(32767,v))
                out[c].append(v); s2=s1; s1=v; k+=1
            cp+=8
        hist[c]=[s1,s2]
    pos+=size; size=nx
w=wave.open(sys.argv[2],'wb'); w.setnchannels(ch); w.setsampwidth(2); w.setframerate(rate)
w.writeframes(b''.join(struct.pack('<'+'h'*ch,*[out[c][i] for c in range(ch)]) for i in range(min(len(o) for o in out))))
print(ch,rate,len(out[0]))
