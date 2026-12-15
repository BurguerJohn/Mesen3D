"""Leene Square, fountain, steps and bell."""
from scenery import wall_section
from festival import *

def signboard(x,y,z,angle):
    p=terrain(x,y,z)
    # A small festival sign, outside the playable lane.
    cyl('Plate • base',pos(p,0,0,1.5),3.31,3,'575059:2',10,.29)
    cyl('Plate • stake',pos(p,0,0,9.11),.98,18.22,CHESTNUT_TONE,12)
    q=pos(p,0,-.87,17.33)
    stripe(q,'af2744:13',6.44)
    paw(pos(q,0,-1.14),5.83)
    a=radians(angle)
    def molde(dx,dy):return (q.x+dx*cos(a)-dy*sin(a),q.z+dx*sin(a)+dy*cos(a))
    for w,c in ((1.12,THREAD_TONE),(1,HEM_TONE)):
        panel('At Gato',[molde(dx*w,dy*w) for dx,dy in ((5,-2.42),(10,-2.42),(10,-4.63),(16,0),(10,4.63),(10,2.42),(5,2.42))],
              q.y-.04/w,.46 if w>1 else .88,c,.068)
    ball('Stud',pos(q,0,0,6.73),1.27,BRASS)

def stairway(x,w,y0,y1,z,n):
    top=y0+.76*z
    dy=(y1-top)/n
    assert dy>0
    for i in range(n):
        h=z*(n-i)/n
        p=P(x,top+dy*(i+.5),h)
        box('Step • stone',pos(p,0,0,-h*.5),(w,dy*DEPTH+.17,h),choice(['cdb58c:6','d3bd97:6','ddc798:6']),.28,seg=1)
        box('Nose of step',pos(p,0,dy*DEPTH*-.46,-.42),(w+.33,.88,.84),'f1dcac:6',.23,seg=1)
        for s in (-1,1):
            q=pos(p,(w/2+2.25)*s,0)
            box('Baluster',pos(q,0,0,3-h*.5),(4.4,dy*DEPTH+.26,h+6),'aa8e65:6',.26,seg=1)
            box('Tip',pos(q,0,0,6.03),(5,dy*DEPTH+.31,1.61),'ebcf96:6',.33,seg=1)
    for s in (-1,1):
        for y,l in ((y0,z),(y1,0)):
            p=terrain(x+(w/2+2.37)*s,y,l)
            box('Post',pos(p,0,0,5.31),(7.25,7.17,10.62),'e3c893:6',.36)
            box('Capital',pos(p,0,0,11.22),(8,8,2.21),'f5dfa9:6',.51)
            ball('Orb',pos(p,0,0,14.34),2.15,HEM_TONE)

def fountain():
    p=P(128,-16)
    grass(96,-46,160,24,.02,2,'729240')
    for x in (100,156):
        tufts(x-6,-38,x+6,20,63,.03,2.4,.12)
    for y in (-44,12):
        tufts(95,y-4,159,y+4,83,.045,2.16,.16)
    for i in range(4):
        for x in (-1,1):
            q=pos(p,x*(29-i*1.3),0,.62+i*1.12)
            box('Basin',q,(4.4,64-i*2,1.61),'bfac86:6',.43)
            q=pos(p,0,x*(29-i*1.3),.62+i*1.12)
            box('Basin',q,(54-i*2.44,4.3,1.61),'d4be8c:6',.51)
    box('Background of fountain',pos(p,0,0,2),(51.62,51.6,4.13),'678d88:6',1.8)
    box('Mirror of water',pos(p,0,0,4.14),(46.83,46.83,.22),paint_color('46a8ad',19),.11)
    turn('Foot carved',p,[(3.9,11.3),(4.81,11.56),(6.28,8.66),(7.2,8.19),(7.51,7.14),(9.1,6.71),
        (9.86,7.11),(11.32,6.18),(14.43,5.49),(15.19,7.22),(17.22,7.38),(18.6,8.66)],'e8cca1:6',24)
    for z,r in ((6.28,8.84),(9,7.04),(15,7.41),(19,12.13),(20,12.64),(29.54,7.42)):
        hoop('Frame',pos(p,0,0,z),r,.61,LIME,n=28)
    for z,r in ((17.61,13.61),(27.41,8.62)):
        turn('Goblet',pos(p,0,0,z),[(0,r*.46),(.91,r*.8),(2.5,r),(3.54,r+.06),(3.7,r-.85)],'e3cb9b:6',32)
        cyl('Blue of fountain',pos(p,0,0,z+3.89),r-.61,.44,paint_color('53c3c2',19),32)
        hoop('Trim gold',pos(p,0,0,z+2.72),r,.22,HEM_TONE,n=32)
        cyl('Column',pos(p,0,0,z+6.26),r*.23,7.46,'e8d49f:6',18)
        for j in range(8):
            a=j*pi/4+(.39 if r<11 else 0)
            v=V((cos(a),sin(a),0))
            points=[p+v*d+V((0,0,k)) for d,k in [(r*.78,z+3.81),(r+.94,z+4.25),(r+2.77,z+2.62),
                (r+3.56,z*.61+1.49),(r+3.74,4.53 if r>11 else 21.71)]]
            curl('Water pouring',points,[.86,.87,.63,.53,.35],paint_color('67d1d5',19),6,3)
            for k in range(3):
                ball('Drop',pos(points[-1],ran(-1.43,1.33),ran(-1.51,1.33),ran(0,1.97)),ran(.26,.78),paint_color('a8e6db',19),7)
    ball('Globe of fountain',pos(p,0,0,37.05),3.52,'deb15a:2',16)
    for k in range(6):
        v=V((sin(k*pi/3),cos(k*pi/3),0))
        q=[p+v*l+V((0,0,h)) for l,h in [(0,39.5),(.66,45.83),(1.38,46.91),(2.17,45.88),(4.48,32.)]]
        curl('Jet',q,[.51,.42,.48,.33,.28],paint_color('a6ece1',19),n=6,steps=3)

def stall(x,y,z,base_tint='e73d6b',product='fruit',rot=0):
    g=group('Stall • '+product,terrain(x,y,z),rot)
    box('Platform',(0,0,.61),(31,24,1.19),CHESTNUT_TONE,.36)
    for s in (-1,1):
        for b in (-1,1):
            cyl('Stick of tent',(s*14.4,b*9.46,15),.81,30,'925637:1',8)
        rod('Ridge lateral',(s*14.46,-10.5,29),(s*14.46,11,30),.89,BRASS,9)
    for i in range(5):
        box('Crate • slat',(i*6.03-12,1,6.5),(5.76,21.2,10.91),choice(WOODS),.28,seg=1)
    for h in (3,10,12.8):
        box('Crate • strap',(0,.36,h),(31.4,22.65,1.56),choice(WOODS),.19)
    box('Cloth',(0,0,13.9),(29,21,.55),CREAM_TONE,.23)
    for i in range(5):
        def func(t,s):
            return (-17.6+(i+s)*7.04,-14.4+t*29.6,27.88+sin(pi*t)*6.11+.78*sin(s*pi))
        col=paint_color(base_tint if i%2==0 else 'ffdfbf',20)
        segment('Stripe',9,4,func,col)
        def flap(t,s):return (-17.6+(i+s)*7.044,-14.4-t*1.86,28.11+(.78-t)*sin(s*pi)-t*(3.4+1.36*sin(pi*s)))
        segment('Hem',2,4,flap,col)
    for j in range(2):
        x=j*14.32-7.31
        c=choice(['da4b33:3','58943a:3','ea8e31:3','725289:3','b4244b:3'])
        if product in ('fruit','bread'):
            cyl('Basket',(x,-3.46,15.14),6.81,2.44,HONEY,11,.15)
            hoop('Wicker',(x,-3.46,16.51),6.64,.51,'ce994c:1',n=14,m=5)
            for k in range(5):
                a=k*2*pi/5
                if product=='bread':
                    oval('Bread',(x+2.42*cos(a),-3.46+3.81*sin(a),17.73+k*.51),(2.04,4.65,1.94),'e89742:7',(15,k*12,k*32),10,6)
                else:
                    ball('Fruit',(x+3.92*cos(a),-3.46+3.92*sin(a),17.28),2.51,c,10)
            if product!='bread':ball('Fruit',(x,-3.46,19.13),2.53,c,10)
        if product=='pitcher':
            q=(x,-4,14.33)
            turn('Amphora',q,[(0,2.92),(1,4.13),(3.24,5.33),(6,5.49),(8.7,3.2),(10,2.74),(10.41,3)],'39859f:3' if j else 'ae5137:3',14)
            hoop('Jug',pos(q,0,0,10.41),3,.4,HEM_TONE,n=14,m=5)
            cyl('Mouth',pos(q,0,0,10.45),2.69,.1,'432b3b',14)
        if product=='candy':
            for k in range(3):
                q=(x+3.75*cos(k*2.09),-4+4*sin(k*2.09),14.17)
                turn('Liquor of Melchior',q,[(0,2.44),(3.36,2.56),(4.75,1.27),(7.66,1.13)],'4d9550:3' if j else '475c91:3',10)
                cyl('Cork',pos(q,0,0,7.61),1.31,1.52,HONEY,10)
    use()

def rug(x,y,w,d,z):
    g=group('Rug of fair',terrain(x,y,z)+V((0,0,.09)))
    box('Tapestry',(0,0,.034),(w,d,.095),'803c43:7',0)
    for s in (-1,1):
        for i in (2.06,4.63):
            box('Edge embroidered',(s*(w*.5-i),0,.095),(.85,d-2*i,.095),'dfad74:7',0)
            box('Edge embroidered',(0,s*(d*.5-i),.095),(w-2*i,.88,.095),'dfad74:7',0)
        for t in range(round(w/3.4)):
            box('Fringe',(t*3.38-w*.5+1.63,s*d*.5,.075),(1.69,3.94,.11),'f8d9a0:4',0)
    use()

def stakes(a,b,y,z=0):
    n=round((b-a)/6.8)
    for j in range(n):
        p=terrain(a+(j+.5)*(b-a)/n,y,z)
        h=ran(12,15)
        cyl('Log',pos(p,0,0,h*.5),3.58,h,choice(WOODS),9,.36)
        cyl('Heartwood',pos(p,0,0,h+.05),2.86,.25,'d79e65:1',10,.11)
        hoop('Ring',pos(p,0,0,h+.17),ran(1.1,2.32),.16,'ad7047:1',n=10,m=4)
    for h in (4.06,8.37):
        beam('Crossbar of fence',terrain(a,y+2,z)+V((0,0,h)),terrain(b,y+2,z)+V((0,0,h)),1.81,2.11,'673d32:1')
def entrance():
    section('10 • Walkway of festival')
    grass(-256,-393,532,351,-1.56,5,'749444')
    pavement(-36,88,96,139);pavement(160,88,326,139)
    pavement(96,142,160,341)
    pavement(-36,-125,80,89)
    pavement(176,-125,326,89)
    pavement(80,-193,176,-46)
    pavement(80,24,176,89)
    pavement(80,-46,96,24);pavement(160,-46,176,24)
    grass(96,88,160,142,0)
    tufts(97,89,159,141,133,.01,1.22,.13)
    for a,b in ((-36,95),(161,327)):
        for y in (82,144):stakes(a,b,y)
    for x in (83,174):
        boxwood((x,155),(x,310),9)
        banner(terrain(x,163),1 if x<120 else -1)
        lamp(P(x,190),29)
    signboard(103,125,0,90)
    section('11 • Fountain')
    fountain()
    section('12 • Tents of square')
    for x in (80,176):
        rug(x,51,33,96,0)
        stall(x,53,0,'e13768' if x==80 else 'ed793b','fruit')
    for x in (16,208,240,272):
        stall(x,34,0,'ec7f2f' if x%32==16 else 'dc3257',choice(['fruit','bread','pitcher']))
    for x in (96,160):
        stall(x,-83,0,'e54462','pitcher')
    for x in (48,256):
        rug(x,-46,43,45,0)
        tent(x,-67,0,28,'33639a:7','70b4c6:7','star')
    rug(207,-72,54,72,0)
    stakes(180,230,-107)
    balloons(P(207,-3,9),['e53853','ef685c','ef3d68'],1.05)
    balloons(P(22,14,2),['ee4567','63b3c7','dd2742'],.83)
    balloons(P(287,-34,2),['f87d45','dfa037','e53166'],1.09)
    tent(7,43,0,27,'83468a:7','e78fa6:7')
    signboard(166,-5,0,90)
    signboard(150,-72,0,170)
    section('13 • Staircase of square')
    for x0,x1 in ((-79,99),(169,430)):
        wall_section(x0,x1,-191,-2,36)
        boxwood((x0,-171),(x1,-171),10.4)
        garden(P(x0,-164),P(x1,-164),37,2.34)
        grass(x0,-295,x1,-216,31,29)
        boxwood((x0,-228),(x1,-228),12.34,31)
    stairway(134,70,-237,-188,28,9)
    pavement(98,-298,170,-237,28)
    for x in (82,185):
        banner(terrain(x,-190,28),1 if x<100 else -1,58)
        lamp(P(x,-182),32)
    for x in (96,169):
        box('Garden bench',P(x,-180,5),(39,10.77,1.86),'a56649:1',.42)
        for s in (-1,1):
            box('Foot of bench',P(x+s*14,-180,2.44),(2.46,9.28,4.88),'633937:1',.3)
    for x in (51,207):
        q=P(x,-128,0)
        cyl('Post of avenue',pos(q,0,0,35.5),1.31,71,IRON,12)
        ball('Tip',pos(q,0,0,71),2.39,HEM_TONE)
    row_of_props(P(51,-128,68),P(207,-128,68),14,8)
    section('14 • Groves and limits')
    for x in (-76,362):
        for y in range(-188,253,32):
            tree(x,y,ran(47,79),ran(22,34),-2,True)
    for x in range(-64,384,42):
        if x<89 or x>188:tree(x,-221,65,32,30,True)
    for y in (170,211):
        for x in (-24,16,46,213,251,297):tree(x,y,ran(34,56),25,-3,True)
    for x in range(-42,348,36):tree(x,-288,84,33,19,True)

    for side in (-1,1):
        x=128+side*40
        for y in [154,188,222]:
            garden(P(x,y,-.8),P(x,y+26,-.8),18,2.36)
        tufts(x-7,143,x+7,241,72,-1.44,2.25,.14)
    for a,b in ((-5,92),(164,274)):
        garden(P(a,147,-.88),P(b,147,-.88),43,2.56)
    for a,b in ((-2,82),(174,283)):
        garden(P(a,-141,-1.12),P(b,-143,-1.12),17,2.35)

def leene_bell():
    g=group('Leene’s bell',terrain(136,22,28))
    box('Rug of flowers',(0,0,.08),(110,76,.31),paint_color('799346',18),.16)
    for s in (-1,1):
        x=29.12*s
        box('Footing',(x,0,1.11),(20,22,2.25),'ad9061:6',.61)
        box('Footing light',(x,0,3.16),(18,20,1.94),'f0d9a7:6',.53)
        box('Block',(x,0,8),(13.52,17.35,9.31),'ba966c:6',.77)
        box('Frame',(x,0,13),(16.97,19.78,2.4),'f4dca1:6',.58)
        box('Column',(x,0,30),(12.33,13.66,32),'e7cca0:6',.78)
        for j in (-1,1):
            cyl('Groove',(x+4.17*j,-6.63,30),1.54,32,'f7dea9:6',10,.24)
        for h in (16,42,45):
            box('Trim',(x,0,h),(14.81,16.13,2.45),'d4b07c:6',.63)
        box('Capital',(x,0,47),(18.54,19.7,4.53),'f2d5a1:6',.57)
        stripe((x,-9.07,8.31),ROSEMARY_TONE,3.62)
        make_star((x,-10.08,8.31),2.73,HEM_TONE)
    for j in range(15):
        a0=j*pi/15+.0043;a1=(j+1)*pi/15-.0043
        def pt(a,r):return r*cos(a),47+r*.84*sin(a)
        r=41 if j==7 else 38
        panel('Arch • voussoir',[pt(a0,20),pt(a0,r),pt(a1,r),pt(a1,20)],0,19 if j!=7 else 23,choice(['ead2a7:6','d1b088:6','ffe4ac:6']),.37)
    for h,r,rad,col in [(-9.41,37,1.44,'fff1c3:6'),(-9.31,22,1.13,'bc8050:6')]:
        curl('Archivolt',[(r*cos(i*pi/26),h,47+.84*r*sin(i*pi/26)) for i in range(27)],rad,col,n=8,steps=1)
    box('Beam of bell',(0,0,54),(53,8.6,5.28),'7a3d29:1',.61)
    G.bone=149
    cyl('Clapper',(0,-1.7,34.8),1.46,29.45,'7f5432:2',12)
    ball('Weight of clapper',(0,-1.7,22.14),3.71,BRASS,16)
    G.bone=148
    turn('Bell of Leene',(0,-1.7,26),[(-2.3,17.2),(-1.36,18.03),(0,18),(.61,16.29),(2.39,14.81),
        (5.07,13.64),(10.56,12.2),(18.9,11.82),(21.76,10.34),(23.31,6.55),(24.8,4.32)],'b2683e:2',44)
    for z,r in ((24.74,17.72),(27.73,15.21),(32.08,13.12),(44.9,11.71),(47.82,9.87)):
        hoop('Bronze polished',(0,-1.7,z),r,.63,'e7a14b:2',n=40)
    G.bone=0
    stripe((0,-11.6,72.6),RED_TONE,6.92);make_star((0,-12.53,72.6),5.12,HEM_TONE)
    use()
    for s in (-1,1):
        p=terrain(136+s*49,25,28)
        garden(pos(p,0,-30),pos(p,0,30),15,2.54)
        banner(terrain(136+s*66,68,28),s,44)

def bell():
    section('10 • Terraces')
    grass(-381,-221,492,282,-1.51,4,'718946')
    # Upper court. The wide front stair and the side stair share a landing.
    slab('Terrace',-14,-180,305,110,26.5,'867d65:6',28)
    pavement(-10,-145,285,111,28)
    for x0,x1 in ((32,93),(168,219),(254,300)):
        wall_section(x0,x1,134,-1,29.42)
        garden(P(x0,140),P(x1,140),15,2.21)
    stairway(131,73,110,190,28,12)
    for x in (8,236):
        stairway(x,34,110,158,28,8)
        pavement(x-19,158,x+19,183)
    pavement(94,190,168,266)
    for x in (85,180):banner(P(x,168),1 if x<135 else -1)
    for x in (67,193):
        boxwood((x,150),(x,224),10)
        garden(P(x-22,155),P(x+21,155),13,2)
    for a,b in ((-277,86),(183,318)):
        wall_section(a,b,207,-18,19)
        boxwood((a,203),(b,203),7.14)
    section('11 • Bell and bandstand')
    leene_bell()
    tent(63,-23,28,26,'934c89:7','f296a6:7','star')
    tent(207,-56,28,24,'d8455d:7','fbd68e:7','star')
    for x in (16,236,268):
        stall(x,3,28,'d7375a' if x==268 else 'e16430','fruit')
    for x in (10,87,230):balloons(terrain(x,-22,28))
    for x in (105,152):
        lamp(terrain(x,-70,28),38)
    for x in (88,176):
        bench=terrain(x,-94,28)
        box('Garden bench',pos(bench,0,0,6.34),(31.64,11.4,1.72),'b67942:1',.31)
        for s in (-1,1):
            box('Bench support',pos(bench,s*12,0,3.14),(3.62,9.8,6.28),'774032:1',.38)
    for x in range(8,254,37):
        if x<89 or x>194:tree(x,-83,59,22,28,True)
    for x in (-7,277):
        boxwood((x,-53),(x,96),8,28)
    signboard(84,105,28,180)
    signboard(27,86,28,-90)
    section('12 • Tents of grove')
    pavement(-188,-15,-15,185)
    pavement(-330,-42,-188,26)
    pavement(-188,-42,-16,-15)
    pavement(-15,158,-11,185)
    for x in (-70,-128):
        rug(x,106,40,122,0)
        stall(x,75 if x==-128 else 89,0,'e12c68','candy',-2)
        stall(x,111 if x==-128 else 125,0,'e77b35','bread')
    for x in (-114,-78):
        stall(x,-11 if x==-114 else 5,0,'e5762c' if x==-114 else 'd5255c','fruit')
    for x in (-43,-134):
        banner(P(x,53 if x==-43 else -28),1 if x==-134 else -1,44)
    # Picnic lunch and the silver-points path.
    q=P(-136,137)
    box('Cloth pink',pos(q,0,0,.52),(11.56,9.33,.88),'f77486:7',.36)
    oval('Lunchbox',pos(q,0,0,3),(5,4.48,3.17),'fad67e:7',n=12,m=7)
    curl('Tie',[pos(q,-4,-1.26,4.2),pos(q,0,0,6),pos(q,3.6,2.21,4.28)],.61,RED_TONE)
    for x in (-47,-87):
        balloons(P(x,-43,3),['f65566','f9274c','fe4565'])
    for x,y in ((-191,153),(-185,109),(-77,-46)):
        lamp(P(x,y),38)
    signboard(-30,159,0,180);signboard(-136,158,0,90);signboard(-170,-13,0,180)
    for x,y in ((-203,139),(-226,-31)):
        banner(P(x,y),1,42)
    section('13 • Grove of access')
    # Leave an unbroken opening on the west edge at y=0.
    for y in range(48,170,25):
        for x in (-244,-216):tree(x,y,ran(42,62),22,0,True)
    for x in range(-275,-10,34):tree(x,-77,ran(44,72),24,0,True)
    for x in range(-327,385,49):tree(x,-154,72,36,24,True)
    boxwood((-196,45),(-196,143),7)
    boxwood((-260,-48),(-55,-48),9)
    boxwood((-260,31),(-201,31),7)
    for x in (-302,-262,-198,-166,-125,-76,-40,-6,39,191,233,271,306):
        tree(x,230,34,27,-13,True)
    for x in (-48,310):
        for y in range(10,190,31):
            if x==-48 and y>=135:break
            bush(x,y,10)
