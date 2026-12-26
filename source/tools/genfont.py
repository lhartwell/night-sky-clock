# Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
# SPDX-License-Identifier: GPL-3.0-only
import os; os.chdir(os.path.dirname(os.path.abspath(__file__)))  # so the paths below work from anywhere
from PIL import Image,ImageDraw,ImageFont
import numpy as np,math
D='/usr/share/fonts/opentype/inter/'
CH={i:chr(i) for i in range(32,127)};CH[127]='°';CH[1]='★';CH[2]='·';CH[3]='→';CH[4]='–'
F=[('f13','Inter-Medium.otf',13,None),('f15','Inter-Medium.otf',15,None),('f15b','Inter-SemiBold.otf',15,None),('f18b','Inter-SemiBold.otf',18,None),('f24b','InterDisplay-SemiBold.otf',24,None),('f36','InterDisplay-Medium.otf',36,'0123456789-–°: FC%'),('f50','InterDisplay-Medium.otf',50,'0123456789-°:%'),('f74','InterDisplay-Medium.otf',74,'0123456789:-')]
o=open('../main/core/fonts.h','w');o.write('// Inter typeface, SIL Open Font License 1.1\n#include <stdint.h>\nstruct Glyph{uint32_t offset;uint8_t w,h;int8_t x,y;uint8_t advance4;};struct Font{const uint8_t*bits;const Glyph*glyphs;uint8_t ascent,height;};\n')
for n,f,s,sub in F:
    ft=ImageFont.truetype(D+f,s);a,d=ft.getmetrics();bits=bytearray();gl=[]
    for c in range(128):
        ch=CH.get(c)
        if ch is None or(sub and ch not in sub): gl.append((0,0,0,0,0,0));continue
        im=Image.new('L',(s*2+8,s*2+8));ImageDraw.Draw(im).text((8,8),ch,font=ft,fill=255)
        bb=im.getbbox();adv=ft.getlength(ch)
        if n in('f74',) and ch.isdigit(): adv=max(ft.getlength(q) for q in '0123456789')
        off=len(bits)
        if bb:
            A=np.array(im.crop(bb));dx=0
            if n=='f74' and ch.isdigit(): dx=round((adv-ft.getlength(ch))/2)
            bits+=A.tobytes();gl.append((off,bb[2]-bb[0],bb[3]-bb[1],bb[0]-8+dx,bb[1]-8,min(255,round(adv*4))))
        else: gl.append((off,0,0,0,0,round(adv*4)))
    o.write('static const uint8_t %s_b[]={%s};\nstatic const Glyph %s_g[]={%s};\nstatic const Font %s={%s_b,%s_g,%d,%d};\n'%(n,','.join(map(str,bits)),n,','.join('{%d,%d,%d,%d,%d,%d}'%g for g in gl),n,n,n,a,a+d))
# moon albedo map (orthographic near side, original procedural drawing from approximate mare positions)
N=128;rng=np.random.default_rng(7);y,x=np.mgrid[0:N,0:N];X=(x+.5)/N*2-1;Y=1-(y+.5)/N*2
alb=np.full((N,N),214.)
def blob(lon,lat,rx,ry,dk,soft=.35):
    global alb
    cx=math.cos(math.radians(lat))*math.sin(math.radians(lon));cy=math.sin(math.radians(lat))
    rx=math.sin(math.radians(rx))*max(.25,math.cos(math.radians(lon)));ry=math.sin(math.radians(ry))
    r=np.sqrt(((X-cx)/rx)**2+((Y-cy)/ry)**2)+noise*.28
    alb-=dk*np.clip((1+soft-r)/(2*soft),0,1)
def nz(k):
    a=Image.fromarray(rng.random((k,k)).astype('f')).resize((N,N),Image.BICUBIC);return np.array(a)*2-1
noise=nz(9)*.6+nz(20)*.4
for b in[(-16,33,19,17,62),(18,28,11,10,68),(31,9,13,12,70),(59,17,7,8,72),(51,-8,11,14,58),(34,-15,6,6,58),(-57,18,17,26,52),(-43,-3,16,14,44),(-17,-21,12,10,46),(-39,-24,7,7,64),(-23,-10,9,7,40),(0,56,34,4,34),(-31,57,6,5,30),(3,13,6,5,40),(4,2,6,4,30),(-10,10,7,5,24)]:blob(*b)
def spot(lon,lat,r,a):
    global alb
    cx=math.cos(math.radians(lat))*math.sin(math.radians(lon));cy=math.sin(math.radians(lat));alb+=a*np.exp(-((X-cx)**2+(Y-cy)**2)/r**2)
spot(-11,-43,.05,60);spot(-20,10,.045,55);spot(-38,8,.03,45);spot(-47,24,.025,50)
cx=math.cos(math.radians(43))*math.sin(math.radians(-11));cy=-math.sin(math.radians(43));an=np.arctan2(Y-cy,X-cx);rr=np.hypot(X-cx,Y-cy)
alb+=16*np.exp(-rr/.45)*np.clip(np.cos(an*7+1)+np.cos(an*11),0,2)
alb+=noise*5+nz(50)*6
lat=Y; alb-=0
alb*=(0.80+0.20*np.sqrt(np.clip(1-X*X-Y*Y,0,1)))
A=np.clip(alb,0,255).astype(int).ravel()
o.write('static const uint8_t MOON[%d]={%s};\n#define MOONN %d\n'%(N*N,','.join(map(str,A)),N))
