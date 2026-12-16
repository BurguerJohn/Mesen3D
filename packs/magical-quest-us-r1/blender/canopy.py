"""Parallax set dressing, sky islands and cloud sea."""
from atelier import *
import random
from garden import leaf

def cloud(lib,id):
    b=Brush(lib,f'Cloud{id}')
    rng=random.Random(29+id*11)
    clusters=[(-33,4,1,17),(-22,3,7,22),(0,5,10,28),(24,5,7,19),(36,4,1,15)]
    for i,(x,y,z,r) in enumerate(clusters):
        r*=rng.uniform(.8,1.14)
        z*=rng.uniform(.68,1.3)
        if id==2:z*=.37;r*=.87
        b.ball((x,y,z),(r*1.07,r,r*.84),'fffaff',CLOUD,16,9)
        for j in range(3):
            q=V((x+rng.uniform(-r,r)*.67,-r*rng.uniform(.48,.88),z-r*.29))
            size=r*rng.uniform(.34,.71)
            b.ball(q,(size*1.14,size,size*.82),'faf9ff',CLOUD,12,7)
    if id==0:
        b.ball((0,5,-21),(55,29,26),'f5efff',CLOUD,18,9,shape=.77)

def sky_tree(lib,j):
    b=Brush(lib,f'Island{j}')
    rng=random.Random(j+1992)
    b.curve([(5,0,-7),(3,0,10),(-4,2,22),(6,2,35),(8,-1,50)],
            lambda t:8.36-5*t,'b2744e',WOOD,10)
    for s in (-1,1):
        b.curve([(0,0,12),(6*s,-1,20),(19*s,0,26),(21*s,0,41)],
            lambda t:5.23-3.58*t,'9f6243',WOOD,10)
        b.curve([(3,0,5),(13*s,-3,1),(23*s,0,-2)],lambda t:4.73-4.6*t,'855345',WOOD,8)
    b.ball((0,1,-3),(38,23,10),'5fad4e',LEAF,16,9)
    b.ball((0,2,-10),(32,19,13),'765441',WOOD,16,9)
    for i in range(19):
        a=tau*i/19
        r=rng.uniform(4.6,10.8)
        b.ball((cos(a)*27,sin(a)*14,-2),(r,r,r*.8),'6eb23f',LEAF,9,6)
    for x,y,z,r in [(-20,3,42,19),(2,4,51,27),(19,5,44,21)]:
        for k in range(10):
            a=k*tau/10
            s=r*rng.uniform(.34,.69)
            p=V((x+r*.69*cos(a),y+rng.uniform(-9,9),z+r*.68*sin(a)))
            hue=mix('1c8057','6cbf43' if j else '42b483',rng.random())
            b.ball(p,(s,s*.96,s),hue,LEAF,10,7)
        b.ball((x,y-2,z),r,'55b547' if j else '33a564',LEAF,14,9)
        for k in range(7):
            p=(x+rng.uniform(-r,r)*.81,y-r*.93,z+rng.uniform(-r,r)*.58)
            b.ball(p,rng.uniform(1.36,2.91),rng.choice(['ff5484','ff8161','ffe065']),GLOSS,7,5)

def mast(set_,x,low,high,depth,size,layer=0):
    rng=random.Random(round(x*10+depth))
    n=max(1,round((low-high)/(96*size)))
    dz=(low-high)/n
    for j in range(n):
        kind=2 if j==n-1 else (j%2)
        A=I
        hue=(1,1,1) if layer==0 else (.77,1,1.15)
        set_.put(f'Vine{kind}',x,low-dz*j,depth,A,(size,size,dz/96),layer,hue)

def make(set_):
    rng=random.Random(3648)
    for j in range(3):cloud(set_.library,j)
    for j in range(2):sky_tree(set_.library,j)
    for x,bottom,top,d,s in [(-12,728,353,70,1.26),(195,706,265,43,1.04),(312,702,291,48,1.06),
                             (536,729,444,50,.97),(974,508,287,80,.86),(1363,747,390,51,1.07),
                             (1421,734,234,73,.98),(1695,715,384,52,1.08),(1855,540,264,70,.82),
                             (2056,716,406,56,1.16),(2256,672,239,74,.95),(2413,737,396,54,1.01),
                             (2712,657,292,48,1.15),(3038,780,414,54,1.28),(3158,769,574,43,.83),
                             (3279,702,344,56,1.11),(3770,766,634,54,1.02)]:
        mast(set_,x,bottom,top,d,s)
    # Pin the few hanging pickups that don't sit close to a trunk.
    for i,(x,y,direction) in enumerate([(168,664,1),(296,616,1),(568,536,-1),(1384,616,-1),
                        (1448,632,-1),(1672,632,1),(2392,632,1),(2744,520,-1)]):
        b=Brush(set_.library,'Pedicel%d'%i)
        pts=path([(22*direction,32,9),(16*direction,29,17),(7*direction,18,18),(0,2,6)],4)
        b.tube(pts,lambda t:1.24-.59*t,'4f9933',LEAF,7)
        leaf(b,pts[7],ry(-direction*65),9,4,-1.55,'95db34','177a38',1,.58)
        set_.put(b.name,x,y,0)
    # Near clumps are kept behind the front edge of the walking surface.
    for start,end,base,high in [(-64,101,711,116),(632,711,710,95),(1115,1181,715,94),
                            (1684,1795,716,43),(1813,2081,704,89),(2417,2878,707,108),
                            (3701,3880,708,127)]:
        for x in range(start,end,22):
            h=high*(1-sat(abs(x-(start+end)*.5)/((end-start)*.54))**1.45)
            if start<0:h=high*(1-sm(x/137))
            for j in range(1+int(h/32)):
                y=base-j*31-rng.uniform(0,18)
                d=32+16*j+rng.uniform(-7,9)
                if 650<x<1143:d+=56
                k=rng.choice([0,1,2,3,3])
                set_.put(f'Bower{k}',x+rng.uniform(-6,6),y,d,rz(rng.uniform(-37,38)),rng.uniform(.86,1.72))
    # Rolling cloud bank with a hollow under the first jumping arc.
    coast=[(-200,678),(0,693),(75,714),(178,757),(267,722),(528,729),(661,713),
           (924,736),(1168,721),(1442,727),(1691,708),(1837,680),(2007,706),
           (2130,759),(2423,716),(2584,662),(2718,647),(2910,705),(3022,759),
           (3340,753),(3550,717),(3800,742)]
    for x in range(-114,3930,50):
        h=ramp(x,coast)
        depth=rng.uniform(38,70)
        s=rng.uniform(.89,1.43)
        set_.put('Cloud0',x,h+29,depth,I,(s,s,.97*s))
        if rng.random()<.8 and not 659<x<1150:
            set_.put(f'Bower{rng.choice([0,2,3])}',x-15,h+6,depth-27,rz(rng.uniform(-44,35)),rng.uniform(.8,1.26))
        set_.put('Cloud0',x-12,h+55,-37,I,(1.37,1.48,1.43))
    # Half-speed layer. The islands pass behind the plants on the game plane.
    for x in range(-145,2310,67):
        y=685+19*sin(x*.046)+rng.uniform(-15,14)
        set_.put('Cloud0',x,y+24,198,I,(1.56,1.1,1.88),1)
        if rng.random()<.73:
            set_.put('Cloud1',x+34,y-16,263,I,(1.67,1,1.04),1)
    for x in range(-147,2260,252):
        mast(set_,x,706,rng.uniform(287,540),178,rng.uniform(.46,.76),1)
    for x,y,r in [(140,631,.7),(390,596,.73),(791,621,1.06),(1240,571,.84),(1575,624,1.16),(1860,564,.85)]:
        set_.put('Island%d'%rng.randrange(2),x,y,142,rz(rng.uniform(-17,14)),r,1)
    # High sails break up the sky without closing it over the player.
    for i in range(38):
        x=rng.uniform(-97,1360); y=rng.uniform(267,600)
        size=rng.uniform(.34,1.29)
        set_.put(f'Cloud{1+i%2}',x,y,238+rng.uniform(35,157),rz(rng.uniform(-15,15)),(size,1,size*.73),2)
    for i in range(22):
        set_.put('Cloud1',i*57,635+sin(i*8)*12,394,I,(1.84,1,1.62),2)
