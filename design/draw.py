import sys
from pathlib import Path
from math import sin
import re
from PIL import Image, ImageDraw, ImageFont, ImageColor

out = Path(__file__).resolve().parent
fonts = Path.home()/'AppData/Local/Temp/opencode/vitaswap-font'
menu = (out.parent/'app/menu.h').read_text()
items = re.findall(r'{ "([^"]+)", "([^"]+)" }', menu)
results = re.findall(r'"(Last restore: [^"]+)"', menu)
assert len(items)==6
light='--light' in sys.argv
if light:
    out=out/'light'
    out.mkdir(exist_ok=True)
ink, mint, gold = '#092D45','#62E8CF','#FFD266'
white, paper, dim = '#FFFFFF','#081927','#B0C7D8'
body, focus, error = '#EFF7FC','#104953','#FF958C'
S = 4
def pts(p): return tuple(round(v*S) for v in p)
def canvas(w,h,c):
    global im,d
    im=Image.new('RGBA',pts((w,h)),c)
    d=ImageDraw.Draw(im)
def box(x,y,w,h,r,c):
    d.rounded_rectangle(pts((x,y,x+w,y+h)),r*S,c)
def dot(x,y,r,c):
    d.ellipse(pts((x-r,y-r,x+r,y+r)),c)
def line(p,w,c):
    d.line(pts(p),c,round(S*w),joint='curve')
    for x,y in (p[:2],p[-2:]): dot(x,y,w/2,c)
def poly(p,c): d.polygon(pts(p),c)
def bitmap(): return im.resize((im.width//S,im.height//S),Image.Resampling.LANCZOS)
def export(name,size):
    file=out/(name+'.png')
    bitmap().convert('RGB').quantize(256).save(file,bits=8)
    assert file.read_bytes()[24:26]==b'\x08\x03' and Image.open(file).size==size
def bubbles(x,y,g,r,c,spot):
    for j,n in enumerate((3,4,3)):
        for i in range(n):
            dot(x+(i-(n-1)/2)*g,y+(j-1)*g,r,spot if (i,j)==(2,1) else c)
def sea(w,h,base,amp,colors):
    for i,c in enumerate(colors):
        edge=[v for x in range(-2,w+3,2) for v in (x,base+amp*(i*.57+sin(5*x/w+i*.95)))]
        poly(edge+[w,h,0,h],c)
def emblem(x,y,k):
    bubbles(x,y,13*k,5*k,white,gold)
    for a,c in ((1,mint),(-1,gold)):
        # One rising current and its half-turn.
        p=[v for i in range(81) for t in [i/80] for v in
           (x+a*k*(-40+9*t+46*t*t),y+a*k*(6-99*t+59*t*t))]
        line(p,11*k,c)
        poly([v for u,b in [(9,-52),(35,-29),(4,-19)] for v in (x+a*k*u,y+a*k*b)],c)
canvas(128,128,'#105875')
sea(128,128,48,24,['#0B4764','#083854',ink])
emblem(64,64,1)
export('icon0',(128,128))
canvas(840,500,'#103B57')
sea(840,500,360,65,['#124C65','#105D70','#0E7180','#10848A'])
for x,y,r in [(539,80,6),(575,49,11),(702,330,17),(746,279,8),(775,214,5),(125,412,8),(158,385,4)]:
    dot(x,y,r,'#276179')
    dot(x-0.25*r,y-0.35*r,r*.19,'#508196')
export('bg',(840,500))
def handheld(x,y,k,slim):
    def panel(w,h,r,c,dy=0):
        box(x-w*k/2,y+(dy-h/2)*k,w*k,h*k,r*k,c)
    def button(u,v,r,c):
        dot(x+u*k,y+v*k,r*k,c)
    shell=white if slim else '#141B26'
    trim='#7893A4' if slim else '#C7D4DF'
    key='#43586B' if slim else '#D2DDE5'
    panel(196,94 if slim else 98,45 if slim else 37,trim)
    if not slim: panel(192,93,35,'#6F8394',1)
    panel(192 if slim else 188,90 if slim else 88,43 if slim else 33,shell,-1)
    panel(124,78,11,'#DDE7EF' if slim else '#060B13',-1)
    panel(114,66,4,'#050C16',-1)
    panel(110,62,2,'#103E59',-1)
    bubbles(x,y-k,k*17,k*6.4,white,gold)
    button(60,-33,3,trim)
    button(60,-33,1.7,'#0B263A')
    for a in (-1,1):
        button(72*a,12,9.4,trim)
        button(72*a,12,7.6,'#344456' if slim else '#090F19')
        button(72*a,12,5,'#5D7182' if slim else '#344151')
        for u in (85,89):
            for v in (5,9,13): button(u*a,v,1,trim)
        if a==-1:
            box(x-89*k,y-17*k,23*k,7*k,2*k,key)
            box(x-81*k,y-25*k,7*k,23*k,2*k,key)
        else:
            for u,v in [(0,-9),(0,9),(-9,0),(9,0)]: button(77+u,v-14,4.6,key)
    for u in (-66,63,76):
        if slim: button(u,30,4.6,key)
        else: box(x+(u-5)*k,y+27*k,10*k,4*k,2*k,key)
for slim,name in enumerate(('fat','slim')):
    canvas(208,104,(0,0,0,0))
    handheld(104,52,1,slim)
    bitmap().save(out/(name+'.png'))
canvas(280,158,'#0F526F')
sea(280,158,104,20,['#0E6780','#0A7884','#109093'])
handheld(72,55,.48,False)
handheld(208,55,.48,True)
for a,c in [(1,mint),(-1,gold)]:
    line([v for i in range(61) for t in [i/60] for v in
          (140+a*(100*t-50),55+a*(-42-56*t*(1-t))*.78)],6,c)
    line([v for x,y in [(34,-38),(50,-42),(45,-57)] for v in (140+a*x,55+a*y*.78)],6,c)
export('startup',(280,158))
if light:
    paper,body,dim,focus,error='#F2F9F9',ink,'#405E70',mint,'#A32638'
accent='#086373' if light else mint
icons=[]
for n,name in enumerate(['restore','save','undo','report_icon']):
    canvas(40,40,(0,0,0,0))
    def stroke(*p): line(p,3.4,accent)
    if n==0:
        stroke(12,13,8,13,4,17,4,30,8,34,32,34,36,30,36,17,32,13,28,13)
        stroke(20,4,20,26)
        stroke(13,19,20,26,27,19)
        dot(9,24,1.8,accent); dot(31,24,1.8,accent)
    if n==1:
        stroke(13,8,7,8,7,35,33,35,33,14,27,8)
        stroke(20,26,20,4)
        stroke(13,11,20,4,27,11)
    if n==2:
        stroke(5,6,5,17,16,17)
        d.arc(pts((5,6,34,35)),198,501,accent,14)
        dot(9,30,1.7,accent)
    if n==3:
        stroke(8,4,25,4,33,12,33,36,8,36,8,4)
        stroke(24,5,24,13,32,13)
        stroke(15,20,26,20); stroke(15,27,23,27)
    pic=bitmap()
    assert pic.getchannel('A').getextrema()==(0,255)
    pic.save(out/(name+'.png'))
    icons.append(pic)

def text(x,y,s,size=24,c=body,bold=False,anchor='lm'):
    font=ImageFont.truetype(str(fonts/('MPLUSRounded1c-'+('Bold' if bold else 'Medium')+'.ttf')),size*S)
    assert d.textbbox(pts((x,y)),s,font,anchor=anchor)[2]<=im.width
    d.text(pts((x,y)),s,c,font,anchor=anchor)
def header(title):
    canvas(960,544,paper)
    box(0,0,960,94,0,ink)
    text(46,44,title,36,white,True)
    emblem(873,47,.68)
def check(x,y,fail=False):
    dot(x,y,13,error if fail else accent)
    if fail:
        line((x,y-7,x,y+1),3,paper); dot(x,y+6,1.6,paper)
    else: line((x-6,y,x-2,y+4,x+6,y-5),2.8,paper)
def selection(y,h):
    box(28,y-h,904,2*h,18,mint)
    box(31,y-h+3,898,2*h-6,15,focus)
    line((882,y-10,892,y,882,y+10),4,ink if light else mint)
def footer(*pairs):
    box(0,480,960,64,0,'#DDEEEE' if light else '#10293B')
    for x,key,label in pairs:
        if key in ('start','select'):
            width=84 if key=='start' else 98
            box(x,496,width,32,16,body)
            text(x+width/2,510,key.upper(),20,paper,True,'mm')
            x+=width+12
        else:
            dot(x+16,512,16,body)
            if key=='cross':
                for a in (-1,1): line((x+10,512-6*a,x+22,512+6*a),3,paper)
            else:
                dot(x+16,512,9,paper); dot(x+16,512,6,body)
            x+=44
        text(x,510,label,20,body,True)
def screen(name):
    assert im.size==pts((960,544))
    bitmap().convert('RGB').save(out/(name+'.png'))
for fail in (False,True):
    header('VitaSwap')
    check(60,125,fail)
    text(86,123,results[-1 if fail else 0],24,error if fail else accent,True)
    for i,(name,desc) in enumerate(items[:4]):
        y=193+78*i
        if i==(3 if fail else 0):
            selection(y,38)
        elif i and i-1!=(3 if fail else 0): box(112,y-40,790,1,0,'#C6DCDD' if light else '#254155')
        im.alpha_composite(icons[i].resize(pts((40,40))),pts((50,y-20)))
        text(112,y-17,name,24,body,True)
        text(112,y+13,desc,20,body if i==(3 if fail else 0) else dim)
    footer((46,'cross','Select'),(210,'start','Exit'),(734,'select','Theme'))
    screen('menu_failed' if fail else 'menu')
header(items[3][0])
text(48,143,'Which console is this?')
for i,(name,_) in enumerate(items[4:]):
    desc=('Fat','Slim')[i]
    y=240+i*136
    if i: box(28,y-62,904,124,18,white if light else '#10293B')
    else: selection(y,62)
    handheld(154,y,1,i)
    text(288,y-18,name,24,body,True); text(288,y+16,desc,20,dim if i else body)
footer((46,'cross','Select'),(210,'start','Exit'))
screen('consoles')
header(items[0][0])
for i,s in enumerate(['102 icons in place, 7 folders, 8 pages','0 not in the saved layout, put at the end',
                      '0 in the saved layout, not on this console','6 duplicate icons removed (no game is deleted)']):
    text(48,144+i*46,s,24,body,i==0)
box(28,333,904,114,18,'#FFF0C8' if light else '#392F20')
text(48,366,'The console restarts to apply it. The first time, a small plugin',24,ink if light else gold)
text(48,406,'is added to ur0:tai/config.txt.',24,ink if light else gold)
footer((46,'cross','Apply and restart'),(342,'circle','Cancel'))
screen('confirm')
header(items[3][0])
dot(480,208,60,mint)
line((454,208,472,226,507,189),10,ink)
text(480,308,'Saved',36,accent,True,'mm')
text(480,375,'ux0:data/vitaswap/report_PCH-1000_2026-12-31_11-26-36.txt',24,body,False,'mm')
footer((46,'start','Exit'))
screen('report')

sheet=Image.new('RGB',(1520,1560),'#CFDFE3' if light else '#040F18')
def place(name,x,y,w=None,mask=None):
    pic=Image.open(out/(name+'.png')).convert('RGBA')
    if w: pic=pic.resize((w,round(pic.height*w/pic.width)),Image.Resampling.LANCZOS)
    sheet.paste(pic,(x,y),mask if mask else pic)
canvas(128,128,(0,0,0,0)); dot(64,64,64,white)
place('icon0',562,56,mask=bitmap())
place('startup',740,41)
place('bg',784,1107,700)
for i,name in enumerate(['restore','save','undo','report_icon']):
    pic=icons[i]; sheet.paste(pic,(1100+i*100,100),pic)
canvas(460,158,ink)
text(230,77,'VitaSwap   /   0.1',36,white,True,'mm')
sheet.paste(bitmap(),(36,41))
for i,name in enumerate(['menu','menu_failed','consoles','confirm','report']):
    place(name,36+748*(i%2),234+442*(i//2),700)
sheet.save(out/'overview.png')
