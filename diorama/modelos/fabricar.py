"""Build editable Blender scenes. Run from a private, factory-startup background Blender."""
import sys,os
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from atelier import *
from mathutils import Quaternion
import json
from time import perf_counter
t0=perf_counter()
def say(*s):print('CASA',round(perf_counter()-t0,2),*s,flush=True)
def new_scene(room):
    sc=bpy.data.scenes.new('01   •   O despertar' if room==1 else '02   •   Café da manhã')
    G.room=room;G.scene=sc
    sc['andar_casa']=room
    sc.unit_settings.system='METRIC'
    w=bpy.data.worlds.new('Céu da manhã')
    sc.world=w;w.color=(.035,.052,.09)
    sc.render.engine='CYCLES'
    sc.cycles.samples=32;sc.cycles.use_denoising=True
    sc.render.resolution_x=1280;sc.render.resolution_y=1120;sc.render.resolution_percentage=100
    sc.render.film_transparent=False
    sc.view_settings.view_transform='AgX'
    try:sc.view_settings.look='AgX - Medium High Contrast'
    except:pass
    section('00 • Câmera e luzes')
    target=P(120 if room==1 else 128,120 if room==1 else 108)
    cam=bpy.data.cameras.new('Ortográfica • casa')
    cam.type='ORTHO';cam.ortho_scale=S*(259 if room==1 else 271)
    ob=bpy.data.objects.new('Vista do jogo',cam);G.col.objects.link(ob)
    tilt=math.asin(.65); yaw=radians(-7 if room==1 else 5)
    v=V((sin(yaw)*cos(tilt),-cos(yaw)*cos(tilt),sin(tilt)))
    ob.location=U(target+v*420)
    ob.rotation_euler=(-v).to_track_quat('-Z','Y').to_euler()
    sc.camera=ob
    def light(name,where,lookat,color,watts,size,kind='AREA'):
        data=bpy.data.lights.new(name,kind)
        data.energy=watts;data.color=tint(color)
        if kind=='AREA':data.shape='DISK';data.size=size*S
        else:data.shadow_soft_size=size*S
        o=bpy.data.objects.new(name,data);G.col.objects.link(o)
        o.location=U(where);o.rotation_euler=(V(lookat)-V(where)).to_track_quat('-Z','Y').to_euler()
    light('Sol • luz de recorte',(-80,70,185),target,'ffe8c0',1530,83)
    light('Céu • luz de preenchimento',(65,-105,142),target,'c6e6ff',1240,144)
    light('Luz suave frontal',(-64,-145,80),target,'ffe5cf',570,112)
    light('Claridade da janela',P(136 if room==1 else 103,83 if room==1 else 66,39),P(88,148),'ffd38c',345,37)
    if room==2:light('Lamparina',P(201,69,31),target,'ffb958',26,6,'POINT')
    return sc
def bind_coat():
    # The hem is carried by the thigh but the belt is fixed to the torso.
    # Use the exact same weights for the Blender Hook and the GPU skinning.
    for ob in G.parts.get(G.room,[]):
        if not ob.get('cintura'):continue
        rig=G.roots[(G.room,1)]
        target=next(x for x in rig.children_recursive if x.get('controle')==2)
        rest=rig.matrix_world.inverted_safe()@ob.matrix_world
        vg=ob.vertex_groups.new(name='Cós')
        for vertex in ob.data.vertices:
            p=(rest@vertex.co)/S
            t=max(0,min(1,(p.z-12.75)/4.86))
            blend=t*t*(3-2*t)
            if ob.get('painel'):
                # Front panels part with the stride. The rear hem is held
                # against the waist by the weight of the satchel.
                w=max(0,min(1,(p.y+2.86)/6.01))
                centre=max(0,1-abs(p.x)/2.93)
                # Smooth the meeting of the two panels above the knees.
                # A corner at centre front must never follow one knee to
                # the other side of the buckle when he sits upright.
                back=w*w*(3-2*w)
                hold=.113+.78*back+.49*centre*centre*(1-back)
                if p.y<0:
                    lift=max(0,min(1,(p.z-13.16)/4.15))
                    blend=lift*lift*(3-2*lift)
                blend=hold+(1-hold)*blend
            vg.add([vertex.index],blend,'REPLACE')
        hook=ob.modifiers.new('Cós • acompanha o cinto','HOOK')
        hook.object=target;hook.vertex_group=vg.name
        hook.matrix_inverse=target.matrix_world.inverted_safe()@ob.matrix_world
        hook.falloff_type='NONE';hook.strength=1
        ob['segunda_junta']=2

def skin_groups(ob):
    if ob.get('segunda_junta'):
        yield 'Cós',int(ob['segunda_junta'])
    if ob.get('saia'):
        yield 'Passo D',25
        yield 'Passo E',26

def bind_skirt():
    # A vertex belongs to the pelvis, with at most one thigh as the
    # secondary joint. Zero weight down the middle keeps the pleats
    # continuous; the two disjoint Hooks also work in the Blender viewport.
    rig=G.roots[(G.room,17)]
    controls={o.get('controle'):o for o in rig.children_recursive if o.get('controle')}
    for ob in G.parts.get(G.room,[]):
        if not ob.get('saia'):continue
        rest=rig.matrix_world.inverted_safe()@ob.matrix_world
        for name,j in skin_groups(ob):
            target=controls[j]
            group=ob.vertex_groups.new(name=name)
            for vertex in ob.data.vertices:
                x,y,z=(rest@vertex.co)/S
                if (x<0)!=(j==25):continue
                lower=max(0,min(1,(18.61-z)/11.47))
                side=min(1,abs(x)/2.98)
                side=side*side*(3-2*side)
                forward=max(0,min(1,(-y-1.1)/4.43))
                forward=forward*forward*(3-2*forward)
                motion=(.091+.348*forward)*lower**1.47*side
                if motion>.0001:group.add([vertex.index],motion,'REPLACE')
            hook=ob.modifiers.new(name+' • acompanha o joelho','HOOK')
            hook.object=target;hook.vertex_group=group.name
            hook.matrix_inverse=target.matrix_world.inverted_safe()@ob.matrix_world
            hook.falloff_type='NONE';hook.strength=1

def save_meshes(filename,items,outdir=OUT,rest=None):
    cache={}; offset=0;total=0
    vs=[];inds=[]
    for ob in items:
        data=ob.data
        i=data.as_pointer()
        if i not in cache:
            data.calc_loop_triangles()
            count=len(data.loops)
            coord=np.empty(len(data.vertices)*3,np.float32)
            data.vertices.foreach_get('co',coord)
            idx=np.empty(count,np.int32)
            data.loops.foreach_get('vertex_index',idx)
            coords=coord.reshape((-1,3))[idx]/S
            norm=np.empty(count*3,np.float32)
            data.corner_normals.foreach_get('vector',norm)
            tris=np.empty(len(data.loop_triangles)*3,np.int32)
            data.loop_triangles.foreach_get('loops',tris)
            # Merge split vertices on smooth surfaces. Retain sharp edges.
            v=np.hstack((coords,norm.reshape((-1,3))))
            _,loc,reverse=np.unique(v.view(np.dtype((np.void,v.dtype.itemsize*6))).ravel(),return_index=True,return_inverse=True)
            cache[i]=(coords[loc],norm.reshape((-1,3))[loc],reverse[tris].astype(np.uint32),idx[loc])
        p,n,tri,source=cache[i]
        mat=ob.material_slots[0].material if ob.material_slots else None
        m=ob.matrix_world.copy()
        if rest:
            m=rest(ob)
        elif ob.get('actor',0):
            root=G.roots[(G.room,int(ob['actor']))]
            m=root.matrix_world.inverted_safe() @ m
        rot=np.asarray(m.to_3x3(),np.float32)
        world=p@rot.T+np.asarray(m.translation,np.float32)/S
        dirs=n@np.linalg.inv(rot)
        # Grain runs along the long dimension of each individual board.
        v=np.empty((len(p),11),np.float32)
        v[:,:3]=world;v[:,3:6]=dirs
        kind=int(mat.get('ink',0)) if mat else 0
        v[:,6:9]=p[:,np.argsort(-np.ptp(p,axis=0))] if kind==1 else p
        if kind in (17,22): # One stable origin per tree crown for cutaway shots.
            v[:,6:9]=np.asarray(m.translation,np.float32)/S
        if filename in ('praca','sino') and kind in (20,21):
            v[:,6:9]=ob.get('vento',(0,0,0))
        if rest or not mat:
            rgb=mat.diffuse_color[:3] if mat else (.55,.58,.65)
            color=bytes(round(255*min(1,max(0,value))**(1/2.2)) for value in rgb)
        else:color=bytes.fromhex(mat['rgb'])
        col=int.from_bytes(color+bytes([kind]),'little')
        v.view(np.uint32)[:,9]=col
        joint=int(ob.get('joint',0))
        if joint<0 or joint>=(160 if filename in ("praca","sino") else 64) or not np.isfinite(v[:,:9]).all():raise ValueError(ob.name)
        v.view(np.uint32)[:,10]=joint
        for group,secondary in skin_groups(ob):
            if not (0<secondary<64):raise ValueError(ob.name)
            vg=ob.vertex_groups[group]
            mask=np.array([next((g.weight for g in x.groups if g.group==vg.index),0.) for x in data.vertices])
            blend=mask[source]
            use=blend>0
            if np.any(v.view(np.uint32)[use,10]>255):
                raise ValueError('Os pesos dos dois passos se sobrepõem em '+ob.name)
            v[use,8]=blend[use]
            v.view(np.uint32)[use,10]=joint|(secondary<<8)
        vs.append(v);inds.append(tri+offset)
        total+=len(tri);offset+=len(p)
    with (outdir/(filename+'.mesh')).open('wb') as file:
        file.write(struct.pack('<4sII',b'MSH3',offset,total))
        np.vstack(vs).astype('<f').tofile(file)
        np.concatenate(inds).astype('<I').tofile(file)
    say(filename,len(items),'meshes',offset,'vertices',total//3,'triangles')
def setup_view(sc):
    if bpy.context.window:bpy.context.window.scene=sc
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type=='VIEW_3D':
                space=area.spaces.active
                space.overlay.show_overlays=False
                space.shading.type='SOLID';space.shading.color_type='MATERIAL'
                sh=space.shading
                sh.light='FLAT';sh.show_specular_highlight=False
                sh.show_cavity=True;sh.cavity_type='BOTH'
                sh.curvature_ridge_factor=.16;sh.curvature_valley_factor=1.25
                sh.cavity_ridge_factor=.3;sh.cavity_valley_factor=1.
                sh.show_shadows=True;sh.shadow_intensity=.23
                sh.show_object_outline=True;sh.object_outline_color=(.024,.008,.005)
                sh.background_type='VIEWPORT';sh.background_color=(.845,.772,.637)
                r=space.region_3d
                r.view_perspective='ORTHO'
                r.view_distance=19.25
                r.view_rotation=sc.camera.rotation_euler.to_quaternion()
                r.view_location=sc.camera.matrix_world@V((0,0,-21))
                if screen.name=='Modeling':
                    from mathutils import Euler
                    r.view_distance=9.65
                    r.view_location=(-.49,.21,1.32)
                    r.view_rotation=Euler((radians(61),0,radians(-4))).to_quaternion()
def help_page():
    note=bpy.data.texts.new('LEIA • Casa do Crono')
    note.write("""A CASA DO CRONO   /   CADERNO DE CENA
Truce, 1000 d.C.

Escolha 01 • O despertar ou 02 • Café da manhã na lista de cenas.
Espaço reproduz a animação. Os marcadores indicam as ações da partida.
No quarto, veja 436 em família, 1057 na beirada, 1558 em pé.
No andar de baixo, 1361 mostra o caminho para a cozinha.
A câmera Vista do jogo abre em plano geral. Em Propriedades da cena
troque a câmera ativa por Cinema para seguir a animação do Mesen.
O arquivo registra os quadros visíveis da abertura a 60,099 fps.

A vista sólida usa contorno e cores dos materiais. F12 usa Cycles e
o compositor Nanquim. A imagem final do Mesen usa um shader próprio.

Para testar uma edição, salve uma cópia do arquivo. Arraste a cópia
sobre EXPORTAR EDICAO.cmd e abra JOGAR EDICAO.cmd na pasta diorama.
Edite os atores do primeiro andar da lista de cenas (01). O Mesen
compartilha essas malhas nos dois ambientes. Use uma cor por malha
em Material > Viewport Display. Preserve os controles pais e os
grupos Cós da túnica e Passo D e Passo E da saia. Os dois grupos de
passo devem ficar separados, com no máximo um por vértice.
A animação da linha do tempo é uma amostra local. Na partida,
a ROM comanda as poses e as posições a cada quadro.
""")
def main():
    if not bpy.app.background:raise RuntimeError('Use Blender em modo background')
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.preferences.filepaths.save_version=0
    scs=[]
    arg=sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else []
    for room in [1,2]:
        if 'upper' in arg and room==2:continue
        if 'lower' in arg and room==1:continue
        sc=new_scene(room);scs.append(sc)
        if bpy.context.window:bpy.context.window.scene=sc
        random.seed(720+room)
        from interiores import casa
        if 'actors' not in arg:casa(room)
        if 'shell' not in arg:
            from personagens import elenco
            elenco(room)
        sc.view_layers[0].update()
        if 'shell' not in arg:
            bind_coat();bind_skirt()
        say('andar',room,len(sc.objects),'objects')
        objs=G.parts.get(room,[])
        if 'actors' not in arg:save_meshes('quarto' if room==1 else 'sala',[o for o in objs if not o['actor']])
        if 'shell' not in arg and room==scs.index(sc)+1 and room==1:
            save_meshes('atores',[o for o in objs if o['actor']])
        if 'actors' not in arg and 'shell' not in arg:
            assert len(sc.objects)>100
        for ob in objs:
            if ob.hide_render:ob.hide_viewport=True
        if not any(k in arg for k in ('actors','shell','export','static')):
            from cena_animada import animate
            animate(room)
    if 'shell' not in arg:
        with (OUT/'juntas.bin').open('wb') as out:
            for i in range(64):out.write(struct.pack('<I3f',*G.pivot.get(i,(0,0,0,0))))
    if 'export' not in arg:
        setup_view(scs[0])
        for sc in list(bpy.data.scenes):
            if sc not in scs:bpy.data.scenes.remove(sc)
        from nanquim import decorate
        decorate(scs)
        help_page()
        target='Casa do Crono.blend' if not arg else 'Estudo.blend'
        bpy.ops.wm.save_as_mainfile(filepath=str(HOME/target),compress=True)
        say('Salvo',target)
    say('Terminado')
if __name__=='__main__':main()
