"""Geometry and materials for the house. Units here are 5 cm. Z points up."""
import bpy, bmesh, math, os, sys, random, struct, numpy as np
from math import sin,cos,pi,radians,sqrt,atan2
from mathutils import Vector as V, Matrix as M, Euler
from pathlib import Path
from functools import lru_cache
ROOT=Path(__file__).resolve().parents[2]
HOME=ROOT/'work'/'blender'
HOME.mkdir(parents=True, exist_ok=True)
PACK=ROOT/'packs'/'chrono-trigger-us'
OUT=PACK/'game'
S=0.05
DEPTH=1/.65
def P(x,y,z=0): return V((x-128,(112-y)*DEPTH,z))
def U(pt): return V(pt)*S
def pos(pt,x=0,y=0,z=0):return V(pt)+V((x,y,z))
def unit(v):return V(v).normalized()
def tint(s):
    s=s.lstrip('#')
    return tuple((int(s[i:i+2],16)/255)**2.2 for i in (0,2,4))
# Solid, lumber, hammered metal, glaze, fleece, luminous glass, rough stone,
# cotton, foliage, dark leather, skin, hair, frosted mirror, enamel, candle
def material(name,hexcode,kind=0,rough=.55,metallic=0):
    c=tint(hexcode)
    m=bpy.data.materials.new(name)
    m.diffuse_color=(*c,1)
    m['ink']=kind
    m['rgb']=hexcode
    m.roughness=rough
    m.metallic=metallic
    m.use_nodes=True
    bs=m.node_tree.nodes.get('Principled BSDF')
    bs.inputs['Base Color'].default_value=(*c,1)
    bs.inputs['Roughness'].default_value=rough
    bs.inputs['Metallic'].default_value=metallic
    if kind in (5,14):
        bs.inputs['Emission Color'].default_value=(*c,1)
        bs.inputs['Emission Strength'].default_value=5 if kind==5 else 8
    if kind in (1,4,6,7,9):
        nt=m.node_tree
        tc=nt.nodes.new('ShaderNodeTexCoord');tc.location=(-920,150)
        mul=nt.nodes.new('ShaderNodeVectorMath');mul.operation='MULTIPLY';mul.location=(-720,110)
        mul.inputs[1].default_value=(.7,10,13) if kind==1 else (1,1,1)
        nt.links.new(tc.outputs['Object'],mul.inputs[0])
        noise=nt.nodes.new('ShaderNodeTexNoise');noise.location=(-520,110);noise.inputs['Scale'].default_value={1:5,4:130,7:32,9:85}.get(kind,6.)
        noise.inputs['Detail'].default_value=2
        nt.links.new(mul.outputs[0],noise.inputs[0])
        ramp=nt.nodes.new('ShaderNodeValToRGB');ramp.location=(-295,230)
        ramp.color_ramp.elements[0].position=.25;ramp.color_ramp.elements[1].position=.75
        for el,k in zip(ramp.color_ramp.elements,(.68,1.16) if kind==1 else (.84,1.08)): el.color=(*(min(1,i*k) for i in c),1)
        nt.links.new(noise.outputs['Fac'],ramp.inputs[0]);nt.links.new(ramp.outputs[0],bs.inputs['Base Color'])
        bump=nt.nodes.new('ShaderNodeBump');bump.location=(-250,-100)
        bump.inputs['Strength'].default_value=.18;bump.inputs['Distance'].default_value=.008 if kind==1 else .002
        nt.links.new(noise.outputs['Fac'],bump.inputs['Height']);nt.links.new(bump.outputs[0],bs.inputs['Normal'])
    return m
@lru_cache(None)
def paint(c):
    if type(c)!=str:return c
    color,*fields=c.split(':')
    k=int(fields[0]) if fields else 0
    rough={1:.48,2:.32,3:.21,4:.86,6:.78,7:.68,8:.48,9:.52,10:.54,11:.36,12:.19,13:.27}.get(k,.58)
    return material(('Carvalho','Latão','Porcelana','Tecido','Luz','Pedra','Linho','Folha','Couro','Pele','Cabelo','Espelho','Esmalte','Chama','Nanquim','Reserva')[k-1]+' · '+color if k else color,color,k,rough,.77 if k==2 else .32 if k==12 else 0)
class State:
    scene=None; col=None; bone=0; actor=0; roots={}; group=None
    mats={}; parts={}; room=0; pivot={}
G=State()
def section(title,base=None):
    c=bpy.data.collections.new(title)
    (base or G.scene.collection).children.link(c)
    G.col=c;G.group=None;G.bone=0;G.actor=0
    return c
def group(name,at=(0,0,0),orientation=0):
    ob=bpy.data.objects.new(name,None);G.col.objects.link(ob)
    ob.empty_display_type='PLAIN_AXES';ob.empty_display_size=.06
    ob.location=U(at);ob.rotation_euler.z=radians(orientation)
    G.group=ob
    return ob
def use(group=None,bone=0):
    G.group=group;G.bone=bone
def finish(name,mesh,loc,mat,rot=(0,0,0)):
    ob=bpy.data.objects.new(name,mesh)
    G.col.objects.link(ob)
    ob.location=U(loc)
    if isinstance(rot,M):ob.rotation_euler=rot.to_euler()
    else:ob.rotation_euler=[radians(a) for a in rot]
    if G.group:ob.parent=G.group
    ob['joint']=G.bone
    ob['actor']=G.actor
    if not len(mesh.materials):mesh.materials.append(paint(mat))
    ob.material_slots[0].link='OBJECT';ob.material_slots[0].material=paint(mat)
    G.parts.setdefault(G.room,[]).append(ob)
    return ob
def geometry(name,vertices,polys,smooth=False,bev=0,seg=2):
    data=bpy.data.meshes.new(name)
    data.from_pydata([tuple(U(v)) for v in vertices],[],polys)
    data.update()
    if bev>0:
        bm=bmesh.new();bm.from_mesh(data)
        bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
        bmesh.ops.bevel(bm,geom=list(bm.edges),offset=bev*S,segments=seg,affect='EDGES',clamp_overlap=True,profile=.52)
        for f in bm.faces:
            f.smooth = max(abs(float(v)) for v in f.normal)<.9999
        bm.to_mesh(data);bm.free()
    if smooth:
        for f in data.polygons:f.use_smooth=True
    return data
@lru_cache(None)
def cuboid(x,y,z,b,seg):
    points=[(i*x/2,j*y/2,k*z/2) for k in (-1,1) for j in (-1,1) for i in (-1,1)]
    faces=[(0,2,3,1),(4,5,7,6),(0,1,5,4),(1,3,7,5),(3,2,6,7),(2,0,4,6)]
    return geometry('Marcenaria',points,faces,bev=min(b,min(x,y,z)*.47),seg=seg)
def box(name,p,d,c,b=.13,r=(0,0,0),seg=2):
    return finish(name,cuboid(*[round(v,4) for v in d],b,seg),p,c,r)
def axis(a,b):
    return (V(b)-V(a)).to_track_quat('Z','Y').to_matrix()
def beam(name,a,b,dx,dy,c,edge=.09):
    return box(name,(V(a)+V(b))*.5,(dx,dy,(V(b)-V(a)).length),c,edge,axis(a,b))
def ringmesh(name,rings,cap=True,closed=False,smooth=True):
    n=len(rings[0]); m=len(rings)
    verts=[tuple(v) for ring in rings for v in ring]
    faces=[]
    for j in range(m if closed else m-1):
        a=j*n;b=(j+1)%m*n
        for k in range(n):
            l=(k+1)%n
            faces.append((a+k,a+l,b+l,b+k))
    if cap and not closed:faces+=[tuple(reversed(range(n))),tuple(range((m-1)*n,m*n))]
    mesh=geometry(name,verts,faces,smooth=smooth)
    if cap and not closed:
        mesh.polygons[-1].use_smooth=False;mesh.polygons[-2].use_smooth=False
    return mesh
@lru_cache(None)
def turn_data(profile,n,smooth):
    rings=[[(max(.001,r)*cos(2*pi*i/n),max(.001,r)*sin(2*pi*i/n),z) for i in range(n)] for z,r in profile]
    return ringmesh('Torno',rings,smooth=smooth)
def turn(name,p,profile,c,n=20,r=(0,0,0),smooth=True):
    return finish(name,turn_data(tuple(tuple(x) for x in profile),n,smooth),p,c,r)
def cyl(name,p,rad,h,c,n=20,b=.055,r=(0,0,0)):
    t=min(b,rad*.6,h*.42);a=h*.5
    profile=[(-a,rad-t),(-a+t,rad),(a-t,rad),(a,rad-t)] if t>0 else [(-a,rad),(a,rad)]
    return turn(name,p,profile,c,n,r)
def rod(name,a,b,r,c,n=10,end=None):
    u=V(b)-V(a);l=u.length
    if l<.0001:return
    return turn(name,(V(a)+V(b))*.5,[(-l/2,r),(l/2,r if end is None else end)],c,n,axis(a,b))
@lru_cache(None)
def ovaldata(x,y,z,n,m):
    return ringmesh('Oval',[[(x*cos(t)*cos(i*2*pi/n),y*cos(t)*sin(i*2*pi/n),z*sin(t)) for i in range(n)] for t in [-pi*.499+pi*.998*j/m for j in range(m+1)]])
def oval(name,p,d,c,r=(0,0,0),n=16,m=10):
    return finish(name,ovaldata(*d,n,m),p,c,r)
def ball(name,p,rad,c,n=12):return oval(name,p,(rad,rad,rad),c,n=n,m=max(5,n//2))
@lru_cache(None)
def halo_data(rad,tube,n,m):
    return ringmesh('Aro',[[((rad+tube*cos(2*pi*k/m))*cos(2*pi*i/n),(rad+tube*cos(2*pi*k/m))*sin(2*pi*i/n),tube*sin(2*pi*k/m)) for i in range(n)] for k in range(m)],cap=False,closed=True)
def hoop(name,p,rad,tube,c,r=(0,0,0),n=24,m=8):return finish(name,halo_data(rad,tube,n,m),p,c,r)
def mesh(name,verts,faces,c,smooth=False,b=0):
    return finish(name,geometry(name,verts,faces,smooth,b),(0,0,0),c)
def loft(name,profile,c,n=20):
    # Cross sections (x,y,z,rx,ry); good for organic silhouettes.
    rings=[[(x+rx*cos(i*2*pi/n),y+ry*sin(i*2*pi/n),z) for i in range(n)] for x,y,z,rx,ry in profile]
    return finish(name,ringmesh(name,rings),(0,0,0),c)
def curl(name,pts,width,c,n=9,steps=3,stretch=1.,front=(0,-1,0)):
    # Generalised sweep with a parallel-transport frame and varying radius.
    q=[V(v) for v in pts]
    w=width if type(width) in (list,tuple) else [width]*len(pts)
    path=[];radii=[]
    for i in range(len(q)-1):
        a,b,h,d=q[max(0,i-1)],q[i],q[i+1],q[min(len(pts)-1,i+2)]
        for j in range(steps):
            t=j/steps
            path.append(b+((h-a)*t+(a*2-b*5+h*4-d)*t*t+(-a+b*3-h*3+d)*t**3)*.5)
            radii.append(w[i]+(w[i+1]-w[i])*t)
    path.append(q[-1]);radii.append(w[-1])
    rings=[];up=V(front)
    for i,(p,r) in enumerate(zip(path,radii)):
        z=unit(path[min(i+1,len(path)-1)]-path[max(0,i-1)])
        if abs(z.dot(up))>.99:up=z.orthogonal().normalized()
        x=unit(up.cross(z));up=unit(z.cross(x))
        rings.append([p+max(.006,r)*(x*cos(k*2*pi/n)+up*stretch*sin(k*2*pi/n)) for k in range(n)])
    return finish(name,ringmesh(name,rings),(0,0,0),c)
def panel(name,points,y,t,c,bevel=.06):
    n=len(points)
    verts=[(x,y+j*t/2,z) for j in (-1,1) for x,z in points]
    faces=[tuple(range(n)),tuple(reversed(range(n,n*2)))]
    for i in range(n):faces.append((i,i+n,(i+1)%n+n,(i+1)%n))
    return mesh(name,verts,faces,c,b=bevel)
def ribbon(name,pts,wide,c,axis=(1,0,0)):
    v=[];f=[]
    for j,p in enumerate(pts):
        for k in [-1,1]: v.append(V(p)+V(axis)*wide[j]*k)
        if j:f.append((2*j-2,2*j-1,2*j+1,2*j))
    return mesh(name,v,f,c,True)

# House-wide palette
BRASS='e6ae52:2';GOLD='ffcf70:2';BRONZE='ad6935:2';IRON='35414b:2';BLACK='252236';CORK='895029:1'
HONEY='bc6a33:1';OAK='934621:1';WALNUT='67321f:1';EDGE='482625:1';LIME='f4d9a2:6';PINE='197672:1';SAGE='528880:1'
MILK='fff1ce:3';BLUE='2a5f82:3';CLAY='b54c31:3';RED='b32831:4';TEAL='187572:4';CREAM='ffe7b1:4';PAGE='fff0c7:7';WARM='ffe19d:5';DARK='241c2c';GLASS='7ecdd0:12'
WOODS=['9c5532:1','af6438:1','a75b34:1','be7542:1','a75a2c:1','ad6137:1','99532e:1']
BOOKS=['b32c34:9','375971:9','2c8479:9','a66d32:9','883543:9','6c3d43:9','597055:9','265268:9']

