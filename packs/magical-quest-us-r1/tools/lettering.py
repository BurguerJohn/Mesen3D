"""Draw the high resolution storybook HUD atlas. Requires Pillow and the
Windows Georgia and Trebuchet fonts at build time only. No font files ship.
"""
from pathlib import Path
import math
import os
import struct
from PIL import Image, ImageDraw, ImageFont, ImageColor

ROOT=Path(__file__).resolve().parents[1]
FONTS=Path(os.environ.get('WINDIR','C:/Windows'))/'Fonts'
DARK='#211836'
INK='#442335'
CHOC='#843724'
COPPER='#c96c26'
GOLD='#ffb835'
LIME='#54f1de'
CREAM='#fff2a2'
WHITE='#fffee2'
BLUE='#232447'
PURPLE='#433661'

class Pen:
    def __init__(self,w,h,k=16):
        self.k=k
        self.im=Image.new('RGBA',(w*k,h*k))
        self.d=ImageDraw.Draw(self.im)
    def q(self,*vals):return tuple(round(v*self.k) for v in vals)
    def ellipse(self,x,y,w,h,fill,stroke=None,line=.38):
        self.d.ellipse(self.q(x-w,y-h,x+w,y+h),fill,stroke,round(line*self.k))
    def line(self,pts,color,size):
        self.d.line([self.q(x,y) for x,y in pts],fill=color,width=round(size*self.k),joint='curve')
    def box(self,x0,y0,x1,y1,r,fill,stroke=None,w=.3):
        self.d.rounded_rectangle(self.q(x0,y0,x1,y1),r*self.k,fill,stroke,round(w*self.k))
    def poly(self,pts,col):
        self.d.polygon([self.q(x,y) for x,y in pts],fill=col)
    def diamond(self,x,y,r,col):
        pts=[]
        for j in range(8):
            a=j*math.pi/4
            s=.31 if j%2 else 1
            pts.append((x+math.cos(a)*r*s*.78,y+math.sin(a)*r*s))
        self.poly(pts,col)
    def bead(self,x,y,r):
        self.ellipse(x,y+.13,r,r,CHOC,DARK,.22)
        self.ellipse(x,y,r*.89,r*.89,GOLD,COPPER,.19)
        self.ellipse(x-r*.19,y-r*.29,r*.53,r*.43,CREAM)
        self.ellipse(x-r*.27,y-r*.37,r*.25,r*.2,WHITE)
    def ribbon(self,x,y,w,h):
        self.box(x,y+.74,x+w,y+h+.74,h*.41,'#181733aa')
        self.box(x,y,x+w,y+h,h*.41,CHOC,DARK,.68)
        self.box(x+.69,y+.53,x+w-.71,y+h-1.28,h*.37,GOLD,CREAM,.48)
        self.box(x+1.36,y+1.47,x+w-1.36,y+h-1.77,h*.31,BLUE,INK,.52)
        self.box(x+1.99,y+2,x+w-1.99,y+h-2.17,h*.27,None,COPPER,.37)
    def medallion(self,x,y,r):
        for q,c,dy in [(1,DARK,.62),(.933,COPPER,.34),(.9,CREAM,-.04),(.84,GOLD,.05),
                       (.75,CHOC,.19),(.71,BLUE,.22),(.61,PURPLE,.35)]:
            self.ellipse(x,y+dy,r*q,r*q,c)
        self.diamond(x-.66*r,y-.66*r,.22*r,WHITE)
    def ears(self,x,y,s,col):
        for dx,dy,r in [(0,0,.78),(-.72,-.78,.48),(.72,-.78,.48)]:
            self.ellipse(x+dx*s,y+dy*s,r*s,r*s,col)
    def face(self,x,y,s):
        def e(a,b,w,h,c):
            self.ellipse(x+s*a,y+s*b,s*w,s*h,c)
        self.ears(x,y,s,DARK)
        for sign in (-1,1):
            e(.26*sign,-.12,.35,.54,'#ffd395')
            e(.43*sign,.19,.33,.32,'#ffd395')
        e(0,.36,.50,.41,'#ffcc88')
        for sign in (-1,1):
            e(.18*sign,-.12,.16,.32,WHITE)
            e(.16*sign,-.05,.092,.23,DARK)
        e(0,.32,.41,.32,DARK)
        e(0,.54,.20,.10,'#ff5042')
        e(0,.15,.59,.20,'#ffdf9e')
        e(0,.11,.23,.16,DARK)
        e(-.06,.044,.082,.034,WHITE)
    def type(self,label,x,y,w,h,colors=(WHITE,GOLD),outline=.56,face='georgiab.ttf'):
        # Lay out the glyph from its ink bounds, so ascenders stay aligned.
        font=ImageFont.truetype(str(FONTS/face),144)
        left,top,right,bottom=font.getbbox(label)
        height=max(1,bottom-top);width=max(1,right-left)
        factor=height/h
        stroke=round(outline*factor)
        def mask(sz):
            q=Image.new('L',(width+2*stroke,height+2*stroke))
            ImageDraw.Draw(q).text((stroke-left,stroke-top),label,fill=255,stroke_width=sz,font=font)
            return q.resize(self.q(w+2*outline,h+2*outline),Image.Resampling.LANCZOS)
        under=mask(stroke)
        pos=self.q(x-.5*w-outline,y-.5*h-outline)
        if outline:
            dark=Image.new('RGBA',under.size,DARK)
            self.im.paste(dark,(pos[0],pos[1]+int(outline*self.k*.92)),under)
            self.im.paste(dark,pos,under)
        ink=mask(0)
        fg=Image.new('RGBA',ink.size)
        c0=ImageColor.getrgb(colors[0]);c1=ImageColor.getrgb(colors[1])
        d=ImageDraw.Draw(fg)
        for j in range(fg.height):
            t=j/fg.height
            t=.35*t if t<.48 else .45+t*.55
            color=tuple(round(a*(1-t)+b*t) for a,b in zip(c0,c1))
            d.line((0,j,fg.width,j),fill=color)
        self.im.paste(fg,pos,ink)
    def finish(self):
        return self.im.resize((self.im.width//2,self.im.height//2),Image.Resampling.LANCZOS)

def heart(full):
    b=Pen(11,11)
    for s,dy,c in [(1.06,.64,DARK),(1,0,DARK),(.85,0,'#bc133d' if full else '#504262'),
                   (.68,-.46,'#ff2948' if full else '#685978')]:
        p=[]
        for j in range(81):
            t=j*math.pi/40
            x=16*math.sin(t)**3
            y=13*math.cos(t)-5*math.cos(t*2)-2*math.cos(t*3)-math.cos(4*t)
            p.append((5.5+x*s*.296,4.64+dy-y*.296*s))
        b.poly(p,c)
    b.ellipse(3.64,3.18,1.07,.74,'#fff0ad' if full else '#9586a0')
    return b

def art():
    tiles={}
    def tile(index,pen):tiles[index]=pen.finish()
    codes="0123456789ABCDEF"
    extra={0x13:"'",0x14:'!',0x15:'?',0x16:';',0x17:':',0x18:',',0x19:'.',0x1a:'"',0x1b:'(',0x1c:')',0x1e:'-',0x1f:'=',0x96:'x'}
    extra.update({k:chr(k) for k in range(65,91)})
    extra.update(dict(enumerate(codes)))
    for key,char in extra.items():
        b=Pen(11,12)
        w,h=6.54,7.64
        y=5.72
        if char in "'!.,;:":w=2.83
        if char in "'\"":h=3.06;y=3.32
        if char in '.,':h=2.76;y=8.2
        if char in '-=':h=1.6 if char=='-' else 3.26
        if char=='I':w=3.92
        if char=='1':w=4.53
        if char in '()':w=3.8
        if char=='x':w=5.5;h=5.4
        b.type(char,5.5,y,w,h,(WHITE,'#ffca5d') if key<10 else (WHITE,'#f4edcb'),.79,
               'trebucbd.ttf' if key>=10 else 'georgiab.ttf')
        tile(key,b)
    b=Pen(11,12);b.poly([(1,4),(10,4),(5.5,10)],GOLD);tile(0x21,b)
    for i,s in enumerate(['1P-SCORE','HI-SCORE']):
        b=Pen(57,14)
        b.type(s,28.5,6.29,52,7.35,(WHITE,'#45dacc'),.99,'georgiab.ttf')
        tile(160+i,b)
    b=Pen(39,27)
    b.ribbon(1.26,5,36.48,19.67)
    b.type('Time',19.5,5.74,20.92,6.19,(WHITE,GOLD),.9,'georgiaz.ttf')
    for x in (3.8,35.2):b.bead(x,9,1.95);b.bead(x,20.14,1.49)
    b.diamond(12.4,1.99,1.44,WHITE)
    tile(162,b)
    b=Pen(17,17)
    for r,c,y in [(7.63,DARK,8.72),(6.91,COPPER,8.62),(6.55,CREAM,8.15),(5.91,GOLD,8.42)]:
        b.ellipse(8.51,y,r,r,c)
    b.ears(8.56,9,4.11,CHOC)
    b.ears(8.56,9.43,3.54,DARK)
    b.diamond(4.52,3.12,2.43,WHITE)
    tile(163,b)
    b=Pen(22,21);b.face(11,12.09,8.46);tile(164,b)
    tile(165,heart(True));tile(166,heart(False))
    b=Pen(93,30)
    b.box(4,5,77,25,4,'#1f203a77')
    for j in range(3):
        x=3+j*21
        b.box(x,4.2,x+22.86,25.6,4,None,DARK,2.45)
        b.box(x+.62,4.74,x+22.19,24.89,3.71,None,COPPER,1.46)
        b.box(x+.6,4.34,x+22.13,24.5,3.61,None,CREAM,.69)
        for y in [5.36,24.18]:b.bead(x+1.16,y,2.08)
    b.medallion(76.48,14.54,13.53)
    for a in (.42,1.23,1.9,2.73,3.53,4.38,5.05,5.86):
        b.bead(76.48+10.79*math.cos(a),14.54+10.79*math.sin(a),1.01)
    b.face(76.48,16.16,7.35)
    b.diamond(85.34,6.66,2.94,WHITE)
    tile(167,b)
    b=Pen(147,104,12)
    b.box(1,2,146,103,9,'#19112988')
    b.box(1,1,146,101,9,COPPER,DARK,1.6)
    b.box(2.71,2.71,144.29,99.29,7,BLUE,'#ffd86b',1.36)
    b.box(4.57,4.59,142.35,97.46,6,BLUE,'#987144',.58)
    for i in (7,140):
        for j in (7,95):
            b.bead(i,j,3.16)
            b.diamond(i,j,2.05,WHITE)
    tile(168,b)
    return tiles

def main():
    tiles=art()
    atlas=Image.new('RGBA',(2048,1536))
    entries=[(0,0,0,0)]*256
    x=y=3;h=0
    for index,im in sorted(tiles.items(),key=lambda it:-it[1].height):
        w,dy=im.size
        if x+w+3>atlas.width:y+=h+6;x=3;h=0
        assert y+dy+3<=atlas.height
        atlas.paste(im,(x,y))
        entries[index]=(x,y,w,dy)
        x+=w+6;h=max(h,dy)
    atlas=atlas.crop((0,0,2048,y+h+2))
    with (ROOT/'assets'/'storybook.mqi').open('wb') as f:
        f.write(struct.pack('<8sII',b'MQTYPE01',*atlas.size))
        for rect in entries:f.write(struct.pack('<4H',*rect))
        f.write(atlas.tobytes())
    print('Storybook',len(tiles),'glyphs and ornaments',atlas.size)

if __name__=='__main__':main()
