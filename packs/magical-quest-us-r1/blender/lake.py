"""Stage 1-3. Flooded banks, reed beds and the burrow under the roots."""
from atelier import *
from garden import leaf, blossom
from ravine import ledge, far_shore, top
import random
import rapids

COAST=[
    [(-48,128),(160,128),(192,144),(224,176)],
    [(352,176),(384,144),(448,112),(544,112),(576,128),(624,176),(656,192),
     (816,192),(848,176),(880,144),(912,128),(1056,128),(1088,144),(1120,176)],
    [(1440,208),(1600,128),(1760,128)],
    [(2496,128),(2544,80),(2576,64),(2624,64)],
    [(2624,176),(2688,208),(2784,208)],
    [(2784,160),(2816,128),(2848,128),(2880,144),(2912,176)],
    [(2912,208),(3072,208),(3136,176)],
    [(3136,96),(3200,96),(3232,112),(3264,144)],
    [(3376,144),(3440,112),(3504,112),(3536,128),(3904,128)]
]

def spring(lib):
    jade='128047';lime='7bd83a';yellow='ffce42'
    b=Brush(lib,'Springer')
    b.ball((0,.31,-.2),(5.66,4.41,6.77),jade,SATIN,18,10)
    b.ball((0,-2.84,.25),(4.99,3.17,5.69),yellow,SATIN,15,9)
    b.ball((0,-4.39,.71),(3.94,1.8,4.57),'ffeb81',SATIN,15,9)
    for s in (-1,1):
        b.curve([(s*3.4,-.2,2.35),(s*5.76,-1,-.84),(s*4.53,-4.01,-2.3)],
                lambda t:1.19-.32*t,lime,LEAF,8)
        b.ball((s*4.79,-4.31,-2.47),(1.54,1.51,1.11),lime,SATIN,9,6)
        for j in (-1,0,1):
            b.ball((s*4.69+.68*j,-5.45,-2.79),(.39,.8,.57),'d2ee45',GLOSS,8,5)
    b.joint(1,'Eyes and muzzle')
    b.ball((0,0,.44),(7.42,5.81,4.56),'25ae46',SATIN,26,16)
    b.ball((0,-4.41,-.72),(6.42,3.84,2.77),'edc72e',SATIN,17,11)
    b.ball((0,-5.15,.34),(6.26,3.72,2.02),'75d82b',SATIN,17,10)
    for s in (-1,1):
        b.ball((s*3.1,-1.32,3.16),(3.53,3.2,4.23),'2ebd39',SATIN,16,10)
        b.ball((s*3.01,-3.75,3.53),(2.67,1.94,3.21),'fff8d4',EYE,14,9)
        b.ball((s*2.51,-5.53,3.4),(1.39,.62,2.35),'241334',INK,14,9)
        b.ball((s*2.45-.37,-6.02,4.31),.42,'ffffff',LIT,8,5)
        b.curve([(s*.49,-4.96,4.79),(s*3.61,-5.66,6.58),(s*5.47,-4.42,6.22)],
            lambda t:.26+.57*sin(pi*t),'175528',VELVET,10)
        b.ball((s*1.79,-7.79,1.63),(.52,.41,.36),jade,VELVET,12,7)
        b.ball((s*5.83,-4.37,.42),(1.78,1.92,1.91),'77cf31',SATIN,19,12)
        b.ball((s*6.17,-6.12,.54),(.98,.41,.54),'ff954b',SATIN,16,9)
        b.curve([(s*4.92,-6.97,-.18),(s*5.91,-6.49,-.33),(s*6.86,-6.16,.29)],.22,'45253c',INK,8)
        for x,y,z,r in [(4.46,-2.9,1.69,.71),(5.35,-2.87,-.04,.49),(4.95,-2.41,-1.42,.32)]:
            b.ball((s*x,y,z),r,'167548',SATIN,11,7)
    b.curve([(-5.89,-6.61,-.23),(-4.1,-8.01,-.47),(0,-8.75,-.77),(4.1,-8.01,-.47),(5.89,-6.61,-.23)],
            lambda v:.16+.27*sin(pi*v),'54222f',INK,7)
    b.joint(2,'Croak')
    b.ball((0,-5.99,-3.47),(5.69,3.06,3.88),'501124',INK,24,14)
    b.ball((0,-7.19,-4.54),(4.26,2.56,1.48),'fa6354',SATIN,20,13)
    b.ball((0,-4.73,-6.35),(5.6,4.48,1.47),yellow,SATIN,22,12)
    for j in range(2):
        b.joint(3+j,'Back leg')
        b.ball((0,0,-2.51),(2.46,1.94,4.45),'51d642',SATIN,13,9,ry(-12))
        b.ball((.71,1,-6.62),(1.39,1.26,3.57),'1baa45',SATIN,11,7)
        b.ball((.82,-1,-9.03),(1.73,2.86,1.08),'7acb2c',SATIN,10,7)
        for k in (-1,0,1):
            b.ball((.72+k*1.17,-3,-9.12),(.54,1.51,.57),'bee333',SATIN,8,5,rz(k*18))

def reeds(lib):
    rng=random.Random(801)
    b=Brush(lib,'Reeds')
    for j in range(12):
        angle=(j-6)*7.6
        R=ry(angle)@rx(rng.uniform(-28,24))@rz(rng.uniform(-45,51))
        base=V((rng.uniform(-3.7,3.7),rng.uniform(-2.16,3.92),0))
        h=rng.uniform(22,53)
        leaf(b,base,R,h,rng.uniform(1.58,3.21),-8.2,'8aca28','145749',1,.92)
    for j in range(3):
        R=ry(rng.uniform(-18,18))
        h=rng.uniform(26,49)
        base=V((rng.uniform(-4,4),2.66,.23))
        b.tube([base,base+R@Z*h],.56,'81b14a',LEAF,6,wind=lambda u,v:.75*v)
        b.ball(base+R@Z*h,(1.84,1.86,6.34),'8e4d35',VELVET,11,9,R,wind=.74)
        b.ball(base+R@Z*(h+5.2),(1.09,1.16,2.33),'ffce69',SATIN,9,6,R,wind=.77)
    b=Brush(lib,'Lotus')
    b.ball((0,0,0),(12.27,11.73,1.11),'54b04b',LEAF,21,7)
    for i in range(15):
        a=i*137.5
        R=rz(a)@rx(-42+i*2)
        b.ball(R@Z*3,(2.32,.94,4.01),lambda u,v:mix('ff76a1','fff0e9',v),SATIN,11,7,R,wind=.28)
    b.ball((0,0,5.5),(2.86,2.61,1.56),'ffc146',GLOSS,9,7)

def root_mat(lib):
    b=Brush(lib,'RootMat')
    b.box((0,0,-16),(126,34,31),3,'68363a',WOOD)
    for i in range(24):
        x=-64+i*5.33
        for s in (-1,1):
            def pt(v):
                a=v*tau*1.3+i*1.2
                return (x+s*(v-.5)*14+2*sin(a*1.64),-18+s*1.25*cos(a),-30+v*29)
            b.tube([pt(j/16) for j in range(17)],1.75,
                   ('8c513f','bc7a47','dd9e5c','aa6846')[i%4],WOOD,8)
        leaf(b,(x,4,-3),ry(-21+i%4*16),8.4,3,-3,'b4cf38','206449',0,.2)
    b=Brush(lib,'BriarBed')
    for i in range(5):
        x=-32+i*16
        for j in range(4):
            R=ry(j*43-71)@rx(i*8-18)
            b.lathe((x,0,0),[(-7,0),(-3,4.18),(2,3),(14,0)],lambda u,v:mix('41305f','e79ed2',v),SATIN,8,R)
        b.ball((x,0,-4),(11,6,7),'713e73',SATIN,10,6)

def shore(stage):
    rng=random.Random(168)
    for i,line in enumerate(COAST):
        ledge(stage,i+10,line)
    for x in (110,142,479,521,997,3499,3611,3701):
        line=next(L for L in COAST if L[0][0]<=x<=L[-1][0])
        h=top(line,x)
        r=.79+.17*rng.random()
        d=54+rng.uniform(-11,12)
        stage.put('Cedar%d'%rng.randrange(2),x,h,d,rz(rng.uniform(-22,22)),r)
        stage.put('Crown0',x,h-183*r,d+6,rz(rng.uniform(-32,41)),r*1.49)
        for j in range(4):
            stage.put('Bower%d'%rng.randrange(4),x-53+31*j,h-149*r,d-14,rz(rng.uniform(-45,45)),1.42)
        stage.put('Bower2',x-21,h+1,29,rz(88),.56)
    for i,x in enumerate((1627,1661,1692,1734)):
        stage.put('Stump',x,[90,111,82,102][i],32,rz(x),( .77,.76,.64))
        stage.put('Bower%d'%rng.randrange(4),x+15,119,23,rz(29),.63)
    stage.put('Gate',48,128,23,rz(22),(-1.02,1.02,1.02))
    stage.put('Gate',3792,128,23,rz(-22),1.02)
    for x in (682,701,754,778,2703,2752,2960,3001,3042):
        extent=192 if x<=800 else 208
        stage.put('Reeds',x,extent,22,rz(rng.uniform(-21,34)),(1,1,1.23))
        stage.put('Bower1',x,extent+3,19,rz(67),.78)
    for j,x in enumerate((280,633,768,1267,1388,1846,1972,2071,2353,2422,2744,2964,3087,3349)):
        stage.put('Lotus',x,144,18+j%2*18,rz(17*j),rng.uniform(.59,1.02))
    for x in range(1810,2470,79):
        stage.put('BriarBed',x,221+14*cos(x*.026),19,rz(-9),1.23)
        stage.put('BriarBed',x+28,205+sin(x*.024)*25,42,rz(4),1.42)
    stage.put('RootMat',2144,112)
    for x in (1081,1255,2940,3195,3324,3515):
        stage.put('Bower3',x,239,-53,rz(21),1.46)

def pond(stage):
    # A curved surface behind the characters. The near face of the water is
    # shaded separately, so the swimming characters are always visible.
    b=Brush(stage.library,'Pond')
    b.surface(96,32,lambda u,v:((u-.5)*272,182-159*v,16.1-16.1*v),'1c7dc4',WATER,False,True)
    b.surface(96,16,lambda u,v:((u-.5)*272,23,-142*v),'12589c',WATER,False,True)
    for x in range(0,4120,272):stage.put(b.name,x,144)
    far_shore(stage,-15)

def make(stage):
    rapids.make(stage.library)
    spring(stage.library)
    reeds(stage.library)
    root_mat(stage.library)
    shore(stage)
    pond(stage)
