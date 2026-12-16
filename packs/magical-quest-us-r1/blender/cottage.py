"""The magician's thatched cottage. The open front preserves the ROM sightlines."""
from atelier import *
import random
from garden import blossom,leaf

DARK='4c2630'
OAK='9b4f30'
HONEY='c67a43'
PINE='e4a15a'
TRIM='72352a'
BRASS='fbb83c'
PAPER='ffe4ab'
LAPIS='2d4c82'
SHADE='272042'
RIM='c67c31'

def star(b,p,r,mat=GOLD,c=BRASS,R=I):
    for i in range(5):
        A=R@ry(72*i)
        b.ball(V(p)+A@Z*r*.41,(r*.31,r*.22,r*.59),c,mat,8,5,A,1.4)

def bottle(b,p,h,c):
    A=diag(h,h,h)
    b.lathe(p,[(0,0),(.01,.2),(.06,.24),(.27,.32),(.45,.28),
              (.64,.112),(.8,.11),(.82,.146),(.85,.14),(.86,0)],
            lambda u,v:mix(c,'ffd881',.28*v),GLOSS,12,A)
    b.lathe(p,[(.84,0),(.86,.094),(.96,.12),(.985,.09),(.99,0)],'bf7a3d',WOOD,10,A)
    b.hoop(V(p)+Z*(h*.71),h*.12,.032*h,BRASS,GOLD,11,5)
    b.ball(V(p)+V((-.11,-.256,.4))*h,(h*.08,.03*h,.12*h),'fff0b9',LIT,9,5,ry(16))

def book(b,p,width,height,color,lean=0):
    A=ry(lean)
    p=V(p)+A@Z*height*.5
    b.box(p,(width,10,height),.78,color,SATIN,A,n=2)
    for z in (-.37,.37):
        b.box(p+A@V((0,-5,z*height)),(width*.95,.65,.77),.28,BRASS,GOLD,A,n=2)
    b.box(p+A@V((0,-5,0)),(width*.52,.45,height*.31),.18,mix(color,'331e32',.41),SATIN,A,n=1)

def lantern(lib):
    b=Brush(lib,'Honey lamp')
    b.curve([(0,4,7),(0,2,13),(0,0,14),(0,-2,11),(0,-2,8)],.73,RIM,METAL,7)
    b.lathe((0,-2,0),[(-12,0),(-11,1.67),(-8,1.71),(-7,4.5),(-6,5),(-5.5,4.61),
                    (1,3.6),(6,5.46),(7,5.66),(8,3.21),(10,1.48),(11,0)],RIM,GOLD,8)
    b.lathe((0,-2,0),[(-6,0),(-5.5,4.76),(4.78,5.05),(6.2,4.98),(6.3,0)],
        lambda u,v:mix('ff8b25','fff99b',sm(v*2.2)),LIT,8)
    for j in range(5):
        A=rz(j*72+27)
        b.tube([V((0,-2,0))+A@V((0,4.97,z)) for z in (-5.7,5.86)],.49,'a96025',GOLD,6)
    for z in [-5.94,6.34]:b.hoop((0,-2,z),5.43,.73,'f7ac40',GOLD,10,6)

def frame(lib):
    b=Brush(lib,'Bay window')
    for sign in (-1,1):
        x=sign*34
        b.box((x,0,0),(5.1,7,51),1.15,TRIM,WOOD)
        b.box((x,-3.3,0),(1.51,1.24,44),.54,HONEY,WOOD)
        b.box((0,0,sign*23),(73,7.3,5.44),.94,OAK,WOOD)
        b.box((0,-3.61,sign*23),(65,1.28,1.56),.54,PINE,WOOD)
    b.box((0,0,0),(2.92,5.1,45),.62,OAK,WOOD)
    b.box((0,0,4),(67,3,2.26),.68,OAK,WOOD)
    b.box((0,-2,-25.34),(79,12,3.6),1.12,HONEY,WOOD)
    for sign in (-1,1):
        b.box((sign*24,-2,-28.4),(6,9,5),1.04,OAK,WOOD)
        b.ball((sign*24,-2,-30.6),(3.3,3.7,3.12),OAK,WOOD,10,7)
        # Blue velvet drapes, gathered with gold cords.
        def panel(u,v):
            gather=1-sm((v-.08)/.34)*.49
            k=sin(u*tau*3)*1.11
            return (sign*(36-(4+13*u)*gather),-5.1+k-v*1.29,23.59-40.36*v-2*sin(pi*u))
        b.surface(22,10,panel,lambda u,v:mix('2a2958','386697',.51+.44*sin(u*tau*3+.5)),VELVET,
            False,wind=lambda u,v:.31*v)
        for v in (.915,.975):
            b.tube([V(panel(j/21,v))-Y*.56 for j in range(22)],.47,BRASS,GOLD,5)
        b.hoop((sign*30.9,-5.9,-5.74),(6.44,2.14),.93,BRASS,GOLD,14,6)
        star(b,(sign*26,-8.21,-8.66),2.76)
    b.tube([(-40,-4,27.11),(40,-4,27.11)],1.04,BRASS,GOLD,9)
    for sign in (-1,1):b.ball((sign*40,-4,27.11),1.94,BRASS,GOLD,10,7)

def clock(lib):
    b=Brush(lib,'Midnight clock')
    b.box((0,-1,-4),(28,12,47),3.2,TRIM,WOOD)
    b.box((0,-7,-13),(18.18,3,24),1.34,SHADE,MATTE)
    b.box((0,-3,-28),(34,15,5),1.34,'bd6835',WOOD)
    b.ball((0,-3,8),(17,6,19),'774230',WOOD,18,11)
    b.ball((0,-7.15,8),(14,2.71,14),'ffe5a8',SATIN,24,13)
    b.hoop((0,-8.94,8),13.11,1.24,BRASS,GOLD,24,7,rx(90))
    b.hoop((0,-9.6,8),10.84,.35,OAK,WOOD,24,5,rx(90))
    for j in range(12):
        A=ry(30*j)
        b.ball(V((0,-10,8))+A@Z*9.44,(.6,.35,1.08 if j%3 else 1.61),TRIM,INK,7,4,A)
    for a,l in [(-53,5.8),(29,7.84)]:
        b.tube([(0,-10.11,8),V((0,-10.24,8))+ry(a)@Z*l],.71,SHADE,INK,7)
    b.ball((0,-10.6,8),1.35,BRASS,GOLD,10,6)
    star(b,(0,-6.11,26.42),4.61)
    for s in (-1,1):
        b.box((s*11.69,-8,-13),(2.81,2,23),.74,OAK,WOOD)
        b.ball((s*11,-2,-31.14),2.32,BRASS,GOLD,10,6)
    b=Brush(lib,'Pendulum')
    b.tube([(0,0,0),(0,0,-16)],.74,BRASS,GOLD,8)
    b.ball((0,0,-15),(4.07,1.72,4.7),BRASS,GOLD,14,10)
    star(b,(0,-1.41,-15),2.42,SATIN,'b96724')

def table(lib):
    b=Brush(lib,'Apothecary table')
    rng=random.Random(723)
    for j in range(8):
        x=j*12-42
        b.box((x,0,-3.3),(11.96,29,6.58),.79,rng.choice([PINE,HONEY,'d18c49']),WOOD)
        b.tube([(x-4,-15,-4.24),(x,-15,-3.58),(x+3,-15,-3.47)],.31,OAK,WOOD,6)
    b.box((0,0,-8.66),(91,24,4.16),1,OAK,WOOD)
    for sign in (-1,1):
        x=sign*36.71
        for y in (-6,7):
            b.lathe((x,y,0),[(-48,0),(-48,4.61),(-46,4.86),(-43,3.31),(-37,2.74),(-21,3.66),
                (-18,4.71),(-16,4.06),(-14,3.64),(-12,5.22),(-9,4.88),(-9,0)],
                lambda u,v:mix('894532','d1874c',v),WOOD,10)
            b.hoop((x,y,-17),4.42,.72,'ffbf59',GOLD,11,5)
        b.ball((sign*37,-12.26,-8.59),1.57,'edae56',GOLD,9,6)
    b.box((0,2,-32.13),(75,4.3,3.81),1.11,TRIM,WOOD)
    # A short linen runner on the upstage edge. Keep the playable top free.
    b.box((-19,0,.11),(29.3,29,.44),.2,'4c5598',VELVET,n=1)
    b.box((-19,-14.8,-4.88),(29.3,.8,10.66),.36,'474582',VELVET,n=2)
    for j in range(6):
        star(b,(-31+j*4.8,-15.43,-5.56),1.62)
    b.box((-19,-15.31,-8.72),(28,.72,.95),.3,BRASS,GOLD,n=1)

def door(lib):
    # The local origin is the hinge. The SNES door opens in four steps.
    b=Brush(lib,'Door')
    for j in range(4):
        x=-4-j*8
        b.box((x,0,0),(8.16,4.91,64),.51,[OAK,'ae6533',HONEY,OAK][j],WOOD,n=2)
        for i in (1,2):
            xx=x-3+i*2
            b.curve([(xx,-2.5,-31),(xx+.77,-2.53,-13),(xx-.54,-2.54,0),(xx-.34,-2.57,17),(xx,-2.56,31)],.28,TRIM,WOOD,5)
    for s in (-1,1):
        b.box((-16,-2.38,s*24),(31.85,2.11,3.38),.87,TRIM,WOOD)
        b.box((-4,-3.83,s*24),(11.26,2.2,2.88),.5,'6e6983',METAL)
        for j in range(2):
            b.ball((-1.74-j*5,-5.12,24*s),.91,'e1def7',METAL,9,6)
    b.box((-25,-2.7,-13),(6.71,2.21,12.69),1.1,SHADE,METAL)
    b.ball((-25,-6.67,-12.17),(4.32,4.34,5.02),BRASS,GOLD,16,10)
    b.hoop((-25,-4.4,-12.17),4.25,.76,'eaa340',GOLD,16,6,rx(90))
    star(b,(-16,-3.22,13.75),5.44)

def make(set_):
    lib=set_.library
    rng=random.Random(5193)
    frame(lib);table(lib);clock(lib);lantern(lib);door(lib)
    b=Brush(lib,'Cabin floor')
    for j in range(6):
        b.box((0,13*j-8,-6.34),(412,13.07,12.34),.83,[OAK,'b57744',HONEY,TRIM,'bb7a3e',OAK][j],WOOD,n=2)
    b.box((0,-15,-10),(419,5,15),1.83,'6e3b29',WOOD)
    b.box((0,-17,-3.26),(418,3.7,5.54),1.43,'d5924e',WOOD)
    for i in range(18):
        b.ball((i*23-197,-18,-9),1.4,RIM,METAL,8,5)
    set_.put(b.name,912,688,0,layer=4)
    set_.put('Apothecary table',912,640,0,layer=4)
    # Front edge at y=-14, rear joinery at y=44. Open holes for the two bays.
    for x in (844,1004):
        set_.put('Bay window',x,600,43,layer=4)
    for x,w in [(788,48),(924,96),(1063,54)]:
        b=Brush(lib,'Wall%d'%x)
        b.box((0,0,0),(w+1,8,154),1.1,'bd7349',WOOD)
        for s in range(8):
            b.box((-w/2+4+s*w/8,-3.93,0),(w/8,1.9,147),.86,
                mix('b26e48','d28c55',rng.random()),WOOD,n=2)
        set_.put(b.name,x,607,49,layer=4)
    b=Brush(lib,'Wainscot')
    b.box((0,0,-43),(351,8,59),1.48,'8e4a36',WOOD)
    b.box((0,0,46),(351,8,53),1.48,'a45a33',WOOD)
    for i in range(22):
        b.box((-167+i*15.9,-4,-49),(16,4,44),1.08,mix('63302a','a76036',rng.random()),WOOD,n=2)
    b.box((0,-7,-28),(351,6,4.5),.97,'7d382a',WOOD)
    b.box((0,-7,-25.58),(351,6.3,1.28),.47,BRASS,GOLD,n=2)
    b.box((0,-7,61),(351,8,11.54),1.84,TRIM,WOOD)
    set_.put(b.name,924,612,48,layer=4)
    # Pillars, shelves and wizard's personal effects.
    b=Brush(lib,'Rafter')
    b.box((0,0,0),(9.25,11.31,149),1.7,TRIM,WOOD)
    b.box((0,-5.5,0),(3.9,1.46,144),.60,'af6431',WOOD)
    for z in [-61,47,55]:
        b.box((0,0,z),(12,12,5),1.2,OAK,WOOD,n=2)
        b.ball((0,-6.52,z),1.55,BRASS,GOLD,9,6)
    for x in (766,796,890,954,1052,1096):set_.put(b.name,x,608,39,layer=4)
    for x in [780,1069]:
        b=Brush(lib,'Keepsakes%d'%x)
        for j in range(3):
            b.box((0,0,j*24),(28,16,2.84),.62,TRIM,WOOD)
            if (j+(x==780))%2:
                for n in range(4):
                    book(b,(-10+n*6,-2,1.6),5.59,rng.uniform(14,21),[LAPIS,'61335e','298179','b44130'][n],[-5,-3,0,5][n])
            else:
                for n in range(3):bottle(b,(-9+n*9,-2,1.6),rng.uniform(12,16),['00c0a0','a046bb','ed493a'][n])
        set_.put(b.name,x,628,35,layer=4)
    set_.put('Midnight clock',923,582,37,layer=4)
    for x in [800,889,955,1049]:
        set_.put('Honey lamp',x,594,24,I,.8,4)
    make_roof(set_)

def make_roof(set_):
    lib=set_.library
    rng=random.Random(1184)
    b=Brush(lib,'Entry gable')
    b.box((0,0,32),(60,9,68),1.38,'ecc18a',MATTE)
    # Open door reveal framed in split timbers.
    b.box((0,14,-32),(57,5,69),.74,'321d33',VELVET)
    b.box((0,7,0),(65,22,7),1.4,TRIM,WOOD)
    b.box((0,-4,2),(61,7,5.43),.81,HONEY,WOOD)
    for s in (-1,1):
        for z in [28,71]:
            b.box((0,-5,z),(59,4,4.69),.97,TRIM,WOOD)
        b.box((s*24,0,-27),(10.4,13,77),1.39,TRIM,WOOD)
        b.box((s*26,-7,-22),(4.19,4.82,88),1.24,OAK,WOOD)
        b.box((s*26,-1,43),(5.91,12,66),1.17,TRIM,WOOD)
        b.box((s*18.6,5,-34),(4.84,21,66),.89,HONEY,WOOD)
        b.box((s*10,-6,49),(3,3,39),.69,TRIM,WOOD)
        b.box((s*17,0,74),(5.4,13,73),1.64,OAK,WOOD,ry(34*s*-1))
    b.box((0,-5,48),(18,3,22),.74,LAPIS,GLASS)
    b.box((0,-8,48),(2,3,22),.63,TRIM,WOOD)
    b.box((0,-7,48),(18,3,2),.61,TRIM,WOOD)
    b.box((0,0,79),(26,10,23),1.1,'daa465',WOOD)
    b.ball((0,-7.6,16.44),(13.54,3.08,9.54),TRIM,WOOD,16,10)
    b.hoop((0,-9.34,16.44),(11.45,7.76),1.07,BRASS,GOLD,20,6,rx(90))
    star(b,(0,-11.11,16.83),6.57)
    set_.put(b.name,731,623,13,layer=4)
    b=Brush(lib,'Ash pillar')
    b.lathe((0,0,0),[(0,0),(.32,9),(4,9),(5.61,7.9),(10.12,7.74),(14,6.8),(122,6.75),(126,9),
        (129,9.53),(131,7.17),(139,7.08),(140,0)],lambda u,v:mix('a05935','e3a867',.53+.34*sin(37*u)),WOOD,16)
    for z in [8,14,119,124]:b.hoop((0,0,z),7.47,1.31,'82412f',WOOD,16,7)
    for z in (11,121):b.hoop((0,0,z),7.38,1.53,'eca94d',GOLD,16,6)
    for x in (764,1111):
        set_.put(b.name,x,688,14,layer=4)
    b=Brush(lib,'Fireplace')
    b.box((0,0,0),(38,18,143),1.64,'aa694b',WOOD)
    b.box((0,-11,-2),(33,9,126),1.7,'dbad71',WOOD)
    for z in [-43,44]:
        b.box((0,-9,z),(43,21,6.62),1.44,TRIM,WOOD)
        b.box((0,-11,z+4.3),(40,18,3),.71,HONEY,WOOD)
    for s in (-1,1):
        for j in range(5):
            b.box((12*s,-17,-36+j*16.11),(7.33,6.31,15.61),1.32,mix(OAK,PINE,rng.random()),WOOD)
    set_.put(b.name,1095,617,41,layer=4)
    # Wheat bundles. Tease out several straws on the silhouette of each tile.
    for k in range(4):
        b=Brush(lib,f'Thatch{k}')
        for j in range(6):
            y0=26
            x0=j*7.02-19.6
            def straw(dx,t,drift):
                return V((x0+dx+49*t+drift*sin(pi*t),y0-38*t+.62*sin(t*9),-75*t))
            drift=rng.uniform(-3,4)
            pts=[straw(0,i*.1,drift) for i in range(11)]
            gold=rng.choice(['e8aa54','eaa350','e4aa5a','e4a963','f0b760'])
            b.tube(pts,(7.74,6.88),lambda u,v:mix(gold,'ae5935',sm(v)*.55),WOOD,10)
            for l in range(4):
                c=rng.choice(['f9ce74','e7a654','e29548','f7c265','d48741'])
                off=l*2.11-3.06
                p=[straw(off,t/10,drift)-Y*(6.64+1.31*sin(t*.72+l)) for t in range(11)]
                p[-1].z-=rng.uniform(1.06,9.31)
                b.tube(p,lambda t:1.43*(1.28-.96*sm(t)),c,WOOD,6)
        # Individual overlapping scallops toward the front eave.
        for j in range(6):
            p=(26+j*7,-7.5,rng.uniform(-74,-71))
            b.ball(p,(4.89,4.92,rng.uniform(7.61,10.64)),'c78443',WOOD,10,7,ry(-36))
    for j in range(9):
        set_.put(f'Thatch{j%4}',744+41.83*j,475,23,layer=4)
    b=Brush(lib,'Wheat ridge')
    b.box((14,51,-38),(373,16,77),5.73,'B07541',WOOD)
    b.box((0,12,-3),(391,32,15.49),6.74,'eabc68',WOOD,n=4)
    b.box((23,12,-75),(384,12,12.1),2.73,'9e592e',WOOD,n=3)
    b.box((23,10,-81),(384,10,5.2),1.63,'733526',WOOD,n=3)
    for j in range(27):
        x=j*14.14-182
        b.ball((x,5,-1),(11,17,7.63),mix('ffc568','e7a557',rng.random()),WOOD,12,8,ry(9))
        if j%2==1:b.hoop((x,5,-1),(7.68,17.31),1.25,'b37638',WOOD,16,5,ry(90))
    set_.put(b.name,913,459,10,layer=4)
    # Short roof over the end wall, with the diagonal rolling the other way.
    b=Brush(lib,'Porch thatch')
    for j in range(14):
        w=(14-j)*4.93+2
        b.box((1,14,5.01*j-75),(w,14,6.67),.75,mix('875135','c2875b',rng.random()),WOOD,n=2)
    for j in range(9):
        p=V((2,9+j*4,0))
        b.tube([p,p+V((-20,-5,-30)),p+V((-42,-8,-73+rng.uniform(-5,3)))],
               (5.42,4.77),mix('cd8842','eab569',rng.random()),WOOD,10)
    set_.put(b.name,728,461,11,layer=4)
    for x in (818,875,993,1061):
        set_.put(f'Bower{rng.randrange(4)}',x,457,64,I,(1.43,1.27,1.19))
