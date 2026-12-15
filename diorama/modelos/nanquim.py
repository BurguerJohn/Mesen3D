"""Materiais e composição nativa do Blender. Nenhum script precisa rodar na reprodução."""
from atelier import *

def node(tree,kind,x,y,label=''):
    ob=tree.nodes.new(kind)
    ob.location=(x,y)
    if label:ob.label=label
    return ob

def wire(tree,value,target):
    if isinstance(value,bpy.types.NodeSocket):tree.links.new(value,target)
    else:target.default_value=value

def mult(tree,x,y,a,b,factor=1.,mode='MULTIPLY',label=''):
    n=node(tree,'ShaderNodeMix',x,y,label)
    n.data_type='RGBA';n.blend_type=mode
    wire(tree,factor,n.inputs[0]);wire(tree,a,n.inputs[6]);wire(tree,b,n.inputs[7])
    return n.outputs[2]

def scalar(tree,x,y,operation,a,b,clamp=False):
    n=node(tree,'ShaderNodeMath',x,y)
    n.operation=operation;n.use_clamp=clamp
    wire(tree,a,n.inputs[0]);wire(tree,b,n.inputs[1])
    return n.outputs[0]

def ink_pass(sc):
    layer=sc.view_layers[0]
    layer.use_pass_normal=True;layer.use_pass_z=True
    nt=bpy.data.node_groups.new('Nanquim • '+sc.name,'CompositorNodeTree')
    sc.compositing_node_group=nt
    nt.interface.new_socket(name='Image',in_out='OUTPUT',socket_type='NodeSocketColor')
    out=node(nt,'NodeGroupOutput',933,260)
    image=node(nt,'CompositorNodeRLayers',-1070,256)
    image.scene=sc
    # Occlusion boundaries from Z plus the local variation of the surface
    # normals. Both are rendered by Cycles for the active camera.
    d=scalar(nt,-820,30,'MINIMUM',image.outputs['Depth'],34)
    def edge(src,x,y,name):
        a=node(nt,'CompositorNodeFilter',x,y,name)
        a.inputs['Type'].default_value='Sobel'
        a.inputs['Factor'].default_value=1
        wire(nt,src,a.inputs['Image'])
        return a.outputs['Image']
    e=edge(d,-606,54,'Profundidade')
    n=edge(image.outputs['Normal'],-606,-229,'Dobras')
    l=node(nt,'ShaderNodeVectorMath',-397,-222)
    l.operation='LENGTH';nt.links.new(n,l.inputs[0])
    edgez=scalar(nt,-389,41,'MULTIPLY',e,2.93,True)
    fold=scalar(nt,-187,-201,'MULTIPLY',l.outputs['Value'],.213,True)
    pen=scalar(nt,24,31,'MAXIMUM',edgez,fold)
    a=scalar(nt,227,32,'MULTIPLY',pen,.708,True)
    br=mult(nt,558,262,image.outputs['Image'],(.018,.009,.021,1),a,'DARKEN','Traço • sépia')
    nt.links.new(br,out.inputs[0])
    sc.render.use_compositing=True

def paper(sc):
    sc.view_settings.look='None'
    sc.view_settings.view_transform='Standard'
    sc.view_settings.exposure=-.22
    w=sc.world;w.use_nodes=True;w.color=(.17,.194,.24)
    nt=w.node_tree;nt.nodes.clear()
    o=node(nt,'ShaderNodeOutputWorld',531,251)
    b=node(nt,'ShaderNodeBackground',284,251)
    lp=node(nt,'ShaderNodeLightPath',-492,344)
    pick=mult(nt,-45,272,(.143,.162,.226,1),(1.13,1.042,.902,1),lp.outputs['Is Camera Ray'],'MIX','Papel de desenho')
    nt.links.new(pick,b.inputs[0]);nt.links.new(b.outputs[0],o.inputs[0])

def swatch(m,actor):
    k=int(m.get('ink',0))
    nt=m.node_tree
    bs=nt.nodes.get('Principled BSDF')
    if not bs or m.get('finalizado'):return
    m['finalizado']=True
    bs.inputs['Roughness'].default_value=max(.46,m.roughness)
    bs.inputs['Specular IOR Level'].default_value=.21 if k in (2,3,12) else .055 if not actor else .016
    bs.inputs['Metallic'].default_value=.26 if k==2 else 0
    base=(*m.diffuse_color[:3],1)
    if k in (15,16):
        bs.inputs['Base Color'].default_value=(0,0,0,1)
        bs.inputs['Emission Color'].default_value=base
        bs.inputs['Emission Strength'].default_value=1.28 if k==16 else 1.05
        bs.inputs['Specular IOR Level'].default_value=0
        return
    if k in (5,14):
        bs.inputs['Emission Strength'].default_value=2.09 if k==5 else 3.97
        return
    if k==1:
        x,y,z=base[:3]
        lighter=(x*.53+.47*(y**.455*1.55+.05)**2.2,
                 y*.38+.62*(y**.455*1.2+.068)**2.2,
                 z*.35+.65*(y**.455*.98+.052)**2.2)
        for n in nt.nodes:
            if n.type=='VALTORGB':
                for e,s in zip(n.color_ramp.elements,(.71,1.21)):
                    e.color=(*(min(1,k*s) for k in lighter),1)
    if actor:
        geo=node(nt,'ShaderNodeNewGeometry',-1295,516)
        v=node(nt,'ShaderNodeVectorMath',-1062,512,'Luz principal')
        v.operation='DOT_PRODUCT';v.inputs[1].default_value=(-.48,-.61,.621)
        nt.links.new(geo.outputs['Normal'],v.inputs[0])
        f=node(nt,'ShaderNodeValToRGB',-801,548,'Dois tons de sombra')
        nt.links.new(v.outputs['Value'],f.inputs['Fac'])
        ramp=f.color_ramp;ramp.interpolation='EASE'
        ramp.elements.remove(ramp.elements[-1])
        keys=[(.032,(.53,.4,.52)),(.08,(1.01,.96,.91)),(.65,(1.08,1.04,.99)),(.73,(1.31,1.2,1.1))]
        for i,(t,c) in enumerate(keys):
            item=ramp.elements.new(t) if i else ramp.elements[0]
            item.position=t;item.color=(*c,1)
        dye=mult(nt,-424,521,base,f.outputs[0],1,'MULTIPLY','Cor local')
        nt.links.new(dye,bs.inputs['Base Color'])
        nt.links.new(dye,bs.inputs['Emission Color'])
        bs.inputs['Emission Strength'].default_value=.49
    else:
        bs.inputs['Emission Strength'].default_value=.122
        bs.inputs['Emission Color'].default_value=base

def decorate(scenes):
    people={}
    for sc in scenes:
        paper(sc);ink_pass(sc)
        for ob in sc.objects:
            if ob.type=='LIGHT':
                # Keep animated light F-curves intact by using a fixed exposure.
                ob.data.exposure=-1.21
            if ob.type!='MESH' or ob.active_material is None:continue
            if ob.get('actor'):
                m=ob.active_material
                if m not in people:
                    copy=m.copy();copy.name='Elenco • '+m.name
                    people[m]=copy
                ob.active_material=people[m]
    for sc in scenes:
        for ob in sc.objects:
            if ob.type=='MESH' and ob.active_material:
                swatch(ob.active_material,ob.get('actor',0)!=0)

