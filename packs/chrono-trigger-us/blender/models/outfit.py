"""Travel outfit, pleats, cuffs, collar and bag."""
from hair import *
from mathutils.bvhtree import BVHTree
BLUE_TONE='4e8093:4'
INDIGO='41657a:4'
SKY_TONE='87afbd:4'
SEAM_TONE='233043:15'
SOMBRA_AZUL='223c55:4'
RAW_TONE='fff0cf:7'
STRAW_TONE='ddbc94:7'
WHEAT_TONE='bc976e:7'
BOOT_TONE='753632:9'
SOLE_TONE='36202a:9'
AMBER_TONE='ffcf62:2'

_cache={}
def mark(pts,c=INK_TONE,r=.078,name='Crease',s=1):
    # Reproject the pen centreline on the surface after tailoring. This
    # keeps folds from floating free of the sleeve or the foot in profile.
    matches=[ob for ob in G.parts[G.room] if ob.parent==G.group and not ob.get('brush',False)]
    key=(G.group.as_pointer(),len(matches))
    if key not in _cache:
        vertices=[];faces=[]
        for ob in matches:
            a=len(vertices)
            mat=M.LocRotScale(ob.location,ob.rotation_euler,ob.scale)
            vertices.extend((mat@p.co)/S for p in ob.data.vertices)
            faces.extend([a+i for i in poly.vertices] for poly in ob.data.polygons)
        _cache[key]=BVHTree.FromPolygons(vertices,faces)
    tree=_cache[key]
    pts=spline([(s*x,y,z) for x,y,z in pts],4)
    line=[tree.find_nearest(p)[0] for p in pts]
    width=[max(.004,r*sin(pi*j/(len(line)-1))**.76) for j in range(len(line))]
    pen=curl(name,line,width,c,7,1)
    pen['brush']=True

def trousers(r):
    from boots import boots
    r.use(0)
    oval('Breeches',(0,.16,11.27),(4.65,3.14,2.41),RAW_TONE)
    for i,s in enumerate((-1,1)):
        r.use(8+i)
        first_part=len(G.parts[G.room])
        # Loose legs are wide over the knee and gathered against the gaiter.
        prof=[(5.76,2.89,-.14,1.67,1.63),(6.12,3.03,-.23,2.51,2.21),
              (6.36,3.28,-.34,2.66,2.85),(6.64,3.12,-.32,2.39,2.57),
              (7.23,3.18,-.24,2.87,2.99),(8.52,3.14,-.03,3.11,3.46),
              (10.16,2.92,.02,2.93,3.41),(11.74,2.42,.15,2.54,2.87),(12.16,2.28,.21,2.14,2.39)]
        rows=[]
        for z,x,y,a,b in prof:
            row=[]
            for j in range(36):
                t=j*pi/18
                k=(12-z)*.026
                u=k*(.67*sin(6*t+.52*z)+.84*cos(8*t+.2*z))
                row.append((s*x+(a+u)*sin(t),y-(b+u)*cos(t),z-.16*s*sin(t)+k*.79*sin(5*t)))
            rows.append(row)
        finish('Pants • legs puffed',ringmesh('Twill',rows),(0,0,0),RAW_TONE)
        for pts,c,w in [
            ([(1.12,-2.28,9.75),(2.31,-3.47,8.47),(3.86,-3.59,7.12),(5.43,-2.18,6.84)],STRAW_TONE,.184),
            ([(1.12,-2.27,9.87),(2.48,-3.52,8.48),(3.62,-3.6,7.41),(4.91,-2.91,6.94)],INK_TONE,.055),
            ([(1.4,-2.41,7.82),(2.34,-3.28,7.13),(3.54,-3.19,6.79)],WHEAT_TONE,.092),
            ([(4.03,-3.36,8.96),(4.41,-3.37,7.99),(5.6,-2.18,7.32)],SEPIA,.058),
            ([(5.54,-1.46,10.29),(6.16,-.81,9.13),(6.12,.28,7.91),(5.81,1.16,7.06)],STRAW_TONE,.128),
            ([(2.12,3.11,9.03),(3.06,3.44,8.14),(4.68,2.38,6.73)],WHEAT_TONE,.092)]:
            mark(pts,c,w,s=s)
        for ob in G.parts[G.room][first_part:]:ob['waist']=True
        boots(r,i,s)

def skinned(name,fn,n,m,color,up=True):
    v=[];p=[]
    for i in range(n+1):
        for j in range(m+1):
            v.append(fn(j/m,i/n))
            if i and j:
                a=i*(m+1)+j
                q=(a-m-2,a-m-1,a,a-1)
                p.append(q if up else q[::-1])
    return mesh(name,v,p,color,True)

def curved_strip(name,fn,points,width,color,h,along=6):
    # Wedge-shaped accents with both edges stuck to the same garment.
    # Trail coordinates are in units of a turn / height on this surface.
    if not isinstance(width,(list,tuple)):width=[width]*len(points)
    path=spline([(x,t,w) for (x,t),w in zip(points,width)],along)
    verts=[];faces=[]
    for j,(u,t,r) in enumerate(path):
        prev=path[max(0,j-1)];nxt=path[min(len(path)-1,j+1)]
        d=unit(V(((nxt.x-prev.x)*3,nxt.y-prev.y,0)))
        for side in (-1,0,1):
            k=max(.0003,r)*side
            verts.append(fn(u-d.y*k/3,t+d.x*k,h))
        if j:
            for k in (0,1):
                i=j*3+k
                faces.append((i-3,i-2,i+1,i))
    ob=mesh(name,verts,faces,color,True)
    ob['brush']=True

def hem_panel(r,s):
    """One angular panel per leg. Close at the belt and split lower
    down, leaving an opening above each knee on a long stride."""
    r.use(8+int(s>0))
    first_part=len(G.parts[G.room])
    def hem(t):
        # Front, point, side vent, back, second point. Their heights are
        # deliberately unequal on the two overlapping edges.
        table=[(0,8.84 if s<0 else 8.01),(.07,8.61 if s<0 else 7.82),
               (.18,9.04),(.30,9.54),(.40,10.47),(.48,10.86),(.56,10.57),
               (.64,9.82),(.78,9.1),(.9,8.14),(1,8.42)]
        for i,(a,b) in enumerate(table[1:],1):
            if t<=a:break
        x,y=table[i-1]
        return y+(b-y)*(t-x)/(a-x)
    def cloth(u,t,h=0.):
        v=min(1,max(0,u))
        a=v*pi
        c,k=cos(a),sin(a)
        # The outer layer crosses the front seam at the hip. The other
        # side runs underneath and recedes toward the belt.
        offset=((-1.11+.71*t*t) if s==1 else (.32-.37*t))*max(0,c)**4
        offset+=(-.07+.75*t*t)*min(0,c)**6
        x=(4.82+2.39*t**.83)*k+offset
        z=12.98+(hem(v)-12.98)*t+.18*t*sin(a*7+.62*s)
        z+=t**4*.07*cos(9*a+.48*s)
        # Offset the silhouette from both thighs, diminishing toward the belt.
        chest=3.71*sqrt(max(.0,1.-(x/5.17)**2))
        leg=3.93*sqrt(max(.0,1.-((x-3.11)/3.68)**2))
        leg=max(leg,(4.46 if c>0 else 4.27)*abs(c))
        w=min(1,max(.0,t*2.24))
        depth=(1-w)*chest+w*leg
        crease=.105*sin(6*a+1.12*t+.49*s)+.071*sin(11*a+t)
        depth+=t*crease+.04+.18*t
        if c>0:depth+=((.32+.16*t) if s>0 else -.04)*c**4
        # Ease the surface around the side opening. No front/back
        # discontinuity at the outside of the thigh.
        side=min(1,abs(c)*3.91)
        y=-math.copysign(depth*side**.73,c)
        if c<0:y+=t*.18*sin(a*6)
        return (s*(x+(h+.04)*k),y-h*c,z)
    skinned('Tunic • flap of top' if s>0 else 'Tunic • flap inner',cloth,12,46,BLUE_TONE,s<0)
    skinned('Tunic • reverse of hem',lambda u,t:cloth(u,.951+.049*t,.036),2,48,INDIGO)
    curl('Hem • ink',[cloth(i/64,1,.012) for i in range(65)],.055,SEAM_TONE,6,1)
    for u in (0,1):
        curl('Hem • overlap',[cloth(u,i/24,.02) for i in range(25)],.059,SEAM_TONE,6,1)
    # Long, tapering folds gather at the belt and release at the vent.
    curved_strip('Tunic • fold blue',cloth,[(.089,.168),(.18,.382),(.295,.593),(.364,.64)],
                [.004,.063,.046,.003],INDIGO,.067)
    curved_strip('Tunic • fold',cloth,[(.083,.16),(.19,.385),(.285,.57),(.366,.621)],
                [.001,.014,.028,.001],SEAM_TONE,.115)
    curved_strip('Tunic • fold of light',cloth,[(.167,.536),(.208,.673),(.303,.8)],
                [.002,.046,.003],SKY_TONE,.065)
    curved_strip('Tunic • meeting',cloth,[(.076,.36),(.124,.462),(.168,.648)],
                [.004,.021,.001],SEAM_TONE,.079)
    curved_strip('Tunic • back',cloth,[(.67,.56),(.771,.62),(.892,.764)],
                [.001,.022,.001],SEAM_TONE,.052)
    for ob in G.parts[G.room][first_part:]:
        ob['waist']=True
        ob['panel']=True

def tunic(r):
    r.use(1)
    loft('Neck',[(0,0,19.8,2.5,2.32),(0,0,21.8,2.21,2.12),(0,-.21,23.46,2.04,1.92)],SKIN_TONE,22)
    prof=[(21.34,2.65,2.48),(20.87,4.74,3.12),(20.14,5.82,3.61),
          (19.39,6.13,3.89),(18.36,6.03,3.99),(16.37,5.53,3.71),
          (15.18,5.23,3.65),(14.42,5.09,3.85),(13.96,5.32,4.05),
          (13.38,4.97,3.92),(12.29,4.77,3.72)]
    def cloth(u,t,h=0):
        a=pi*(u-.5)
        z=21.34-9.05*t
        for (y1,x1,d1),(y2,x2,d2) in zip(prof,prof[1:]):
            if z>=y2:break
        f=(z-y1)/(y2-y1)
        rx=(1-f)*x1+f*x2
        ry=(1-f)*d1+f*d2
        b=.059*sin(6*a+1.4*t)+.054*sin(3*a+1.04*t)
        b+=max(0,t-.42)*.19*cos(11*a-3.96*t)
        drape=(.126*sin(a*5+2*t)-.23*sin(2*a+t))*max(.0,t)
        return ((rx+b+h)*sin(a),-(ry+b+h)*cos(a),z+drape)
    rings=[[cloth(.5+2*j/64,1-i/24) for j in range(64)] for i in range(25)]
    finish('Tunic • kimono of travel',ringmesh('Cotton',rings),(0,0,0),BLUE_TONE)
    lapel=[(.843,.055),(.725,.195),(.617,.362),(.507,.51),(.384,.713),(.26,.894)]
    widths=[.031,.092,.096,.097,.108,.07]
    curved_strip('Collar • shadow of fold',cloth,lapel,widths,SOMBRA_AZUL,.061,8)
    curved_strip('Collar • overlap',cloth,[(u+.002,t-.012) for u,t in lapel],
                [.018,.068,.071,.071,.073,.046],INDIGO,.124,8)
    curved_strip('Collar • light',cloth,[(u-.009,t-.065) for u,t in lapel],
                [.001,.016,.024,.023,.017,.003],SKY_TONE,.165)
    curved_strip('Overlap • stroke',cloth,[(u+.006,t+.08) for u,t in lapel],
                [.003,.012,.01,.012,.015,.001],SEAM_TONE,.133)
    curved_strip('Reverse • shadow',cloth,[(.216,.094),(.265,.194),(.403,.438),(.486,.523)],
                [.035,.084,.068,.025],SOMBRA_AZUL,.048)
    curved_strip('Tunic • pleat under o arm',cloth,[(.428,.718),(.573,.608),(.677,.528),(.814,.361)],
                [.003,.071,.061,.003],INDIGO,.049)
    for points,width in [
        ([(.438,.70),(.544,.612),(.671,.546),(.788,.41)],[.003,.011,.016,.003]),
        ([(.474,.715),(.537,.676),(.626,.628)],[.004,.011,.002]),
        ([(.585,.94),(.68,.845),(.813,.82),(.868,.774)],[.002,.018,.012,.004]),
        ([(.273,.612),(.369,.749),(.527,.906)],[.003,.014,.002]),
        ([(.73,.498),(.8,.49),(.861,.468)],[.004,.009,.002])]:
        curved_strip('Tunic • crease',cloth,points,width,SEAM_TONE,.081)
    curved_strip('Tunic • daylight',cloth,[(.52,.755),(.651,.644),(.736,.54)],
                [.003,.024,.002],SKY_TONE,.066)
    for s in (-1,1):
        def back(u,t,h):return cloth(1.5+s*u,t,h)
        curved_strip('Back • fabric pulled',back,[(.061,.625),(.216,.498),(.318,.427)],
                    [.004,.077,.001],INDIGO,.057)
        curved_strip('Back • crease',back,[(.132,.613),(.204,.539),(.332,.441)],
                    [.004,.015,.001],SEAM_TONE,.11)
        curved_strip('Back • light',back,[(.203,.416),(.291,.312),(.37,.261)],
                    [.003,.026,.002],SKY_TONE,.064)
    for s in (-1,1):hem_panel(r,s)
    from satchel import satchel
    satchel(r)

def crono(r):
    from sleeves import build_arms
    from neck_scarf import neck_scarf
    r.humanoid()
    trousers(r)
    build_arms(r)
    tunic(r)
    neck_scarf(r)
    face(r)
    fire(r)
    r.finish()
