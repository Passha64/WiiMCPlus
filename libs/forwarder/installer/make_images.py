#!/usr/bin/env python3
"""
make_images.py - the "Wii nera" pictures of the channel (1.1.0, drafts
approved by the user on 26/11):

  installer/background.png button.png button_over.png box.png logo.png
            throbber.png icon.png   the installer (make_installer.py puts
                                    them into Tantric's installer) and its
                                    Homebrew Channel icon
  hbc/icon.png                      WiiMC+ in the Homebrew Channel
  source/images/background*.png     the channel's loading screen: black
                                    with the logo where WiiMC+'s start-up
                                    screen shows it (LOGO_Y 200, menu_bootscreen.cpp);
                                    _wide is squeezed to 3/4 (16:9: the
                                    picture is stretched, WiiMC+ draws 854 wide)

The PNGs are written RGBA (the installer does not read palettes) with the
smallest filter/compression found, so they fit in the room of the old ones.
Needs Python 3, Pillow and numpy.
"""
import os
import struct
import zlib

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
SRC = os.path.join(ROOT, 'source') + '/'
FONT = SRC + 'fonts/font.ttf'
BG = (0x1e, 0x20, 0x24); BAR = (0x2a, 0x2d, 0x32); STRIP = (0x15, 0x17, 0x1a)   # theme Wii nera
AZ = (0x34, 0xbd, 0xef); SEL = (0x1f, 0x6f, 0x93); RING = (0x8f, 0xdc, 0xfa); TRACK = (0x50, 0x55, 0x5d)
S = 4   # shapes drawn 4 times larger, then reduced


def logo_full():
    """The start-up logo: WII white + MC+ (244x48)."""
    a = Image.open(SRC + 'images/look_logo_wii.png').convert('RGBA')
    a.alpha_composite(Image.open(SRC + 'images/look_logo_mcplus.png').convert('RGBA'))
    return a


LOGO = logo_full()

# ---------------------------------------------------------------- PNG, small and RGBA
def chunk(t,d): return struct.pack('>I',len(d))+t+d+struct.pack('>I',zlib.crc32(t+d)&0xffffffff)
def paeth(a,b,c):
    p=a+b-c; pa=abs(p-a); pb=abs(p-b); pc=abs(p-c)
    return np.where((pa<=pb)&(pa<=pc),a,np.where(pb<=pc,b,c))
def encode(im):
    a=np.asarray(im.convert('RGBA')).astype(np.int16); h,w,_=a.shape; bpp=4
    best=None
    for mode in ('fixed0','fixed1','fixed2','fixed4','heur'):
        raw=bytearray(); prev=np.zeros(w*4,np.int16)
        for y in range(h):
            row=a[y].reshape(-1); left=np.concatenate([np.zeros(bpp,np.int16),row[:-bpp]]); ul=np.concatenate([np.zeros(bpp,np.int16),prev[:-bpp]])
            cands={0:row,1:row-left,2:row-prev,3:row-((left+prev)//2),4:row-paeth(left,prev,ul)}
            if mode=='heur': f=min(cands,key=lambda k:np.abs(((cands[k]+128)%256)-128).sum())
            else: f=int(mode[-1])
            raw.append(f); raw+=bytes((cands[f]%256).astype(np.uint8)); prev=row
        for lvl in (9,):
            c=zlib.compressobj(9,zlib.DEFLATED,15,9,zlib.Z_DEFAULT_STRATEGY); z=c.compress(bytes(raw))+c.flush()
            c2=zlib.compressobj(9,zlib.DEFLATED,15,9,zlib.Z_FILTERED); z2=c2.compress(bytes(raw))+c2.flush()
            z=min(z,z2,key=len)
            if best is None or len(z)<len(best): best=z
    return b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w,h,8,6,0,0,0))+chunk(b'IDAT',best)+chunk(b'IEND',b'')

def rrect(size, r, fill, border=None, bw=2):
    w,h=size; im=Image.new('RGBA',(w*S,h*S),(0,0,0,0)); d=ImageDraw.Draw(im)
    if border: d.rounded_rectangle([0,0,w*S-1,h*S-1],r*S,fill=border); d.rounded_rectangle([bw*S,bw*S,w*S-1-bw*S,h*S-1-bw*S],(r-bw)*S,fill=fill)
    else: d.rounded_rectangle([0,0,w*S-1,h*S-1],r*S,fill=fill)
    return im.resize(size,Image.LANCZOS)
def background():
    H,W=480,640; yy,xx=np.mgrid[0:H,0:W].astype(np.float32)
    a=np.zeros((H,W,3),np.float32)+BG
    g=np.exp(-(((xx-320)/330)**2+((yy-150)/210)**2))     # bagliore azzurro come il banner
    a+=g[...,None]*np.array([10,46,66])
    v=(1-0.40*(((xx-320)/320)**2+((yy-240)/300)**2)).clip(0.5,1)
    a*=v[...,None]
    a[(np.arange(H)%4)==2]*=0.93   # righe del CRT appena accennate
    return Image.fromarray(a.clip(0,255).astype(np.uint8)).convert('RGBA')
def button(over):
    return rrect((232,44),22, SEL+(255,) if over else BAR+(255,), RING+(255,) if over else TRACK+(255,), 2)
def box():
    return rrect((556,244),24,STRIP+(236,),(0x3a,0x3f,0x46,255),2)
def throbber():
    n=48*S; im=Image.new('RGBA',(n,n),(0,0,0,0)); d=ImageDraw.Draw(im)
    d.ellipse([6*S,6*S,n-6*S,n-6*S],outline=TRACK+(255,),width=5*S)
    for k in range(60):   # arco azzurro con la coda che sfuma
        a0=-90+k*2; c=tuple(int(TRACK[i]+(AZ[i]-TRACK[i])*k/59) for i in range(3))
        d.arc([6*S,6*S,n-6*S,n-6*S],a0,a0+3,fill=c+(255,),width=5*S)
    return im.resize((48,48),Image.LANCZOS)
def small_logo(w,h):
    bb=LOGO.getbbox(); l=LOGO.crop(bb); s=min(w/l.width,h/l.height); l=l.resize((round(l.width*s),round(l.height*s)),Image.LANCZOS)
    out=Image.new('RGBA',(w,h),(0,0,0,0)); out.alpha_composite(l,((w-l.width)//2,(h-l.height)//2)); return out
def hbc_icon(sub=None):
    im=rrect((128,48),10,BG+(255,),(0x3a,0x3f,0x46,255),1)
    if sub:
        im.alpha_composite(small_logo(108,24),(10,5))
        d=ImageDraw.Draw(im); d.text((64,38),sub,font=ImageFont.truetype(FONT,10),fill=AZ+(255,),anchor='mm')
    else: im.alpha_composite(small_logo(112,30),(8,9))
    return im
def loading(wide):
    im=Image.new('RGBA',(640,480),(0,0,0,255)); l=LOGO
    if wide: l=l.resize((round(l.width*0.75),l.height),Image.LANCZOS)
    im.alpha_composite(l,(320-l.width//2,200-l.height//2)); return im


def save(im, path):
    data = encode(im)
    open(path, 'wb').write(data)
    print(f'{os.path.relpath(path, ROOT)}: {len(data)} bytes')


def main():
    for name, im in (('background', background()), ('button', button(False)), ('button_over', button(True)),
                     ('box', box()), ('logo', small_logo(152, 32)), ('throbber', throbber()),
                     ('icon', hbc_icon('CHANNEL INSTALLER'))):
        save(im, os.path.join(HERE, name + '.png'))
    save(hbc_icon(), os.path.join(ROOT, 'hbc', 'icon.png'))
    img = os.path.join(ROOT, 'libs', 'forwarder', 'source', 'images')
    save(loading(False).convert('RGB').convert('RGBA'), os.path.join(img, 'background.png'))
    save(loading(True), os.path.join(img, 'background_wide.png'))


if __name__ == '__main__':
    main()
