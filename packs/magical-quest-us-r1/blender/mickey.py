"""Character color model. Each numbered joint is an editable Blender mesh.

All pieces use the same local coordinates as pose.h. The face looks down -Y.
The two ears have independent pivots to retain their round shapes in profile.
"""
from atelier import *

BLACK='141223'
FUR='161526'
EDGE='241735'
RED='f52338'
WHITE='fffaff'
BUTTON='ffe259'

def taper(t):
    return .12+.88*(sin(pi*t)**.5)

def disc(b,edge,centre,surf,col,material,rings=5,lift=0):
    # Parameterize a domed, painted patch over the face. Its entire boundary
    # follows the curvature of the surface below it, even in three-quarter view.
    x0,z0=centre
    for i in range(rings+1):
        f=i/rings
        row=[]
        for x,z in edge if i else [centre]:
            xx,zz=lerp(x0,x,f),lerp(z0,z,f)
            y=surf(xx,zz)-lift*(1-f*f)
            row.append(b.point((xx,y,zz),col,material))
        if not i:row*=len(edge)
        else:b.stitch(prev,row,rev=True)
        prev=row

def head(b):
    b.joint(2,'Crown | cheeks | muzzle')
    b.ball((0,.37,.24),(7.18,6.96,7.13),FUR,VELVET,56,38)
    # The game manual shows a broad, upturned snout and a small jaw beneath
    # it. The smile sits on the bottom of the projecting arch, not its front.
    # Each profile sample gives height, depth and the lateral spread.
    profile=path([
        (-8.51,4.26,2.15),(-8.28,4.93,2.56),(-7.92,5.49,2.7),
        (-7.39,5.96,2.87),(-6.75,6.29,3.06),(-6.26,6.56,3.37),
        (-5.93,7.38,3.7),(-5.48,8.57,4.02),(-4.82,9.68,4.37),
        (-4.02,10.36,4.49),(-3.23,10.69,4.42),(-2.57,10.72,4.15),
        (-2.02,10.45,3.82),(-1.54,9.51,3.19),(-1.19,8.41,2.71),
        (-.78,7.75,2.73),(-.29,7.03,2.21),(.52,6.94,2.09),
        (2.61,6.54,1.97),(4.31,5.8,1.87),(6.86,2.95,1.85)],5)
    from bisect import bisect_left
    heights=[p.x for p in profile]
    def section(z):
        i=min(len(profile)-1,max(1,bisect_left(heights,z)))
        a,d=profile[i-1],profile[i]
        return a.lerp(d,sat((z-a.x)/(d.x-a.x)))
    def skin(x,z):
        a=abs(x)
        _,depth,width=section(z)
        skull=6.99*sqrt(max(.016,1-(a/7.29)**2-((z-.24)/7.27)**2))-.27
        # The high point of each cheek is near the dimple. Let the pad
        # turn back into the skull at the extreme edge of the silhouette.
        cheek=6.18-.172*(a-4.46)**2-.203*(z+3.34)**2
        jaw=depth-(.138+.061*sm((-z-6.4)/1.9))*a*a
        dome=depth-(a/width)**2*(depth-4.91)
        base=lerp(skull,jaw,sm((-z-4.12)/1.92))
        front=lerp(base,dome,sm((width+1.73-a)/2.05)*sm((-z+.27)/1.72))
        # Smooth union except on the outer hairline.
        margin=sm((a-1.31)/2.74)*sm((-z+.58)/2.05)
        pad=cheek-front
        front+=margin*.5*(pad+sqrt(pad*pad+.66))
        return -.088-.5*(skull+front+sqrt((skull-front)**2+.028))
    outline=[(0,4.81),(-.63,5.98),(-1.91,6.67),(-3.16,6.41),(-4.22,5.49),
             (-5.14,3.51),(-5.18,1.33),(-4.42,-1.11),(-5.78,-.49),
             (-6.97,-.86),(-7.63,-2.04),(-7.51,-3.57),(-6.57,-5.03),
             (-5.06,-6.26),(-3.63,-6.98),(-2.53,-7.85),(-1.28,-8.32),(0,-8.48)]
    edge=path(outline+[(-x,z) for x,z in outline[-2:0:-1]],5,True)
    def tint(x,z):
        blush=exp(-((abs(x)-5.35)/1.65)**2-((z+3.03)/1.55)**2)
        return mix(mix('ffcb9c','ffdbb5',sm((z+6.9)/6)),'fb9576',.53*blush)
    prev=None
    for j in range(55):
        u=j/54
        row=[]
        for x,z in edge if j else [(0,-2.99)]:
            x*=u
            z=lerp(-2.99,z,u)
            row.append(b.point((x,skin(x,z),z),tint(x,z),SATIN))
        if prev:b.stitch(prev,row,rev=True)
        else:row*=len(edge)
        prev=row
    for j in range(1,15):
        v=j/14
        row=[]
        for x,z in edge:
            d=sm((-z+.68)/2.66)
            x1=x*(1-(.09+.48*d)*v*v)
            z1=z+d*(.51-z)*(.47*v*v-.03*v)
            y1=skin(x,z)+(.16+4.57*d)*v
            row.append(b.point((x1,y1,z1),mix(tint(x,z),'e08558',v*.41),SATIN))
        b.stitch(prev,row,rev=True)
        prev=row

    # A tilted oval with a single swept highlight following the glossy surface.
    center=V((0,-11.12,-1.55))
    R=rx(23)
    b.ball(center,(1.93,1.53,1.39),'14121b',GLOSS,36,24,R)
    points=[]
    for j in range(21):
        u=j/20
        x=-1.17+1.99*u
        z=.51+.29*sin(pi*u)+.09*u
        y=-1.53*sqrt(1-(x/1.93)**2-(z/1.39)**2)
        points.append(center+R@V((x,y,z)))
    b.tube(points,lambda t:.032+.168*sin(pi*t)**.69,'f8f7ff',LIT,9)
    def inkline(points,r,col=EDGE,offset=.128):
        track=[(x,skin(x,z)-offset,z) for x,z in path(points,7)]
        b.tube(track,lambda t:r*taper(t),col,INK,8)
    for s in (-1,1):
        inkline([(s*x,z) for x,z in [(4.51,-3.17),(4.99,-2.81),(5.48,-2.86),(5.91,-3.39)]],.122)
        inkline([(s*x,z) for x,z in [(4.54,-2.82),(5.11,-2.59),(5.73,-2.77)]],.081,'ce7554')
    # Short arcs on the bridge keep the edge of the muzzle legible at game scale.
    inkline([(-2.58,-1.76),(-1.77,-1.19),(0,-1.02),(1.77,-1.19),(2.58,-1.76)],.089,'713236',.097)
    def lip(x,z):return skin(x,z)-.131
    b.joint(3,'Smile | open')
    top=[(0,-6.03),(1.22,-5.94),(2.4,-5.67),(3.49,-5.08),(4.53,-4.1),(5.16,-2.87)]
    bottom=[(0,-8.01),(1.06,-7.86),(1.94,-7.31),(2.85,-6.11),(4.44,-4.23),(5.16,-2.87)]
    def arch(a):return [(-x,z) for x,z in a[:0:-1]]+a
    upper=path(arch(top),7)
    lower=path(arch(bottom),7)
    prev=None
    for i in range(19):
        t=i/18
        row=[]
        for (x1,z1),(x2,z2) in zip(upper,lower):
            x,z=lerp(x1,x2,t),lerp(z1,z2,t)
            row.append(b.point((x,lip(x,z),z),mix('26101d','61162d',t*t),INK))
        if prev:b.stitch(prev,row,loop=False)
        prev=row
    inkline(arch(top),.138,EDGE,.18)
    inkline(arch(bottom),.098,EDGE,.18)
    tongue=path([(-1.49,-7.39),(-.99,-7.71),(0,-7.89),(1.02,-7.73),(1.46,-7.39),
                 (1.04,-7.11),(.57,-7.06),(0,-7.24),(-.55,-7.04),(-1.11,-7.09)],5,True)
    disc(b,tongue,(0,-7.53),lambda x,z:lip(x,z)-.086,'ff7883',SATIN,6,.032)
    b.joint(4,'Smile | closed')
    inkline(arch(top),.164,EDGE,.173)
    b.joint(5,'Gasp')
    def oval(w,h,x,z,slant=0,pear=0):
        return [(x+w*cos(t)*(1-pear*sin(t))+slant*sin(t),z+h*sin(t)) for t in (tau*i/48 for i in range(48))]
    disc(b,oval(1.46,1.15,0,-6.54),(0,-6.54),lip,'391528',INK,9)
    disc(b,oval(.88,.29,0,-7.22),(0,-7.22),lambda x,z:lip(x,z)-.073,'ff5365',SATIN,6)

    # The lower ends of the whites sink behind the bridge. Slim pupils sit
    # low within the whites and follow the gaze towards the direction of play.
    b.joint(6,'Eyes | gaze')
    for s in (-1,1):
        cx=s*1.83; cz=.97
        def eye(x,z):
            v=(z-cz)/2.73
            u=(x-cx-s*.07*v)/1.21
            return -7.024+.066*x*x+.064*(z-.25)**2-.278*max(0,1-u*u-v*v)
        disc(b,oval(1.284,2.798,cx,cz,.064*s,-.064),(cx,cz),eye,'281826',INK,13)
        disc(b,oval(1.137,2.637,cx,cz-.018,.064*s,-.064),(cx,cz),lambda x,z:eye(x,z)-.055,'fffff7',EYE,12)
        px=s*1.63+.19
        disc(b,oval(.759,1.44,px,.22,-.056*s),(px,.22),lambda x,z:eye(x,z)-.115,'181422',INK,10,.037)
        hx=px-.19;hz=.68
        disc(b,oval(.194,.262,hx,hz),(hx,hz),lambda x,z:eye(x,z)-.203,'fffffe',LIT,6,.04)
        inkline([(s*x,z)for x,z in [(1.04,4.14),(1.72,5.19),(2.55,5.16),(3.37,4.25)]],.127,'39202d')
    b.joint(7,'Eyes | squint')
    for s in (-1,1):
        inkline([(s*x,z)for x,z in [(.48,.37),(1.57,1.22),(2.53,1.19),(3.43,.53)]],.247)
        inkline([(s*x,z)for x,z in [(.54,1.03),(1.47,1.82),(2.81,2.19)]],.12,'7b3b33')
    for k in range(2):
        b.joint(8+k,('Near ear','Far ear')[k])
        b.ball((0,0,0),(4.57,1.67,4.59),BLACK,VELVET,40,24,shape=.995)

def trousers(b):
    b.joint(0,'Red shorts')
    b.lathe((0,0,0),[(-3.69,0),(-3.53,2,1.9),(-3.24,3.31,2.92),(-2.71,4.21,3.42),
                     (-1.55,4.84,3.98),(-.35,5,4.12),(.60,4.84,4.04),(1.71,4.37,3.82),
                     (2.55,3.91,3.56),(2.88,3.87,3.46),(3,3.72,3.41),(3.01,0)],
            lambda u,v:mix('db0a37','ff343d',v),SATIN,26,shape=.87)
    b.hoop((0,0,2.62),(3.86,3.52),.14,'d71132',SATIN,24,6)
    for s in (-1,1):
        b.lathe((2.14*s,0,-2.42),[(-1.22,0),(-1.18,2.22,2.43),(-.84,2.49,2.67),
                (-.23,2.68,2.91),(.73,2.81,3.39),(2.06,0)],
                lambda u,v:mix('d0092d',RED,sm(v*1.52)),SATIN,26,ry(6*s))
        R=rz(17*s)@ry(7*s)
        b.ball((s*1.88,-3.95,-.03),(.93,.32,1.47),'b8211f',SATIN,14,10,R)
        b.ball((s*1.88,-4.05,.10),(.96,.42,1.51),BUTTON,GLOSS,16,12,R)
    b.joint(1,'Jersey')
    b.lathe((0,0,0),[(-.3,0),(0,3.85,3.18),(1.88,3.59,3.14),(3.43,3.02,2.55),
                    (5.6,3.05,2.61),(7.43,3.17,2.62),(8.4,2.66,2.38),
                    (9.3,2.1,2.04),(9.9,1.64),(10.2,0)],FUR,VELVET,24)

def loafer(b):
    # Sections along the length of the shoe, measured from the ankle.
    # Each section specifies the width, height and rise of the footbed.
    # The upper turns up at the toe and bulges over the edge of the welt.
    stations=path([
        (-3.38,.11,2.28,.24),(-3.29,1.06,3.16,.15),(-2.96,1.81,4.03,.08),
        (-2.33,2.38,4.81,.04),(-1.48,2.63,5.22,.02),(-.38,2.72,5.29,.024),
        (.63,2.59,5.04,.16),(1.18,2.51,4.62,.32),(1.67,2.48,4.02,.44),
        (2.04,2.47,3.57,.43),(2.33,2.56,3.88,.37),(2.67,2.73,3.56,.26),
        (3.03,2.92,3.68,.12),(3.51,3.17,4.02,.046),(4.4,3.51,4.80,.01),
        (5.41,3.66,5.39,.014),(6.34,3.54,5.56,.055),(7.21,3.11,5.29,.138),
        (8.04,2.53,4.72,.254),(8.72,1.79,3.78,.492),(9.08,.94,2.98,.91),
        (9.22,.06,2.22,1.64)],3)
    for k in range(2):
        b.joint(10+k,('Right shoe','Left shoe')[k])
        prev=None
        for x,w,top,floor in stations:
            row=[]
            # The sole, piping and uppers share the same loop. No gaps
            # between surfaces when the camera looks under a lifted foot.
            x*=.926
            floor-=.22*sm((x-5.3)/2.2)
            w*=1.035
            lip=floor+min(.67,(top-floor)*.21)
            middle=lerp(lip,top,.306)
            fold=exp(-((x-1.9)/.244)**2)+.61*exp(-((x-2.45)/.21)**2)
            arch=[]
            for i in range(25):
                t=pi*i/24
                z=lerp(middle,top,sin(t))
                shade=sm((z-floor)/3.16)
                col=mix('ed7c06','ffca12',shade)
                col=mix(col,'ffdf37',sm((z-3.11)/2.47))
                col=mix(col,'c27104',.43*fold*sin(t)**2)
                arch.append((power(cos(t),.97),z,col))
            seam=[(1.0,lerp(middle,lip,.31),'ffae06'),
                  (.963,lerp(middle,lip,.65),'ff9904'),
                  (.884,lerp(middle,lip,.912),'f48200'),
                  (.837,lip,'a84a05'),(.86,lerp(lip,floor,.123),'e07506'),
                  (.865,lerp(lip,floor,.31),'ff9b04'),
                  (.842,lerp(lip,floor,.69),'eb7700'),
                  (.803,lerp(lip,floor,.944),'c86603'),(.747,floor,'b35a08')]
            span=arch+[(-y,h,c) for y,h,c in seam]+list(reversed(seam))
            for y,h,c in span:
                # Lift the ends of the outsole towards the silhouette.
                end=sm((x-7.49)/1.03)+sm((-x-2.47)/.68)
                c=mix(c,'ffac0d',end*sm((middle-h)/1.28))
                row.append(b.point((x,y*w,lerp(h,middle,.66*end*sm((middle-h)/1.28))),c,SATIN))
            if prev:b.stitch(prev,row)
            else:b.faces.append(tuple(row[::-1]))
            prev=row
        b.faces.append(tuple(prev))

        # The rolled opening is tilted slightly towards the instep.
        b.lathe((-.38,0,0),[(3.03,2.72,2.58),(4.02,2.47,2.46),(4.67,2.18,2.28),
                            (5.18,2.14,2.13),(5.37,1.96,2.03),(5.39,0)],
                lambda u,v:mix('ffbb0a','cc6000',v**2),SATIN,32)
        b.hoop((-.38,0,5.11),(2.12,2.15),.636,'ffd523',SATIN,36,12,ry(5))
        b.ball((-.38,0,5.28),(1.79,1.79,.27),'813818',VELVET,24,9,ry(5))
        for s in (-1,1):
            b.curve([(1.78,s*1.61,3.55),(1.58,s*2.08,3.19),(1.29,s*2.58,2.66)],
                    lambda t:.077*taper(t),'dd7706',SATIN,7)

def gloves(b):
    # The X axis goes from wrist to knuckles. The stitched side faces -Y.
    for k in range(2):
        for variant,name in enumerate(('Relaxed','Fist','Reach')):
            b.joint(12+k+2*variant,('Near ','Far ')[k]+name+' glove')
            b.hoop((-.04,0,0),(1.64,1.68),.66,'e6e5fa',SATIN,26,10,ry(90))
            b.hoop((.06,-.11,0),(1.72,1.73),.55,WHITE,SATIN,26,10,ry(90))
            b.ball((2.05,.08,.01),(2.46,1.54,2.57),WHITE,SATIN,28,16,shape=.941)
            for j in (-1,0,1):
                ink=[(1.14,j*.47),(1.55,j*.64),(2.24,j*.82),(2.82,j*.972)]
                b.curve([(x,-.01-1.54*sqrt(1-((x-2.05)/2.46)**2-(z/2.57)**2),z) for x,z in ink],
                        lambda t:.021+.134*sin(t*pi)**.65,EDGE,INK,8,4)
            # Individual round tipped digits and a separate opposed thumb.
            # The fist curls into the palm, the two open variants fan out.
            def finger(points,r0,r1):
                p=bezier(points,11)
                b.tube(p,lambda t:lerp(r0,r1,sm(t)),WHITE,SATIN,14)
                b.ball(p[-1],r1,WHITE,SATIN,15,10)
            for j in (-1,0,1):
                if variant==1:
                    finger([(2.65,.18,1.54*j),(4.92,-.69,1.94*j),
                            (4.96,1.37,1.44*j),(3.28,1.43,1.37*j)],1.17,.94)
                elif variant==0:
                    finger([(2.56,.12,1.33*j),(3.88,.02,1.77*j),
                            (5.12,-.19,2.18*j),(5.32-.57*abs(j),1.21-.27*j,2.12*j)],1.09,.956)
                else:
                    finger([(2.42,.15,j*1.37),(3.84,.09,j*1.94),
                            (5.88,.03,j*2.56),(6.54-1.08*abs(j),.34,j*3.08)],1.09,.915)
            if variant==1:
                finger([(1.53,.36,1.52),(2.29,.18,3.07),(3.7,1.53,2.66),(3.78,2.02,.92)],1.34,1.16)
            elif variant==2:
                finger([(1.59,.21,1.13),(1.7,.45,2.34),(1.64,.72,3.52),(2.21,.86,4.09)],1.21,1.01)
            else:
                finger([(1.47,.42,1.09),(1.93,1.24,2.54),(2.55,1.67,2.56),(3.17,2.05,1.98)],1.21,1.04)

def hose(b,first,segs,r0,r1,name):
    # Each circular cross section has a joint transform. End rings are shared
    # by adjacent sections so the limbs stay seamless even in a tight curl.
    for k in range(segs+1):
        b.joint(first+k,f'{name} {k:02d}')
    b.joint(first)
    rings=[]
    for j in range(segs+1):
        t=j/segs
        r=lerp(r0,r1,t)
        row=[]
        for i in range(12):
            a=tau*i/12
            q=b.point((cos(a)*r,sin(a)*r,j),BLACK,VELVET)
            b.paint[q]=(*b.paint[q][:5],first+j,0,1)
            row.append(q)
        if rings:b.stitch(rings[-1],row)
        rings.append(row)

def make(library):
    b=Brush(library,'Mickey')
    trousers(b);head(b);loafer(b);gloves(b)
    hose(b,18,9,1.26,1.07,'Near arm')
    hose(b,28,9,1.26,1.07,'Far arm')
    hose(b,38,8,1.52,1.17,'Near leg')
    hose(b,47,8,1.52,1.17,'Far leg')
    hose(b,56,16,.49,.15,'Tail')
    return b
