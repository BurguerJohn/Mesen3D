"""Travel belt and folded canvas satchel."""
from outfit import skinned,curved_strip,AMBER_TONE,BOOT_TONE,SOLE_TONE,INK_TONE,BRASS
from workshop import *

HAZE_TONE='756678:4'
FIG_TONE='58475e:4'
NIGHT_TONE='362638:4'
CANVAS_LIGHT_TONE='a09195:4'
THREAD_TONE='302031:15'

def waist(r):
    r.use(1)
    # The belt drops towards one hip. The brass has a rolled lip and a
    # darker oxide near the strap. Its middle remains visibly open.
    def belt(u,t,h=0):
        a=pi*u
        roll=.08*sin(t*pi)
        return V(((5.23+h+roll)*sin(a),-(4.28+roll+h)*cos(a),
                  13.11+.44*sin(a)-.17*cos(a)+1.29*(.5-t)))
    rows=[[belt(j/24,t,h) for j in range(48)] for t,h in
          [(1,-.34),(1,-.032),(.93,.045),(.66,.054),(.22,.068),(.07,.046),(0,-.05),(0,-.37)]]
    finish('Belt of leather',ringmesh('Hide',rows,False,True),(0,0,0),'502729:9')
    for t,col,w in [(.075,'a75c37:9',.041),(.93,SOLE_TONE,.034)]:
        curl('Belt • cutter',[belt(j/36,t,.082) for j in range(-20,21)],w,col,6,1)
    def buckle(x,z,h=0):
        return (-.52+x*.992-z*.115,-4.57-h+.029*x*x-.063*x,12.89+x*.115+z*.992)
    frame=[(-1.34,-.52),(-1.22,-.7),(-.91,-.74),(.92,-.73),(1.21,-.68),(1.3,-.47),
           (1.3,.46),(1.22,.68),(.89,.74),(-.94,.74),(-1.23,.69),(-1.34,.5),(-1.34,-.52)]
    curl('Buckle • patina',[buckle(x,z) for x,z in frame],.267,'a75127:2',10,3)
    curl('Buckle • brass',[buckle(x,z,.142) for x,z in frame],.226,AMBER_TONE,10,3)
    curl('Buckle • light',[buckle(x,z,.359) for x,z in [(.41,.74),(-.31,.74),(-1.04,.7),(-1.29,.58),(-1.33,.15)]],
         [.007,.062,.067,.06,.005],'fff3ae:16',6,3)
    rod('Tongue',buckle(-1.32,0,.23),buckle(.06,0,.20),.121,AMBER_TONE)
    ball('Tongue • head',buckle(.06,0,.20),.136,AMBER_TONE)
    for u in (.1,.155,.21):
        p=belt(u,.5,.095)
        oval('Eyelet',p,(.161,.098,.137),BRASS,(0,0,180*u))
        oval('Eyelet • center',belt(u,.5,.158),(.093,.084,.079),INK_TONE)
    for u in (-.232,.272):
        box('Loop of belt',belt(u,.5,.074),(.61,.45,1.62),BOOT_TONE,.129,(0,-6,180*u))

def satchel(r):
    waist(r)
    # Front of the pouch faces away from the back. Make the bottom swell
    # and the sides tuck in near the flap, like cotton over a few books.
    def pouch(u,t,h=0):
        a=(u-.5)*2.34
        q=sin(a);c=cos(a)
        b=sin(pi*t)
        k=1-.12*(1-min(1,t*6))**2-.145*max(0,5*t-4)**2
        rx=4.02+.33*b+.14*t
        ry=1.66+.48*b+.16*t
        x=-.65-.67*t-(rx*k+h)*q*(1+.394*c*c)
        # An angular gather on each wing of the gusset.
        crease=.24*abs(q)**7*math.exp(-16*(c-.09*sin(t*6))**2)
        x+=q*(crease-.07*sin(6*a+t*7))
        y=4.72+.33*t+(ry*k+h)*c*(1+.395*q*q)
        y+=.105*cos(5*a+6*t)*b+.13*sin(a*2-.2*t)
        z=14.61-5.47*t-.116*x+.39*q*q*t-.29*max(0,c)*t**2
        z+=.098*sin(4*a+5*t)
        return V((x,y,z))
    rows=[[pouch(.5-2*pi*j/64/2.34,i/16) for j in range(64)] for i in reversed(range(17))]
    finish('Satchel • bellows of canvas',ringmesh('Canvas',rows),(0,0,0),FIG_TONE)
    for s in (-1,1):
        x=-.53+2.68*s
        curl('Strip of mounting',[(x,3.29,12.36),(x+.08,3.59,14.38),(x-.09,3.65,14.91),(x-.31,4.4,14.53),(x-.37,4.99,13.82)],
             [.58,.61,.634,.56,.59],SOLE_TONE,10,5,.31,(0,-1,0))
        ball('Rivet',(x+.04,3.11,14.47),.162,AMBER_TONE)
        # Side pleats run nearly parallel to the spine. A darker
        # indentation turns a corner towards the lower piping.
        def side(u,t,h):return pouch(.5+s*u,t,h)
        for pts,w,c,h in [
            ([(.364,.86),(.522,.756),(.657,.51),(.686,.23)],[.001,.072,.067,.001],NIGHT_TONE,.048),
            ([(.484,.79),(.606,.656),(.653,.5),(.69,.23)],[.001,.013,.021,.001],THREAD_TONE,.081),
            ([(.258,.82),(.418,.739),(.59,.483)],[.002,.026,.006],HAZE_TONE,.06),
            ([(.269,.93),(.421,.835),(.601,.78),(.706,.62)],[.001,.023,.014,.002],THREAD_TONE,.055),
            ([(.283,.958),(.404,.911),(.517,.874)],[.001,.039,.003],HAZE_TONE,.059)]:
            curved_strip('Bellows • pleat',side,pts,w,c,h)
    def flap(u,t,h=0):
        d=2*u-1
        tip=.66-.263*abs(d)**1.17+.034*sin(d*4+.3)
        p=pouch(.5+.485*d*(.893+.108*t),.019+tip*t,h+.127+.093*t*t)
        p.z+=.073*t*cos(4.4*d)-.024+max(0,.23-t)*1.47
        return p
    skinned('Flap • shadow',lambda u,t:flap(u,t*1.097,-.098),11,36,NIGHT_TONE,False)
    skinned('Flap • envelope',flap,14,40,HAZE_TONE,False)
    for low in [True,False]:
        line=[flap(j/46,1 if low else 0,.024) for j in range(47)]
        curl('Flap • piping',line,.066 if low else .039,THREAD_TONE if low else CANVAS_LIGHT_TONE,6,1)
    for s in (-1,1):
        curl('Flap • piping',[flap(.5+.5*s,i/17,.03) for i in range(18)],.055,THREAD_TONE,6,1)
        def wing(u,t,h):return flap(.5+s*u,t,h)
        for pts,w,c,h in [
            ([(.01,.775),(.146,.764),(.274,.707),(.435,.367)],[.006,.063,.044,.004],FIG_TONE,.04),
            ([(.144,.814),(.305,.69),(.414,.49)],[.002,.018,.003],THREAD_TONE,.073),
            ([(.124,.56),(.262,.434),(.43,.16)],[.003,.038,.004],CANVAS_LIGHT_TONE,.042),
            ([(.362,.854),(.462,.561),(.487,.212)],[.003,.031,.002],FIG_TONE,.063)]:
            curved_strip('Flap • fold',wing,pts,w,c,h)
    # Narrow tabs lie across the top seam and anchor the belt loops.
    for s in (-1,1):
        e=.5+s*.23
        p=flap(e,.144,.042)
        a=flap(e,0,.068)
        b=V((-.79-s*2.71,4.09,14.64+.31*s))
        curl('Clip • flap',[b,a+V((0,-.477,.044)),a+V((0,-.032,.018)),p],
             [.34,.346,.354,.374],NIGHT_TONE,10,4,.471,(0,.13,1.))
        ball('Clip • stud',p+V((0,.105,.024)),.132,BRASS)
    # Small ivory toggle and its dark, doubled cord.
    p=flap(.48,.888,.263)
    u=unit((-.86,.19,-.48))
    for a,b,w,col in [(-1.175,1.16,.231,THREAD_TONE),(-1.121,1.087,.268,'ffe5bd:7'),
                       (-.342,.299,.312,'482331:9'),(-.149,-.079,.331,'b87e50:7')]:
        rod('Lock of bone',p+u*a,p+u*b,w,col,14)
    for s in (-1,1):
        edge=p+s*1.15*u
        oval('Lock • tip',edge,(.257,.257,.258),'ffe0b5:7')
        rod('Lock • carving',p+s*.73*u,p+s*.82*u,.284,THREAD_TONE,12)
    q=pouch(.484,.819,.083)
    curl('Strap of button',[q+V((-.31,0,.08)),q+V((-.16,.234,.275)),p+V((-.15,.032,-.16)),p+V((0,.258,0)),p+V((.09,.05,.31))],
         [.172,.136,.098,.127,.114],'55322c:9',8,3)
    ball('Strap • rivet',q,.181,BRASS)
