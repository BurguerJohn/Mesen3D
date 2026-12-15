"""Read the user's saved Blender geometry without evaluating runtime animation as a rest pose."""
import os,sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from fabricar import *
from tempfile import TemporaryDirectory

def rest_matrix(ob):
    p=ob.parent
    if ob.get('actor'):
        if p is None or p.get('controle')!=ob.get('joint') or 'repouso' not in p:
            raise ValueError("Restaure o controle que é pai de "+ob.name)
        return M.Translation(V(p['repouso']))@ob.matrix_parent_inverse@ob.matrix_basis
    if p and p.get('movel'):
        return p.parent.matrix_world@ob.matrix_parent_inverse@ob.matrix_basis
    return ob.matrix_world.copy()

def export():
    if not bpy.app.background:raise RuntimeError('Use o exportador em segundo plano')
    # An open Blender session can contain an earlier study and a new import.
    # Select a consistent pair. Never silently pick between two edited copies.
    tagged=[sc for sc in bpy.data.scenes if sc.get('andar_casa') in (1,2)]
    version=max((sc.get('versao_casa',1) for sc in tagged),default=0)
    scenes={}
    for idx in (1,2):
        matches=[sc for sc in tagged if sc['andar_casa']==idx and sc.get('versao_casa',1)==version]
        if not matches:raise ValueError('Selecione o arquivo com os dois andares da mesma versão da casa.')
        if len(matches)!=1:raise ValueError('Há duas versões do mesmo andar. Exporte uma cópia com um quarto e uma sala.')
        scenes[idx]=matches[0]
    target=PACK/'edicao'
    target.mkdir(exist_ok=True)
    with TemporaryDirectory(dir=target) as tmp:
        path=Path(tmp)
        for idx in (1,2):
            sc=scenes[idx]
            if bpy.context.window:bpy.context.window.scene=sc
            sc.view_layers[0].update()
            parts=[o for o in sc.objects if o.type=='MESH' and not o.get('ignorar_jogo') and len(o.data.polygons)>0]
            for ob in parts:
                groups=dict(skin_groups(ob))
                if any(m.show_render and not (m.type=='HOOK' and m.object and
                        m.vertex_group in groups and m.object.get('controle')==groups[m.vertex_group]) for m in ob.modifiers):
                    raise ValueError('Aplique os modificadores de '+ob.name+' antes de exportar.')
                if len(ob.material_slots)>1:
                    raise ValueError('Separe '+ob.name+' por material antes de exportar.')
                if ob.parent and 'controle' in ob.parent and not ob.get('actor'):
                    ob['joint']=ob.parent['controle']
                    ob['actor']=1+16*((ob['joint']-1)//16)
            if idx==1:
                save_meshes('atores',[o for o in parts if o.get('actor')],path,rest_matrix)
            save_meshes('quarto' if idx==1 else 'sala',[o for o in parts if not o.get('actor')],path,rest_matrix)
        for name in ('atores.mesh','quarto.mesh','sala.mesh'):
            os.replace(path/name,target/name)
    print('CASA Edição exportada para',target)
if __name__=='__main__':export()
