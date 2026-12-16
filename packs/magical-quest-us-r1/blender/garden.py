"""Foliage library. Leaves are curved, ribbed surfaces, not camera cards."""
from atelier import *
import random

def leaf(b,base,R,length,width,bend,col,back='107467',detail=1,wind=.8,heart=0):
    base=V(base)
    def loc(u,v):
        x=2*u-1
        a=v*pi
        radius=max(.002,sin(a))**(.64-.26*heart)*(1.10-.56*v if heart else 1.08-.31*v)
        px=x*radius*width
        pz=v*length-(abs(x)**1.7)*length*.245*heart*max(.0,sin(a))**.38*(1-v)**2
        py=width*(.19*abs(x)+.24*x*x-.48)*radius+bend*v*v
        return base+R@V((px+.05*length*sin(a),py,pz))
    def color(u,v):
        ed=abs(2*u-1)
        tone=mix(back,col,.21+.79*sm(v*1.2))
        return light(tone,.91+.10*ed+.058*sin(v*13+2*ed)+.095*(u<.5))
    def breeze(u,v):return wind*v**1.4
    b.surface(6 if detail else 4,9 if detail else 5,loc,color,LEAF,False,wind=breeze,ao=lambda u,v:.63+.37*sm(v*1.58))
    if detail:
        vein=mix(col,'ffe87a',.45)
        b.tube([loc(.5,t/9)-R@Y*.056 for t in range(9)],lambda t:width*(.046-.038*t),vein,LEAF,5,wind=lambda u,t:breeze(u,t*.88889))
        if detail>1:
            for n in [2,3,4,5]:
                v=n/9
                for sign in (-1,1):
                    b.tube([loc(.5+i*sign*.12,v+i*.059)-R@Y*.023 for i in range(4)],
                           lambda t:width*(.021-.015*t),mix(vein,col,.4),LEAF,4,
                           wind=lambda u,t:breeze(u,v+.177*t))

def blossom(b,p,R,r,col,n=5,wind=.15):
    p=V(p)
    for j in range(n):
        A=R@ry(j*360/n)
        b.ball(p+A@V((0,.082*r,r*.56)),(r*.39,r*.228,r*.532),
               lambda u,v:mix('ffb04c',col,sm(v*1.48)),SATIN,10,6,A@rx(13),wind=wind)
        if r>=4:
            b.ball(p+A@V((0,-r*.092,r*.80)),(r*.145,r*.05,r*.157),mix(col,'fff5db',.51),
                   SATIN,7,4,A@rx(10),wind=wind)
    b.ball(p-R@Y*(r*.15),(r*.41,r*.28,r*.41),'ffc126',GLOSS,12,8,R,wind=wind)
    for j in range(5):
        A=R@ry(j*72)
        b.ball(p+A@V((0,-r*.35,r*.25)),r*.087,'fff587',SATIN,6,4,wind=wind)

def curl(b,p,R,length,color,wind=1):
    # A little fiddlehead with a tapered spiral.
    p=V(p)
    q=[p,p+R@V((.12,.08,.39))*length,p+R@V((.4,.1,.53))*length]
    for i in range(22):
        a=i*.45;r=.284*(1-.041*i)
        q.append(p+R@V((.42+r*sin(a),.1+.006*i,.82-r*cos(a)))*length)
    b.tube(q,lambda t:length*(.051-.032*t),color,LEAF,7,wind=lambda u,v:wind*v*.82)

def sprig(lib,k):
    b=Brush(lib,'Sprig%d'%k)
    rng=random.Random(8+k)
    p=path([(0,0,0),(-.87,.8,5),(.78,.17,11),(2,0,14.42)],4)
    b.tube(p,lambda t:.89-.62*t,lambda u,v:mix('774729','96bc3a',v),WOOD,8,wind=lambda u,v:v*.62)
    for j in range(3):
        pos=p[[4,7,12][j]]
        R=ry([54,-64,28][j])@rx(rng.uniform(-13,23))@rz(rng.uniform(-55,55))
        length=[9.2,8.9,11.3][j]
        leaf(b,pos,R,length,length*.37,-4.61,['539f27','6dae35','9fd935'][j],'225732',2,.8,.46)
    if k:curl(b,p[5],ry(-55),8.7,'92be2b')
    return b

def bush(lib,k):
    rng=random.Random(438+k)
    b=Brush(lib,'Bower%d'%k)
    base=['0d594b','116346','1c7636','006157'][k]
    top=['65b923','42b862','a8d938','31bd93'][k]
    b.ball((0,0,1),(17,14,15),base,LEAF,14,9,ao=.72)
    # Overlapping fans of leaves hide the volume and color the interior.
    for j in range(32):
        a=j*137.5
        reach=rng.uniform(11,17)
        pos=rz(a)@V((0,-rng.uniform(7,14),rng.uniform(-5,8)))
        R=rz(a)@rx(rng.uniform(0,52))@ry(rng.uniform(-44,44))
        col=mix(top,'e5ed55',rng.random()*.42)
        leaf(b,pos,R,reach,reach*rng.uniform(.33,.5),-rng.uniform(2.5,7),col,base,1 if j%4==0 else 0,rng.uniform(.23,.73),rng.uniform(0,.72))
    if k<3:
        for j in range(3):
            p=rz(j*120+34)@V((0,-17,6))
            A=rz(j*120)@rx(-11)@ry(rng.uniform(-38,38))
            blossom(b,p,A,rng.uniform(3.36,5.3),('ff3d8d','fff8df','ff7143')[k],wind=.17)
    return b

def stalk(lib,k):
    tip=k==2
    b=Brush(lib,'Vine%d'%k)
    rng=random.Random(1974+k)
    # Three thick interlocking ribbons around a shaded pith. One complete
    # turn per length makes the climbing stems tile seamlessly.
    b.tube([(0,0,i*8) for i in range(13)],lambda t:6.17*(1-.99*t if tip else 1),'1b7660',LEAF,12)
    for j in range(5):
        offset=(j%3)*tau/3+(.83 if j>2 else 0)
        twist=1 if j<3 else -1
        rad=6.7 if j<3 else 3.0
        def spiral(t):
            a=offset+tau*t*twist*(1.35 if tip else 1)
            r=(8.52 if j<3 else 14.56)*(1-.95*t if tip else 1)
            return (r*cos(a),r*sin(a),96*t)
        color=['59a832','7ebd33','32964a','41994c','34825c'][j]
        def tone(u,v):return mix('106453',color,.55+.44*sin(tau*u+.78))
        b.tube([spiral(i/42) for i in range(43)],lambda t:rad*(1-.96*t if tip else 1),
               tone,LEAF,13 if j<3 else 8,cap=tip)
    for j in range(6 if not tip else 4):
        a=j*137.5+k*44
        s=j%2*2-1
        A=rz(rng.uniform(-38,38)+s*10)
        z=rng.uniform(9,84)
        if tip:z*=.78
        q=A@V((s*10,-9,z))
        R=A@ry(52*s)@rx(rng.uniform(-12,18))
        b.curve([q,q+R@Z*4,q+R@V((0,-.7,7))],lambda t:1.26-.45*t,'48882d',LEAF,7)
        length=rng.uniform(11.8,17.2)
        hue=['99cd2b','57b83a','aaca35','78be36'][j%4]
        leaf(b,q+R@Z*5.5,R@ry(6*s),length,length*.49,-3.1,hue,'226148',2,.72,1)
        if j%2:
            curl(b,q+R@Z*4,ry(s*27),rng.uniform(8,13),'92c738',.72)
    if not tip:
        q=V((-13 if k==0 else 13,-10,61))
        s=1 if k else -1
        for j in (0,1):
            p=q+V((s*(8+6*j),-3,-10+j*4))
            b.curve([q,q+V((8*s,-4,4)),p],lambda t:1.02-.54*t,'629e37',LEAF,7)
            b.ball(p,(3.16,3,3.74),['bf1759','f4306a'][j],GLOSS,12,8)
        leaf(b,q+V((6*s,-4,4)),ry(69*s),11.37,5.46,-3,'a2d42d','457c2d',2,1,1)
    else:curl(b,(0,0,88),ry(21),15,'8ec236')
    return b

def tuft(lib,k):
    b=Brush(lib,'Tuft%d'%k)
    rng=random.Random(k+870)
    for j in range(8):
        R=ry(rng.uniform(-66,66))@rx(rng.uniform(-48,47))@rz(rng.uniform(0,180))
        leaf(b,(rng.uniform(-4,4),0,0),R,rng.uniform(3.3,8.1),rng.uniform(.83,1.59),-1.1,
             ['cee937','93cf2d','78ca39'][j%3],'298037',0,.27)
    if k:
        b.tube([(0,0,0),(1,0,3),(1,0,6.9)],.26,'699f1e',LEAF,6,wind=lambda u,v:.16*v)
        blossom(b,(1,0,6.9),rx(-12),2.95,'fffde4' if k==1 else 'ff4387',wind=.16)
    return b

def spiral(lib):
    b=Brush(lib,'Tendril')
    curl(b,(0,0,0),I,16.2,'9ad634',1)
    leaf(b,(1,0,4),ry(-52),11.2,5.8,-1.15,'9cdc34','399b30',2,.8,.92)

def make(lib):
    for j in range(3):
        stalk(lib,j);tuft(lib,j)
    for j in range(4):bush(lib,j)
    for j in range(2):sprig(lib,j)
    spiral(lib)
