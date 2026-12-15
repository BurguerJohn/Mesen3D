"""Hand-built props. Every surface is editable Blender geometry."""
from atelier import *
def star(name,p,r,c,points=4,horizontal=False):
    v=[]
    for i in range(2*points):
        a=pi*i/points;d=r*(.39 if i%2 else 1)
        v.append((d*sin(a),d*cos(a)))
    if horizontal:return mesh(name,[pos(p,x,y,0) for x,y in v],[tuple(range(len(v)))],c)
    return panel(name,[(p[0]+x,p[2]+y) for x,y in v],p[1],.09,c,.01)
def spool(x,y,z,h,rad,c=OAK):
    ring=[(0,.81),(.065,1),(.15,.92),(.21,.58),(.47,.6),(.65,.91),(.73,.94),(.82,.72),(.93,1),(1,1)]
    turn('Pé torneado',(x,y,z),[(a*h,b*rad) for a,b in ring],c,12)
    cyl('Anel',(x,y,z+h*.78),rad*.91,.51,BRONZE,14)
def pull(x,y,z,size=1):
    cyl('Escudo',(x,y,z),.97*size,.24,BRONZE,16,.04,(90,0,0))
    ball('Puxador',(x,y-.43*size,z),.54*size,GOLD)
    hoop('Argola',(x,y-.68*size,z-.7*size),.77*size,.12*size,BRASS,(90,0,0),16,6)
def storage(x,y,z,w,d,h,n,m,c=OAK):
    box('Carcaça',(x,y,z+h/2),(w,d,h),WALNUT,.25)
    box('Rodapé',(x,y,z+.64),(w+.83,d+.72,1.29),EDGE,.24)
    box('Cornija',(x,y,z+h-.46),(w+.85,d+.88,1.02),HONEY,.19)
    box('Tampo',(x,y,z+h+.32),(w+1.26,d+1.18,.73),OAK,.22)
    for j in range(n):
        for i in range(m):
            dx=(w-1.35)/m;dz=(h-2.75)/n
            u=x+(i-(m-1)/2)*dx;v=z+1.4+dz*(j+.5);front=y-d/2
            box('Frente da gaveta',(u,front-.3,v),(dx-.33,1,dz-.34),c,.18)
            box('Moldura',(u,front-.82,v),(dx-1.7,.24,dz-1.4),HONEY if c==OAK else c,.11)
            box('Rebaixo',(u,front-.94,v),(dx-2.2,.18,dz-1.77),c,.08)
            pull(u,front-1.03,v+.25,min(.9,dz*.21))
def chest(x,y,z,yaw=0):
    # A round lid built from separate bent planks and wrapped brass straps.
    p=V((x,y,z))
    old=G.group
    center=group('Baú • fecho e ferragens',p,yaw)
    center.parent=old
    box('Caixa',(0,0,3.3),(13.7,8.8,6.5),WALNUT,.55)
    for i in range(3):box('Tábua frontal',(0,-4.38,1.08+i*1.97),(13.48,.43,1.83),WOODS[(i+2)%len(WOODS)],.14)
    for i in range(10):
        a=(i+.5)*pi/10
        box('Ad uela',(0,-4.27*cos(a),6.2+4.27*sin(a)),(13.6,.72,1.48),OAK if i%3 else HONEY,.11,(-math.degrees(a),0,0))
    for a in (-1,1):
        cyl('Tampa lateral',(a*6.74,0,6.18),4.27,.5,OAK,32,.06,(0,90,0))
        for dx in (a*6.2,a*3.4):
            u=[(dx,-4.69,.5),(dx,-4.69,5.85)]+[(dx,-4.64*cos(t*pi/14),6.19+4.64*sin(t*pi/14)) for t in range(15)]+[(dx,4.69,.57)]
            curl('Aro forjado',u,.49,BRONZE,8,1,.57,(0,0,1))
            for v in (1.4,5.4,7.4):ball('Rebite',(dx,-4.9,v),.25,GOLD,8)
    for v in (.53,6.15):box('Ferragem',(0,-.05,v),(14.18,9.63,.8),BRONZE,.12)
    box('Fecho',(0,-4.96,5.6),(3.2,.74,3.5),BRASS,.36)
    ball('Fechadura',(0,-5.35,5.88),.52,EDGE)
    box('Ranhura',(0,-5.4,5.27),(.47,.12,.85),EDGE,.1)
    use(old)
def book(x,y,z,w,d,h,col,lean=0):
    box('Capa',(x,y,z+h/2),(w,d,h),col,.16,(0,lean,0))
    box('Miolo de papel',(x,y+.17,z+h/2+.01),(w-.45,d-.51,h+.08),PAGE,.07,(0,lean,0))
    for k in (.14,.22,.78,.88):
        xx=x+sin(radians(lean))*h*(k-.5)
        box('Gravação dourada',(xx,y-d/2-.06,z+h*k),(w-.2,.105,.24),BRASS,.03,(0,lean,0))
    if w>2.8:box('Título',(x,y-d/2-.07,z+h*.56),(w*.6,.16,h*.24),BRONZE,.09,(0,lean,0))
def clock(x,y,z,r=6,pendulum=False):
    if pendulum:
        box('Caixa do pêndulo',(x,y,z-r-2),(r*1.33,2.45,r*2.1),WALNUT,.46)
        box('Vidro',(x,y-1.28,z-r-2),(r,1,r*1.6),DARK,.35)
        G.bone=52
        rod('Haste',(x,y-2,z-r*.65),(x,y-2,z-r*1.89),.2,BRASS)
        cyl('Pêndulo',(x,y-2.2,z-r*1.8),r*.26,.55,GOLD,24,.17,(90,0,0))
        G.bone=0
    for j,(rad,d,c) in enumerate([(r+1,2.4,WALNUT),(r+.49,2.25,HONEY),(r,1.9,BRASS),(r-.48,1.36,PAGE)]):
        cyl('Relógio',(x,y-j*.53,z),rad,d,c,32,.2,(90,0,0))
    hoop('Moldura do mostrador',(x,y-2.39,z),r-.28,.24,BRASS,(90,0,0),32,7)
    for i in range(12):
        a=i*pi/6;k=1.09 if i%3==0 else .63
        rod('Índice',(x+sin(a)*(r-1.03),y-2.4,z+cos(a)*(r-1.03)),(x+sin(a)*(r-1.03-k),y-2.4,z+cos(a)*(r-1.03-k)),.16 if i%3==0 else .12,WALNUT,7)
    for a,l in [(-1.04,.48),(.64,.74)]:
        G.bone=53 if l>.6 else 54
        rod('Ponteiro',(x,y-2.54,z),(x+l*r*sin(a),y-2.54,z+l*r*cos(a)),.24,BLACK,7,.095)
        G.bone=0
    G.bone=55
    rod('Segundeiro',(x-.94,y-2.59,z+.57),(x+.74*r,y-2.59,z-.406*r),.087,'bd3628',7)
    G.bone=0
    ball('Pivô',(x,y-2.6,z),.46,BRONZE)
def picture(x,y,z,w,h,mirror=False):
    box('Moldura',(x,y,z),(w,1.45,h),WALNUT,.38)
    box('Folha de ouro',(x,y-.77,z),(w-1.25,.56,h-1.26),BRASS,.16)
    box('Passe-partout',(x,y-1.05,z),(w-2.18,.31,h-2.2),PAGE,.14)
    box('Tela',(x,y-1.25,z),(w-3.56,.24,h-3.64),GLASS if mirror else '96c6c2',.075)
    if mirror:
        for dx in [-2.6,-.8]:
            rod('Reflexo',(x+dx-2.3,y-1.4,z-2.77),(x+dx+2.35,y-1.4,z+3.28),.32 if dx>-1 else .16,'dffff1',7)
    else:
        cyl('Sol',(x+w*.18,y-1.42,z+h*.12),min(w,h)*.106,.15,'ffd065',20,.05,(90,0,0))
        for j,c in enumerate(['54838d','285664','296760']):
            left=x-w*.5+1.83;right=x+w*.5-1.83;bottom=z-h*.5+1.86
            peak=x+w*[-.17,.08,.23][j]
            panel('Serra',[(left,bottom),(right,bottom),(right,bottom+h*.15),(peak,z+h*(.14-.146*j)),(left,bottom+h*.12)],y-1.51-.14*j,.1,c,0)
def jug(x,y,z,c,r=2,h=5):
    turn('Jarra',(x,y,z),[(0,r*.62),(.25,r*.63),(h*.36,r),(h*.61,r*.96),(h*.84,r*.57),(h-.3,r*.6),(h,r*.72),(h,r*.53),(h*.8,r*.46)],c,16)
    curl('Asa',[(x+r*.57,y,z+h*.9),(x+r*1.39,y,z+h*.83),(x+r*1.35,y,z+h*.54),(x+r*.81,y,z+h*.36)],r*.129,c,8)
    hoop('Borda',(x,y,z+h),r*.64,.11,BRASS,n=16,m=6)
def planter(x,y,z,r,count=13,tree=False,flowers=False):
    h=r*1.44
    turn('Vaso',(x,y,z),[(0,r*.59),(.3,r*.63),(h*.77,r*.92),(h*.87,r),(h,r),(h,r*.86),(h*.8,r*.78)],'428686:3' if tree else CLAY,18)
    cyl('Terra',(x,y,z+h*.93),r*.88,.22,EDGE,18)
    hoop('Filete de esmalte',(x,y,z+h*.79),r*.95,.125,BRASS,n=20,m=6)
    palm=['154d42:8','217452:8','348b5d:8','469957:8','8dbc55:8','73ae4b:8']
    if tree:rod('Caule',(x,y,z+h),(x,y,z+h+4.45*r),.46,'815439:1',9,.21)
    for i in range(count):
        a=i*2.399+z;t=(i+1)/count
        u=V((cos(a),sin(a),0)); v=V((-sin(a),cos(a),0))
        base=V((x,y,z+h*.89+(3.93*r*t if tree else 0)))
        length=r*(1.09+.62*(1-t))*(.85 if flowers else 1)
        tip=base+u*length+V((0,0,r*(.45+1.64*t)))
        mid=base+(tip-base)*.59+V((0,0,r*.38))
        width=length*(.23 if tree else .28)
        verts=[base,mid-v*width,mid+v*width,mid+V((0,0,r*.17)),tip]
        mesh('Folha',verts,[(0,1,3),(0,3,2),(1,4,3),(3,4,2)],palm[(i%4+int(t*2))%6],True)
        if flowers and i%3==1:
            mid=base+u*(r*.81)+V((0,0,r*(1.91+.81*t)))
            rod('Haste',base,mid,.065,palm[2],6)
            for j in range(5):
                a0=j*2*pi/5
                oval('Pétala',pos(mid,r*.29*cos(a0),r*.29*sin(a0),.01),(.24*r,.23*r,.31*r),'ed5142:4' if i%2 else 'ffc954:4',n=8,m=5)
            ball('Pólen',pos(mid,0,0,.46),.195*r,GOLD,n=9)
def bottle(x,y,z,c,r=1.3,h=6):
    turn('Frasco',(x,y,z),[(0,r*.78),(.2,r),(h*.55,r),(h*.73,r*.44),(h*.91,r*.43),(h*.96,r*.56),(h,r*.56)],c,12)
    cyl('Rolha',(x,y,z+h),r*.35,h*.19,CORK,10,.04)
    cyl('Rótulo',(x,y,z+h*.35),r*1.015,h*.235,PAGE,12,.016)

