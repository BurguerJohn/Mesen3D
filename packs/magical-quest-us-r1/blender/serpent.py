"""The giant serpent. Independent jaw, tongue, fangs, crest and overlapping scutes."""
from atelier import *
from garden import leaf
from ravine import ledge, far_shore
import random

plum='602048'
skin='c26879'
rose='eb9191'
cheek='f5b990'
chocolate='451638'
hide='332956'
blue='48558c'
bevel='9294ce'
sheen='c2bcee'
steel='e5e5ff'

def face(lib):
    b=Brush(lib,'Serpent')
    b.ball((0,1.85,1.57),(21.18,17.35,18.44),plum,VELVET,28,19)
    b.ball((0,.16,1.07),(20.47,17.96,17.28),skin,SATIN,39,27)
    b.ball((0,3.75,9.99),(20.52,17.33,15.17),hide,SATIN,27,16)
    b.ball((0,2.17,11.07),(20.04,17.52,14.63),blue,SATIN,40,26)
    # Pointed swept-back fin and fluted centre of the brow.
    b.curve([(0,1.13,21.86),(0,5.01,25.55),(0,14.3,28.18),(0,23.5,29.55)],
            lambda v:3.56*(1-v)+.13,bevel,METAL,10)
    b.curve([(0,-8,23.55),(0,-15,18.61),(0,-18.7,8.43)],
            lambda t:3.41-1.8*t,hide,SATIN,10)
    for s in (-1,1):
        R=rz(s*24)@ry(s*15)
        b.curve([(13*s,2,16),(17*s,5,21),(23*s,11,25),(27*s,19,28.6)],
                lambda v:5.72*(1-v)**1.27+.09,
                lambda u,v:mix(blue,steel,.26+.43*v+.17*cos(tau*u)),METAL,14)
        # Cheek and grin.
        b.ball((14*s,-10,-.02),(7.19,10.28,7.49),'d66f78',SATIN,38,24,R)
        b.ball((14.81*s,-14.69,-.18),(5.73,7.15,6.63),'e78080',SATIN,35,21,R)
        b.ball((18.51*s,-6.13,11.43),(2.83,4.92,4.88),hide,SATIN,20,14)
        b.ball((19.89*s,-6.31,11.61),(2.12,3.53,3.44),'f58c23',GOLD,20,13)
        b.ball((20.32*s,-6.88,11.83),(2.17,2.62,2.63),'ffcb38',GOLD,18,11)
        b.curve([(s*20,-8,.5),(s*18.62,-13.33,3.77),(s*15.28,-18.83,.27),
                 (s*10.13,-22.4,-2.18)],lambda v:.46+1.87*sin(pi*v),rose,SATIN,10)
        b.curve([(s*18.2,-14,1.73),(s*15.69,-17.54,-.51),(s*11.61,-21.82,-2.86),(s*7.02,-25.57,-4.36)],
                lambda v:.39+1.06*sin(pi*v),chocolate,INK,9)
        # Socket and asymmetrical furrow. The top of each eye is tucked under the helmet.
        orb=V((s*8.69,-13.42,10.64))
        b.ball(orb,(9.63,4.26,9.53),chocolate,INK,21,11,R)
        b.ball(orb-R@Y*.82,(8.35,4.33,8.67),'ffe4b6',SATIN,22,14,R)
        b.ball(orb-R@Y*1.73,(7.49,4.93,8.1),'fff8dd',EYE,20,14,R)
        b.curve([(0,-20,9.13),(s*4.51,-20.78,13.28),(s*12.74,-17.78,19.49),(s*18.54,-10,19.56)],
                lambda v:.74+3.21*sin(v*pi)**.65,hide,SATIN,14)
        b.curve([(s*.56,-21.44,11.84),(s*7.55,-22,17.52),(s*14.16,-17.99,20.66),
                 (s*20,-9.64,21.78)],lambda v:.25+1.75*sin(pi*v)**.6,bevel,METAL,11)
    # Broad upper muzzle. The underside is a continuous taper from the
    # rolled lip up to the nose bridge between the eyes.
    b.lathe((0,0,0),[(-4.86,0,0,0,-18),(-4.59,8,11,0,-20.55),
            (-3.87,12,13.12,0,-20.46),(-2.54,14.07,13.54,0,-20.26),
            (-.86,15.02,13.69,0,-20.05),(1.01,15.36,13.44,0,-19.97),
            (3.41,15.12,12.94,0,-19.46),(5.48,13.85,11.31,0,-19.12),
            (6.98,11.94,9.37,0,-18.82),(7.79,8.64,6.2,0,-18.56),
            (8.41,5.32,4.45,0,-18.35),(8.92,0,0,0,-17.85)],
            lambda u,v:mix('aa445a','ffa997',.23+.82*sin(pi*v)),SATIN,44,shape=.93)
    # A single long crease under each cheek connects to the corner of the mouth.
    for s in (-1,1):
        q=[(21.27,-12.42,.61),(20.03,-17.48,2.63),(18.12,-20.71,1.39),
           (15.46,-22.31,-.88),(13.54,-25.38,-2.47),(11.35,-28.48,-3.1),
           (8.84,-31.13,-3.75),(4.86,-32.69,-4.08),(0,-33.02,-4.11)]
        b.curve([(s*x,y,z) for x,y,z in q],lambda t:.16+.67*sm(t*5),chocolate,INK,10)
        b.curve([(s*x,y+.43,z+1.18) for x,y,z in q[:6]],
                lambda v:.17+1.43*sin(pi*v)**.74,'f5918f',SATIN,11)
        b.curve([(s*20.47,-14.61,3.82),(s*19.11,-17.79,3.81),(s*16.89,-20.21,2.13)],
                lambda v:.06+.37*sin(pi*v),'923553',INK,8)
        R=rz(s*16)@ry(29*s)@rx(-26)
        center=V((s*6.03,-28.14,5.27))
        b.ball(center,(4.94,4.64,4.47),lambda u,v:mix('da6069','ffaf9c',v),SATIN,26,15,R)
        b.ball(center-R@Y*3.65,(2.47,1.42,2.88),'af4b63',SATIN,22,13,R)
        b.ball(center-R@Y*4.36,(1.87,.92,2.14),'541532',INK,22,12,R)
        for x,y,z,r in [(9.12,-30.73,2.21,.49),(10.66,-29.97,1.06,.51),
                        (11.68,-28.41,2.94,.42),(12.72,-27.04,.83,.38)]:
            b.ball((s*x,y,z),r,'ac4551',SATIN,10,7)
        # Hooked ivory, darker at the root. A second tooth sits behind it.
        b.lathe((s*10.41,-27.93,-2.21),[
            (-16.41,0,0,-.86*s,.13),(-14.62,.5,.5,-.46*s,-.81),
            (-11.23,1.49,1.33,.17*s,-1.87),(-7.07,2.38,2.12,.34*s,-2.1),
            (-3.19,3.14,2.74,.23*s,-1.31),(-1.18,3.51,2.86),
            (.43,3.02,2.34),(1.86,0)],
            lambda u,v:mix('9a91c8','fffff3',.7-.28*cos(u*tau)-.23*v),SATIN,26)
        b.lathe((s*14.46,-21.94,-2.23),[(-6.15,0),(-2,1.68),(.7,2.02),(2,0)],
                'f4eaf7',SATIN,14)
    b.joint(1,'Glare')
    for s in (-1,1):
        p=V((s*8.88,-19.71,11.32))
        R=rz(16*s)@ry(-s*13)
        b.ball(p,(3.42,2.13,5.58),'3d1c3f',INK,23,15,R)
        b.ball(p+V((-.43*s,-1.41,-.31)),(2.41,1.14,4.38),'171329',INK,19,13,R)
        b.ball(p+V((-.87,-2.38,1.13)),.91,'fffffa',LIT,13,8)
        b.ball(p+V((.41,-2.51,-1.03)),.41,'b2d8ff',LIT,10,7)

    b.joint(2,'Blink')
    for s in (-1,1):
        b.ball((s*8.11,-16.2,10.67),(8.79,5.87,8.16),blue,SATIN,18,10,rz(20*s))
        b.curve([(s*2.27,-20.41,9),(s*6,-21,8.46),(s*12.62,-19.11,11.8)],1.05,hide,INK,9)
    b.joint(3,'Jaw')
    # The throat fans out towards the hinges. The lower teeth, lip and
    # tongue are attached to the same moving surface as the chin.
    b.lathe((0,0,0),[(-23.29,0,0,0,-10.94),(-22.97,5.67,4.96,0,-10.92),
            (-21.94,10.12,9.77,0,-11.27),(-19.47,14.39,13.39,0,-11.51),
            (-15.42,17.33,15.62,0,-11.62),(-11.18,18.78,16.51,0,-11.64),
            (-8.74,19.05,16.52,0,-11.94),(-6.45,19.13,16.87,0,-12.26),
            (-5.36,18.74,17.16,0,-12.41),(-4.71,17.81,16.74,0,-12.31),
            (-4.17,15.54,15.09,0,-12.08),(-4.02,0,0,0,-11.91)],
            lambda u,v:mix('af4561','ffbb9a',.28+.79*max(0,-sin(u*tau))-.21*cos(3*pi*v)),SATIN,44,shape=.95)
    b.ball((0,-16.71,-4.31),(16.23,12.17,1.72),'531330',INK,36,13)
    b.ball((0,-20.47,-3.38),(12.12,7.34,1.69),'df3358',SATIN,28,13)
    for s in (-1,1):
        b.curve([(15.27*s,-7.31,-4.59),(16.86*s,-13.54,-4.52),
                 (14.29*s,-20.76,-4.93),(9.88*s,-26.01,-5.26),(0,-28.68,-5.78)],
                lambda t:.47+.78*sin(pi*t*.69),'ef8679',SATIN,12)
        for j in range(2):
            b.lathe((s*(5+5.44*j),-26.47+j*2,-4.64),[(-1.96,0),(-.92,1.97),(.91,1.64),(3.78,0)],'fff5de',SATIN,14)
    b.joint(4,'Open mouth')
    b.ball((0,-14.76,-10.37),(16.9,11.42,11.36),'41162f',INK,32,18)
    b.ball((0,-23.78,-15.49),(9.51,4.32,4.57),'f34465',SATIN,24,13)
    b.curve([(0,-25.28,-11.74),(0,-27.11,-12.55),(0,-27.96,-14.08)],.37,'be1841',INK,8)

    b.joint(5,'Forked tongue')
    end=V((0,-16.26,-.11))
    b.curve([(0,0,0),(0,-5,-1.67),(1.21,-11.72,.36),end],lambda t:1.91-.85*t,'fa2450',SATIN,10)
    for s in (-1,1):
        b.curve([end,(s*1.81,-19.26,-.03),(s*4.08,-22.8,2.43)],
                lambda v:.11+1.01*(1-v),'ff456a',SATIN,8)

def armor(lib):
    b=Brush(lib,'Scute')
    # The segment is drawn facing right. The plated side sits above three
    # overlapping gold bands. Its long axis follows the incoming curve.
    b.ball((0,0,0),(10.11,12.73,14.84),hide,VELVET,20,12)
    for j in range(3):
        z=-7.82+j*4.3
        r=1-.064*(j-1)**2
        b.ball((-.09*j,-2.56,z),(10.13*r,11.63*r,6.27),
               lambda u,v:mix('984636','ffba52',.17+.83*sm((v-.06)*1.58)),SATIN,24,13)
        b.curve([(-8.42,-9.03,z-.56),(-4.65,-13.2,z-.81),(0,-14.11,z-.63),(5.54,-12.61,z+.83),(9.12,-7,z+3)],
                lambda v:1.03*sin(pi*v)**.55+.04,'ffe19b',SATIN,7)
    b.ball((-1.46,.43,6.79),(11.54,13.34,9.64),blue,SATIN,21,14)
    b.ball((-.41,-8.37,5.57),(11.53,5.59,8.48),hide,SATIN,21,12,ry(-18))
    b.hoop((-.61,-12.32,5.47),(9.52,6.71),1.03,bevel,METAL,23,7,ry(-18)@rx(90))
    b.ball((.11,-12.79,5.36),(8.89,3.25,6.54),'403764',SATIN,19,12,ry(-18))
    b.ball((1.5,-15.7,6.3),(3.08,1.35,2.84),bevel,SATIN,12,8)
    b.ball((.2,-16.71,7.12),.95,steel,LIT,9,5)
    b.curve([(1.41,0,13.11),(-2.47,.96,16.61),(-7.51,2.07,18.23)],
            lambda v:3.37*(1-v)+.08,'655991',SATIN,10)
    b=Brush(lib,'Spur')
    b.lathe((0,0,0),[(-4,0),(-3,5.87),(0,7.19),(6,5.7),(13,3.12),(23,0)],
            lambda u,v:mix('332548','8375bd',.29+.71*v),SATIN,14,ry(-88))
    for i in range(3):
        b.hoop((-3-5*i,0,0),6.79-i*1.63,.93,'fcac46',SATIN,16,7,ry(90))
    b=Brush(lib,'Sycamore')
    for j in (-1,0,1):
        leaf(b,(0,0,0),ry(46*j),10.18-abs(j)*2.48,3.8,-1.64,'a3e13b','20713f',1,.23)
    b.tube([(0,0,0),(-1,0,-2.62)],.49,'fcbe61',WOOD,6)

def grove(stage):
    rng=random.Random(429)
    ledge(stage,30,[(-48,176),(816,176)])
    stage.put('Gate',48,176,23,rz(22),(-1.02,1.02,1.02))
    for i,x in enumerate((161,258,362,526,619,758)):
        d=rng.uniform(47,68)
        stage.put('Cedar%d'%(i%2),x,176,d,rz(51*i),(1.1,1,.95),0,(.81,.85,1))
        stage.put('Crown1',x,-18,d,I,(1.68,1,1.18))
        stage.put('Bower3',x+17,168,27,rz(38),.83)
    for j in range(24):
        stage.put('Bower%d'%rng.randrange(4),j*34,rng.uniform(-20,-5),
                  14+rng.uniform(15,39),rz(j*97),rng.uniform(1.45,2.32))
    for j in range(16):
        stage.put('Bower%d'%rng.randrange(3),j*57+16,180,34,rz(j*71),rng.uniform(.7,1.16))
    for x in range(-176,1072,272):
        stage.put('Lagoon',x,147,155)
    far_shore(stage,23,-50)

def make(stage):
    spirit(stage.library)
    face(stage.library)
    armor(stage.library)
    grove(stage)

def spirit(lib):
    """The little laughing wisp which slips out of the defeated boss."""
    ink='385583'
    shade='77ace4'
    snow='f4ffff'
    b=Brush(lib,'Reveler')
    # Two overlapping tapers give the tail the S shape from the drawings.
    b.lathe((0,0,0),[(-20,0,0,-3,1),(-18,.97,1,-.2,1),(-16,1.73,1.4,1.8,1),
             (-13,3.7,3.1,1.6,1),(-11,6.96,5.53,.4,1),(-8,9.61,7.47),(-5,10.9,8.5),
             (-1,9.48,7.37),(3,6.6,5.78),(5,0)],
             lambda u,v:mix(shade,snow,.38+.54*v-.41*sin(tau*u)),SATIN,25)
    b.joint(1,'Imp | Snicker')
    b.ball((0,1,6),(9.38,7.6,8.88),'a9d9ff',SATIN,19,12)
    b.ball((0,-2,6.5),(8.76,5.73,8.17),snow,SATIN,22,12)
    b.ball((0,-5.53,2.1),(8.94,5.06,6.93),ink,INK,22,11)
    b.ball((0,-6,1.6),(8.59,5.26,6.01),snow,SATIN,22,11)
    # Wide laughing mouth and protruding tongue.
    b.ball((0,-8.89,2.6),(7.93,3.81,4.39),ink,INK,22,13)
    b.ball((0,-10.16,4.71),(7.78,2.81,2.27),snow,SATIN,20,12)
    b.ball((0,-11.73,5.74),(2.33,1.8,1.68),shade,SATIN,15,9)
    b.joint(2,'Tongue')
    b.ball((.46,-12.21,.04),(4.2,1.86,3.78),'a4dbff',SATIN,16,10,ry(-15))
    b.curve([(.19,-14,-.6),(.3,-14.36,.52),(.41,-14.04,1.74)],.21,ink,INK,6)
    b.joint(1)
    for s in (-1,1):
        b.curve([(0,-12.89,2.78),(s*3.38,-12.7,2.97),(s*6.22,-11.08,3.83),(s*8.41,-8.49,5.4)],
                lambda t: .29+.47*sin(pi*t),ink,INK,7)
        b.curve([(s*6.04,-1.81,11.02),(s*7.56,-2,13.92),(s*8.03,-1.22,18.88)],
                lambda v:3.51*(1-v)+.08,lambda u,v:mix('87beff',snow,v+.38),SATIN,10)
        b.ball((s*3.41,-7.08,8.73),(3.37,1.82,3.02),ink,INK,16,9,ry(-24*s))
        b.ball((s*3.26,-7.65,8.79),(2.83,1.73,2.41),snow,SATIN,16,9,ry(-24*s))
        b.ball((s*2.84,-9.23,8.67),(.96,.58,1.62),ink,INK,12,8)
        b.curve([(s*.07,-9.18,9.42),(s*3.66,-9.42,11.24),(s*7.63,-5.92,13.67)],
                lambda t:.3+.91*sin(t*pi),ink,INK,9)
        b.curve([(s*6.34,0,-4.42),(s*10.22,-1.81,-2.86),(s*12.79,-3.1,3.86)],
                lambda v:3.63-1.41*v,'b6dcff',SATIN,11)
    b.joint(3,'Hand L')
    for s in range(2):
        b.joint(3+s,'Hand R')
        b.ball((0,0,0),(3.66,2.94,3.72),snow,SATIN,14,9)
        for x in (-1,0,1):
            b.curve([(x*1.93,0,1.74),(x*3.13,-.62,5.26),(x*4.67,-1.46,7.27-abs(x)*1.73)],
                    lambda v:.96+.37*sin(v*pi),snow,SATIN,8)
            b.ball((x*4.67,-1.46,7.27-abs(x)*1.73),1.02,snow,SATIN,9,6)
        b.ball((-2.94,-1.92,.66),(1.76,1.43,2.46),snow,SATIN,11,7,ry(-39))
    b=Brush(lib,'Coma')
    b.curve([(0,0,0),(2,-1,-2.54),(2.72,-2.46,-5.02),(2.47,-3.25,-8.61)],
            lambda v:2.64-.88*v,'f7637d',SATIN,10)
    b.ball((2.47,-3.25,-8.61),(1.93,1.86,2.12),'ff8092',SATIN,14,7)
