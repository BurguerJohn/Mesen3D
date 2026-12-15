"""Modelagem em torno do pulso. +u é o dorso, +v aponta para o mínimo.
Os caminhos de cada dedo descrevem as juntas até a polpa e voltam para a palma.
A palma de Gina fica mais aberta para o gesto das cortinas.
"""
from retratos import *
from mathutils.bvhtree import BVHTree
def hand(s,mother=False):
    first=len(G.parts[G.room])
    angle=radians(36 if mother else 48)
    x,y,z=(6.59,-1.58,11.43) if mother else (6.84,-1.56,11.68)
    size=.88 if mother else 1.07
    def coord(q):
        u,v,h=q
        return V((s*(x+size*(cos(angle)*u+sin(angle)*v)),y+size*(cos(angle)*v-sin(angle)*u)+.236*h,z+h))
    def sweep(title,path,radii,stretch=1):
        curl(title,[coord(p) for p in path],[q*size for q in radii],PELE,12,3,stretch,(sin(angle)*s,cos(angle),0))
    def hill(t,m):
        return math.copysign(abs(t)**m,t)
    # A gently squared palm tapering towards the wrist.
    rings=[]
    for h,u,v,rx,ry in [(-1.84,.02,.06,.39,.89),(-1.54,.07,.01,.75,1.28),(-1.13,.02,-.04,.98,1.48),
                          (-.81,.01,-.02,1.04,1.46),(-.52,0,0,1.,1.27),(-.15,0,0,.94,1.05),(.44,0,.03,.91,.95)]:
        ring=[]
        for i in range(24):
            t=s*i*pi/12
            a=hill(cos(t),.77);b=hill(sin(t),.83)
            ring.append(coord((u+rx*a,v+ry*b,h+.055*b)))
        rings.append(ring)
    finish('Mão • palma',ringmesh('Palma',rings),(0,0,0),PELE)
    names=('Indicador','Médio','Anelar','Mínimo')
    lines=[];lights=[];shadows=[]
    for j,(v,l,r) in enumerate([(-1.052,1.,.446),(-.336,1.09,.449),(.38,1.015,.43),(1.064,.84,.392)]):
        d=(v*.9 if mother else v*.85)
        a=.81-.135*(abs(v)**1.7)
        top=-1.12+(.09*(j==3) if mother else [.042,-.04,-.032,.115][j])
        if mother:
            path=[(.23,v*.83,-.79),(a*.72,v,top-.31),(a*.81,v*1.045,top-.85*l),
                  (.19,v*1.03,top-1.34*l),(-.1,v*.985,top-1.47*l),(-.18,v*.94,top-1.43*l)]
            widths=[r*1.04,r*1.07,r*.94,r*.83,r*.64,.055]
        else:
            # The long plane from the knuckle to the first bend needs
            # a discernible corner to read as a fist in a close-up.
            path=[(.26,v*.81,-.63),(a*.76,v*.946,top+.064),
                  (a*.973,v,top-.231),(a+.043,v*1.026,top-.672*l),
                  (a*.89,v,top-.811*l),(a*.245,v*.96,top-1.054*l),
                  (-.385,d,top-1.026*l),(-.778,d*.86,top-.66*l),(-.73,d*.76,top-.52*l)]
            widths=[r*.95,r*1.07,r*1.055,r*.928,r*.998,r*.915,r*.899,r*.79,.055]
            lights.append(([(a+.55,v-.24,top-.29),(a+.552,v,top-.27),(a+.512,v+.19,top-.34)],.076))
            if j<3:
                shadows.append(([(a+.447,v+.248,top-.593),(a+.372,v+.267,top-.874),
                                 (a*.535,v+.294,top-1.221*l),(.06,v+.241,top-1.32*l)],.089))
        sweep('Mão • '+names[j],path,widths,.92)
        if j<3:
            mid=v+.36
            lines.append(([(.82-.123*abs(mid),mid,-1.074),(1.123-.17*abs(mid),mid,-1.49),
                          (1.02-.155*abs(mid),mid,-1.98),(.286,mid,-2.445)],.06 if mother else .073))
        if j<3:
            lines.append(([(a+.53,v-.216,-1.772),(a+.512,v,-1.736),(a+.48,v+.168,-1.79)],.039))
    if mother:
        thumb=[(-.36,-.36,-.29),(-.42,-.91,-.7),(-.5,-1.49,-1.12),(-.53,-1.71,-1.56),(-.52,-1.68,-1.72)]
    else:
        thumb=[(-.42,-.47,-.36),(-.448,-1.084,-.73),(-.276,-1.58,-1.12),(.09,-1.67,-1.619),(.189,-1.55,-1.84)]
    sweep('Mão • polegar',thumb,[.54,.613,.546,.444,.056],.91)
    lines.append(([(.38,-1.41,-.74),(.28,-1.57,-1.04),(.24,-1.71,-1.45),(.06,-1.66,-1.77)],.073))
    lines.append(([(.08,-1.98,-1.27),(-.21,-2.03,-1.18),(-.42,-1.96,-1.25)],.049))
    lines.append(([(.92,-.32,-.47),(1.071,-.58,-.73),(.94,-.72,-1.07)],.052))
    if not mother:
        lights.append(([(.248,-1.968,-1.4),(-.12,-2.124,-1.11),(-.37,-1.958,-.963)],.064))
        lines.append(([(.126,-2.048,-1.422),(-.067,-2.108,-1.471),(-.158,-2.036,-1.55)],.034))
        lines.append(([(.96,.621,-.559),(1.04,.682,-.791),(.978,.81,-1.132)],.038))
        shadows.append(([(-.561,-1.927,-.918),(-.419,-2.151,-1.357),(-.14,-2.005,-1.733)],.109))
    # Lay tapered marks on the outer surface with a projection toward the palm.
    verts=[];polys=[]
    for ob in G.parts[G.room][first:]:
        off=len(verts)
        verts.extend(v.co/S for v in ob.data.vertices)
        polys.extend([k+off for k in poly.vertices] for poly in ob.data.polygons)
    surface=BVHTree.FromPolygons(verts,polys)
    ink=[(guide,r,col,dist) for paths,col,dist in ((shadows,'d88062:10',.006),(lights,'ffeed2:10',.017),(lines,SEPIA,.036)) for guide,r in paths]
    for guide,r,col,dist in ink:
        result=[]
        for q in spline(guide,4):
            p=coord(q);direction=unit(p-coord((0,0,-.9)))
            hit=surface.ray_cast(p+direction*1.3,-direction,2.5)[0]
            if hit is None:hit=surface.find_nearest(p)[0]
            result.append(hit+direction*dist)
        taper=[max(.007,r*sin(pi*j/(len(result)-1))**.69) for j in range(len(result))]
        ob=curl('Mão • dobra',result,taper,col,6,1)
        ob['pincel']=True
