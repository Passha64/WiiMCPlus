import sys
from PIL import Image, ImageDraw, ImageFont
P='/home/claude/prove/'
B='/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'; R='/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
f_t=ImageFont.truetype(B,20); f_n=ImageFont.truetype(B,15); f_l=ImageFont.truetype(B,17); f_s=ImageFont.truetype(R,15); f_h=ImageFont.truetype(B,26)
screens=[
 ('A  Elenco + Ordina per','cl-ordina/foto/01-ordina.png',[(1,30,455),(2,40,24),(3,380,68),(4,60,410),(6,22,80),(7,600,74),(8,300,372),(5,450,160),(15,597,300),(18,620,44)]),
 ('B  Impostazioni','tema-classic-impostazioni/foto/02-generale.png',[(5,450,145),(6,135,157),(16,230,458),(15,597,250)]),
 ('C  Lettore','cl-lettore-senza-coda-lista/foto/01-senza-coda-ultima.png',[(11,175,352),(10,296,352),(15,300,300),(7,548,97)]),
 ('D  Tastiera','cl-schermate-secondarie/foto/04-tastiera-a.png',[(12,158,171),(13,40,145),(14,520,55),(10,30,410)]),
 ('E  Impostazioni di rete','cl-schermate-secondarie/foto/02-rete.png',[(10,30,370),(17,100,128),(16,240,454)]),
 ('F  Finestra di attesa','cl-attesa/foto/01-attesa.png',[(9,150,330),(3,566,250)]),
 ('G  Mini-lettore','cl-caricamento/foto/02-caricamento-2.png',[(8,330,420),(5,420,189)]),
 ('H  Barra del video','cl-barra-video/foto/01-barra.png',[(8,60,320),(10,170,408),(11,66,408),(15,330,362)]),
]
legend=[
 (1,'Sfondo','immagine del WiiMC originale','#1a1630ff'),
 (2,'Scheda dell\'area attiva','areaOn  #6a2c8a  38%','#6a2c8a60'),
 (3,'Linee: sotto la barra, bordo finestre','barLine / popupLine  #9c86e8','#9c86e8ff'),
 (4,'Righe dell\'elenco','row / rowAlt  nero 16%','#0000002a'),
 (5,'Riga scelta','selection #6a2c8a 38%, bordo bianco 82%','#6a2c8a60'),
 (6,'Testi','text #ffffff, secondario text2 #d8d0f0','#ffffffff'),
 (7,'Pillole (A–Z, 1/2, Coda)','track nero 50%, bordo bianco 82%','#00000080'),
 (8,'Pannelli: finestre di scelta, mini-lettore, barra video','panel  nero 94%','#000000f0'),
 (9,'Messaggi e attesa','popup  nero 88%','#000000e0'),
 (10,'Pulsanti finestre e pulsante principale','button #08060e 94%, bordo bianco 82%','#08060ef0'),
 (11,'Pulsanti tondi del lettore','roundButton  #08060e  75%','#08060ec0'),
 (12,'Tasti','key  nero 38%','#00000060'),
 (13,'Tasto puntato','keyOn  #6a2c8a  91%','#6a2c8ae8'),
 (14,'Campo di testo','field  nero 56%','#00000090'),
 (15,'Barre di avanzamento e scorrimento','track nero 50%, pieno fill #ffffff','#ffffffff'),
 (16,'Barra in basso (Indietro)','bottomBar  #6a2c8a','#6a2c8aff'),
 (17,'Accento (titoletti come "DLNA")','accent  #dcd4f4','#dcd4f4ff'),
 (18,'Logo','originale, "+" oro  #ffc845','#ffc845ff'),
]
TW,TH=640,480; G=12; LAB=30
W=3*TW+4*G+640; H=60+3*(TH+LAB+G)+G
img=Image.new('RGB',(W,H),(30,30,34)); d=ImageDraw.Draw(img)
d.text((G,14),'WiiMC Classic — tavola 1: stato attuale (fix484). Dimmi i numeri da cambiare.',font=f_h,fill='white')
def marker(dr,n,x,y):
    r=14; dr.ellipse((x-r,y-r,x+r,y+r),fill=(255,212,0),outline=(0,0,0),width=2)
    t=str(n); w=dr.textlength(t,font=f_n); dr.text((x-w/2,y-9),t,font=f_n,fill='black')
for i,(title,path,ms) in enumerate(screens):
    cx=G+(i%3)*(TW+G); cy=60+(i//3)*(TH+LAB+G)
    d.text((cx,cy+4),title,font=f_t,fill='white')
    sc=Image.open(P+path).convert('RGB'); img.paste(sc,(cx,cy+LAB))
    for n,x,y in ms: marker(d,n,cx+x,cy+LAB+y)
# legend in the 9th cell and the right column
lx=G+3*(TW+G)+G//2; ly=60; 
d.text((lx,ly+4),'Legenda (nome nel theme.xml, colore)',font=f_t,fill='white'); ly+=40
bg=(0x1a,0x16,0x30)
step=(H-ly-G)//len(legend)
for n,name,val,col in legend:
    marker(d,n,lx+14,ly+18)
    c=[int(col[i:i+2],16) for i in (1,3,5,7)]; a=c[3]/255
    sw=tuple(int(c[k]*a+bg[k]*(1-a)) for k in range(3))
    d.rectangle((lx+36,ly+4,lx+70,ly+34),fill=sw,outline=(160,160,170))
    d.text((lx+82,ly),name,font=f_l,fill='white'); d.text((lx+82,ly+21),val,font=f_s,fill=(200,200,210))
    ly+=step
img.save(sys.argv[1])
