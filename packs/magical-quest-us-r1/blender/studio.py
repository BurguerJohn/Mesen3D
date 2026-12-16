"""Scene assembly and runtime export. Run inside Blender, not ordinary Python."""
from pathlib import Path
import bpy
import struct
import numpy as np
from atelier import *

HERE=Path(__file__).resolve().parent
PACK=HERE.parent
WORK=PACK.parents[1]/'work'/PACK.name

def pose_file(src):
    return np.fromfile(src,'<f4').reshape(-1,73,4,3)

def affine(a):
    return Matrix([(*row, ) for row in a.T]+[(0,0,0,1)])

def matt():
    mat=bpy.data.materials.new('Treetops | Gouache')
    mat.use_nodes=True
    tree=mat.node_tree
    node=tree.nodes.new('ShaderNodeVertexColor')
    node.layer_name='Paint'
    node.location=(-470,250)
    shader=tree.nodes.get('Principled BSDF')
    tree.links.new(node.outputs['Color'],shader.inputs['Base Color'])
    shader.inputs['Roughness'].default_value=.56
    shader.inputs['Specular IOR Level'].default_value=.24
    return mat

def mesh_from(part,label,material):
    name,verts,faces,colors=part
    mesh=bpy.data.meshes.new(label+' / '+name)
    mesh.from_pydata(verts,[],faces)
    mesh.update()
    mesh.polygons.foreach_set('use_smooth',np.ones(len(faces),np.bool_))
    mesh.materials.append(material)
    pat=mesh.color_attributes.new(name='Paint',type='BYTE_COLOR',domain='POINT')
    cols=np.asarray(colors,np.float32)[:,:4]/255
    cols[:,:3]*=.58+.42*cols[:,3:]
    cols[:,3]=1
    pat.data.foreach_set('color_srgb',np.ascontiguousarray(cols).reshape(-1))
    return mesh

def model_meshes(library):
    material=matt()
    return {name:{k:mesh_from(part,name,material) for k,part in b.parts.items() if len(part[1])}
            for name,b in library.items()}

def write_meshes(library,meshes,path,places=()):
    """One indexed vertex buffer for all models and a separate instance table."""
    header=[];vertices=[];indices=[];base=start=0
    for name,parts in meshes.items():
        first=start
        for k,mesh in parts.items():
            count=len(mesh.vertices)
            mesh.calc_loop_triangles()
            idx=np.empty(len(mesh.loop_triangles)*3,np.uint32)
            mesh.loop_triangles.foreach_get('vertices',idx)
            indices.append(idx+base)
            xyz=np.empty((count,3),'<f4');norm=np.empty_like(xyz)
            mesh.vertices.foreach_get('co',xyz.reshape(-1))
            mesh.vertices.foreach_get('normal',norm.reshape(-1))
            raw=np.empty((count,24),np.uint8)
            raw[:,:12]=xyz.view(np.uint8)
            raw[:,12:15]=np.round(norm*127).clip(-127,127).astype(np.int8).view(np.uint8)
            raw[:,15]=0
            raw[:,16:]=np.asarray(library[name].parts[k][3],np.uint8)
            vertices.append(raw)
            base+=count;start+=len(idx)
        header.append(struct.pack('<32sII',name.encode(),first,start-first))
    with path.open('wb') as out:
        out.write(struct.pack('<8s4I',b'MQSTAGE3',len(header),len(places),base,start))
        for entry in header:out.write(entry)
        names={s:k for k,s in enumerate(meshes)}
        for name,A,layer,radius,tint in places:
            out.write(struct.pack('<II16f',names[name],layer,*[v for row in A.transposed() for v in row[:3]],radius,*tint))
        for a in vertices:a.tofile(out)
        for a in indices:a.tofile(out)
    print('Saved',path.name,len(library),'models,',len(places),'instances,',base,'vertices,',start//3,'triangles')

def group(scene,name):
    c=bpy.data.collections.new(name)
    scene.collection.children.link(c)
    return c

def place(group,name,data,A=None):
    ob=bpy.data.objects.new(name,data)
    group.objects.link(ob)
    if A is not None:ob.matrix_world=A
    if data is None:ob.empty_display_size=.1
    return ob

def actor(group,brush,meshes,pose,world=Matrix.Identity(4)):
    parent=place(group,brush.name,None,world)
    children={}
    for k,mesh in meshes.items():
        label,verts,_,paint=brush.parts[k]
        flex=paint[0][-1]
        traj=pose[k]
        if not np.any(traj[:3]):continue
        ob=place(group,label,mesh.copy() if flex else mesh)
        ob.parent=parent
        if flex:
            for i,v in enumerate(ob.data.vertices):
                v.co=affine(pose[paint[i][5]])@V(verts[i])
        else:ob.matrix_basis=affine(traj)
        children[k]=ob
    return parent,children

def set_lights(scene,objects,target,span):
    world=bpy.data.worlds.new('Treetops | Daylight')
    scene.world=world
    world.use_nodes=True
    bg=world.node_tree.nodes.get('Background')
    bg.inputs['Color'].default_value=(.44,.55,.85,1)
    bg.inputs['Strength'].default_value=.61
    for name,point,power,tint,size in [
        ('Warm sun',(-.52,-.7,1.14),37,(1,.846,.64),.79),
        ('Window fill',(.61,-.6,.44),12,(.74,.83,1),.66),
        ('Edge light',(-.1,.7,.8),48,(1,.86,.73),.56)]:
        d=bpy.data.lights.new(name,'AREA')
        d.shape='DISK';d.energy=power*span*span;d.color=tint;d.size=size*span
        ob=place(objects,name,d)
        ob.location=V(target)+V(point)*span
        ob.rotation_euler=(-V(point)).to_track_quat('-Z','Y').to_euler()

def camera(scene,objects,target,width,h=0.11):
    c=bpy.data.cameras.new('Treetops')
    c.type='ORTHO';c.ortho_scale=width
    c.clip_start=.01;c.clip_end=3000;c.lens=70
    ob=place(objects,'Camera',c)
    ob.location=V(target)+V((0,-1,h))*(width*2)
    ob.rotation_euler=V((0,1,-h)).to_track_quat('-Z','Y').to_euler()
    scene.camera=ob
    return ob

def make_scene(name='Treetops | Character model'):
    scene=bpy.data.scenes.new(name)
    scene.render.resolution_percentage=100
    scene.render.image_settings.file_format='PNG'
    scene.view_settings.view_transform='Khronos PBR Neutral'
    scene.view_settings.look='None'
    scene.render.fps=60
    return scene
