"""Editable animation curves from a Mesen recording."""
from workshop import *
from animation_tracks import key_object,channels,camera_track

def controls(sc,mat,vis,ts):
    controls={ob['control']:ob for ob in sc.objects if 'control' in ob}
    absolute={}
    for i,ob in sorted(controls.items()):
        parent,*q=G.pivot[i]
        ob['rest']=list(U(q))
        # The robot's shins stretch; the boots remain rigid on the floor.
        # A non-uniform parent would introduce shear when Blender decomposes.
        if i in (30,31):
            parent=0
            ob.parent=G.roots[5,20]
        ob['parent']=parent
        absolute[i]=mat[:,i]@np.array(M.Translation(U(q)))
        base=absolute[parent] if parent else np.array(ob.parent.matrix_world)
        ok=vis[:,i].copy()
        if parent:ok&=vis[:,parent]
        local=np.linalg.inv(base)@absolute[i]
        key_object(ob,ts,local,ok)
        if ob.animation_data:
            ob.animation_data.action.name='Fair • '+ob.name
    return len(controls)

def details(objs,mat,vis,ts):
    # The renderer exports world transforms for all the secondary joints.
    # Bake each group about a nearby pivot, preserving its original bind.
    groups={}
    for ob in objs:
        j=ob.get('joint',0)
        if j>=64 and not ob.get('actor'):groups.setdefault(j,[]).append(ob)
    for j,parts in groups.items():
        first=parts[0]
        pivot=bpy.data.objects.new('Fair • '+first.name,None)
        pivot.empty_display_size=.047
        pivot['detail']=j
        first.users_collection[0].objects.link(pivot)
        bind=M.Translation(first.matrix_world.translation)
        pivot['rest']=list(bind.translation)
        for ob in parts:
            parent=ob.parent.matrix_world.copy() if ob.parent else M.Identity(4)
            inv=bind.inverted()@parent@ob.matrix_parent_inverse
            ob.parent=pivot
            ob.matrix_parent_inverse=inv
        key_object(pivot,ts,mat[:,j]@np.array(bind),vis[:,j])

def visitors(sc,mat,vis,ts,room):
    # Walking visitors have a torso with two independent hips. Their
    # exported vertices are already in world space in the static set.
    people=np.fromfile(OUT/f'visitors{room}.bin',dtype=[('slot','<u4'),('j','<u4'),('at','<f4',3),('scale','<f4'),('yaw','<f4')])
    for item in people:
        j=int(item['j'])
        meshes=[o for o in G.parts[room] if o.get('joint')==j and not o.get('actor')]
        assert meshes
        root=meshes[0].parent
        root['slot']=int(item['slot'])
        root['visitor']=j
        base=np.array(root.matrix_world)
        track=mat[:,j]@base
        for side in range(2):
            k=j+1+side
            parts=[o for o in G.parts[room] if o.get('joint')==k and not o.get('actor')]
            if not parts:continue
            pivot=bpy.data.objects.new('Step '+('E' if side else 'D'),None)
            pivot.empty_display_size=.055
            root.users_collection[0].objects.link(pivot)
            pivot.parent=root;pivot['visitor']=k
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

def scene_light(sc,raw,ts,tick):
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
    obj=bpy.data.objects.new('Light of recital',data)
    sc.camera.users_collection[0].objects.link(obj)
    obj.location=coords[0];obj.rotation_euler=turn[0]
    channels(obj,'Recital • beam',ts,[('location',coords),('rotation_euler',turn)])
    u=np.clip((tick-10359)/19,0,1)*np.clip((10585-tick)/24,0,1)
    data.energy=0
    channels(data,'Recital • intensidade',ts,[('energy',u*2290)])

def cutouts(sc,objs,film,ts):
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
        channels(ob,'Grove • '+ob.name,ts,[('location',pos)])
MARKERS={
  3:[(6843,'Entrance'),(6906,'Flock'),(6974,'Fountain'),(7068,'Market stalls'),(7128,'Stairs')],
  4:[(7237,'Central staircase'),(7311,'Leene’s bell'),(7341,'Bell garden'),(7398,'Turn left'),(7518,'Avenue'),(7661,'Grove entrance')],
  5:[(7802,'Challenger'),(7956,'Face to face'),(8032,'They call me Gato'),(8663,'Battle'),(8809,'Select target'),
     (8874,'Glove'),(9027,'First cut'),(9136,'Counterattack'),(9554,'Critical I'),(9597,'Critical II'),
     (9689,'Out of reach'),(9911,'Cut'),(10018,'Gust'),(10360,'Recital'),(10767,'Final strike I'),
     (10811,'Final strike II'),(10895,'Victory'),(10971,'Rewards'),(11738,'Silver Points')]}

def animate_fair(sc,room):
    file=Path(__file__).with_name('presentation.npz')
    with np.load(file) as bundle:
        sel=bundle['map']==room
        tick=bundle['tick'][sel];fps=float(bundle['fps'])
        raw=bundle['mat'][sel];film=bundle['film'][sel]
    ts=(tick-tick[0]+1).astype('f4')
    sc['first_frame']=int(tick[0]);sc['samples']=len(tick)
    mats=np.broadcast_to(np.eye(4),(len(ts),raw.shape[1],4,4)).copy()
    mats[:,:,:3,:4]=raw
    mats[:,:,:3,3]*=S
    vis=raw[:,:,2,3]>-500
    objs=G.parts[room]
    for ob in objs:
        if ob.get('actor'):
            ob.hide_viewport=False;ob.hide_render=False
    sc.view_layers[0].update()
    total=controls(sc,mats,vis,ts)
    if room!=5:
        details(objs,mats,vis,ts)
        visitors(sc,mats,vis,ts,room)
    cutouts(sc,objs,film,ts)
    camera_track(sc,ts,film)
    sc.camera=next(o for o in sc.objects if o.get('automatic'))
    sc.camera.data.clip_end=120
    sc.camera.data.dof.focus_distance=21
    if room==5:scene_light(sc,raw,ts,tick)
    sc.render.fps=60;sc.render.fps_base=60/fps
    sc.sync_mode='FRAME_DROP'
    sc.frame_start=1;sc.frame_end=int(ts[-1])
    frame=lambda n:int(round(float(ts[np.argmin(abs(tick-n))])))
    for at,label in MARKERS[room]:sc.timeline_markers.new(label,frame=frame(at))
    sc.frame_set(frame({3:7006,4:7311,5:8809}[room]))
    sc.view_layers[0].update()
    print('TIMELINE',sc.name,total,'controls',len(tick),'poses',flush=True)

def scene_notes():
    note=bpy.data.texts.new('README • Leene Fair')
    note.write("""LEENE FAIR   /   Truce, 1000 AD
Select a scene in the top bar. The animated camera follows the replay.
The second camera holds a wide view. Use the markers to locate songs,
attacks and critical hits. Enable overlays to see the joint controls.
Gato has controls for the hands, lid, spring, glove and microphone.
The game renders the dialogue, effects and lighting during playback.
Use --scene fair for the replay or --scene battle for direct control.""")
