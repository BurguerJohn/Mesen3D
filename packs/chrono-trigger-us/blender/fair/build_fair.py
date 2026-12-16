"""Build the fair with a separate, factory-startup background Blender."""
from pathlib import Path
import sys,os
here=Path(__file__).resolve().parent
sys.path[:0]=[str(here),str(here.parent/'models')]
from workshop import *
from build_house import save_meshes,say,bind_coat,setup_view
from mathutils import Quaternion

def make_scene(room):
    object_name={3:'01  •  Leene Square',4:'02  •  Bell and Grove',5:'03  •  Gato'}[room]
    sc=bpy.data.scenes.new(object_name)
    G.room=room;G.scene=sc
    sc['fair']=room
    sc.unit_settings.system='METRIC'
    if bpy.context.window:bpy.context.window.scene=sc
    w=bpy.data.worlds.new('Morning of millennium')
    sc.world=w;w.color=(.42,.52,.68)
    sc.render.engine='CYCLES'
    sc.cycles.samples=32;sc.cycles.use_denoising=True
    sc.render.resolution_x=1280;sc.render.resolution_y=1120;sc.render.resolution_percentage=100
    sc.view_settings.view_transform='AgX'
    try:sc.view_settings.look='AgX - Medium High Contrast'
    except:pass
    section('00 • Camera and light')
    target=P(135,125,28) if room==5 else P(128,-5,12) if room==3 else P(-53,29,23)
    cam=bpy.data.cameras.new('Orthographic • fair')
    cam.type='ORTHO';cam.ortho_scale=S*({5:165,4:524,3:462}[room])
    ob=bpy.data.objects.new('View of game',cam);G.col.objects.link(ob)
    tilt=radians(22 if room==5 else 40.54);yaw=radians(-48 if room==5 else -9)
    v=V((sin(yaw)*cos(tilt),-cos(yaw)*cos(tilt),sin(tilt)))
    ob.location=U(target+v*530);ob.rotation_euler=(-v).to_track_quat('-Z','Y').to_euler()
    sc.camera=ob
    for p,base_tint,e in [((-.27,-.79,1),(1,.82,.66),3.35),((.7,.98,.6),(.73,.83,1),1.43)]:
        l=bpy.data.lights.new('Day of festival','SUN');l.color=base_tint;l.energy=e;l.angle=.082
        light=bpy.data.objects.new('Sun',l);G.col.objects.link(light)
        light.rotation_euler=(-V(p)).to_track_quat('-Z','Y').to_euler()
    return sc

def cast(sc,do_export=True):
    import automaton,hero
    random.seed(725)
    cr=hero.create();robot=automaton.gato()
    sc.view_layers[0].update()
    bind_coat()
    if not do_export:return cr,robot
    for id,n in ((1,'crono'),(20,'gato')):
        save_meshes(n,[o for o in G.parts[5] if o.get('actor')==id])
    with (OUT/'stage.bin').open('wb') as out:
        for i in range(64):out.write(struct.pack('<I3f',*G.pivot.get(i,(0,0,0,0))))
    return cr,robot

def main():
    if not bpy.app.background:raise RuntimeError('Run in background mode')
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.preferences.filepaths.save_version=0
    scenes=[]
    args=sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else []
    do_export='project' not in args
    if not do_export:args=[]
    for room in [3,4,5]:
        key={3:'square',4:'bell',5:'arena'}[room]
        if args and key not in args and not (room==5 and 'actors' in args):continue
        sc=make_scene(room);scenes.append(sc)
        if room==5 and (not args or 'actors' in args):cr,robot=cast(sc,do_export)
        if not args or key in args:
            import scenery
            random.seed(515+room)
            scenery.build_fair(room,do_export)
            sc.view_layers[0].update()
            if do_export:
                # save_meshes applies models_src before occlusion is baked.
                save_meshes(key,[o for o in G.parts[room] if not o.get('actor')])
                import occlusion
                occlusion.bake(key,OUT)
        if not args:
            from stage_fair import animate_fair
            if room!=5:
                from characters import Rig,crono
                random.seed(725)
                crono(Rig(1,'Crono',136,145,180))
                sc.view_layers[0].update()
                bind_coat()
            animate_fair(sc,room)
        say(sc.name,len(sc.objects))
    if not args:
        for sc in list(bpy.data.scenes):
            if sc not in scenes:bpy.data.scenes.remove(sc)
        from stage_fair import scene_notes
        scene_notes()
        setup_view(scenes[-1])
        for screen in bpy.data.screens:
            for area in screen.areas:
                if area.type=='VIEW_3D':
                    area.spaces.active.region_3d.view_perspective='CAMERA'
        bpy.ops.wm.save_as_mainfile(filepath=str(HOME/'Leene Fair.blend'),compress=True)
    say('Ready')
if __name__=='__main__':main()
