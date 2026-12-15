"""Curvas editáveis de uma partida no Mesen, sem drivers ou código ao abrir o .blend."""
from atelier import *
from cena_animada import key_object,channels,camera_track

def controles(sc,mat,vis,ts):
    controls={ob['controle']:ob for ob in sc.objects if 'controle' in ob}
    absolute={}
    for i,ob in sorted(controls.items()):
        parent,*q=G.pivot[i]
        ob['repouso']=list(U(q))
        # The robot's shins stretch; the boots remain rigid on the floor.
        # A non-uniform parent would introduce shear when Blender decomposes.
        if i in (30,31):
            parent=0
            ob.parent=G.roots[5,20]
        ob['pai']=parent
        absolute[i]=mat[:,i]@np.array(M.Translation(U(q)))
        base=absolute[parent] if parent else np.array(ob.parent.matrix_world)
        ok=vis[:,i].copy()
        if parent:ok&=vis[:,parent]
        local=np.linalg.inv(base)@absolute[i]
        key_object(ob,ts,local,ok)
        if ob.animation_data:
            ob.animation_data.action.name='Feira • '+ob.name
    return len(controls)

def detalhes(objs,mat,vis,ts):
    # The renderer exports world transforms for all the secondary joints.
    # Bake each group about a nearby pivot, preserving its original bind.
    groups={}
    for ob in objs:
        j=ob.get('joint',0)
        if j>=64 and not ob.get('actor'):groups.setdefault(j,[]).append(ob)
    for j,parts in groups.items():
        first=parts[0]
        pivot=bpy.data.objects.new('Feira • '+first.name,None)
        pivot.empty_display_size=.047
        pivot['detalhe']=j
        first.users_collection[0].objects.link(pivot)
        bind=M.Translation(first.matrix_world.translation)
        pivot['repouso']=list(bind.translation)
        for ob in parts:
            parent=ob.parent.matrix_world.copy() if ob.parent else M.Identity(4)
            inv=bind.inverted()@parent@ob.matrix_parent_inverse
            ob.parent=pivot
            ob.matrix_parent_inverse=inv
        key_object(pivot,ts,mat[:,j]@np.array(bind),vis[:,j])

def visitantes(sc,mat,vis,ts,room):
    # Walking visitors have a torso with two independent hips. Their
    # exported vertices are already in world space in the static set.
    people=np.fromfile(OUT/f'visitantes{room}.bin',dtype=[('slot','<u4'),('j','<u4'),('at','<f4',3),('scale','<f4'),('yaw','<f4')])
    for item in people:
        j=int(item['j'])
        meshes=[o for o in G.parts[room] if o.get('joint')==j and not o.get('actor')]
        assert meshes
        root=meshes[0].parent
        root['slot']=int(item['slot'])
        root['visitante']=j
        base=np.array(root.matrix_world)
        track=mat[:,j]@base
        for side in range(2):
            k=j+1+side
            parts=[o for o in G.parts[room] if o.get('joint')==k and not o.get('actor')]
            if not parts:continue
            pivot=bpy.data.objects.new('Passo '+('E' if side else 'D'),None)
            pivot.empty_display_size=.055
            root.users_collection[0].objects.link(pivot)
            pivot.parent=root;pivot['visitante']=k
            q=U((3 if side else -3,0,13))
            bind=base@np.array(M.Translation(q))
            for ob in parts:
                assert ob.parent==root
                ob.parent=pivot
                ob.matrix_parent_inverse=M.Translation(-q)@ob.matrix_parent_inverse
            ok=vis[:,j]&vis[:,k]
            # Hidden poses use a very small invertible dummy transform.
            local=np.linalg.inv(track)@mat[:,k]@bind
            key_object(pivot,ts,local,ok)
        key_object(root,ts,track,vis[:,j])

def luz(sc,raw,ts,tick):
    # The spotlight is previewed with a native Blender light, including a
    # soft fade on the frames of the robot's musical attack.
    q=raw[:,57,:,3].copy()
    q[:,2]+=159
    phase=tick*3.72/60
    q[:,0]+=.41*159*np.sin(phase)
    q[:,1]-=.14*159
    coords=q*S
    from mathutils import Vector
    turn=np.array([Vector((-.41*sin(a),.14,-1)).to_track_quat('-Z','Y').to_euler() for a in phase])
    data=bpy.data.lights.new('Recital','SPOT')
    data.color=(1,.71,.39);data.shadow_soft_size=.26
    data.spot_size=radians(21.6);data.spot_blend=.27
    obj=bpy.data.objects.new('Luz do recital',data)
    sc.camera.users_collection[0].objects.link(obj)
    obj.location=coords[0];obj.rotation_euler=turn[0]
    channels(obj,'Recital • facho',ts,[('location',coords),('rotation_euler',turn)])
    u=np.clip((tick-10359)/19,0,1)*np.clip((10585-tick)/24,0,1)
    data.energy=0
    channels(data,'Recital • intensidade',ts,[('energy',u*2290)])

def recortes(sc,objs,film,ts):
    # Move the same foreground canopies as the orthographic cutaway in
    # the game. Keep one channel per moving object, none on fixed foliage.
    yaw=np.deg2rad(film[:,3]);pitch=np.deg2rad(film[:,4])
    v=np.column_stack((np.sin(yaw)*np.cos(pitch),-np.cos(yaw)*np.cos(pitch),np.sin(pitch)))
    focus=np.sum(film[:,:3]*v,axis=1)+np.maximum(42,film[:,5]*.32)
    for ob in objs:
        if ob.get('joint') or ob.parent:continue
        mat=ob.material_slots[0].material
        if mat.get('ink') not in (17,22):continue
        p=np.array(ob.location)/S
        t=np.clip((v@p-focus)/22,0,1)
        if not t.any():continue
        pos=np.broadcast_to(ob.location,(len(ts),3)).copy()
        pos[:,2]-=124*S*t*t*(3-2*t)
        ob.location=pos[0]
        channels(ob,'Bosque • '+ob.name,ts,[('location',pos)])
MARKERS={
  3:[(6843,'Entrada'),(6906,'Revoada'),(6974,'A fonte'),(7068,'As barracas'),(7128,'A escada')],
  4:[(7237,'Escadaria central'),(7311,'O sino de Leene'),(7341,'Jardim do sino'),(7398,'À esquerda'),(7518,'Alameda'),(7661,'Entrada do bosque')],
  5:[(7802,'O desafiante'),(7956,'Frente a frente'),(8032,'Eles me chamam de Gato'),(8663,'Combate'),(8809,'Escolha do alvo'),
     (8874,'A luva'),(9027,'Primeiro corte'),(9136,'Contra-ataque'),(9554,'Crítico I'),(9597,'Crítico II'),
     (9689,'Fora de alcance'),(9911,'Corte'),(10018,'Rajada'),(10360,'Recital'),(10767,'Golpe final I'),
     (10811,'Golpe final II'),(10895,'Vitória'),(10971,'Recompensas'),(11738,'Pontos de prata')]}

def animar(sc,room):
    file=Path(__file__).with_name('apresentacao.npz')
    with np.load(file) as bundle:
        sel=bundle['mapa']==room
        tick=bundle['tick'][sel];fps=float(bundle['fps'])
        raw=bundle['mat'][sel];film=bundle['film'][sel]
    ts=(tick-tick[0]+1).astype('f4')
    sc['primeiro_quadro']=int(tick[0]);sc['amostras']=len(tick)
    mats=np.broadcast_to(np.eye(4),(len(ts),raw.shape[1],4,4)).copy()
    mats[:,:,:3,:4]=raw
    mats[:,:,:3,3]*=S
    vis=raw[:,:,2,3]>-500
    objs=G.parts[room]
    for ob in objs:
        if ob.get('actor'):
            ob.hide_viewport=False;ob.hide_render=False
    sc.view_layers[0].update()
    total=controles(sc,mats,vis,ts)
    if room!=5:
        detalhes(objs,mats,vis,ts)
        visitantes(sc,mats,vis,ts,room)
    recortes(sc,objs,film,ts)
    camera_track(sc,ts,film)
    sc.camera=next(o for o in sc.objects if o.get('automatica'))
    sc.camera.data.clip_end=120
    sc.camera.data.dof.focus_distance=21
    if room==5:luz(sc,raw,ts,tick)
    sc.render.fps=60;sc.render.fps_base=60/fps
    sc.sync_mode='FRAME_DROP'
    sc.frame_start=1;sc.frame_end=int(ts[-1])
    frame=lambda n:int(round(float(ts[np.argmin(abs(tick-n))])))
    for at,label in MARKERS[room]:sc.timeline_markers.new(label,frame=frame(at))
    sc.frame_set(frame({3:7006,4:7311,5:8809}[room]))
    sc.view_layers[0].update()
    print('LINHA DO TEMPO',sc.name,total,'controles',len(tick),'poses',flush=True)

def notas():
    note=bpy.data.texts.new('LEIA • Feira de Leene')
    note.write("""FEIRA DE LEENE   /   Truce, 1000 d.C.

Escolha a cena na lista superior. A câmera animada segue uma partida
real do Mesen. A segunda câmera de cada cena conserva o plano geral.
Use as setas para revisar os quadros e os marcadores para localizar
as duas músicas e os ataques, incluindo os dois cortes do crítico.

Ative Sobreposições para encontrar os controles das articulações.
A roupa acompanha o quadril e os joelhos por modificadores Hook.
As mãos do Gato têm controles próprios, assim como a tampa, a mola,
a luva e o microfone. Todos os movimentos são curvas nativas.

O Mesen calcula cada movimento a partir da partida em andamento.
O arquivo do Blender guarda uma tomada editável, sem diálogos, barras
ou partículas de tela. Os materiais em tempo real, a oclusão e o
desfoque são aplicados no renderizador do jogo.

Para assistir à mesma partida com áudio e efeitos, abra FEIRA.cmd.
Para controlar o Crono no combate, abra LUTA.cmd.
""")

