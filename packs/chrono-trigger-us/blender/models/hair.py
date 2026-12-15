"""Variable hair sections with highlights and ink accents."""
from portraits import *

CARMINE_TONE='781f29:11'
RED_TONE='af3120:11'
FIRE_TONE='d54521:11'
CINNABAR_TONE='c43620:11'
GUAVA_TONE='ec6730:11'
REFLECTION_TONE='ffebce:16'
WINE_TONE='501a24:15'
BAND_TONE='faf5dc:7'
SHADOW_TONE='867780:15'

def blade(name,pts,radii,c,front,flat,sign=1,brush=1,inks=None):
    """A lock bends from a thick root to a ridge and a thin, bent point.
    Brush marks use coordinates on the same set of cross sections."""
    ink,shade,low,warm,bright,spark=inks or (WINE_TONE,'762120:11',FIRE_TONE,GUAVA_TONE,REFLECTION_TONE,'ffc480:16')
    path=spline([(*p,r) for p,r in zip(pts,radii)],5)
    up=unit(front)
    frames=[];rings=[]
    steps=len(path)-1
    def skin(frame,angle,pad=0):
        q,x,n,r,v=frame
        def tip(k):
            return math.copysign(abs(k)**1.19,k)
        # Asymmetric ridges catch a narrow sliver of light.
        u=tip(sin(angle))
        h=tip(cos(angle))*(1-.085*u*sign)
        return q+x*((r+pad)*u)+n*((r*v+pad)*h)
    for i,p in enumerate(path):
        t=i/steps
        tangent=unit(path[min(steps,i+1)].xyz-path[max(i-1,0)].xyz)
        if abs(up.dot(tangent))>.992:up=tangent.orthogonal()
        side=unit(tangent.cross(up))
        up=unit(side.cross(tangent))
        # Slight roll from root to tip, parallel-transported along the path.
        twist=.19*(t-.4)*sign
        frame=(p.xyz,side*cos(twist)-up*sin(twist),up*cos(twist)+side*sin(twist),
               max(.008,p.w),flat*(1-.24*t*t))
        frames.append(frame)
        rings.append([skin(frame,2*pi*j/24) for j in range(24)])
    finish(name,ringmesh(name,rings),(0,0,0),c)
    def stroke(text,track,color,h):
        verts=[];fs=[]
        for j,(t,a,b) in enumerate(spline(track,8)):
            t=max(0,min(.999,t))*steps
            i=int(t)
            for k in (-1,-.5,0,.5,1):
                angle=(a+max(.003,b)*k)*sign
                pad=h*1.25*min(1,frames[i][3]*2.1)
                v=skin(frames[i],angle,pad)
                verts.append(v.lerp(skin(frames[i+1],angle,pad),t-i))
            if j:
                for k in range(4):
                    v=j*5+k
                    fs.append((v-5,v-4,v+1,v))
        mesh(text,verts,fs,color,True)
    long=abs(brush)==2
    if brush:
        start=.235 if long else .42
        stroke('Lock • light',[(start,.18,.005),(.47,.42,.185),(.69,.59,.275),(.90,.81,.156),(.987,.95,.008)],
               warm if long else low,.052)
        if long:
            stroke('Lock • shine no edge',[(.32,.65,.007),(.56,.72,.068),(.728,.86,.116),(.865,.96,.091),(.978,1.05,.009)],bright,.079)
            if brush>0:
                stroke('Lock • thread of light',[(.47,.497,.008),(.63,.551,.035),(.758,.73,.007)],spark,.083)
        elif brush>0:
            stroke('Lock • touch of light',[(.71,.69,.008),(.85,.85,.076),(.966,1.02,.008)],spark if inks else 'ffbb74:16',.076)
    # Tapered, dark shapes run out from the roots, leaving air at the tip.
    stroke('Lock • root',[(.07,-.4,.035),(.28,-.43,.216),(.47,-.43,.107),(.68,-.16,.007)],shade,.045)
    stroke('Lock • stroke',[(.107,-.285,.013),(.28,-.34,.059),(.5,-.41,.039),(.705,-.118,.006)],ink,.081)
    if brush<0:
        stroke('Lock • ink',[(.29,-.125,.012),(.39,-.169,.028),(.646,-.085,.004)],ink,.05)
    if name.startswith(('Crown','Nape','Fringe')):
        # A second stroke on the reverse face, attenuated unlike the
        # paper-white stripe on the convex side. It is visible from the
        # back of the room when he runs away from the camera.
        reverse=[(.117,3.69,.011),(.359,3.54,.298),(.565,3.397,.241),(.865,3.207,.007)]
        stroke('Lock • backlight',reverse,'812122:11',.052)
        stroke('Lock • thread no reverse',[(.145,3.801,.018),(.343,3.72,.042),(.565,3.49,.039),(.85,3.224,.006)],ink,.073)
        if brush and not name.startswith('Fringe'):
            stroke('Lock • reflection of copper',[(.264,2.924,.009),(.488,2.724,.244),(.719,2.627,.233),(.963,2.412,.007)],'ec602b:11',.058)
            if brush in (-1,2):
                stroke('Lock • cutout',[(.427,2.624,.003),(.612,2.488,.082),(.764,2.418,.074),(.92,2.294,.003)],'ffb56d:16',.079)
            elif brush==1:
                stroke('Lock • reflection',[(.551,2.549,.003),(.698,2.406,.051),(.881,2.326,.004)],'fc8637:11',.073)
    if brush==2:
        stroke('Lock • ink',[(.335,.032,.003),(.52,.087,.026),(.825,.382,.003)],ink,.061)

def silk(name,sections,color,shade,ink):
    # Path, transverse direction, half-width and curvature. Separate front
    # and back are connected by a rolled edge instead of a flat plane.
    profiles=[];n=10
    for p,d,w,b in sections:
        u=unit(d)
        profiles.append([V(p)+u*(w*q)+V((0,b*(1-q*q),b*(1-q*q)*.46)) for q in [j/5-1 for j in range(11)]])
    rails=[spline(q,3) for q in zip(*profiles)]
    rings=[]
    for i,row in enumerate(zip(*rails)):
        k=min(i+1,len(rails[0])-1)
        j=max(0,i-1)
        normal=unit((row[-1]-row[0]).cross(rails[5][k]-rails[5][j]))
        rings.append([p+.064*normal for p in row]+[p-.064*normal for p in reversed(row)])
    finish(name,ringmesh('Fold',rings),(0,0,0),color)
    for index in (0,10):
        curl(name+' • seam',[v[index] for v in rings],.044,ink,6,1)
    for index in (2,):
        q=[v[index] for v in rings]
        curl(name+' • shadow',q,[.015+.081*sin(pi*j/(len(q)-1)) for j in range(len(q))],shade,8,1)
    return rings

def headband(r):
    def point(a,t,h=.0):
        z=30.12+3.33*t-.52*sin(a)-1.37*(1-cos(a))+.086*cos(3*a+t)+.09*sin(12*t+.8*a)
        v=.068*sin(pi*t)+.04*sin(pi*4*t+.7*cos(2*a))+h
        return V(((7.94+v)*sin(a),.37-(7.91+v)*cos(a),z))
    rows=[[point(2*pi*i/92,j/10) for i in range(92)] for j in range(11)]
    finish('Hachimaki • linen',ringmesh('Band',rows,False),(0,0,0),BAND_TONE)
    for j in (0,10):
        curl('Band • piping',rows[j]+[rows[j][0]],.071,BAND_TONE,8,1)
    def seam(sign,a0,a1,t0,t1,color,width):
        path=[]
        for j in range(17):
            t=j/16
            path.append(point(sign*(a0+(a1-a0)*t),t0+(t1-t0)*t+.08*sin(pi*t),.023))
        curl('Band • tension',path,[.009+width*sin(pi*k/16)**.67 for k in range(17)],color,7,1)
    for s in (-1,1):
        seam(s,.29,1.51,.017,.181,SHADOW_TONE,.062)
        seam(s,.63,1.68,.21,.42,'d0c3af:7',.096)
        seam(s,.86,1.39,.27,.53,SHADOW_TONE,.043)
        seam(s,1.52,2.71,.21,.56,SHADOW_TONE,.076)
    oval('Knot of band',(-2.8,8.75,28.34),(1.58,1.72,1.41),BAND_TONE,(22,0,-13))
    r.use(60)
    silk('Band • tip long',[
        ((-2.94,9.17,28.67),(.62,0,1),.64,.03),((-3.56,11.06,27.63),(.89,.37,1),1.32,.27),
        ((-5.68,13.66,26.27),(.95,.62,1),1.43,-.21),((-6.07,15.05,23.47),(.77,.77,-.042),1.53,-.454),
        ((-5.13,16.51,21.13),(.87,.56,.46),1.39,-.25),((-3.46,18.24,19.91),(.59,.24,1.17),1.462,.134),
        ((-3.,19.63,19.111),(.83,-.327,1.49),1.674,.214)],BAND_TONE,'cbbcab:7',SHADOW_TONE)
    silk('Band • tip short',[
        ((-2.94,9.21,28.61),(.42,.81,1),.56,-.07),((-1.98,11.36,27.88),(.95,.32,1),1.04,.34),
        ((-.91,13.36,27.25),(.94,-.52,1),1.11,.24),((.77,14.69,25.12),(.88,-.36,.634),1.26,-.18),
        ((2.3,16.11,23.54),(.92,.34,.588),1.253,-.454),((3.31,17.59,22.197),(.94,.732,.507),1.407,-.248)],
        'e9e2d6:7','b79b88:7',SHADOW_TONE)
    r.use(2)

def fire(r):
    oval('Hair • nape',(0,3.27,28.63),(7.26,4.9,5.42),CARMINE_TONE,n=32,m=18)
    oval('Hair • crown',(0,1.41,33.41),(7.91,7.42,5.04),RED_TONE,n=32,m=18)
    headband(r)
    # Small triangular sideburns end in front of the ear. Leave the
    # top of the ear clear and run the other locks behind it.
    for s in (-1,1):
        blade('Sideburn',[(s*6.14,-2.16,30.14),(s*6.79,-2.82,28.82),(s*6.93,-3.29,27.93),(s*6.62,-3.71,26.71)],
              [1.26,.99,.63,.015],RED_TONE,(s*.89,-.56,.23),.74,s,0)
        blade('Sideburn • cutout',[(s*6.51,-2.92,28.97),(s*7.17,-3.04,28.12),(s*7.45,-2.87,27.18)],
              [.83,.46,.016],CARMINE_TONE,(s*.83,-.76,.17),.63,s,0)
        blade('Nape • lateral',[(s*4.87,3.18,31.22),(s*6.4,5.71,29.74),(s*7.89,8.22,26.15),(s*9.03,9.21,23.07)],
              [2.19,2.6,1.53,.018],RED_TONE,(s*.86,.53,.32),.78,-s,0)
        blade('Nape • together at knot',[(s*1.89,5.86,30.89),(s*3.74,8.43,28.97),(s*4.79,9.29,26.34),(s*5.36,9.93,22.79)],
              [2.02,2.58,1.72,.015],CARMINE_TONE,(s*.21,.91,.41),.66,s,0)
    # An irregular fan. The long tips fall at different depths, so that
    # their negative spaces survive a half turn of the camera.
    locks=[
       ([(-1.43,3.31,32.94),(-.84,7.2,33.84),(.04,10.64,33.31),(3.46,14.7,30.52)],
        [2.55,3.12,1.59,.018],RED_TONE,(.2,.53,.88),.74,-1,-2),
       ([(-.86,4.91,32.86),(-3.14,8.37,31.85),(-5.48,11.63,29),(-7.86,14.39,25.1)],
        [2.81,2.97,1.64,.018],RED_TONE,(-.41,.53,.69),.81,1,1),
       ([(1.72,4.74,32.22),(4.74,8.68,31.94),(8.52,11.77,30.68),(11.9,15.3,28.11)],
        [2.14,3.31,1.79,.018],RED_TONE,(.58,.42,.69),.85,-1,1),
       ([(-2.32,3.61,32.52),(-5.89,7.03,33.52),(-9.59,10.86,33.27),(-13.36,14.63,31.09)],
        [3.46,3.35,2.34,.015],CINNABAR_TONE,(-.61,.36,.8),.76,-1,-2),
       ([(2.81,3.14,34.71),(5.44,6.09,36.12),(8.67,10.73,37.34),(12.17,14.81,38.46)],
        [2.7,3.28,2.24,.017],CINNABAR_TONE,(.59,.16,.82),.87,1,-1),
       ([(-1.61,3.56,34.61),(-2.41,7.03,37.59),(-4.69,10.46,39.71),(-8.47,14.65,41.31)],
        [2.89,3.18,1.88,.011],CINNABAR_TONE,(.17,.86,.8),.78,1,-1),
       ([(.22,2.61,34.48),(.79,4.54,38.27),(1.47,7.89,41.31),(2.93,10.23,46.36)],
        [3.11,3.12,1.82,.012],CINNABAR_TONE,(.41,.73,.65),.79,-1,1),
       ([(-2.42,-.07,34.22),(-5.89,1.31,37.87),(-9.18,3.79,39.99),(-13.21,6.779,41.623)],
        [2.63,3.51,2.48,.011],CINNABAR_TONE,(-.31,-.65,.81),.79,-1,2),
       ([(1.7,.04,34.49),(4.62,1.13,38.59),(7.88,4.12,41.53),(10.35,8.13,45.78)],
        [2.72,3.48,2.15,.014],FIRE_TONE,(.47,-.72,.7),.74,1,-2),
       ([(2.35,-2.21,34.1),(6.43,-.83,36.67),(10.04,1.78,38.21),(15.72,6.42,38.92)],
        [2.66,3.37,2.23,.013],CINNABAR_TONE,(.51,-.72,.7),.85,1,2),
       ([(-3.55,-2.08,32.91),(-6.71,-1.67,34.14),(-10.12,.82,34.4),(-15.43,5.27,32.81)],
        [2.88,3.23,2.35,.01],FIRE_TONE,(-.4,-.71,.63),.74,-1,2),
       ([(3.91,-1.52,33.69),(6.87,.16,34.42),(10.47,3.91,33.45),(13.52,8.36,30.16)],
        [2.08,2.61,1.89,.014],CINNABAR_TONE,(.47,-.45,.73),.78,-1,-2),
       ([(-4.42,.49,31.13),(-7.45,2.57,30.89),(-10.48,5.93,29.44),(-12.36,8.53,25.85)],
        [2.12,2.77,1.53,.01],RED_TONE,(-.64,-.55,.37),.81,1,-2),
       ([(-2.35,-3.12,32.68),(-3.96,-2.83,37.61),(-5.53,-1.92,40.63),(-9.28,-.394,44.949)],
        [1.93,3.17,2.14,.01],CINNABAR_TONE,(-.13,-.79,.66),.85,-1,-2),
       ([(-.54,-4.69,33.16),(-.94,-4.58,37.11),(-.59,-4.19,40.58),(1.56,-3.16,44.19),(3.743,-2.113,47.561)],
        [2.97,3.51,3.13,2.12,.011],FIRE_TONE,(.55,-.89,.32),.89,1,2)]
    # A split at the back gathers the upper locks into the ribbon.
    locks.extend([
       ([(-.34,5.94,35.14),(-.83,9.63,36.58),(-2.15,12.23,36.52),(-5.76,16.61,34.19)],
        [1.42,2.91,1.74,.012],RED_TONE,(-.19,.84,.56),.66,-1,1),
       ([(.67,5.11,32.7),(3.21,9.11,34.89),(4.74,11.68,35.41),(8.43,16.89,33.03)],
        [1.52,2.86,1.98,.013],CINNABAR_TONE,(.19,.82,.78),.72,1,-2)])
    for j,part in enumerate(locks):
        blade('Crown • %02d'%(j+1),*part)
    blade('Fringe • by low',[(-2.17,-4.91,34.16),(-4.28,-7.05,33.47),
          (-6.64,-8.21,31.14),(-8.28,-8.59,28.3)],[2.14,2.42,1.65,.016],CINNABAR_TONE,(-.17,-.92,.47),.67,1,1)
    blade('Fringe • wing',[(.94,-4.92,34.03),(-1.92,-7.45,36.28),(-5.95,-9.73,35.69),
          (-8.89,-11.38,33.74),(-11.94,-12.71,30.21)],[1.66,2.73,2.57,1.62,.011],FIRE_TONE,(-.15,-.99,.23),.78,-1,-2)
    blade('Fringe • hook',[(-.32,-4.79,33.63),(2.57,-6.23,35.12),(5.98,-6.95,34.1),
          (7.84,-7.44,31.15),(8.73,-7.64,27.92)],[1.79,2.5,2.22,1.62,.011],CINNABAR_TONE,(.31,-.93,.36),.71,1,2)
