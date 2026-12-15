"""Non-destructive animation in the .blend. All f-curves are native, no runtime drivers."""
from atelier import *
def animation(owner,title):
    action=bpy.data.actions.new(name=title)
    ad=owner.animation_data_create()
    ad.action=action
    slot=action.slots.new(id_type=owner.id_type,name=owner.name)
    ad.action_slot=slot
    return action
def channels(owner,title,time,fields):
    action=None
    for key,array in fields:
        arr=np.asarray(array,dtype=np.float32).reshape(len(time),-1)
        for j,col in enumerate(arr.T):
            if np.ptp(col)==0:continue
            if action is None:action=animation(owner,title)
            fc=action.fcurve_ensure_for_datablock(owner,key,index=j)
            # Keep turning points and true samples, collapse long constant holds.
            select=np.ones(len(time),dtype=bool)
            select[1:-1]=(col[:-2]!=col[1:-1])|(col[1:-1]!=col[2:])
            pts=np.column_stack((time[select],col[select])).astype(np.float32)
            fc.keyframe_points.add(len(pts))
            fc.keyframe_points.foreach_set('co',pts.ravel())
            enum=bpy.types.Keyframe.bl_rna.properties['interpolation'].enum_items['LINEAR'].value
            fc.keyframe_points.foreach_set('interpolation',np.full(len(pts),enum,dtype=np.int32))
            fc.update()
def key_object(ob,time,frames,visible):
    values=np.zeros((len(time),10),np.float32);prev=None
    if not np.any(visible):
        ob.scale=(0,0,0)
        return
    for j in np.where(visible)[0]:
        p,q,scale=M(frames[j].tolist()).decompose()
        if prev and prev.dot(q)<0:q.negate()
        prev=q
        values[j]=[*p,*q,*scale]
    last=np.maximum.accumulate(np.where(visible,np.arange(len(time)),int(np.argmax(visible))))
    values[~visible,:7]=values[last[~visible],:7]
    ob.rotation_mode='QUATERNION'
    ob.location=values[0,:3];ob.rotation_quaternion=values[0,3:7];ob.scale=values[0,7:]
    channels(ob,'Casa • '+ob.name,time,[('location',values[:,:3]),('rotation_quaternion',values[:,3:7]),('scale',values[:,7:])])
def cloth(ob,ts,dz):
    # Translate the in-game vertex displacement to an editable shape key.
    if ob.data.users>1:ob.data=ob.data.copy()
    ob.shape_key_add(name='Repouso')
    key=ob.shape_key_add(name='Respiração')
    key.slider_max=1.18
    mi=ob.matrix_world.inverted_safe()
    for vert in key.data:
        u=ob.matrix_world@vert.co/S
        v=((u.x-40)/10.4)**2+((u.y+8.1)/19)**2
        t=max(0,min(1,(abs(u.x-40)-12)/4))
        u.z+=6.92*math.exp(-v)*(1-t*t*(3-2*t))
        vert.co=mi@(u*S)
    key.value=float(dz[0])
    channels(ob.data.shape_keys,'Colcha • '+ob.name,ts,[(key.path_from_id('value'),dz)])
def camera_track(sc,ts,film):
    # Reconstruct the orthographic basis of Constants.camera. Keeping a
    # separate camera makes the wide shot available throughout playback.
    obj=sc.camera.copy()
    obj.data=sc.camera.data.copy()
    obj['automatica']=True
    obj.name='Cinema • câmera do Mesen'
    obj.data.name='Cinema • distância'
    sc.camera.users_collection[0].objects.link(obj)
    target=film[:,:3]*S
    yaw=np.deg2rad(film[:,3])
    pitch=np.deg2rad(film[:,4])
    direction=np.column_stack((np.sin(yaw)*np.cos(pitch),-np.cos(yaw)*np.cos(pitch),np.sin(pitch)))
    position=target+21*direction
    turns=np.column_stack((np.pi/2-pitch,np.zeros_like(pitch),yaw))
    obj.rotation_mode='XYZ'
    obj.location=position[0];obj.rotation_euler=turns[0]
    channels(obj,'Cinema • movimento',ts,[('location',position),('rotation_euler',turns)])
    obj.data.ortho_scale=float(film[0,5]*S)
    channels(obj.data,'Cinema • enquadramento',ts,[('ortho_scale',film[:,5]*S)])

def animate(room):
    sc=G.scene;objs=G.parts[room]
    file=Path(__file__).with_name(('despertar' if room==1 else 'cafe')+'.npz')
    with np.load(file) as data:
        raw=data['mat'];tick=data['tick'];film=data['film'];fps=float(data['fps'])
    n=len(tick)
    # Times follow actual PPU intervals, cutting the 2D naming screen.
    ts=np.arange(1,n+1,dtype='f4')
    sc['versao_casa']=2
    camera_track(sc,ts,film)
    matrices=np.broadcast_to(np.eye(4),(n,64,4,4)).copy()
    matrices[:,:,:3,:4]=raw
    matrices[:,:,:3,3]*=S
    visible=raw[:,:,2,3]>-500
    ctrl={o['controle']:o for o in sc.objects if 'controle' in o}
    attrs={47:'Cortina E',48:'Cortina D',49:'Cortina fechada E',50:'Cortina fechada D',
           52:'Pêndulo',53:'Minutos',54:'Horas',55:'Segundos'}
    for id,title in attrs.items():
        pieces=[o for o in objs if o['joint']==id]
        if not pieces:continue
        parent=pieces[0].parent
        assert all(o.parent==parent for o in pieces)
        b=bpy.data.objects.new(title,None)
        b.empty_display_type='PLAIN_AXES';b.empty_display_size=.09
        pieces[0].users_collection[0].objects.link(b)
        b.parent=parent;b['movel']=id
        rest=np.array(parent.matrix_world,dtype='f8')
        key_object(b,ts,np.linalg.inv(rest)@matrices[:,id]@rest,visible[:,id])
        for ob in pieces:
            ob.hide_render=False;ob.hide_viewport=False
            ob.parent=b
    # Control transforms M * T(pivot) times the inverse rest pivot reproduce
    # exactly the same rest-space coordinates used by SceneVS.
    absolute={}
    for i,ob in sorted(ctrl.items()):
        parent,*q=G.pivot[i]
        ob['repouso']=list(U(q));ob['pai']=parent
        absolute[i]=matrices[:,i]@np.array(M.Translation(U(q)))
        if not parent:
            p=np.array(ob.parent.matrix_world,dtype='f8')
        else:
            p=absolute[parent]
        ok=visible[:,i].copy()
        if parent:ok&=visible[:,parent]
        local=np.linalg.inv(p)@absolute[i]
        key_object(ob,ts,local,ok)
    for ob in objs:
        if ob['joint']==51:cloth(ob,ts,raw[:,51,0,3])
        if ob['actor']:ob.hide_viewport=ob.hide_render=False
    sc.render.fps=60;sc.render.fps_base=60/fps
    sc.sync_mode='FRAME_DROP'
    sc.frame_start=1;sc.frame_end=int(ts[-1])
    frame=lambda target:int(round(float(ts[np.argmin(abs(tick-target))])))
    events=([(2660,'O quarto'),(2885,'A janela'),(2931,'Luz da manhã'),(3077,'Bom dia'),(3670,'Acordar'),(3698,'Na beirada da cama'),(3740,'De pé'),(3827,'Espreguiçar'),(4199,'Retrato de Crono'),(4210,'A caminho da sala'),(4335,'Escada')] if room==1 else
            [(4492,'O patamar'),(4640,'Conversa'),(5100,'A sala'),(5335,'Junto ao sofá'),(5800,'Café da manhã'),(5928,'A caminho da cozinha'),(6100,'Na pia')])
    for k,title in events:sc.timeline_markers.new(title,frame=frame(k))
    if room==1:
        light=next(ob.data for ob in sc.objects if ob.type=='LIGHT' and ob.name.startswith('Claridade'))
        sunlight=next(ob.data for ob in sc.objects if ob.type=='LIGHT' and ob.name.startswith('Sol'))
        factor=film[:,6]
        channels(light,'Clarear janela',ts,[('energy',5+factor*340)])
        channels(sunlight,'Amanhecer',ts,[('energy',415+1115*factor)])
    sc.frame_set(frame(3077 if room==1 else 5932))
    sc.view_layers[0].update()
    print('CASA animação',sc.name,n,'amostras',sc.frame_end,'quadros',len(ctrl),'articulações',flush=True)
