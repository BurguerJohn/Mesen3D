"""Build the fair with a separate, factory-startup background Blender."""
from pathlib import Path
import sys,os
here=Path(__file__).resolve().parent
sys.path[:0]=[str(here),str(here.parent/'modelos')]
from atelier import *
from fabricar import save_meshes,say,bind_coat,setup_view
from mathutils import Quaternion

def cenario(room):
    nome={3:'01  •  Praça de Leene',4:'02  •  Sino e bosque',5:'03  •  Gato'}[room]
    sc=bpy.data.scenes.new(nome)
    G.room=room;G.scene=sc
    sc['feira']=room
    sc.unit_settings.system='METRIC'
    if bpy.context.window:bpy.context.window.scene=sc
    w=bpy.data.worlds.new('Manhã do milênio')
    sc.world=w;w.color=(.42,.52,.68)
    sc.render.engine='CYCLES'
    sc.cycles.samples=32;sc.cycles.use_denoising=True
    sc.render.resolution_x=1280;sc.render.resolution_y=1120;sc.render.resolution_percentage=100
    sc.view_settings.view_transform='AgX'
    try:sc.view_settings.look='AgX - Medium High Contrast'
    except:pass
    section('00 • Câmera e luz')
    target=P(135,125,28) if room==5 else P(128,-5,12) if room==3 else P(-53,29,23)
    cam=bpy.data.cameras.new('Ortográfica • feira')
    cam.type='ORTHO';cam.ortho_scale=S*({5:165,4:524,3:462}[room])
    ob=bpy.data.objects.new('Vista do jogo',cam);G.col.objects.link(ob)
    tilt=radians(22 if room==5 else 40.54);yaw=radians(-48 if room==5 else -9)
    v=V((sin(yaw)*cos(tilt),-cos(yaw)*cos(tilt),sin(tilt)))
    ob.location=U(target+v*530);ob.rotation_euler=(-v).to_track_quat('-Z','Y').to_euler()
    sc.camera=ob
    for p,cor,e in [((-.27,-.79,1),(1,.82,.66),3.35),((.7,.98,.6),(.73,.83,1),1.43)]:
        l=bpy.data.lights.new('Dia do festival','SUN');l.color=cor;l.energy=e;l.angle=.082
        light=bpy.data.objects.new('Sol',l);G.col.objects.link(light)
        light.rotation_euler=(-V(p)).to_track_quat('-Z','Y').to_euler()
    return sc

def elenco(sc,exportar=True):
    import automato,heroi
    random.seed(725)
    cr=heroi.criar();robot=automato.gato()
    sc.view_layers[0].update()
    bind_coat()
    if not exportar:return cr,robot
    for id,n in ((1,'crono'),(20,'gato')):
        save_meshes(n,[o for o in G.parts[5] if o.get('actor')==id])
    with (OUT/'palco.bin').open('wb') as out:
        for i in range(64):out.write(struct.pack('<I3f',*G.pivot.get(i,(0,0,0,0))))
    return cr,robot

def main():
    if not bpy.app.background:raise RuntimeError('Execute em modo background')
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.preferences.filepaths.save_version=0
    scenes=[]
    args=sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else []
    exportar='projeto' not in args
    if not exportar:args=[]
    for room in [3,4,5]:
        key={3:'praca',4:'sino',5:'arena'}[room]
        if args and key not in args and not (room==5 and 'atores' in args):continue
        sc=cenario(room);scenes.append(sc)
        if room==5 and (not args or 'atores' in args):cr,robot=elenco(sc,exportar)
        if not args or key in args:
            import cenografia
            random.seed(515+room)
            cenografia.construir(room,exportar)
            sc.view_layers[0].update()
            if exportar:
                save_meshes(key,[o for o in G.parts[room] if not o.get('actor')])
                import ambiente
                ambiente.bake(key,OUT)
        if not args:
            from encenar import animar
            if room!=5:
                from personagens import Rig,crono
                random.seed(725)
                crono(Rig(1,'Crono',136,145,180))
                sc.view_layers[0].update()
                bind_coat()
            animar(sc,room)
        say(sc.name,len(sc.objects))
    if not args:
        for sc in list(bpy.data.scenes):
            if sc not in scenes:bpy.data.scenes.remove(sc)
        from encenar import notas
        notas()
        setup_view(scenes[-1])
        for screen in bpy.data.screens:
            for area in screen.areas:
                if area.type=='VIEW_3D':
                    area.spaces.active.region_3d.view_perspective='CAMERA'
        bpy.ops.wm.save_as_mainfile(filepath=str(HOME/'Feira de Leene.blend'),compress=True)
    say('Pronto')
if __name__=='__main__':main()
