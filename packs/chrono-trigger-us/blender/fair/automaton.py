"""Gato model, paint and pivots for the fair."""
from workshop import *
from characters import Rig
RUBY_TONE='bc233e:13'
WINE_TONE='841934:13'
GUAVA_TONE='e44852:13'
PEACH_TONE='f57b68:13'
CORAL='fb9980:13'
BURGUNDY_TONE='542235:9'
THREAD_TONE='331f30:15'
BLACK_TONE='1a1925:15'
PLATE_TONE='dfd9b5:2'
CHROME_TONE='fff4ce:2'
GRAY_TONE='898382:2'
STEEL_TONE='55505a:2'
PIN_TONE='f2b540:2'
GOLD_TONE='ffe078:2'
ORANGE_TONE='ba5b2e:2'
LED='ffcb34:16'
FRONT_TONE=(90,0,0)
BACK_TONE=(-90,0,0)

def make_head(r):
    r.add(1,0,'Neck',(0,-1,47))
    turn('Necklace of steel',(0,-1,46),[(-3,7.4),(1,7.9),(2,7.35),(3.5,6.6)],STEEL_TONE,32)
    for z in (47.8,49):
        hoop('Ring of necklace',(0,-1,z),6.87,.55,THREAD_TONE,n=32)
    # Polished rim above and below the wraparound visor.
    p=(0,-1.84,53.8)
    turn('Mask of glass smoked',p,[(-4.3,7.2),(-3,8.52),(-1.4,9),(1.1,9.18),(3.5,8.32)],'262130:13',48)
    turn('Trim under o helmet',p,[(1.34,9.1),(1.55,9.54),(2.5,9.5)],THREAD_TONE,48)
    turn('Helmet • enamel salmon',p,[(1.75,9.54),(1.95,9.85),(2.5,9.88),(4.1,9.62),
        (5.9,8.91),(7.43,7.66),(8.6,6.21),(9.44,4.26),(9.91,2.1),(10.08,.14)],PEACH_TONE,48)
    hoop('Ferrule light',pos(p,0,0,2.16),9.84,.142,CORAL,n=48)
    for x,z,c in [(0,.138,THREAD_TONE),(.44,.116,CORAL)]:
        path=[(x,p[1]+y,z+p[2]+a) for y,a in ((-9.89,2.18),(-9.79,3.8),(-9.12,5.7),(-7.91,7.29),
            (-6.17,8.69),(-3.7,9.7),(0,10.04),(3.7,9.7),(6.17,8.69),(7.91,7.29),(9.12,5.7),(9.82,2.24))]
        curl('Trim of top',path,.23 if not x else .13,c,n=7,steps=3,front=(1,0,0))
    for s in (-1,1):
        # Broad cat ears with chamfered sides and inset enamel.
        q=[(s*x,z) for x,z in ((3.7,61.2),(8.7,59.65),(9.47,60.54),(9.57,66.94),(8.99,67.36),(3.98,63.06))]
        panel('Ear • flap outer',q,-2.9,3.93,THREAD_TONE,.39)
        panel('Enamel of ear',[(s*(6.8+(abs(x)-6.8)*.91),62.5+(z-62.5)*.91) for x,z in q],-3,4.06,GUAVA_TONE,.27)
        panel('Creases of ear',[(s*5.7,62.09),(s*8.65,61.44),(s*8.76,65.86)],-5.12,.34,'742331:13',.18)
        panel('Recess of ivory',[(s*6.72,62.56),(s*8.03,62.23),(s*8.18,64.51)],-5.36,.21,'ffcc92:13',.09)
        side=(0,90*s,0)
        cyl('Receiver • base',(s*8.64,-.76,54.5),3.15,1.89,THREAD_TONE,20,.15,side)
        cyl('Receiver • disc',(s*9.61,-.76,54.5),2.83,1.16,PLATE_TONE,20,.13,side)
        cyl('Receiver • center',(s*10.22,-.76,54.5),1.79,.47,RUBY_TONE,20,.19,side)
        cyl('Axis of receiver',(s*10.5,-.76,54.5),.91,.26,GOLD_TONE,12,.07,side)
        for k in range(3):
            a=.7+.195*k
            x=s*9.49*sin(a);y=-1.86-9.49*cos(a)
            rod('Rivet of helmet',(x,y,57.65),(x*1.042,(y+1.86)*1.042-1.86,57.79),.24,CHROME_TONE,8)
        curl('Reflection no visor',[(s*6.02,-8.65,54.29),(s*7.15,-7.54,54.02),(s*7.88,-6.32,53.92)],[.02,.22,.04],'645262:15',steps=3)
    r.add(16,1,'Gaze',(0,-10.8,53.17))
    for s in (-1,1):
        posi=(s*3.2,-10.37,53.07)
        oval('Ring amber',posi,(1.52,.46,1.73),'c07821:15',(0,0,20*s),24,12)
        oval('Eye lit',pos(posi,0,-.18,.13),(1.35,.49,1.51),LED,(0,0,20*s),24,12)
        oval('Shine of eye',pos(posi,-.31,-.57,.57),(.44,.17,.49),'fff8c5:16',n=12,m=8)
    r.add(17,1,'Chin',(0,-1.8,50.9))
    turn('Jaw • shadow',p,[(-6.29,6.02),(-4.27,8.77),(-2.93,9.3),(-2.4,9.2)],THREAD_TONE,42)
    turn('Jaw • smile',p,[(-6.28,6.96),(-5.87,7.67),(-4.94,8.74),(-3.53,9.25),(-2.91,9.39),(-2.73,9.26)],PLATE_TONE,42)
    for i in (-2,-1,0,1,2):
        a=i*.243
        curl('Groove of high-speaker',[(rr*sin(a),-1.84-rr*cos(a),53.8+z)
             for z,rr in [(-5.31,8.48),(-4.55,8.99),(-3.27,9.37)]],[.04,.116,.084],STEEL_TONE,n=6,steps=2)

def casing(r):
    r.add(0,-1,'Casing',(0,0,29))
    # One continuous pear-shaped chassis. Raised seams follow the shell.
    loft('Body • red cherry',[(0,0,z,x,y) for z,x,y in [
        (13.4,9,8),(14.7,13.6,11.9),(18,17,13.8),(21.1,19,15.45),
        (24,19.1,16.26),(29.5,18.54,16.56),(36.2,18.2,15.7),(40,17.48,14.37),
        (43.5,15.7,12.72),(46.16,13.2,10.44),(47.88,9.9,8.1),(48.3,7.81,7.1)]],RUBY_TONE,48)
    turn('Collar riveted',(0,-1,46),[(-1,9.3),(1.1,9.64),(1.55,9.42),(1.98,8.89)],WINE_TONE,32)
    hoop('Rim of neck',(0,-1,47.7),8.85,.41,THREAD_TONE,n=32)
    for s in (-1,1):
        oval('Flank • flap of hip',(s*13.8,-1.4,19.5),(6.45,11.8,5.66),GUAVA_TONE,(0,-s*8,0),24,12)
        oval('Skirt • silver old',(s*13.5,-1.57,18.49),(6.69,12.05,4.48),PLATE_TONE,(0,-s*8,0),24,12)
        oval('Ring of rubber',(s*12.64,-1,15.76),(5.82,10.3,2.38),THREAD_TONE,n=20,m=10)
        # Torso panel lines and highlight streaks.
        for dx,col,rad in [(0,THREAD_TONE,.19),(.37,GUAVA_TONE,.099)]:
            curl('Joint of torso',[(s*(x+dx),y,z) for x,y,z in [(8.4,-6.1,47.24),(10.07,-9.75,44.18),
                (12.9,-10.6,39.33),(14.56,-9.56,33.87),(15.27,-9.4,27.6),(15.98,-8.83,21.17)]],rad,col,n=6)
        for i in range(3):
            x=13.16+i*.51
            oval('Vent lateral',(s*x,-10.36+i*.53,36.55-i*1.47),(1.53,.42,.43),BURGUNDY_TONE,(0,s*11,s*43),10,6)
        for xyz in ((12.24,-11.18,38.94),(14.05,-10.12,31.64),(15.6,-9.24,23.86)):
            x,y,z=xyz;ball('Stud',(s*x,y,z),.49,PIN_TONE)
        cyl('Pivot of hip',(s*17.74,-8.48,18.8),1.48,1.12,STEEL_TONE,14,.2,(90,0,41*s))
        oval('Reflection no shoulder',(s*11.24,-10.91,40.73),(.7,.18,1.46),'ff8870:13',(0,26*s,s*38),12,8)
    # Heavy flanged hatch. It opens up to reveal the striped bellows.
    p=(0,-14.72,27.35)
    cyl('Strap of drum',p,12.4,3.75,THREAD_TONE,44,.41,FRONT_TONE)
    turn('Crown of drum',p,[(.53,12.06),(1.96,12.26),(2.69,11.94),(3.15,11.02),(3.21,9.61)],PLATE_TONE,48,FRONT_TONE)
    hoop('Relief of drum',pos(p,0,-3.09),10.36,.32,CHROME_TONE,FRONT_TONE,48)
    cyl('Background of drum',pos(p,0,-3.26),9.84,.61,STEEL_TONE,42,.21,FRONT_TONE)
    cyl('Hole of drum',pos(p,0,-3.67),8.66,.51,BLACK_TONE,40,.18,FRONT_TONE)
    for i in range(12):
        a=i*pi/6+.134
        q=pos(p,sin(a)*11.16,-2.98,cos(a)*11.16)
        cyl('Screw • basin',q,.58,.46,STEEL_TONE,8,.08,FRONT_TONE)
        cyl('Head of screw',pos(q,0,-.23),.44,.18,CHROME_TONE,6,.03,FRONT_TONE)
    rod('Hinge • axis',(-4.5,-16.34,38.23),(4.5,-16.34,38.23),1.16,STEEL_TONE,16)
    for x in (-3.87,0,3.87):
        cyl('Bearing',(x,-16.34,38.23),1.61,1.58,PIN_TONE,16,.18,(0,90,0))
    r.add(12,0,'Hatch',(0,-16.34,38.23))
    turn('Lid • profile dark',p,[(3.3,9.6),(3.92,9.83),(4.63,9.63)],THREAD_TONE,42,FRONT_TONE)
    turn('Lid • copper pink',p,[(4.61,9.63),(5.42,9.47),(6.65,8.93),(7.91,7.78),
          (9.08,5.93),(9.78,3.86),(10.16,1.95),(10.26,.08)],PEACH_TONE,42,FRONT_TONE)
    hoop('Lid • lip',pos(p,0,-4.9),9.56,.23,CORAL,FRONT_TONE,42)
    box('Clasp of belly',pos(p,0,-8.87,-4.66),(5.84,2.31,3.24),RUBY_TONE,.77,(25,0,0),3)
    box('Clasp • trim',pos(p,0,-10.27,-4.31),(3.36,.28,.51),CORAL,.1,(25,0,0))
    # Brass throat plate below the belly.
    r.use(0)
    for s,y,c in [(1.17,-11.56,THREAD_TONE),(1,-12.18,PIN_TONE),(.73,-12.96,ORANGE_TONE)]:
        panel('Shield of festival',[(x*s,9+z*s) for x,z in ((-5.18,6),(5.18,6),(4.32,1.17),(1.62,-5.78),(0,-6.64),(-1.62,-5.78),(-4.32,1.17))],y,1.73,c,.43)
    curl('Crest gold',[(-2.5,-13.98,11.24),(0,-14.12,8.5),(2.5,-13.98,11.24)],[.66,.83,.66],GOLD_TONE)
    # Rear speaker and cooling fins seen when Gato walks north.
    p=(0,14.57,31)
    for y,rad,c in [(0,9.53,THREAD_TONE),(1.57,9.07,PLATE_TONE),(2.49,8.22,STEEL_TONE),(2.91,7.68,BLACK_TONE)]:
        cyl('Exit of sound',pos(p,0,y),rad,1.86,c,32,.36,BACK_TONE)
    for i in range(-3,4):
        l=sqrt(7.51**2-(i*1.94)**2)
        box('Grill of high-speaker',pos(p,0,4,i*1.94),(l*2,.86,1.18),PLATE_TONE,.36,(-18,0,0))
    hoop('Trim rear',pos(p,0,3),7.98,.56,GOLD_TONE,BACK_TONE,36)
    for x in (-3,0,3):
        box('Exit of air',(x,13.03,42.21),(1.44,1.13,4.3),WINE_TONE,.34,(27,0,0))

def build_arms(r):
    for i,s in enumerate((-1,1)):
        object_name=' D' if s<0 else ' E'
        p=(19*s,0,40.2)
        r.add(2+i,0,'Shoulder'+object_name,p)
        oval('Pauldron',(17.6*s,0,40.8),(6.73,7.4,6.47),RUBY_TONE,n=24,m=14)
        q=(22.8*s,-.44,39.9)
        rot=(0,s*94,0)
        cyl('Ring of shoulder',q,5.83,1.32,THREAD_TONE,24,.18,rot)
        cyl('Spool',(23.72*s,-.44,39.84),5.36,1.93,PEACH_TONE,24,.38,rot)
        cyl('Washer',(24.78*s,-.44,39.76),3.08,.35,BURGUNDY_TONE,24,.17,rot)
        cyl('Pin',(25.22*s,-.44,39.72),2.58,.72,PLATE_TONE,12,.19,rot)
        cyl('Screw',(25.69*s,-.44,39.65),1.42,.52,PIN_TONE,6,.13,rot)
        q=(24*s,-.72,30.5)
        rod('Tube of arm',p,q,3.54,THREAD_TONE,18,2.66)
        for j in range(4):
            a=V(p).lerp(V(q),.43+.141*j)
            rod('Slats of arm',a,a+unit(V(q)-V(p))*.88,3.58-.21*j,PLATE_TONE if j%2 else STEEL_TONE,14)
        r.add(4+i,2+i,'Elbow'+object_name,q)
        ball('Sphere of elbow',q,3.39,STEEL_TONE,16)
        w=(s*24,-3.4,20.8)
        v=unit(V(w)-V(q))
        rot=axis(q,w)
        turn('Armband glazed',q,[(-.9,2.84),(-.52,3.75),(1.77,4.23),(5.17,5.48),
            (7.93,5.91),(9.05,5.84),(9.83,5.33)],PEACH_TONE,28,rot)
        for j,rad,col in ((.67,4.11,WINE_TONE),(1.17,4.13,CORAL),(8.59,5.83,GUAVA_TONE),(9.53,5.44,THREAD_TONE)):
            hoop('Trim of armband',V(q)+v*j,rad,.23,col,rot,n=26)
        for j in range(7):
            a=2*pi*j/7
            ball('Buckle of cuff',V(q)+rot@V((5.74*cos(a),5.74*sin(a),7.81)),.32,CHROME_TONE,8)
        r.add(6+i,4+i,'Cuff'+object_name,w)
        cyl('Rim of cuff',w,4.66,1.66,STEEL_TONE,22,.17,rot)
        oval('Palm',pos(w,0,-.42,-2.53),(4.07,3.7,3.45),THREAD_TONE,n=16,m=10)
        for j in range(-1,2):
            q=pos(w,s*j*2.31,-1.74,-3.38+abs(j)*.28)
            box('Fingers • phalanx',q,(2.09,4.08,4.49),PLATE_TONE,.72,(-8,0,j*3))
            box('Fingers • tip',pos(q,0,-1.78,.51),(1.95,2.14,2.98),CHROME_TONE,.64,(-17,0,0))
        oval('Thumb',pos(w,-s*3.39,-2.09,-1.95),(1.69,2.17,2.22),PLATE_TONE,(8,s*35,0))
    # Hand microphone with a real cage, rings, cable and switch.
    p=(23.8,-5.12,18.49)
    r.add(15,7,'Microphone',p)
    q=pos(p,0,-3,-10.12)
    rod('Handle of bakelite',pos(p,0,1.71,5.34),q,1.31,STEEL_TONE,16,1.51)
    rod('Button',pos(p,0,-1.25,-4.1),pos(p,0,-2.54,-7.62),1.71,THREAD_TONE,14)
    rod('Collar of microphone',pos(p,0,-2.1,-7),pos(p,0,-2.98,-10),1.89,PIN_TONE,14)
    ball('Grill of microphone',q,3.39,'434153:2',20)
    for j in range(-2,3):
        hoop('Rim acoustic',pos(q,0,0,j*1.08),sqrt(3.44**2-(j*1.08)**2),.17 if j else .31,PLATE_TONE,n=20,m=5)
    for i in range(5):
        hoop('Wire of microphone',q,3.39,.116,GRAY_TONE,(90,0,36*i),n=18,m=5)
    curl('Thread of microphone',[pos(p,0,1.71,5.29),pos(p,1.34,3.64,8.8),pos(p,4.26,5.77,5.2),
        pos(p,6.56,6.56,1.34),pos(p,7.29,5.57,4.12),pos(p,4.17,4.69,6.62),pos(p,1.39,3.63,1.17)],.34,THREAD_TONE,n=7,steps=5)

def build_legs(r):
    for i,s in enumerate((-1,1)):
        object_name=' D' if s<0 else ' E'
        p=(10.31*s,0,16.94)
        r.add(8+i,0,'Hip'+object_name,p)
        turn('Leg • rod',p,[(-11,2.3),(-8.72,2.84),(-4,3.74),(-1.61,4.18),(-.2,3.46)],THREAD_TONE,16)
        for j in range(3):
            cyl('Bellows • leg',pos(p,0,0,-7.16+1.87*j),3.46+.34*j,1.05,PLATE_TONE,16,.21)
        p=(10.31*s,0,6.36)
        r.add(10+i,8+i,'Step'+object_name,p)
        oval('Ankle',pos(p,0,.27,1.42),(4.36,4.89,3.66),WINE_TONE,n=20)
        oval('Boot',pos(p,0,-.93,-.43),(5.03,6.37,4.28),GUAVA_TONE,n=20)
        oval('Joint of boot',pos(p,0,-2.28,-3.17),(5.06,6.73,2.11),THREAD_TONE,n=18)
        box('Sole',pos(p,0,-1.98,-5.18),(8.56,10.48,2.29),STEEL_TONE,1.06,(0,0,6*s))
        q=pos(p,.27*s,-4.82,-1.81)
        turn('Boot • tip',q,[(-.64,3.21),(.81,4.28),(1.34,4.33),(2.16,4.05),(6.71,2.16),
             (8.49,.91),(8.92,.48)],PLATE_TONE,20,(101,0,s*9))
        hoop('Lip of toe_cap',q,4.22,.38,THREAD_TONE,(101,0,s*9))
        for j,c,d in ((0,THREAD_TONE,2.42),(.29,PIN_TONE,2.11),(.81,STEEL_TONE,.97)):
            cyl('Buckle of boot',pos(p,(4.48+j)*s,-.82,-.14),d,.59,c,12,.17,(0,90,0))

def spring_coil(r):
    p=(0,-18.31,27.35)
    r.add(13,0,'Spring',p)
    helix=[pos(p,3.46*cos(i*pi/6),-.37-i*15/96,3.46*sin(i*pi/6)) for i in range(97)]
    curl('Spring bouncing',helix,.64,PLATE_TONE,8,1)
    rod('Spring • rubber',p,pos(p,0,-15.67),1.84,BURGUNDY_TONE,14)
    for i in range(8):
        cyl('Spring • bushing',pos(p,0,-1.88*i),2.14,.97,STEEL_TONE,12,.13,FRONT_TONE)
    p=pos(p,0,-15.7)
    r.add(14,0,'Glove',p)
    cyl('Wrist of glove',p,4.11,3.47,THREAD_TONE,18,.38,FRONT_TONE)
    cyl('Wristband',pos(p,0,-1.73),4.11,2.48,PLATE_TONE,18,.29,FRONT_TONE)
    hoop('Seam',pos(p,0,-1.58),4.2,.33,PIN_TONE,FRONT_TONE,22)
    oval('Glove • leather',pos(p,0,-5.94,.65),(5.57,5.16,5.19),'ee303b:9',(0,-12,0),24,16)
    oval('Glove • fold',pos(p,.3,-5.74,-1.8),(4.57,4.75,2.73),WINE_TONE,n=20)
    oval('Glove • thumb',pos(p,-4.09,-4.73,-1.31),(2.56,3.08,2.93),RUBY_TONE,(28,-24,0),20)
    curl('Topstitch of glove',[pos(p,x,y,z) for x,y,z in [(4.65,-7.46,-1.26),(3.48,-9.12,-2.15),(.68,-10.62,-2.11),(-2.64,-9.67,-1.8),(-4.17,-7.6,-.36)]],.21,THREAD_TONE,n=7)

def gato():
    r=Rig(20,'Gato',136,111)
    casing(r);make_head(r);build_arms(r);build_legs(r);spring_coil(r)
    r.finish()
    return r
