"""Build the Treetops art. Blender is only needed at authoring time."""
import sys
from pathlib import Path
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import bpy
import serpent, lake, ravine, mickey, garden, branches, canopy, props, critters, cottage, sorcerer
from studio import *

class Stage:
    def __init__(self):
        self.library={}
        self.places=[]
        self.area=0
        self.bounds={}
    def put(self,name,x,y,depth=0,R=I,size=1,layer=0,tint=(1,1,1)):
        if isinstance(size,(float,int)):size=(size,)*3
        if name not in self.bounds:
            self.bounds[name]=max(V(p).length for p in self.library[name].parts[0][1])
        A=(R@diag(*size)).to_4x4()
        A.translation=V((x,depth,688-y-.155*depth))
        self.places.append((name,A,layer+(self.area<<4),self.bounds[name]*max(map(abs,size)),tint))
    def create(self):
        mickey.make(self.library)
        garden.make(self.library)
        props.make(self.library)
        critters.make(self.library)
        branches.make(self)
        canopy.make(self)
        cottage.make(self)
        sorcerer.make(self.library)
        self.area=1
        ravine.make(self)
        self.area=2
        lake.make(self)
        self.area=3
        serpent.make(self)
    def export(self,path):
        self.meshes=model_meshes(self.library)
        write_meshes(self.library,self.meshes,path,self.places)

def build():
    stage=Stage()
    stage.create()
    stage.export(PACK/'assets'/'treetops.mq3')
    if (PACK/'blender/models_src').is_dir():
        sys.path.insert(0, str(PACK.parents[1]))
        from sdk.blender.build_sources import apply
        apply(PACK, {'treetops.mq3'})
    return stage

if __name__=='__main__':
    stage=build()
    sys.path.remove(str(HERE))
