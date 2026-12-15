"""Oclusão difusa dos cenários. Executável com Python + NumPy ou dentro do Blender."""
from pathlib import Path
from math import ceil, sqrt, exp, cos, sin
import numpy as np
import struct, sys

GAME=Path(__file__).resolve().parents[2]/'packs'/'chrono-trigger-us'/'game'
VERTEX=np.dtype([('pos','<f4',3), ('n','<f4',3), ('uv','<f4',3),
                 ('ink','u1',4), ('joint','<u4')])
CELL=2.80
N_RAYS=80

def geometry(path):
    with path.open('rb') as f:
        magic,n,m=struct.unpack('<4sII',f.read(12))
        assert magic==b'MSH3' and n and m%3==0
        v=np.fromfile(f,dtype=VERTEX,count=n)
        faces=np.fromfile(f,dtype='<u4',count=m).reshape(-1,3)
    # Moving visitors, water, individual grass blades and balloons are
    # handled in the live pass, never leave an imprint in the light volume.
    ok=(v['joint']==0)&~np.isin(v['ink'][:,3],(8,19,21,22))
    return v['pos'][faces[ok[faces].all(1)]]

def surfaces(tris):
    # Distribute samples on triangle interiors as well as vertices, so walls
    # still fill the grid even when exported as two very large triangles.
    low=np.floor(tris.min((0,1))/CELL)-4
    high=np.ceil(tris.max((0,1))/CELL)+4
    low[2]=max(low[2],-7)
    w,h,d=np.int32(high-low+1)
    vox=np.zeros((d,h,w),dtype='u1')
    a=tris/CELL-low
    a[:,:,2]=np.maximum(a[:,:,2],0)
    length=np.max(np.abs(a-np.roll(a,1,axis=1)),axis=(1,2))
    level=np.ceil(np.log2(np.maximum(1,length*1.48))).astype(int)
    for j in np.unique(level):
        n=1<<int(j)
        p=a[level==j]
        s,t=np.tril_indices(n+1)
        u=(t/n).astype('f4')[None,:,None]
        v=((s-t)/n).astype('f4')[None,:,None]
        batch=max(1,190000//len(t))
        for i in range(0,len(p),batch):
            q=p[i:i+batch]
            r=q[:,0:1]+(q[:,1:2]-q[:,0:1])*u+(q[:,2:3]-q[:,0:1])*v
            x,y,z=np.rint(r).astype('i4').reshape(-1,3).T
            vox[z,y,x]=1
    return vox,(low-.5)*CELL

def sky(mask):
    # Backward sweep, one ray direction per layer traversal. A plane
    # receives the visibility propagated from the plane above. Each step
    # attenuates the light deficit by physical distance, not by depth index.
    d,h,w=mask.shape
    occ=np.zeros_like(mask,dtype='f4')
    weight=0
    trans=mask.astype('f4')*.929
    for i in range(N_RAYS):
        z=.108+.892*(i+.5)/N_RAYS
        slope=sqrt(1-z*z)/z
        a=i*2.399963229728653
        dx,dy=cos(a)*slope,sin(a)*slope
        gain=exp(-CELL/(37.5*z))
        factor=.74+.46*z
        weight+=factor
        ray=np.zeros((h,w),dtype='f4')
        dest=np.empty_like(ray)
        oldx=oldy=0
        for k in range(d-1,0,-1):
            # Record shadow behind this layer only, never inside the surface.
            np.maximum(ray,trans[k],out=ray)
            px=round(dx*(d-k));py=round(dy*(d-k))
            x,y=px-oldx,py-oldy
            oldx,oldy=px,py
            dest.fill(0)
            dest[max(0,-y):h-max(0,y),max(0,-x):w-max(0,x)]=ray[max(0,y):h+min(0,y),max(0,x):w+min(0,x)]
            ray,dest=dest,ray
            ray*=gain
            occ[k-1]+=ray*factor
    # Reconstruct a continuous field with a compact, separable kernel.
    for axis in (2,1,0):
        occ+=.177*(np.roll(occ,1,axis)+np.roll(occ,-1,axis)-2*occ)
    return np.rint(occ*(255./weight)).clip(0,255).astype('u1')

def bake(name,folder=GAME):
    path=folder/(name+'.mesh')
    mask,origin=surfaces(geometry(path))
    out=sky(mask)
    with path.with_suffix('.ao3').open('wb') as f:
        f.write(struct.pack('<4s3I4f',b'AO31',*out.shape[::-1],*origin,CELL))
        out.tofile(f)
    print(name,'AO',out.shape[::-1],int(out.max()),flush=True)

if __name__=='__main__':
    for name in (sys.argv[1:] or ('praca','sino','arena')):bake(name)
