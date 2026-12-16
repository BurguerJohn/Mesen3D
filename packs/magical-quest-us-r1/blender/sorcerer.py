"""The blue-robed magician. Designed around the silhouette in the cottage."""
from atelier import *
from cottage import star

IVORY='fff5e1'
WHITE='fdfeff'
MILK='efe9ff'
INK='291a38'
SPEC='432443'
ROBE='4959bc'
SKY='858bfd'
SEAM='292257'
GOLDEN='feb631'
SKIN='faa374'

def beard(b,p,points,width,col):
    ps=path(points,4)
    def r(t):
        return max(.074,width*(.21+.73*sin(t*pi)**.68+.28*cos(t*pi*.9)))
    b.tube([V(p)+q for q in ps],lambda t:(r(t)*.78,r(t)),col,SATIN,11,normal=Y)

def head(b):
    b.joint(1,'Silver brows')
    b.ball((0,0,0),(12.4,11.3,13.2),SKIN,SATIN,26,16)
    b.ball((0,-4.7,-.93),(13.41,9.57,8.72),'ffae7d',SATIN,28,16)
    b.ball((0,2.65,4.24),(13.39,12.04,12.37),MILK,SATIN,26,15)
    b.ball((0,-6.67,-9.73),(11.54,8.33,8.44),'e2e1f7',SATIN,22,13)
    for s in (-1,1):
        b.ball((s*12.77,.12,1.16),(3.86,2.96,4.54),SKIN,SATIN,15,10)
        b.ball((s*14.14,-1.72,1.31),(1.94,1.18,2.43),'d46d51',SATIN,12,7)
        for j in range(3):
            z=j*3.96-2
            beard(b,(s*10.24,1.04,z),[(0,0,0),(4.14*s,.61,.75),(8.51*s,1.65,3.14),
                 ((10.64-j*.45)*s,2.23,7.5+j*.51)],4.04-j*.28,['cdcce3','dbdbee','f9f6ff'][j])
        for j in range(3):
            beard(b,(0,0,0),[(0,-5.94+j*1.51,14+j*.56),
                (4.53*s,-8.47+j*2.26,13.22+j*.69),(10.56*s,-7.43+j*1.82,8.75+j*1.24),
                (13.74*s,-2.6+j*1.59,5+j*2.43)],3.24,WHITE)
        b.ball((s*7.1,-10.62,-1.06),(4.44,3.36,3.94),'ff9063',SATIN,16,10)
        b.ball((s*3.6,-11.48,3.31),(2.51,1.67,3.55),WHITE,EYE,16,12)
        b.ball((s*3.35-1.01,-13.05,2.41),(1.11,.58,1.88),INK,INKMAT,12,8)
        b.ball((s*3.35-1.21,-13.62,3),.45,WHITE,LIT,8,5)
        beard(b,(0,0,0),[(.41*s,-13.3,9.12),(3.45*s,-12.5,8.37),
             (7.57*s,-10,6.27),(10.67*s,-7.14,6.77)],2.02,WHITE)
        # Small wire reading glasses sit low on his nose.
        b.hoop((s*4.12,-13.87,2.29),(3.63,4.12),.48,SPEC,METAL,23,6,rx(91))
        b.curve([(s*7.49,-13.54,2.11),(s*10.61,-9,2.02),(s*12.63,-1.48,3.61)],.35,SPEC,METAL,6)
        b.ball((s*4.92,-14,4.78),(.85,.2,.33),WHITE,EYE,9,6,ry(-27))
        beard(b,(0,0,0),[(s*10.41,-7,-3),(s*9.3,-9.1,-8),(s*6.01,-9.56,-13.41),
                 (s*1.57,-10.25,-19.48)],3.83,MILK)
    b.tube([(-1.26,-14.11,3.24),(1.31,-14.11,3.24)],.38,SPEC,METAL,7)
    beard(b,(0,0,0),[(0,-8.11,-5.27),(0,-10.06,-10),(0,-10.78,-15.21),(-1.87,-10.05,-21.27)],6.87,WHITE)
    b.ball((0,-14.34,-.57),(4.62,4.64,3.87),'ffad76',SATIN,22,13)
    b.ball((-.94,-18.52,.31),(1.51,.74,.66),'ffddad',SATIN,11,7)
    b.joint(2,'Walrus moustache')
    for s in (-1,1):
        beard(b,(0,0,0),[(0,-14.32,-2.6),(s*3.9,-15.52,-3.72),
            (s*7.54,-14.26,-6.72),(s*10.7,-10.97,-5.31)],3.27,WHITE)
    b.joint(3,'Speaking')
    b.ball((0,-14.91,-7.61),(3.01,1.81,2.61),'5c2936',INKMAT,15,9)
    b.ball((0,-16.48,-8.46),(1.73,.52,.96),'ff6e60',SATIN,12,7)

def hands(b):
    b.joint(4,'Raised hand')
    b.ball((0,0,0),(5.38,3.36,5.67),WHITE,SATIN,18,12,shape=.87)
    b.hoop((0,0,-4.4),(3.36,3.29),1.44,'e4e3fc',SATIN,16,8)
    b.tube(path([(-2,0,-1.53),(-4.36,-1.65,.2),(-6.8,-1.06,1.74)],4),2.22,WHITE,SATIN,9)
    b.ball((-6.8,-1.06,1.74),2.22,WHITE,SATIN,12,8)
    for j in range(3):
        b.joint(5+j,'Finger %d'%j)
        b.ball((0,0,3.6),(1.97,2.11,5.07-j*.31),WHITE,SATIN,14,9,shape=.84)
    b.joint(8,'Other glove')
    b.ball((0,0,0),(5.64,3.31,4.33),WHITE,SATIN,16,10)
    for j in range(3):
        b.ball((3.6+j*2,-.25,j*1.84-1.71),(2.18,2.25,3.73),WHITE,SATIN,12,8,ry(41-j*8))
    b.ball((-2.02,-1.98,2.38),(2.25,1.91,4.36),WHITE,SATIN,12,9,ry(-27))

INKMAT=5
def make(lib):
    b=Brush(lib,'Magician')
    b.joint(0,'Indigo robe')
    # Draped bell shape with a wavy gold hem.
    def fold(u,v):
        a=u*tau
        curve=sin(a*5+.61)+.31*cos(a*9-.7)
        radius=22.6-6.81*sin(v*pi*.77)+curve*(1.92-1.46*v)
        return V((radius*cos(a)+6-9*v,radius*.81*sin(a)+4,3.23+46*v+(2.76-2.36*v)*curve))
    b.surface(55,13,fold,lambda u,v:mix('2f297b','6274e6',.29+.61*sin(v*pi)+.21*sin(u*tau*5)),VELVET)
    for v in [.024,.095]:
        b.tube([fold(j/64,v) for j in range(64)],.64 if v<.05 else .37,GOLDEN,GOLD,7,True)
    for j in range(12):
        a=(j+.53)/12
        star(b,fold(a,.18),1.94,R=rz((a+.25)*360))
    b.ball((-.38,1.98,39.42),(18.37,14.2,17.46),ROBE,VELVET,22,16)
    b.hoop((1.14,2,29.46),(16.44,13.49),2.1,'362455',SATIN,26,8)
    b.hoop((1.14,2,30.66),(16.71,13.69),.74,GOLDEN,GOLD,26,7)
    for s in (-1,1):
        q=(s*10.11-3,-1.53,4.1)
        b.ball(q,(10.07,13.19,5.41),'daa820',GOLD,20,12,rz(-11),.84)
        b.ball((q[0]-3,-11.34,4.21),(8.37,8.1,5.42),'ffe144',SATIN,18,11)
    for s in (-1,1):
        b.curve([(0,-6,48),(s*8,-7,42),(s*6,-12.1,35),(0,-14.11,32)],
                .87,GOLDEN,GOLD,8,5)
    b.ball((0,-15.41,31),(4.17,1.61,4.72),GOLDEN,GOLD,16,10)
    b.ball((0,-16.76,31),(2.95,1.56,3.15),'2be6d8',GLOSS,14,9)
    for j in range(2):
        s=j*2-1
        b.ball((16.41*s,-1.07,40.63),(8.46,8.67,15.22),
               '5f6bd4',VELVET,18,12,ry(-16*s))
    sleeve=rz(-30)@ry(-117)
    b.lathe((-18.72,-2.08,36.23),[(-6,0),(-3,6.51),(2,6.72),(6,9.42),(12,11.24),(13,11),(13,0)],
        '606bdb',VELVET,16,sleeve)
    b.hoop((-28.66,3.71,30.39),10.76,1.27,GOLDEN,GOLD,18,7,sleeve)
    b.ball((-24.12,-1.6,39.3),(5.34,5.14,6.71),'ed9657',SATIN,14,9)
    b.curve([(-23,-1,34),(-24.11,-3.43,41),(-26,-6,50)],3.88,'e99c69',SATIN,11)
    head(b);hands(b)
