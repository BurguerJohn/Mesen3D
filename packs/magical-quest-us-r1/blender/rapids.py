"""Animated river objects and aquatic cast for Treetops."""
from atelier import *
import random

def log(lib):
    rng=random.Random(72)
    b=Brush(lib,'Bobbin')
    r=15.65
    def xyz(u,v):
        a=tau*u
        w=r+.5*sin(a*17+3.2*v)+.32*cos(a*23+v*4)
        return V((w*cos(a),-11.4+v*47,w*sin(a)))
    def dye(u,v):
        grain=.27*sin(tau*u*13+2*v)+.16*sin(tau*u*22-4*v)+.1*sin(v*13+u*55)
        return mix('83352c','e67336',.48+grain)
    b.surface(52,14,xyz,dye,WOOD,rev=True)
    for i in range(38):
        u=i/38
        ps=[xyz(u+.004*sin(i*2+v*.73),v/18) for v in range(19)]
        b.tube(ps,lambda t:.23+.48*sin(pi*t),rng.choice(['97432b','72332d','ffc45b','ce642c']),WOOD,5)
    for z in (-11.41,35.59):
        b.ball((0,z,0),(15.88,.98,15.9),'bf5730',WOOD,25,9)
        b.ball((0,z-.58,0),(14.18,1.22,14.18),'ffb46c',WOOD,32,11)
        for j in range(5):
            rad=2.21+2.49*j
            c=V((.94,z-1.88+.75*(rad/14.1)**2,-.51))
            ps=[c+V(((rad+.19*sin(a*5))*cos(a),0,rad*sin(a))) for a in (tau*k/36 for k in range(36))]
            b.tube(ps,.42,'d06538' if j%2==0 else 'ed8651',WOOD,6,True)
        b.hoop((0,z-.84,0),14.3,.71,'8c3a2c',WOOD,32,7,rx(90))
        for angle,length in [(24,4.82),(145,2.67),(192,4.21),(315,2.47)]:
            origin=V((0,z-1.56,0))
            b.tube([origin+ry(angle+i*3)@Z*(15-i*length/3) for i in range(4)],
                   lambda t:1.37*(1-.99*t),'86432b',WOOD,6)
    b.ball((5,-1,14.39),(2.56,3.15,1.94),'ffd38c',WOOD,12,7)

def starfish(lib):
    b=Brush(lib,'Starfish')
    for j in range(5):
        R=ry(j*72)
        b.lathe((0,0,0),[(-1,2.33),(.4,2.91),(4,1.87),(7,.85),(8,0)],
            lambda u,t:mix('ffe96a','ffa12b',t),SATIN,10,R)
        for z in (4.02,5.43):
            b.ball(R@V((0,-1.83+(z-4)*.244,z)),.33,'fffda8',VELVET,7,5)
    b.ball((0,0,0),(4.29,3.39,4.2),'ffdc3e',SATIN,17,9)
    b.joint(1,'Eyes')
    for s in (-1,1):
        b.ball((1.37*s,-3,.72),(1.35,.89,1.64),'fffae7',EYE,12,8)
        b.ball((1.22*s,-3.77,.75),(.54,.39,1.04),'2e143a',INK,9,5)
        b.ball((1.21*s,-4.08,1.25),.22,'ffffff',LIT,7,4)
        b.ball((2.62*s,-2.56,-.29),(.83,.56,.49),'ff8348',VELVET,8,5)
    b.curve([(-1.99,-3.07,-.65),(-.38,-3.39,-1.61),(1.27,-3.28,-1.17),(2.09,-3.04,-.37)],.26,'8b3b27',INK,5)
    b.joint(2,'Snap')
    b.ball((0,-3.04,-1.66),(2.03,.68,1.54),'490f31',INK,12,8)
    b.ball((0,-3.42,-2.06),(1.55,.52,.63),'ec4042',SATIN,10,7)

def swimmer(lib):
    b=Brush(lib,'Otter')
    b.ball((0,0,0),(5.42,9.54,5.29),'a45129',VELVET,17,11)
    b.ball((0,-1,-2.2),(4.43,7.59,4),'ffdb8d',SATIN,16,10)
    b.joint(1,'Whiskers')
    b.ball((0,0,0),(6.48,6.44,6.1),'c78239',VELVET,19,11)
    b.ball((0,-3.39,-1.2),(5.69,5.03,3.87),'e69245',VELVET,24,14)
    b.ball((0,-6.99,-2.27),(3.84,1.47,1.97),'4f2330',INK,18,12)
    for s in (-1,1):
        b.ball((s*4.91,1.44,3.96),2.18,'975036',VELVET,10,8)
        b.ball((s*5.04,.21,4.35),1.32,'ebb270',VELVET,9,6)
        b.ball((s*2.8,-4.16,1.32),(2.51,2.49,3.39),'fff1cf',EYE,14,8)
        b.ball((s*2.58,-6.23,1.31),(1.49,1.37,2.33),'3e1b2d',INK,13,8)
        b.ball((s*2.44-.54,-7.29,2.08),.56,'ffffff',LIT,7,5)
        b.ball((s*2.29,-6.21,-1.26),(3.01,2.32,1.89),'ffe5ae',SATIN,21,12)
        b.curve([(s*.81,-5.41,3.24),(s*2.38,-5.58,4.34),(s*4.17,-4.13,4.23)],
                lambda t:.11+.21*sin(pi*t),'622c22',INK,9)
        for i in range(2):
            b.curve([(s*3.74,-8.27,-1),(s*5.45,-7.41,-1.79+i*1.76),(s*8.21,-6.73,-2.8+i*2.69)],
                lambda t:.22-.173*t,'532132',VELVET,5)
    b.ball((0,-8.22,-.15),(2.38,1.58,1.62),'321932',GLOSS,14,9)
    for s in (-1,1):
        b.box((s*.82,-8.37,-3.27),(1.52,1.42,2.28),.34,'fffaf6',EYE,ry(s*6))
        for j in (-1,1):
            b.ball((s*(2.83+.41*j),-8.46,-1.23+j*.34),.19,'9d542d',VELVET,8,6)
    b.ball((-.68,-9.68,.32),(.76,.21,.31),'c5daf5',LIT,11,7)
    b.joint(2,'Brush')
    b.curve([(0,0,0),(0,4,-.41),(0,9,2.09),(0,13,5.89),(0,17,4.36)],
            lambda u:1.12+2.12*sin(pi*u),lambda a,t:mix('9d4f28','ffcb67',t),VELVET,11)
    for j in range(4):
        b.joint(3+j,'Paddle')
        b.ball((0,-1,-1),(1.73,3.34,1.69),'ae562a',VELVET,12,7)
        for k in (-1,0,1):
            b.ball((k*.87,-3.56,-1.31),(.62,1.51,.77),'fac371',SATIN,9,5)

def make(lib):
    log(lib);starfish(lib);swimmer(lib)
