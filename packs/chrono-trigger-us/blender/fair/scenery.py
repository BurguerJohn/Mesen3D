"""Fair scenery with map-specific scroll origins."""
from festival import *

def wall_section(x0,x1,y,z=0,h=16):
    p=terrain(x0,y,z)
    box('Parapet of limestone',p+V(((x1-x0)/2,0,h/2)),(x1-x0,6.4,h),'af966e:6',.69)
    stones(pos(p,0,0,h),pos(p,x1-x0,0,h),8.75,2.85)
    n=max(1,round((x1-x0)/21))
    d=(x1-x0)/n
    for i in range(n):
        q=pos(p,(i+.5)*d,-3.23)
        b=[pos(q,.44*d*cos(j*pi/9),-.42,h*.31+h*.46*sin(j*pi/9)) for j in range(10)]
        curl('Arch of masonry',b,1.14,'d4c598:6',n=7,steps=1)
        box('Key of arch',pos(q,0,-.42,h*.75),(2.67,2.6,3.55),'e5ce99:6',.21)
    for i in range(n+1):
        q=pos(p,i*d,-3.3,h*.47)
        box('Pilaster',q,(2.76,3.1,h*.94),'cebb91:6',.24)
        box('Foot',pos(q,0,0,-h*.38),(3.74,3.78,3.31),'ded09e:6',.19)

def arena():
    section('10 • Board and sidewalk')
    grass(-165,-155,425,299,-1.43,5,'678346')
    pavement(34,20,244,65);pavement(34,65,80,160)
    pavement(192,65,244,160);pavement(136,160,184,268)
    grass(80,65,192,160,0,2,'859e45')
    # Grass court. A fine gold dial sits just above the turf, with a broken
    # line at each quarter and small brass studs on the perimeter.
    p=P(136,112.5,.063)
    for radius,c in ((49.83,'b8b054:8'),(47.26,'a6ab4c:8')):
        for i in range(4):
            vs=[];fs=[]
            for j in range(33):
                a=i*pi/2+.08+j*(pi/2-.16)/32
                for d in (-.48,.48):
                    vs.append(p+V(((radius+d)*cos(a),(radius+d)*sin(a),0)))
                if j:fs.append((2*j-2,2*j,2*j+1,2*j-1))
            mesh('Dial • thread of lime',vs,fs,c)
    for i in range(12):
        a=2*pi*i/12
        q=pos(p,49*cos(a),49*sin(a))
        box('Scale of dial',q,(4.5 if i%3 else 6.36,1.59,.09),'ccba64:8',0,(0,0,math.degrees(a)))
    for y in [64.9,159.94]:
        stones(P(80,y,.2),P(192,y,.2),2.26,1.05)
    for x in [80,192]:
        stones(P(x,65,.2),P(x,160,.2),2.28,1.05)
    tufts(81,66,190,159,515,.015,1.48,.052)
    for x in (85,187):
        for y in (68.9,156.4):
            q=P(x,y,.16)
            tufts(x-3.84,y-2.52,x+3.84,y+2.52,33,.04,3.1,.44)
            for i in range(5):
                t=i*pi*2/5
                oval('Button-of-gold',pos(q,1.4*cos(t),1.4*sin(t),1.18),(1.42,1.41,.48),'ffd355:8',n=8,m=5)
    section('11 • Passage at south')
    wall_section(-23,132,165,-19,19)
    wall_section(188,279,165,-19,19)
    for x in (132,188):
        box('Railing of entrance',P(x,202,-3.8),(5.85,127,13.62),'c6ad87:6',.57)
        stones(P(x,161,3.64),P(x,244,3.64),6.26,2.4)
    section('12 • A tent of challenge')
    tent(210,28,0,28,TILE_TONE,CREAM_TONE,'paw',-14)
    for x in (62,165):
        banner(P(x,32),1 if x==62 else -1,56)
        lamp(P(x,43),27)
    row_of_props(P(62,32,52),P(165,32,52),10,8)
    balloons(P(188,27,11),['d63250','de8037','ed4169'],.88)
    balloons(P(235,54),['ce3837','f7aa44','459cad'],.92)
    for x,y,s in ((39,69,1),(239,93,-1),(239,137,-1)):
        banner(P(x,y),s,49)
    for x in (49,223):
        for y in ((77,) if x==49 else (68,145)):
            q=P(x,y)
            for j in (-1,1):
                a=pos(q,j*3.51,0)
                cyl('Barrel • wood',pos(a,0,0,5.83),4,11.67,'ac6642:1',16,.41)
                for h in (2.12,9.73):hoop('Barrel • strip',pos(a,0,0,h),3.84,.42,IRON,n=16,m=5)
            size=(21.7,16.42,1.36) if x==223 and y==145 else (19.22,7.14,1.36)
            box('Bench',pos(q,0,0,12),size,'c58249:1',.38)
    section('13 • Grove of flank west')
    for i in range(14):
        tree(-133+i*41,ran(-67,-39),ran(64,115),34,-3,True)
    for x in (-41,-88,310,353):
        for j in range(8):tree(x+ran(-9,9),-10+j*34,ran(59,94),34,-4,True)
    for x in (-11,26,61,98,137,172,247,277):
        tree(x,ran(-8,1),ran(47,74),ran(21,31))
    for x in (10,270):
        for j in range(5):
            tree(x+ran(-14,7),27+24*j,ran(41,62),ran(22,28),-4,j>1)
    for x0,x1,y in [(15,144,17),(149,173,19),(37,113,172),(203,243,166)]:
        boxwood((x0,y),(x1,y),8.7)
        garden(P(x0,y+4,-.32),P(x1,y+4,-.32),16)
    for x in (32,245):boxwood((x,29),(x,162),10.6)
    for x in (16,55,84,224,256):
        bush(x,190,17,-4)
    boxwood((-16,218),(125,218),15,-1)
    boxwood((195,225),(290,225),18,-1)
    for i in range(7):
        x=5+i*44
        if 109<x<195:continue
        tree(x,248,56,33,-23,True)

    section('14 • Music and points of silver')
    from decorations import gramophone,poster
    gramophone(223,145,12.84,-34)
    poster(189,56,0,-35)
    # Flower beds at the boundary rather than the playable space.
    for x in (38.9,239.67):
        for y in range(54,155,25):
            if x>200 and (y in (129,79)):continue
            garden(P(x,y,0),P(x,y+12,0),9,1.98)
    for x in (96,193):
        garden(P(x,184,-1.26),P(x+24,192,-1.26),19,2.35)
    for s in (-1,1):
        x=160+s*36
        tufts(x-5,172,x+6,228,96,-1.39,2.11,.209)

def build_fair(room,do_export=True):
    if room==5:arena()
    else:
        import square
        (square.entrance if room==3 else square.bell)()
        from extras import create
        create(room,do_export)
        from festivities import animated_props
        animated_props(room,do_export)
