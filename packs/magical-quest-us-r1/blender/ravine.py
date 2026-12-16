"""The rolling fruit descent, through the clouds into the wooded riverbank."""
from atelier import *
import random
from garden import leaf, blossom, curl
from branches import bridge, briar, top
from canopy import mast
import portal, wings

RUNS = [
    [(-48,176),(160,176),(496,512)],
    [(480,608),(496,608),(656,768),(672,784)],
    [(736,784),(896,944),(944,944)],
    [(1024,1072),(1056,1072),(1168,1184)],
    [(1664,1488),(1792,1552),(1920,1680),(2048,1744),(2512,2208)]
]
SPIKES = [
    [(672,784),(736,784)],
    [(1152,1232),(1280,1360),(1536,1360),(1664,1488)]
]
BANKS = [
    [(2024,2208),(2512,2208),(2544,2224),(2624,2224),(2688,2192),(2720,2160),(2736,2160)],
    [(2848,2208),(2880,2176),(2944,2144),(3008,2144),(3072,2208),(3104,2224),(3632,2224)]
]

def roller(lib):
    b=Brush(lib,'Tomato')
    def skin(u,v):
        a=pi*(v-.5)
        r=cos(a)*(1+.016*sin(5*tau*u)*sin(a)**2)
        return (r*22.61*cos(tau*u),r*22.55*sin(tau*u),22.39*sin(a)-2.43*v**31+1.34*(1-v)**24)
    def red(u,v):
        return mix('a00c28','f9342f',.47+.33*sin(5*tau*u+.3)*sin(pi*v)**.44+.14*v)
    b.surface(40,29,skin,red,GLOSS,poles=True)
    # A recessed crown, five recurved sepals and a short bruised stem.
    b.ball((0,0,20.31),(4.74,5.17,1.53),'397532',LEAF,15,8)
    for i in range(5):
        R=rz(72*i+9)@rx(94+i%3*3)@rz(8)
        leaf(b,(0,0,21.89),R,11.72-i%3,3.97,1.48,'b2e849','1e8842',2,.21,.19)
    b.curve([(0,0,21.6),(-.41,0,22.86),(.21,.3,24.68),(1.5,.9,25.54)],
            lambda t:1.84-1.12*t,'68b529',LEAF,9)
    b.ball((1.5,.9,25.53),.77,'cce047',SATIN,8,6)
    # Breakup uses a ring of pieces rather than scaling a billboard.
    b=Brush(lib,'Slice')
    b.ball((0,0,0),(4.8,3.35,3.7),'ef3026',GLOSS,14,8)
    b.ball((0,-1,1.21),(3.89,2.78,2.76),'ff784b',SATIN,12,7)
    for dx in (-1,1):
        b.ball((dx*1.41,-3.27,2.07),(.51,.37,1.25),'ffdd99',SATIN,7,5,ry(32*dx))

def descent(stage):
    rng=random.Random(332)
    for i,line in enumerate(RUNS):
        bridge(stage,line,20+i)
        for x in range(line[0][0]+25,line[-1][0]-3,59):
            stage.put('Sprig%d'%(x%2),x,top(line,x)+12,3,ry(rng.choice([-1,1])*34),rng.uniform(.66,1.04))
    for i,line in enumerate(SPIKES):briar(stage,line,20+i)
    # The canopy is the upper edge of the first cloud deck.
    for x in range(-78,430,31):
        y=228+max(x-142,0)*.94
        for j in range(3):
            stage.put('Bower%d'%rng.randrange(4),x,y+51*j,45+j*12,rz(rng.randrange(180)),rng.uniform(1.21,1.96))
    for y in range(-116,270,34):
        stage.put('Bower0',13+sin(y*.053)*7,y,37,rz(y),1.71)
        stage.put('Bower3',-18,y,68,rz(-y),1.93)
    for x in (-12,158,314,495):
        mast(stage,x,527,rng.uniform(-67,87),149,rng.uniform(.72,.92),1)
    # Long, low billows. An opening in the lower deck frames each landing.
    for x in range(-80,1860,72):
        shift=sin(x*.014)*22
        for j in range(3):
            d=98+j*38+rng.uniform(-14,21)
            stage.put('Cloud0',x,594+j*119+shift,d,rz(rng.uniform(-16,16)),(1.58,1.78,2.15))
        if x<512 or x>1038:
            stage.put('Cloud1',x,754+shift,-66,I,(1.61,1.41,1.6),3)
    for i in range(90):
        x=rng.uniform(-125,1371)
        y=rng.uniform(-65,681)
        s=rng.uniform(.48,1.86)
        stage.put('Cloud%d'%(1+i%2),x,y,272+rng.uniform(-64,129),rz(i*45),(s,1,s*.78),2)
    for x in range(-50,1975,128):
        stage.put('Cloud2',x,616+sin(x*.05)*32,212,I,(1.65,1,1.29),1)
    for x,y,k in [(63,417,0),(433,222,1),(686,354,0),(592,498,1),(782,422,1)]:
        stage.put('Island%d'%k,x,y,182,rz(x),.79,2)
def ledge(stage,idx,line):
    rng=random.Random(541+idx)
    first,last=line[0][0],line[-1][0]
    width=last-first
    x0=(first+last)*.5
    b=Brush(stage.library,'RiverBank%d'%idx)
    def contour(x):return top(line,x)
    origin=contour(x0)
    # A cross-section of rounded limestone cut by the brook. The upper outline
    # follows the collision slopes independently of the painted strata below it.
    def pos(x,y,dn):
        return V((x-x0,y,origin-contour(x)-dn))
    def wall(u,v):
        x=lerp(first,last,u)
        d=lerp(-1,238,v)
        y=-13.05+.68*sin(x*.079+d*.241)+.54*sin(x*.24+d*.024)
        return pos(x,y,d)
    def sand(u,v):
        x=u*width
        veining=sin(x*.135-v*49+1.26*sin(x*.084+v*8))
        strata=sin(x*.36-v*79+.84*veining)+sin(x*.61-v*170)
        warmth=.53+.164*veining+.084*strata+.12*sin(v*105)
        return light(mix('aa6542','f4c184',warmth),.64+.36*sm(v*14))
    b.surface(int(width/2.09),99,wall,sand,WOOD,False,rev=True)
    for x in (first,last):
        p=pos(x,13,0)
        b.box(p-Z*114,(2,51,229),.97,'a6654a',WOOD)
        for j in range(12):
            b.ball(p-Z*(j*13+10)-Y*14,(5.3,18,8.3),mix('ac6741','f3bc79',rng.random()),WOOD,12,7,ry(rng.uniform(-9,9)),shape=.74)
    for j in range(int(width/3)):
        x=rng.uniform(first+4,last-4)
        d=rng.uniform(9,98)
        s=rng.uniform(.81,3.92)
        p=pos(x,-13.25,d)
        b.ball(p,(s,1.14,s*.56),mix('b66d47','ffd392',rng.random()),WOOD,8,5,ry(rng.uniform(-23,44)))
    def turf(u,v):
        x=lerp(first,last,u)
        fall=sm((v-.57)/.39)
        return pos(x,20-35*v,-.62+fall*(9.56+2.02*sin(x*.56)+1.38*sin(x*.96)))
    def dye(u,v):
        col=mix('85c821','d6ec52',.49+.32*sin(u*width*.79)+.12*cos(u*width*1.1))
        return mix(col,'147043',.78*sm((v-.25)/.66))
    b.surface(round(width/1.48),11,turf,dye,LEAF,False,True)
    # Ribbons of grass turn over the rim. Alternate with small moss cushions.
    for j in range(int(width/2.45)):
        x=first+1+j*2.45+rng.uniform(-1,1)
        pos0=pos(x,-12.44,rng.uniform(2.77,6.37))
        col=mix('439f38','b3e742',rng.random())
        b.ball(pos0,(3.21,2.63,rng.uniform(2.24,5.14)),col,LEAF,8,5,ry(rng.uniform(-21,21)))
        leaf(b,pos0+Z*1.45-Y,ry(rng.uniform(162,213))@rx(-20),rng.uniform(4.4,10.17),
             rng.uniform(1.32,2.63),1.67,'e7f75b','399145',0,.29)
    for x in range(first+5,last,12):
        size=rng.uniform(.68,1.21)
        stage.put('Tuft%d'%rng.choices([0,1,2],[12,3,2])[0],x,contour(x),rng.uniform(3,12),rz(rng.uniform(-38,38)),size)
    stage.put(b.name,x0,origin)

def stream(stage):
    b=Brush(stage.library,'Rapids')
    # Continue the water past the cliff edges and the bottom of the viewport.
    b.surface(91,32,lambda u,v:((u-.5)*116,60-72*v,0),'37c2e6',WATER,False,True)
    b.surface(91,12,lambda u,v:((u-.5)*116,-12,-v*144),'2077c4',WATER,False,True)
    stage.put(b.name,2792,2220)
    b=Brush(stage.library,'Lagoon')
    b.surface(120,30,lambda u,v:((u-.5)*416,113-v*172,-v*93),'339fce',WATER,False,True)
    b.surface(24,2,lambda u,v:((u-.5)*416,-59,-92-v*126),'2671af',WATER,False,True)
    for x in range(2000,3950,416):
        stage.put(b.name,x,2157,146)
    b=Brush(stage.library,'Droplet')
    b.ball((0,0,0),(.84,.91,1.51),'e6fcff',GLOSS,9,7)
    b.ball((-.26,-.67,.61),.31,'fffefe',LIT,7,4)
    b=Brush(stage.library,'Ripple')
    b.hoop((0,0,0),1,.074,'e3fcff',LIT,26,5)
def old_tree(lib,j):
    b=Brush(lib,'Cedar%d'%j)
    rng=random.Random(1731+j)
    wood='95503e' if not j else '944534'
    bark='edac66' if not j else 'df9158'
    def log(u,v,dr=0):
        s=v*225
        theta=tau*u+.098*sin(4*v+3*u)
        rib=1.07*sin(13*theta+.04*s)+.89*sin(7*theta+.058*s)
        r=13+9.77*exp(-.067*s)-v*6.69+.84*rib+dr
        return V((r*cos(theta)+5*sin(7*v+j)*sin(v*6),.83*r*sin(theta),s-9))
    def bark_paint(u,v):
        theta=tau*u
        value=.40+.22*cos(theta*7+v*17)+.106*cos(theta*16+v*12)
        return light(mix(wood,bark,value),.56+.44*sm(v*5))
    b.surface(47,67,log,bark_paint,WOOD)
    for i in range(45):
        start=rng.uniform(.08,.85)
        h=rng.uniform(.06,min(.3,1-start))
        a=rng.uniform(.33,1.14)
        points=[log(a+.011*sin(t*.36+a*9),start+h*t/14,-.05) for t in range(15)]
        b.tube(points,lambda v:.68*max(.046,sin(v*pi))**.6,rng.choice([wood,bark,'7e3c32']),WOOD,5)
    for i in range(7):
        R=rz(i*360/7)
        b.curve([R@V(z) for z in [(4,0,28),(10,0,9),(21,-1,2),(36,-6,-2)]],lambda v:7.8-7*v,wood,WOOD,10)
    for i in range(4):
        sig=(-1)**i
        start=74+i*17
        end=(61-i*8)*sig
        def forks(v):
            return mix('864233',bark,.45*v)
        b.curve([(-1,0,start),(19*sig,2,start+19),(end*.82,8,start+37),(end,7,196)],
                lambda t:7.15-5.37*t,lambda u,v:forks(v),WOOD,12)
        b.curve([(end*.8,7,start+37),(end*.76,2,start+51),(end*.72,3,start+71)],lambda t:3.7-3.26*t,wood,WOOD,8)
    # Knothole and a curling strip of ivy.
    p=log(.74,.29,-1)
    b.ball(p,(4.6,1.68,8.4),'653530',WOOD,14,8)
    b.hoop(p,(5.53,9.44),1.52,'b26c40',WOOD,18,6,rx(90))
    points=[log(.31+t*.027,.108+t*.0068,2.16) for t in range(64)]
    b.tube(points,1.28,'337639',LEAF,7)
    for t in range(3,63,4):
        leaf(b,points[t],ry((-1)**(t//4)*62),10.53,5.34,-4.1,'a6d935','236830',1,.38,.86)
    for i in range(6):
        a=-pi*.2+i*pi*.22
        p=log(.26+i*.135,.064)
        b.ball(p,(7.8,6.1,6.37),'57982e',LEAF,8,5)
    # A lighter, layered crown for the far side of the stream.
    b=Brush(lib,'Crown%d'%j)
    base='0f6254' if j else '167147'
    for k in range(38):
        a=k*tau/38
        r=rng.uniform(11.07,20.2)
        x=rng.uniform(21,44)*cos(a)
        z=rng.uniform(13,32)*sin(a)+3
        col=mix(base,'a7db4d',sm((z+29)/72)*rng.uniform(.41,.78))
        b.ball((x,rng.uniform(-14,11),z),(r*1.15,r*.61,r),col,LEAF,9,6)
    b.ball((0,6,1),(42,17,27),base,LEAF,13,8)
    for k in range(24):
        a=k*137.5
        p=V((41*cos(a),-11,28*sin(a)))
        leaf(b,p,ry(90-a*180/pi),13.1,5.39,-5,'82cf3c',base,0,.66)

def wood(stage):
    rng=random.Random(3307)
    for i in range(2):old_tree(stage.library,i)
    for x in (2071,2201,2245,2298,2582,2970,3130,3242,3371,3500,3623):
        line=BANKS[x>2800]
        h=top(line,x)
        depth=rng.uniform(36,58)
        size=rng.uniform(.9,1.1)
        stage.put('Cedar%d'%(x%2),x,h+2,depth,rz((x%3)*26-23),(size,size,size))
        for dx,dz in [(-44,201),(41,201),(0,236)]:
            stage.put('Crown%d'%rng.randrange(2),x+dx,h-size*dz,depth+14,rz(dx*.47),1.32)
            for j in range(3):
                stage.put('Bower%d'%rng.randrange(4),x+dx+j*21-20,h-size*dz+23+rng.uniform(-11,13),
                       depth-6,rz(rng.uniform(-80,74)),rng.uniform(1.16,1.55))
        for dx in (-36,32):
            stage.put('Bower%d'%rng.randrange(4),x+dx,h+3,24,rz(-dx),.69)
    for x in range(1828,2400,78):
        stage.put('Crown%d'%rng.randrange(2),x,1879+sin(x*.011)*64,102,I,rng.uniform(1.52,2.35))
    # A distant shore with rocks, reeds and small trees silhouettes the brook.
    b=Brush(stage.library,'Grove')
    b.ball((0,5,-6),(86,37,7),'63574f',WOOD,18,8,shape=.55)
    for i in range(24):
        x=-73+i*6.36
        b.ball((x,-18,rng.uniform(-5,1)),(6.21,9,rng.uniform(3,7)),rng.choice(
            ['987151','c6955c','755e49','ae7954']),WOOD,9,5,ry(rng.uniform(-43,47)))
        b.ball((x,-12,4),(9,5,5),'3c9d44',LEAF,8,5)
    for x in range(-66,77,26):
        h=rng.uniform(26,41)
        b.curve([(x,0,-4),(x+2,0,10),(x,0,h)],lambda v:4.21-2.1*v,'81513a',WOOD,8)
        b.curve([(x+1,0,6),(x-3,0,12),(x-13,0,22)],lambda v:2.4-1.2*v,'845a41',WOOD,7)
        for j in range(7):
            angle=j*tau/7
            pos=(x+11*cos(angle),-6+5*sin(angle),h+sin(angle)*9)
            col=mix('105d51','6fc94a',.4+.38*sin(angle))
            b.ball(pos,rng.uniform(9,15),col,LEAF,11,7)
    far_shore(stage,1024,800)

def far_shore(stage,h=0,start=-200):
    rng=random.Random(278)
    for x in range(start,2210,147):
        stage.put('Grove',x,h+121,206,I,1,1,(.83,.92,.89))
    for i in range(2):
        for x in range(start,2210,42):
            y=h+96-6*i+sin(x*.0134+i*2)*6+sin(x*.038)*4
            r=rng.uniform(.43,.77)
            stage.put('Crown%d'%rng.randrange(2),x,y,240+i*42,rz(i*18),(r,r,r*(.94+i*.23)),1,
                      [(.64,.9,1.18),(.68,.84,1.47)][i])
    for x in range(start,2210,112):
        stage.put('Cloud%d'%rng.choice([1,2]),x,h+rng.uniform(-60,8),335,I,(1.48,1,.83),1)

def make(stage):
    portal.sculpt(stage.library)
    stage.put("Gate",3536,2224,23,rz(-22),1.02)
    wings.make(stage.library)
    roller(stage.library)
    descent(stage)
    for i,bank in enumerate(BANKS):ledge(stage,i,bank)
    wood(stage)
    stream(stage)
