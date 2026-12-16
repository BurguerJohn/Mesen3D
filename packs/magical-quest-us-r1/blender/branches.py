"""Playable branches and braided bridges, in the stage's world coordinates."""
from atelier import *
import random

# A contour is a list of (horizontal position, height down from the SNES map origin).
# The mesh is sampled continuously between the cartridge's 16-pixel steps.
PATHS=[
    [(-32,688),(208,688),(240,672),(272,672),(304,688),(560,688),(592,672),(624,672),(656,688),(725,688)],
    [(1092,688),(1152,688),(1216,656),(1248,656),(1312,688),(1776,688)],
    [(1761,592),(1792,576),(1869,576)],
    [(1921,576),(1952,576),(2048,624),(2096,672)],
    [(2176,672),(2208,656),(2320,656),(2384,688),(2496,688)],
    [(2464,592),(2496,576),(2592,576)],
    [(2816,576),(2848,576),(2880,576),(2912,592),(2944,624)],
    [(1872,608),(1920,608)],[(2590,624),(2820,624)]
]
BRIDGES=[
    [(350,624),(384,608),(432,608),(496,640)],
    [(348,496),(384,480),(464,480),(512,464),(568,464),(608,480)],
    [(1520,576),(1584,576),(1616,560),(1664,560)],
    [(2976,640),(3024,656),(3168,656)],
    [(2944,464),(3104,464),(3136,480)],
    [(3072,544),(3200,480),(3248,480)],
    [(3600,656),(3664,688),(3840,688)]
]
THORNS=[
    [(1872,608),(1920,608)],[(2592,624),(2816,624)],
    [(3168,656),(3360,656),(3424,624),(3456,592),(3488,576),(3536,576)]
]

def top(line,x):
    # Round only the corners, keeping the centers and spans exact.
    return .24*ramp(x-3,line)+.52*ramp(x,line)+.24*ramp(x+3,line)

def branch(set_,line,a,end,seed):
    lib=set_.library
    rng=random.Random(seed)
    L=end-a
    mid=(a+end)*.5
    cy=top(line,mid)
    b=Brush(lib,f'Bough{seed}')
    def xyz(u,v,inflate=0):
        x=a+v*L
        theta=u*tau
        sy,sz=cos(theta),sin(theta)
        variation=sin(x*.175+theta*3)+.54*sin(x*.06-theta*5)+.32*sin(x*.57+theta*7)
        rad=11.62+variation*.68+inflate
        y=power(sy,.85)*rad*1.04
        z=power(sz,.87)*rad-10
        if sz>0:z=lerp(z,1.02*inflate,sm((sz-.62)/.25))
        return V((x-mid,y,z+cy-top(line,x)))
    def bark(u,v):
        x=(a+v*L)
        sw=sin(x*.079)+.7*sin(x*.19+u*13)
        grain=sin(42*u+sw)+.62*sin(u*115+x*.08+sw*1.4)
        return mix('794332','d5924c',.46+.24*grain+.14*sin(12*u))
    segments=max(12,round(L/3.1))
    b.surface(26,segments,xyz,bark,WOOD,ao=lambda u,v:.8+.2*sin(tau*u))
    # Knotted grain curls in both directions around the trunk.
    for j in range(int(L/4.5)):
        v=rng.random()
        u=rng.uniform(.383,.689)
        size=min(28,L*.41)*rng.uniform(.58,1.79)
        v=min(v,1-size/L)
        color=rng.choice(['74402b','754335','ad5d38','eda65a','dda264'])
        coords=[xyz(u+.018*sin(t*.8+j*3)+.01*t/8,v+t/8*size/L,.056) for t in range(9)]
        r=rng.uniform(.27,.76)
        b.tube(coords,lambda t:r*(.045+.955*sin(pi*t)**.54),color,WOOD,5)
    for j in range(int(L/57)):
        x=mid+rng.uniform(-.36,.36)*L
        o=V((x-mid,-11.61,cy-top(line,x)-11.3))
        R=ry(rng.uniform(-15,15))@rx(92)
        b.ball(o,(4,.56,2.1),'764130',WOOD,12,6,ry(4))
        b.hoop(o,(4.25,2.47),.61,'e1904c',WOOD,16,5,R)
    def moss(u,v):
        x=a+v*L
        drip=.0125*sin(x*1.12)+.014*sin(x*.28)+.016*sin(x*.69)
        q=.07+u*(.36+drip)
        return xyz(q,v,.035+1.38*(sin(u*pi)**.49))
    def velvet(u,v):
        edge=sm((u-.65)/.35)
        tone=mix('75c521','bcdd38',.48+.42*sin((a+v*L)*.58)-.12*sin(u*6))
        return mix(tone,'1c7c34',edge)
    b.surface(10,max(12,round(L/1.41)),moss,velvet,LEAF,False)
    for j in range(round(L/3.52)):
        x=rng.uniform(a,end)
        p=xyz(.408,(x-a)/L,1)
        R=ry(rng.uniform(-29,29))
        r=rng.uniform(1.03,2.67)
        b.ball(p,(r,1.29,r*.86),rng.choice(['74b83e','30a145','8dcb2e','9ace38']),LEAF,7,5,R)
    # Cover a few steps with exposed, rounded slices of wood.
    for j in range(max(1,int(L/60))):
        v=rng.uniform(.12,.88)
        p=xyz(.30,v,1.66)
        for i in range(6):
            jitter=V((rng.uniform(-5.8,5.8),rng.uniform(-2.5,2.5),0))
            b.ball(p+jitter,(rng.uniform(.84,2.85),1.62,.44),'be733a',WOOD,7,4)
    for j in range(int(L/9)):
        x=rng.uniform(a,end)
        set_.put('Tuft'+str(rng.choices([0,1,2],[6,2,1])[0]),x,top(line,x)-.49,rng.choice([6,10,8]),rz(rng.uniform(-35,35)),rng.uniform(.66,1.16))
    for j in range(int(L/62)):
        x=mid+rng.uniform(-L*.33,L*.33)
        if 670<x<1160:continue
        pts=[]
        for m in range(33):
            t=m/32
            angle=pi*.60+t*(tau*1.27)
            local=x+34*(t-.4)
            pts.append((local-mid,13.29*cos(angle),cy-top(line,local)-10.7+12.84*sin(angle)-3*sin(pi*t)))
        b.tube(pts,lambda t:1.3+.80*sin(t*pi),'4b9f30',LEAF,9)
        b.tube([V(q)+V((.99,-.79,.15)) for q in pts],.36,'c6dd3d',LEAF,5)
    set_.put(b.name,mid,cy,0)

def endcap(lib):
    rng=random.Random(1884)
    b=Brush(lib,'Stump')
    # A cross-cut log with scalloped rim, pith, growth rings and torn bark.
    b.lathe((0,0,0),[(-94,0),(-93,23,16),(-69,21,15),(-20,20,13),(-7,19,14),
        (-3.7,20,14.6),(-1.3,19.9,14.69),(-.06,18.45,13.34),(-.11,0)],
        lambda u,v:mix('7a4131','eba55d',.49+.29*sin(u*tau*6)+.18*sin(u*tau*13)),WOOD,28)
    for j in range(24):
        theta=tau*j/24
        def pt(t):
            a=theta+.06*sin(t*11+theta*8)+.05*sin(t*6+theta)
            return V(((20.1+2.48*t)*cos(a),(14.25+1.51*t)*sin(a),-3.1-87*t))
        r=rng.uniform(.44,1.73)
        b.tube([pt(i/18) for i in range(19)],lambda t:r*(.12+.88*sin(t*pi)**.5),rng.choice(
            ['9e512e','744031','f1ab5a','bd703b','7b4432']),WOOD,6)
    b.ball((0,0,-.63),(18.24,13.63,1.03),'ffd185',WOOD,28,8)
    for i in range(6):
        r=1.18+i*2.58
        b.tube([(r*cos(a)+1.27*sin(a*2+i*.48)-2,r*.72*sin(a)+.33*cos(a*4)+.52,.36-.53*(r/16)**2)
                for a in (j*tau/32 for j in range(32))],.31,'ce824a',WOOD,5,True)
    for j in range(6):
        p=rz(60*j)@V((13.7,0,.15))
        b.tube([p,p*.83+Y,p*.61],lambda t:.55*(1.01-t),'7f402b',WOOD,5)
    b.hoop((0,0,-1.1),(18.39,13.74),1.01,'ffca83',WOOD,32,7)

def bridge(set_,line,index):
    b=Brush(set_.library,f'Twist{index}')
    a,z=line[0][0],line[-1][0]
    mid=(a+z)*.5
    cy=top(line,mid)
    rng=random.Random(120+index)
    L=z-a
    def rope(i,j):
        x=a+j*L
        A=i*2*pi/3+(x-a)*tau/58
        if i==3:A=(x-a)*tau/46
        thick=sm(j*38)*sm((1-j)*38)
        r=(10.25 if i==3 else 5.88)*(.64+thick*.36)
        return V((x-mid,r*cos(A),cy-top(line,x)-10+r*sin(A)-4.42*(1-thick)))
    for i in range(4):
        col=['81cd2c','63bd39','b9d93c','298e49'][i]
        r=[5.83,5.56,5.05,1.92][i]
        def dye(u,v):
            return mix('167849',col,.69+.31*cos(tau*u))
        m=round(L/2.18)
        pts=[rope(i,j/m) for j in range(m+1)]
        b.tube(pts,r,dye,LEAF,14 if i!=3 else 9)
        for p in (pts[0],pts[-1]):b.ball(p,r,col,LEAF,10,7)
    for x in range(a+3,z,46):
        set_.put('Tendril',x,top(line,x)+6,-3,ry(rng.uniform(-39,36)),rng.uniform(.51,.91))
        set_.put('Tendril',x+10,top(line,x+10)+10,0,ry(170),rng.uniform(.58,.93))
    set_.put('Sprig0',mid+7,cy+4,5,ry(-18),.88)
    set_.put(b.name,mid,cy,0)

def spikes(lib):
    b=Brush(lib,'Bramble')
    b.ball((0,0,-5.7),(10.43,9.77,7.42),'184944',LEAF,14,8)
    for j in range(8):
        R=rz(45*j+12)@ry(48 if j%2 else 37)
        b.lathe(R@Z*2-Z*3.6,[(-5,0),(-4,4.2),(-2,5.31),(1,4.04),(6,1.52),(12,0)],
            lambda u,v:mix('12534b','b8de52',v),GLOSS,8,R)
    b.lathe((0,0,0),[(-5,0),(-4,6.6),(0,5.9),(1,5.25),(6,2.85,2.93,.45),(13,0,0,1.61)],
            lambda u,v:mix('508f37','f6ffe6',sm(v*1.18)),SATIN,11)
    b.hoop((0,0,.1),5.54,.85,'bcd63d',LEAF,13,6)

def briar(set_,line,index):
    # A continuous dark core keeps the silhouette unbroken at the bends.
    first,last=line[0][0],line[-1][0]
    midpoint=(first+last)*.5
    cy=top(line,midpoint)
    b=Brush(set_.library,'Briar%d'%index)
    n=round((last-first)/2)
    for sign in (1,-1):
        ps=[]
        for i in range(n+1):
            t=i/n;x=lerp(first,last,t)
            a=x*.148
            ps.append((x-midpoint,sign*3.28*cos(a),cy-top(line,x)-6.91+sign*2.6*sin(a)))
        dye=lambda u,v:mix('134343','379950',.49+.49*cos(tau*u))
        b.tube(ps,lambda v:6.95*(.62+.38*sm(min(v,1-v)*n*.32)),dye,LEAF,10)
    set_.put(b.name,midpoint,cy)
    for x in range(first+8,last,16):
        slope=atan2(top(line,x+8)-top(line,x-8),16)
        set_.put('Bramble',x,top(line,x)-2,0,ry(slope*180/pi))

def make(set_):
    lib=set_.library
    endcap(lib);spikes(lib)
    for i,L in enumerate(PATHS):
        n=max(1,round((L[-1][0]-L[0][0])/108))
        for j in range(n):
            branch(set_,L,lerp(L[0][0],L[-1][0],j/n),lerp(L[0][0],L[-1][0],(j+1)/n),156+i*20+j)
    for j,L in enumerate(BRIDGES):bridge(set_,L,j)
    for i,L in enumerate(THORNS):briar(set_,L,i)
    for x,y,s in [(1528,656,1.21),(1576,672,1.21),(1776,583,.83),(1856,576,.87),
                  (1936,576,.93),(2080,657,.8),(2480,584,.78),(2575,576,.84),
                  (2832,576,.83),(2929,611,.89)]:
        set_.put('Stump',x,y,.6,I,(s,1.07,1.65))
    for x,y in [(144,688),(260,672),(446,688),(612,672),(1231,656),(1505,660),(1623,688),
                (1744,652),(2216,656),(2255,656),(2511,576),(2811,579)]:
        set_.put('Sprig1',x,y+1,7,rz(-21),1.11)
