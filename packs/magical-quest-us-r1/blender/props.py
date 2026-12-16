"""Pickups and action props."""
from atelier import *
from garden import leaf

def insignia(b,y,size,color,mat=INK):
    for x,z,r in [(0,-.22,.76),(-.69,.52,.44),(.69,.52,.44)]:
        b.ball((x*size,y,z*size),(r*size,.51*size,r*size),color,mat,18,10)

def crate(lib,name,main,bevel,shine,dark):
    b=Brush(lib,name)
    b.box((0,0,0),(15.93,14.4,15.92),1.85,main,GOLD)
    b.box((0,-6.85,0),(14.94,1.9,14.93),.78,bevel,GOLD)
    b.box((0,-7.67,0),(12.57,1.16,12.57),.52,shine,SATIN)
    b.box((0,-7.98,0),(11.96,.89,11.96),.4,main,SATIN)
    insignia(b,-7.94,4.33,dark,SATIN)
    for x in (-6,6):
        for z in (-6,6):
            b.ball((x,-7.85,z),.61,shine,GOLD,9,6)
    b.box((0,-6.41,7.36),(11,1.05,1),.4,shine,SATIN)

def chest(lib):
    b=Brush(lib,'Chest')
    b.box((0,0,0),(31.9,21.55,31.91),3.5,'cf6111',GOLD)
    b.box((0,-9.21,0),(30.4,4.5,30.4),1.99,'ffbe21',GOLD)
    b.box((0,-10.78,0),(26,2.74,26),1.31,'823015',SATIN)
    b.box((0,-11.78,0),(24.48,2.37,24.48),1.16,'db8c17',GOLD)
    for i in (-1,1):
        for j in (-1,1):
            b.ball((i*12,-11.55,j*12),(2.93,2.17,2.93),'ffcf33',GOLD,16,10)
            b.ball((i*12-.62,-13.46,j*12+.84),.74,'fff7aa',LIT,8,5)
    insignia(b,-12.46,9.89,'713217',SATIN)
    insignia(b,-13.23,9.06,'ffbd34',GOLD)
    b.hoop((0,-16.41,-2.31),5.68,.49,'ffc64d',GOLD,22,7,rx(90))
    for i in [-1,1]:
        b.ball((i*1.58,-17.49,-.47),(.70,.39,1.99),'643417',INK,11,7)
    b.ball((0,-17.44,-2.87),(1.67,.79,1.09),'65371f',INK,12,7)
    b.curve([(-3.42,-17.18,-3.36),(0,-17.71,-5.31),(3.42,-17.18,-3.36)],.39,'733e20',INK,7)

def berry(lib):
    for j in range(2):
        b=Brush(lib,['Berry','Pear'][j])
        dye=lambda u,v:mix('bb0654','ff346d',sm(v*1.47))
        if j:
            b.lathe((0,0,0),[(-7.69,0),(-7.18,3.23),(-5.53,5.27),(-2.6,6.79),(.46,6.52),
                 (3.84,4.55),(5.86,2.54),(7.5,.89),(7.61,0)],dye,GLOSS,24)
        else:
            b.lathe((0,0,0),[(-7.61,0),(-7.5,2.87),(-6.37,4.72),(-4.26,6.65),(-.92,7.72),
                  (2.33,7.58),(4.28,6.54),(5.45,5.23),(5.76,3.62),(5.14,2.34),(4.27,0)],dye,GLOSS,24)
            b.curve([(0,0,4),(.58,.2,7.35),(-.54,1.31,9.96)],lambda t:.91-t*.46,'70411e',WOOD,7)
            for i in (-1,1):
                leaf(b,(0,-1.64,5.66),ry(64*i)@rx(11),7.6,3.9,-1.1,'b3e634','449f37',2,.37,.83)
        b.ball((-3.23,-5.67,2.34),(1.57,.39,1.98),'ffcada',EYE,14,9,rx(-21)@ry(39))
        b.ball((-5.23,-5.16,.29),.714,'ffbcca',EYE,10,6)
    b=Brush(lib,'Propeller')
    for s in (-1,1):
        b.curve([(0,0,0),(s*2,0,4),(s*6,0,7),(s*9,0,8.3)],lambda t:.81+.1*t,'70c137',LEAF,8)
        leaf(b,(s*7,0,7.01),ry(s*72)@rx(47),22,5.37,-3.17,'c8ff44','1db146',2,.26,.31)
    b=Brush(lib,'Seedling')
    b.curve([(0,0,0),(-.75,.1,3),(0,0,6)],.71,'45b33b',LEAF,6)
    for s in (-1,1):
        leaf(b,(0,0,5),ry(s*58),7.5,3,-2,'afe543','42bc36',2,.56,.16)

def coin(lib):
    b=Brush(lib,'Ducat')
    b.ball((0,0,0),(5.72,2,7.28),'e8940d',GOLD,24,10,shape=.75)
    b.hoop((0,-1.2,0),(4.97,6.32),.88,'ffda2e',GOLD,24,8,rx(90))
    b.ball((0,-1,0),(4.28,1.29,5.89),'ffb803',GOLD,20,10)
    insignia(b,-1.55,3.04,'af4b0a',SATIN)
    b=Brush(lib,'Heart')
    for s in (-1,1):b.ball((s*2.43,0,1.28),(3.98,3.44,4.73),'fd244a',GLOSS,16,9,ry(32*s))
    b.lathe((0,0,0),[(-6.66,0),(-2.81,4.1,2.8),(-.1,5.87,3.39),(.92,5.69,3),(2.6,0)],'ff1942',GLOSS,16)
    b.ball((-2.83,-2.99,3.05),(1.17,.43,.93),'fff4c1',LIT,10,7)
    b=Brush(lib,'Star')
    for j in range(5):
        A=ry(72*j)
        b.ball(A@Z*1.47,(1.62,1,2.39),'ffbf22',GOLD,8,6,A)
    b.ball((0,-.6,0),(2.18,.8,2.19),'fff67e',LIT,8,6)
    b=Brush(lib,'Spark')
    for i in (0,90):b.ball((0,0,0),(.46,.72,3.28),'fffac6',LIT,8,5,ry(i),1.58)
    b=Brush(lib,'Bubble')
    b.hoop((0,0,0),2.26,.29,'c0ecff',EYE,14,6,rx(90))
    b.ball((-.89,0,1.24),.58,'fffaff',LIT,9,6)

def step_cloud(lib):
    b=Brush(lib,'Puff')
    for j in range(10):
        a=tau*j/10
        p=V((cos(a)*14,4*sin(a),-.81+sin(3*a)*1.35))
        b.ball(p,(6.46,6.71,5.47),'d5dbff',CLOUD,14,9)
    b.ball((0,0,.11),(16.46,9.12,7.48),'ffffff',CLOUD,20,10)
    for x in (-8,0,8):b.ball((x,-5.52,1.39),(6.25,5,5.54),'f3fbff',CLOUD,12,8)
    b=Brush(lib,'Wisp')
    b.ball((0,0,0),(4,4,4),'ebf4ff',CLOUD,11,7)
    b.ball((-3,-1,.27),(2.7,2.7,3.19),'e7f1ff',CLOUD,10,6)
    b.ball((2.85,-.24,-1),(2.68,2.86,2.3),'fff6fb',CLOUD,10,6)

def make(lib):
    crate(lib,'Crate','feb725','ec7611','fff07a','943212')
    crate(lib,'Slate','9ca3b2','6f6981','fff8ec','433557')
    crate(lib,'Rose','e84354','b22e47','ffb782','782243')
    chest(lib);berry(lib);coin(lib);step_cloud(lib)
