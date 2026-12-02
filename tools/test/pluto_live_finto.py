# Pluto TV fake live list for the bench (scenari pluto-finto-*): run before the test,
# it rewrites /srv/prove-extra/pluto-finto/live.m3u8 every second (pieces p0..p6 made
# with ffmpeg: programme 426x240 video 0x100 table 0x1000, adverts 1024x576 video 0x102
# table 0x100, times from 1.4 s in every piece). User 01/12.
import time, os
D='/srv/prove-extra/pluto-finto'
pat=['p0.ts','p1.ts','p3.ts','p2.ts','p4.ts','p5.ts','p6.ts','p0.ts','p3.ts','p1.ts']
t0=time.time()
while True:
    seq=int((time.time()-t0)/5)
    lines=['#EXTM3U','#EXT-X-VERSION:3','#EXT-X-TARGETDURATION:5','#EXT-X-MEDIA-SEQUENCE:%d'%seq]
    for i in range(seq,seq+5):
        if i>seq: lines.append('#EXT-X-DISCONTINUITY')
        lines+=['#EXTINF:5.0,',pat[i%len(pat)]]
    tmp=D+'/live.tmp'; open(tmp,'w').write('\n'.join(lines)+'\n'); os.replace(tmp,D+'/live.m3u8')
    time.sleep(1)
