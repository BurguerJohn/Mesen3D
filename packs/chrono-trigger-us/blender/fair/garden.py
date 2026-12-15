"""Stone, grass, foliage and flowers in map coordinates."""
from workshop import *
from random import uniform as ran, choice, randint

@lru_cache(None)
def paint_color(hexcode,kind):
    return material('Festival • '+hexcode,hexcode,kind,.75)
def terrain(x,y,z=0):
    return P(x,y+.76*z,z)
def slab(object_name,x0,y0,x1,y1,z,base_tint,esp=1,bevel=0):
    return box(object_name,terrain((x0+x1)/2,(y0+y1)/2,z)-V((0,0,esp/2)),(x1-x0,(y1-y0)*DEPTH,esp),base_tint,bevel)
def base(p=(0,0,0)):
    return group('Placement',p)
GRASS_TONE=('648e55','789941','749d49','98aa5c')
OLD_TONE='867362:6'
ROCK_TONE=['98826c:6','ad9482:6','ab8970:6','b09576:6','c6a884:6','c1a68c:6','b19b82:6']
LEAVES_TONE=['245650','376348','588743','719940','9eb437','c3bf54','c7cf65']
MOSS_TONE=['394f30:8','5d7536:8','485f42:8','314f3c:8','375839:8']
# A handful of smoothly chamfered modules, with independent shape and tint.
def pavement(x0,y0,x1,y1,z=0,object_size=13):
    slab('Mortar',x0,y0,x1,y1,z-.54,OLD_TONE,2.1)
    rows=max(1,round((y1-y0)*DEPTH/(object_size*.67)))
    step=(y1-y0)/rows
    for i in range(rows):
        y=y0+(i+.5)*step
        x=x0
        while x<x1-.28:
            w=ran(.85,1.43)*object_size
            if x==x0 and i%2:w*=.53
            if x1-x<w+.47*object_size:w=x1-x
            if w<=.46:break
            o=box('Cobblestone',terrain(x+w/2,y,z)+V((0,0,ran(-.85,-.64))),
                (object_size,object_size*.68,1.53),choice(ROCK_TONE),.68,(0,0,ran(-.89,.89)),1)
            o.scale=(max(.1,(w-.23)/object_size),(step*DEPTH-.23)/(object_size*.68),1)
            x+=w
def stones(a,b,span_width=4,h=2.6,pal=None,l=9.4):
    if not pal:pal=['d0c292:6','c4af8c:6','d9bd8c:6','c6ac7d:6']
    d=V(b)-V(a);m=max(1,round(d.length/l))
    rot=math.degrees(atan2(d.y,d.x))
    for i in range(m):
        box('Masonry',V(a)+d*((i+.5)/m),(d.length/m-.15,span_width,h),choice(pal),.47,(0,0,rot),1)
def grass(x0,y0,x1,y1,z=0,h=1,c='88a34c'):
    slab('Lawn',x0,y0,x1,y1,z,paint_color(c,18),h)
def leaves(object_name,vs,faces,c):
    if not vs:return
    mesh(object_name,vs,faces,c)
def tufts(x0,y0,x1,y1,n,z=0,tall=2.3,flower_color=.08):
    sets=[([],[])for j in range(6)]
    for i in range(n):
        p=terrain(ran(x0,x1),ran(y0,y1),z)
        h=tall*ran(.37,1.22)
        vs,f=sets[choice((0,0,0,1,1,1,2,2,3))]
        for q in range(randint(3,6)):
            a=ran(-pi,pi);v=V((cos(a),sin(a),0));t=V((-v.y,v.x,0))
            b=p+v*ran(.12,.75);mid=b+v*h*.32+V((0,0,h*.61))
            k=len(vs)
            vs.extend((b-t*.27,b+t*.27,mid+t*.22,mid-t*.22,b+v*h*ran(.34,.89)+V((0,0,h))))
            f.extend(((k,k+1,k+2,k+3),(k+3,k+2,k+4)))
        if random.random()<flower_color:
            vs,f=sets[choice((4,5))]
            for q in range(4):
                a=q*pi/2+.26
                v=V((cos(a),sin(a),0));t=V((-v.y,v.x,0))
                b=p+V((0,0,h*.86))
                k=len(vs)
                vs.extend((b,b+v*.48+t*.38+V((0,0,.48)),b+v*.94+V((0,0,.35)),b+v*.48-t*.38+V((0,0,.41))))
                f.append((k,k+3,k+2,k+1))
    for (vs,f),c in zip(sets,['6d952e:8','93aa39:8','adc54f:8','bac966:8','ffe6ac:8','ffb341:8']):
        leaves('Daisies' if 'ff' in c else 'Grass',vs,f,c)
def garden(a,b,n=14,r=2.3):
    for i in range(n):
        p=V(a).lerp(V(b),ran(0,1))+V((ran(-r,r),ran(-r,r),0))
        oval('Bush',p,(r,r*.83,r*.79),choice(MOSS_TONE),n=7,m=5)
        q=p+V((0,0,r*.63))
        c=choice(['ffe69d:8','ffab47:8','e84951:8','fa9b7f:8','fff1bf:8'])
        for j in range(5):
            t=2*pi*j/5
            oval('Petal',q+V((cos(t),sin(t),0))*(.22*r),(r*.31,r*.206,r*.15),c,(0,-24,math.degrees(t)),6,4)
        ball('Center',pos(q,0,0,r*.16),r*.19,'ffb438:8',6)

@lru_cache(None)
def canopy(seed):
    rng=random.Random(seed)
    rings=[]
    for i in range(7):
        z=-.999+i*1.998/6
        a=(1-z*z)**.5
        rings.append([(cos(j*pi/5)*a*rng.uniform(.86,1.17),sin(j*pi/5)*a*rng.uniform(.86,1.17),
            z+rng.uniform(-.06,.06)) for j in range(10)])
    return ringmesh('Canopy lacy',rings,smooth=True)
@lru_cache(None)
def shoots(seed):
    # Small sprays growing out of the crown. Share one mesh among the
    # trees, and anchor the wind to each individual crown in the renderer.
    rng=random.Random(seed+620)
    vs=[];faces=[]
    for j in range(22):
        a=2.39996*j
        z=rng.uniform(-.43,.99)
        d=sqrt(1-z*z)
        N=V((d*cos(a),d*sin(a),z))
        u=V((-sin(a),cos(a),0));v=N.cross(u)
        stem=N*.941
        t=rng.random()*2*pi
        for h in (-.96,.36,1.5):
            length=rng.uniform(.132,.26)
            direction=(u*cos(h+t)+v*sin(h+t)+N*.54)*length
            across=(v*cos(h+t)-u*sin(h+t))*length*.324
            mid=stem+direction*.55+N*.057
            tip=stem+direction+N*.028
            i=len(vs)
            vs.extend([stem,mid-across,mid+N*.043,mid+across,tip])
            faces.extend([(i,i+1,i+2),(i,i+2,i+3),(i+1,i+4,i+2),(i+2,i+4,i+3)])
    return geometry('Branches • tips of leaves',vs,faces,True)
def canopy_at(p,r,c):
    o=finish('Canopy',canopy(randint(0,4)),p,paint_color(c,17),(ran(-16,16),ran(-14,15),ran(-90,90)))
    o.scale=r
    if c in LEAVES_TONE[1:] and r[0]>.9:
        seed=int(37*abs(p.x)+23*abs(p.y)+17*abs(p.z))
        if r[0]<6.4 and seed%3==0:return
        other=LEAVES_TONE[min(len(LEAVES_TONE)-1,LEAVES_TONE.index(c)+1)]
        fine=finish('Sprout',shoots(seed%7),p,paint_color(other,22))
        fine.scale=r;fine.rotation_euler=o.rotation_euler
def tree(x,y,height_units=65,radius_units=25,z=0,backdrop=False):
    p=terrain(x,y,z)
    a=ran(-.12,.12)*height_units
    b=ran(-.1,.1)*height_units
    h=height_units
    # Trunks and forked branches, partly visible through the lower canopy.
    if not backdrop:
        curl('Trunk knotted',[pos(p,0,0,-2),pos(p,a*.28,b*.26,h*.27),pos(p,a*.43,b*.9,h*.56),
            pos(p,a,b,h*.91)],[radius_units*.31,radius_units*.18,radius_units*.143,radius_units*.09],choice(['573f35:1','614334:1','564337:1']),n=9,steps=2)
        for i in range(4):
            t=i*pi*.5+ran(-.25,.25)
            u=V((cos(t),sin(t),0))
            mid=pos(p,a*.49,b*.44,h*.32)
            rod('Branch',mid,pos(p,a,b,h*.76)+u*(radius_units*.61),radius_units*.121,'775238:1',7,radius_units*.045)
            rod('Root',pos(p,0,0,3),pos(p,0,0,-.75)+u*radius_units*.48,radius_units*.185,'654837:1',8,radius_units*.06)
    else:
        oval('Grove • shadow',pos(p,0,0,h*.35),(radius_units*.83,radius_units*.91,h*.72),paint_color('2d5643',17),n=9,m=7)
    center=pos(p,a,b,h*.67)
    for i in range(3):
        n=(3 if backdrop else 5)-i
        r=radius_units*([.76,.65,.6][i] if backdrop else [.59,.51,.48][i])
        for j in range(n):
            t=2*pi*j/n+i*.82
            d=radius_units*(.58-.144*i)
            point=pos(center,d*cos(t),d*sin(t),r*(i*.89-.45)+ran(-.19,.17)*r)
            typ=max(0,min(5,randint(i,i+2)+i-(1 if backdrop else 0)))
            canopy_at(point,(r,r*ran(.79,1.1),r*ran(.83,1.16)),LEAVES_TONE[typ])
    canopy_at(pos(center,0,0,radius_units*.83),(radius_units*.61,radius_units*.59,radius_units*.62),LEAVES_TONE[3 if backdrop else 5])
    if not backdrop:
        for i in range(10):
            t=i*.62;d=radius_units*.99
            v=pos(center,d*cos(t),d*sin(t),ran(-.36,.6)*radius_units)
            canopy_at(v,(radius_units*.29,radius_units*.25,radius_units*.24),choice(LEAVES_TONE[1:5]))
def bush(x,y,r,z=0):
    p=terrain(x,y,z)
    for i in range(5):
        a=i*1.57
        q=pos(p,r*.57*cos(a),r*.34*sin(a),r*(.35 if i<4 else .68))
        if i==4:q=pos(p,0,0,r*.61)
        canopy_at(q,(r*.59,r*.54,r*.58),choice(LEAVES_TONE[1:4] if i<4 else LEAVES_TONE[3:6]))
def boxwood(a,b,r=8,z=0):
    n=max(1,round((V((*a,0))-V((*b,0))).length/(r*1.28)))
    for i in range(n+1):
        t=i/n
        bush(a[0]+(b[0]-a[0])*t,a[1]+(b[1]-a[1])*t,r*ran(.8,1.24),z)
