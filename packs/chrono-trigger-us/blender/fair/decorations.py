"""Props for Gato’s stage and detail work for the fair."""
from festival import *

CHERRY_FRUIT_TONE='b62c47:13'
COPPER_TONE='ba6132:2'
OLIVE_TONE='475845:9'
BRASS_TONE='f8bb4d:2'
SMOKE_TONE='47374a:13'
MINT_TONE='3e8986:13'

def gramophone(x,y,z,angle_deg):
    # Curved brass crook and a fluted, two-sided horn. Its rim is rolled,
    # not a flat card. The flower shape echoes the seed heads in the garden.
    group('A voice of fair',P(x,y,z),angle_deg)
    for s in (-1,1):
        for t in (-1,1):
            ball('Foot turned',(s*5.8,t*4.64,.84),.96,COPPER_TONE,9)
    for h,w,d,c,r in ((1.47,15,12.8,COPPER_TONE,.7),(4.73,14,11.8,MINT_TONE,5.9),
                      (7.77,15.17,12.91,BRASS_TONE,.54),(8.24,14.57,12.31,CHESTNUT_TONE,.66)):
        box('Box acoustic',(0,0,h),(w,d,r),c,.29)
    for s in (-1,1):
        box('Bracket',(s*6.42,-5.35,4.78),(.93,1.4,5.98),COPPER_TONE,.16)
        for t in (2.68,6.8):
            ball('Stud',(s*6.38,-6.1,t),.34,BRASS_TONE,8)
    for j in range(7):
        x=(j-3)*1.38
        box('Shutter',(x,-5.95,4.59),(.79,.43,3.51-.18*abs(x)),THREAD_TONE,.16,(0,-17,0))
    for h,r,c in ((8.88,5.76,THREAD_TONE),(9.12,5.27,SMOKE_TONE),(9.4,2.16,CHERRY_FRUIT_TONE),(9.68,.69,HEM_TONE)):
        cyl('Plate',(-.75,-.18,h),r,.39,c,24,.11)
    for r in (3.4,4.64):hoop('Groove',(-.75,-.18,9.38),r,.069,'998474:13',n=22,m=4)
    rod('Crank',(6.33,1.27,4.83),(10.5,1.27,4.83),.42,COPPER_TONE,9)
    rod('Crank',(10.5,1.27,4.83),(10.5,-1.23,2.67),.42,COPPER_TONE,9)
    rod('Cuff',(10.44,-1.23,2.67),(13.44,-1.23,2.67),.72,THREAD_TONE,9)
    curl('Tube curved',[(4.08,4.33,8.61),(5.81,5.41,13.29),(5.31,5.59,16.42),(3.68,5,17.51),(1.71,4.16,17.84)],
         [1.33,1.32,1.37,1.4,1.64],COPPER_TONE,10,5)
    for h in (9.73,11.46):hoop('Sleeve',(4.67,4.67,h),1.44,.32,BRASS_TONE,n=12,m=5)
    curl('Arm of disc',[(5.11,4.51,11.11),(5,1.37,11.71),(3.32,-1.1,11.83),(2.13,-2,10.81)],.39,HEM_TONE,8,3)
    ball('Capsule',(2.09,-2.1,10.34),.91,'e2c397:2',10)
    origin=V((1.95,4.21,17.74))
    axis=V((-.59,-.77,.56)).normalized()
    u=axis.cross(V((0,0,1))).normalized();v=axis.cross(u)
    def flower_color(t,a,inside=0):
        r=1.44+1.4*t+(6.29+.54*cos(9*a))*t**2.9-inside*.29
        return origin+axis*(t*12.43)+r*(u*cos(a)+v*sin(a))
    for j in range(9):
        angle=lambda g:(j+g)*2*pi/9
        for k,c in ((0,BRASS_TONE if j%2 else 'f1a13e:2'),(1,'e88d30:2' if j%2 else 'db7124:2')):
            segment('Bell',8,5,lambda t,g:flower_color(t,angle(g),k),c)
        curl('Trim',[flower_color(t/9,angle(.5)) for t in range(3,10)],.16,COPPER_TONE,5,2)
        curl('Edge of metal',[flower_color(1,angle(t/5)) for t in range(6)],.42,'fede75:2',7,2)
    rod('Throat',origin,origin+axis*5.32,1.54,'602631:9',14,2.12)
    use()

def poster(x,y,z=0,angle_deg=-31):
    # Silver tokens on the prize board. The number is raised brass lettering.
    group('Prize of arena',terrain(x,y,z),angle_deg)
    for s in (-1,1):
        rod('Easel',(s*6,-4,.25),(s*6,.31,19.58),.96,'965335:1',9)
        rod('Easel',(s*6,6,.25),(s*6,.31,19.58),.96,'6c3e2b:1',9)
    box('Frame',(0,0,13),(22.6,2.3,17.56),'904229:1',1.17)
    box('Frame',(0,-1.23,13),(20.62,.57,15.37),'2b505a:9',.31)
    for h in (5.77,20.2):box('Frame',(0,-1.44,h),(21.75,.86,.71),HEM_TONE,.23)
    for s in (-1,1):
        for t in (-1,1):
            ball('Nail',(s*9.19,-1.6,13+t*5.63),.45,HEM_TONE,7)
    for h in (10.2,11.72,13.18):
        cyl('Coin',(-5.9,-2.31,h),2.74,.8,'b5c0be:2',16,.16)
    q=(-5.9,-3.46,14.43)
    cyl('Silver',q,2.96,.81,'becdcd:2',18,.14,(90,0,0))
    hoop('Stamp',pos(q,0,-.46),2.42,.18,'e0f1eb:2',(90,0,0),18,5)
    make_star(pos(q,0,-.58),1.98,'f6ffdf:2')
    for path in [[(-1,15.12),(.64,16.52),(.64,9.84)],[(-.71,9.84),(2.11,9.84)],
                 [(7.26,16.53),(3.85,16.53),(3.68,13.54),(6.73,13.54),(7.55,12.48),(7.48,10.71),(6.61,9.84),(3.82,9.91)]]:
        for z,c,r in ((-1.86,THREAD_TONE,1),(-2.33,'ffe69a:7',.62)):
            a=[(x,z,y)for x,y in path]
            for b,e in zip(a,a[1:]):rod('Sign',b,e,r,c,8)
            for v in a:ball('Serif',v,r,c,8)
    stripe((0,-1.4,22.51),CHERRY_FRUIT_TONE,4.92)
    paw((0,-2.4,22.51),4.27)
    use()
