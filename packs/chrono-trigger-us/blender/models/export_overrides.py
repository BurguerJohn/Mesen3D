"""Read the user's saved Blender geometry without evaluating runtime animation as a rest pose."""
import os,sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from build_house import *
from tempfile import TemporaryDirectory

def rest_matrix(ob):
    p=ob.parent
    if ob.get('actor'):
        if p is None or p.get('control')!=ob.get('joint') or 'rest' not in p:
            raise ValueError("Restore the parent control of "+ob.name)
        return M.Translation(V(p['rest']))@ob.matrix_parent_inverse@ob.matrix_basis
    if p and p.get('furniture'):
        return p.parent.matrix_world@ob.matrix_parent_inverse@ob.matrix_basis
    return ob.matrix_world.copy()

def export():
    if not bpy.app.background:raise RuntimeError('Run the exporter in background mode')
    # An open Blender session can contain an earlier study and a new import.
    # Select a consistent pair. Never silently pick between two edited copies.
    tagged=[sc for sc in bpy.data.scenes if sc.get('floor_house') in (1,2)]
    version=max((sc.get('version_house',1) for sc in tagged),default=0)
    scenes={}
    for idx in (1,2):
        matches=[sc for sc in tagged if sc['floor_house']==idx and sc.get('version_house',1)==version]
        if not matches:raise ValueError('Select a file with both floors from the same house revision.')
        if len(matches)!=1:raise ValueError('Duplicate floor. Export one bedroom and one living room.')
        scenes[idx]=matches[0]
    target=PACK/'overrides'
    target.mkdir(exist_ok=True)
    with TemporaryDirectory(dir=target) as tmp:
        path=Path(tmp)
        for idx in (1,2):
            sc=scenes[idx]
            if bpy.context.window:bpy.context.window.scene=sc
            sc.view_layers[0].update()
            parts=[o for o in sc.objects if o.type=='MESH' and not o.get('ignore_game') and len(o.data.polygons)>0]
            for ob in parts:
                groups=dict(skin_groups(ob))
                if any(m.show_render and not (m.type=='HOOK' and m.object and
                        m.vertex_group in groups and m.object.get('control')==groups[m.vertex_group]) for m in ob.modifiers):
                    raise ValueError('Apply modifiers to '+ob.name+' before exporting.')
                if len(ob.material_slots)>1:
                    raise ValueError('Split '+ob.name+' by material before exporting.')
                if ob.parent and 'control' in ob.parent and not ob.get('actor'):
                    ob['joint']=ob.parent['control']
                    ob['actor']=1+16*((ob['joint']-1)//16)
            if idx==1:
                save_meshes('actors',[o for o in parts if o.get('actor')],path,rest_matrix)
            save_meshes('bedroom' if idx==1 else 'living-room',[o for o in parts if not o.get('actor')],path,rest_matrix)
        for name in ('actors.mesh','bedroom.mesh','living-room.mesh'):
            os.replace(path/name,target/name)
    print('HOUSE Edit exported for',target)
if __name__=='__main__':export()
