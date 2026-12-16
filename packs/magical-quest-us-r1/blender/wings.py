"""The tree-dwelling bat in the yellow flight suit, and its smaller flock."""
from atelier import *

skin='f6ae79'
snout='ffcb8c'
umber='7a382b'
fabric='ffca25'
shadow='cb6b12'
coffee='562336'
whites='fff7da'

def leather(b):
    # A flexible membrane, double-scalloped trailing edge, and raised fingers.
    def point(u,v):
        sweep=sin(u*pi)
        z=2.5+11.5*sweep-5*u
        trail=-6.2-6*u+4.52*abs(sin(2*pi*u))**.56
        return V((u*15+v*2.96,1+u*4-4.2*sweep*sin(pi*v),lerp(z,trail,v)))
    def dye(u,v):
        return mix('e0c4df','765984',.18+.63*v-.17*cos(u*tau*2))
    b.surface(24,8,point,dye,VELVET,False,wind=lambda u,v:.31*u*v)
    for j in (0,1):
        b.tube([point(i/24,j) for i in range(25)],(1.09,.47)[j],('f8e4da','59384e')[j],SATIN,7)
    for i in (0,.5,1):
        b.tube([point(i,k/8) for k in range(9)],lambda t:.96-.53*t,'f3d6d1',SATIN,7)
    b.ball(point(.5,0),1.56,'fff1cd',SATIN,9,6)

def head(b,mini=False):
    # The cap wraps over the ears. Both lenses are raised so the eyes can be
    # read from the side while the bat turns to face the player.
    b.ball((0,.22,.39),(8.67,7.16,8.86),fabric,SATIN,20,13)
    b.ball((0,-2.21,.79),(7.95,6.35,7.55),'22132b',VELVET,22,14)
    b.ball((0,-.47,5.24),(8.55,6.76,4.93),'119fb9',SATIN,20,9)
    b.ball((0,-3,2),(8.06,5.4,5.7),'23172d',INK,20,12)
    for s in (-1,1):
        b.ball((s*7.82,-1.07,1.03),(1.58,3.84,4.62),shadow,SATIN,14,9)
        b.ball((s*8.84,-1.19,1.05),(1.02,2.51,3.1),fabric,SATIN,13,9)
        lens=V((s*3.67,-7.28,5.79))
        R=rz(15*s)@ry(35*s)@rx(5)
        b.ball(lens,(3.92,1.42,2.99),'43384d',METAL,18,11,R)
        b.hoop(lens,(3.55,2.8),.54,'c0b1a0',METAL,15,6,R@rx(90))
        b.ball(lens-R@Y*.67,(3.16,1.26,2.42),'597093',GLOSS,18,10,R)
        b.ball(lens+R@V((-.94,-1.8,.6)),(.68,.22,1.52),'e4fcff',LIT,9,7,R@ry(12))
        p=V((s*2.84,-8.66,1.94))
        b.ball(p,(2.73,1.54,2.93),whites,EYE,22,14,ry(s*16))
        b.ball(p+V((-.51*s,-1.51,-.19)),(1.17,.64,1.77),coffee,INK,13,8,ry(s*15))
        b.ball(p+V((-.37*s,-2.06,.62)),.37,'fffeea',LIT,8,6)
        b.curve([(s*.47,-9.53,2.72),(s*2.44,-10.26,3.57),(s*5.61,-8.74,4.59)],
                lambda t:.72-.26*t,'311526',INK,8)
        b.ball((s*5.43,-5.78,-2.15),(3.67,3.96,3.11),skin,SATIN,16,9)
    # Swept red forelock.
    for i in (-1,0,1):
        b.curve([(i*2.9,-1,7.5),(i*3.21,-2,10.55),(i*4.05,-.61,12.35-abs(i)*1.27),
                 (i*5.24-1.3,2.5,12.57-abs(i)*1.73)],
                lambda t:.07+1.97*(1-t**1.6),'db4a22',VELVET,9)
    # Long top lip and a red, polished nose.
    b.ball((0,-9.22,-.27),(8.31,5.95,1.85),skin,SATIN,26,14)
    b.ball((0,-12.44,-.22),(6.72,3.78,1.76),snout,SATIN,28,14)
    b.ball((0,-14.68,1.24),(2.46,2.31,1.48),'ea1827',GLOSS,18,11)
    b.ball((-.83,-16.56,1.78),(.93,.35,.39),'ffe0cb',LIT,10,6)
    for s in (-1,1):
        b.lathe((s*3.71,-15.78,-1.84),[(-3.21,0,0,-s*.24,-.46),(-1.62,.69,.66,0,-.45),(-.37,1.15),(1.01,.84),(1.4,0)],
                'fff6df',EYE,11)
    if mini:jaw(b,False)

def jaw(b,wide=False):
    dz=-3.71 if wide else 0
    b.lathe((0,0,dz),[(-12.64,0,0,0,-6.11),(-12.07,4.12,3.75,0,-6.31),
            (-10.42,6.53,5.59,0,-6.94),(-8.29,8.37,6.54,0,-7.46),
            (-6.76,8.83,6.9,0,-7.67),(-5.31,8.91,6.87,0,-7.71),
            (-4.28,8.79,5.67,0,-7.47),(-3.09,7.57,4.21,0,-7.29),(-2.08,0,0,0,-6)],
            lambda u,v:mix('cd6741','ffcc98',.46+.46*max(-sin(u*tau),0)),SATIN,32)
    top=[(0,-15.92,-1.66),(3.71,-15.55,-1.68),(6.47,-14.06,-1.53),
         (7.9,-11.47,-1.01),(8.62,-8.51,-.79)]
    lower=[(0,-15.13,-7.33+dz),(3.19,-14.79,-6.98+dz),(6.11,-13.36,-5.82+dz*.86),
           (7.84,-11.52,-3.49+dz*.52),(8.62,-8.51,-.79)]
    up,down=smile_band(b,top,lower,.53,'2b0c22')
    b.tube(down,lambda t:.06+.29*sin(pi*t),umber,INK,8)
    b.ball((0,-15.36,-6.22+dz),(3.86,.74,1.03),'fb606f',SATIN,23,11)
    for s in (-1,1):
        b.curve([(s*7.54,-11.13,-.62),(s*8.32,-9.84,-.18),(s*9.04,-8.18,-.64)],
                lambda t:.18+.19*sin(pi*t),umber,INK,8)
        b.lathe((s*5.29,-14.36,-5.84+dz*.84),[(-.49,0),(-.24,1.04),(.62,.9),(2.34,0)],'fff9db',EYE,14)
        b.curve([(s*.17,-14.49,-8.47+dz),(s*1.63,-14.58,-8.14+dz),(s*3.28,-13.66,-8.34+dz)],
                .14,'d47a4a',SATIN,8)

def hand(b):
    b.ball((0,0,0),(3.38,3.17,3.08),skin,SATIN,15,9)
    for i in (-1,0,1):
        b.ball((i*1.65,-1.27,-.87),(1.4,2.09,2.06),snout,SATIN,15,10)
    b.ball((-2.25,-1.67,1.01),(1.58,1.8,1.56),skin,SATIN,12,8)
    for s in (-1,1):
        b.curve([(s*.83,-3.01,-.19),(s*.83,-3.18,-1.24),(s*.83,-2.97,-2.01)],
                lambda t:.039+.11*sin(t*pi),umber,INK,7)
    b.hoop((0,0,2.49),2.48,.99,'ffbe26',GOLD,22,9)

def foot(b):
    b.ball((0,.44,2),(2.75,2.26,3.1),fabric,SATIN,12,9)
    b.ball((.68,-1.42,-.42),(3.47,4.87,1.75),skin,SATIN,14,8)
    for i in (-1,0,1):
        b.lathe((i*1.78+.68,-5.56,-.58),[(-1.78,0),(-.75,.92),(1,1.17),(2.38,0)],'ffead5',SATIN,9,rx(-87))
def make(lib):
    b=Brush(lib,'Nightwing')
    b.ball((0,1.44,-.61),(12.14,9.33,12.29),skin,VELVET,24,15)
    b.ball((0,-1.69,-2.17),(11.23,8.57,9.81),snout,VELVET,22,13)
    b.ball((0,1,-7.93),(11.71,9.82,6.48),fabric,SATIN,22,12)
    b.hoop((0,1,-6.72),(11.65,9.38),.84,'ffe76a',SATIN,24,7)
    for s in (-1,1):
        b.curve([(s*5.56,6.41,5),(s*8.77,.44,10.06),(s*9.34,-5.83,4.86),
                 (s*6.27,-8.95,-6.68)],lambda t:1.63-.24*t,fabric,SATIN,10,steps=8)
        b.ball((s*6.25,-9.11,-6.62),(1.81,1.17,2.27),'54445d',METAL,14,8)
        b.ball((s*6.29,-10.14,-6.51),(1.29,.81,1.67),'fff092',GOLD,12,7)
    b.joint(1,'Cap, eyes and muzzle')
    head(b)
    b.joint(2,'Grin');jaw(b)
    b.joint(3,'Surprised');jaw(b,True)
    for j in range(2):
        side=('Left','Right')[j]
        b.joint(4+j,side+' wing');leather(b)
        b.joint(6+j,side+' fist');hand(b)
        b.joint(8+j,side+' shoe');foot(b)
        for k,r,hue in [(10,2.41,skin),(12,2.13,skin),(14,2.25,fabric),(16,1.94,fabric)]:
            b.joint(k+j,side+[' upper arm',' forearm',' thigh',' shin'][(k-10)//2])
            b.ball((0,0,.5),(r,r,.62),hue,SATIN,11,8,shape=.84)
    b=Brush(lib,'Pip')
    head(b,True)
    for j in range(2):
        b.joint(j+1);leather(b)
        b.joint(j+3);foot(b)
