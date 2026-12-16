"""Small modeling vocabulary for the Treetops set. Units are original screen pixels.

Right-handed Blender coordinates. X points right, Y upstage, Z up.
Paint is specified in sRGB, like an animation color model sheet.
"""
from math import sin, cos, atan2, pi, tau, sqrt, radians, exp, copysign
from mathutils import Matrix, Vector
from functools import lru_cache

V = Vector
X, Y, Z = V((1, 0, 0)), V((0, 1, 0)), V((0, 0, 1))
I = Matrix.Identity(3)
def rx(deg): return Matrix.Rotation(radians(deg), 3, 'X')
def ry(deg): return Matrix.Rotation(radians(deg), 3, 'Y')
def rz(deg): return Matrix.Rotation(radians(deg), 3, 'Z')
def diag(x, y, z): return Matrix.Diagonal((x, y, z))
def sat(t): return min(1., max(0., t))
def lerp(a, b, t): return a+(b-a)*t
def sm(t): return sat(t)**2*(3-2*sat(t))
def power(t, p): return copysign(abs(t)**p, t)
def ramp(t, stops):
    for (a, x), (b, y) in zip(stops, stops[1:]):
        if t <= b:
            return lerp(x, y, sat((t-a)/(b-a)))
    return stops[-1][1]

@lru_cache(None)
def _rgb(s):
    return tuple(bytes.fromhex(s.lstrip('#')))

def rgb(c):
    return _rgb(c) if isinstance(c, str) else c

def mix(a, b, t):
    return tuple(int(lerp(x, y, sat(t))+.5) for x, y in zip(rgb(a), rgb(b)))

def light(c, f):
    return tuple(int(min(255, max(0, v*f+.5))) for v in rgb(c))

def bezier(points, n=12):
    a,b,c,d = map(V,points)
    return [a*((1-t)**3)+b*(3*t*(1-t)**2)+c*(3*t*t*(1-t))+d*(t**3)
            for t in (i/n for i in range(n+1))]

def path(points, n=4, closed=False):
    """Uniform Catmull-Rom through all supplied points, any dimension."""
    ps=list(map(V,points))
    q=([ps[-1]]+ps+ps[:2]) if closed else ([2*ps[0]-ps[1]]+ps+[2*ps[-1]-ps[-2]])
    out=[]
    for a,b,c,d in zip(q,q[1:],q[2:],q[3:]):
        u,v,w=(c-a)*.5,(2*a-5*b+4*c-d)*.5,(3*b-3*c+d-a)*.5
        out.extend(b+(u+(v+w*t)*t)*t for t in (j/n for j in range(n)))
    if not closed: out.append(ps[-1])
    return out

# Shading groups, shared with scene.hlsl
MATTE, VELVET, SATIN, GLOSS, METAL, INK, EYE, LIT, LEAF, WOOD, CLOUD, GLASS, GOLD, WATER = range(14)

class Brush:
    def __init__(self, library, name):
        self.library=library
        assert name not in library and len(name)<32, name
        self.name=name
        library[name]=self
        self.parts={}
        self.joint(0,'Root')

    def joint(self,k,label=None):
        if k not in self.parts:
            self.parts[k]=(label or f'Part {k:02d}',[],[],[])
        self.part=k
        self.label,self.verts,self.faces,self.paint=self.parts[k]
        return self

    def point(self,p,c,mat=MATTE,wind=0,ao=1):
        i=len(self.verts)
        self.verts.append(tuple(p))
        self.paint.append((*rgb(c),round(255*sat(ao)),mat,self.part,round(255*sat(wind)),0))
        return i

    def stitch(self,a,b,loop=True,rev=False):
        for i in range(len(a) if loop else len(a)-1):
            j=(i+1)%len(a)
            f=(a[i],a[j],b[j],b[i])
            if f[0]==f[1]: f=f[1:]
            if f[-1]==f[-2]: f=f[:-1]
            if len(f)>2:self.faces.append(f[::-1] if rev else f)

    def surface(self,n,m,fn,c,mat=MATTE,loop=True,rev=False,wind=0,ao=1,poles=False):
        """Build a UV patch. Coordinate functions receive u,v in the unit square."""
        prev=None
        for j in range(m+1):
            v=j/m
            row=[]
            pole=poles and j in (0,m)
            for i in range(1 if pole else n+int(not loop)):
                u=i/n
                col=c(u,v) if callable(c) else c
                oc=ao(u,v) if callable(ao) else ao
                w=wind(u,v) if callable(wind) else wind
                row.append(self.point(fn(u,v),col,mat,w,oc))
            if pole: row*=n
            if j:self.stitch(prev,row,loop,rev)
            prev=row

    def ball(self,p,s,c,mat=MATTE,n=16,m=10,R=I,shape=1,wind=0,ao=1):
        p=V(p)
        if isinstance(s,(float,int)):s=(s,s,s)
        A=R@diag(*s)
        def fn(u,v):
            a=tau*u; b=pi*(v-.5); r=power(cos(b),shape)
            return p+A@V((r*power(cos(a),shape),r*power(sin(a),shape),power(sin(b),shape)))
        self.surface(n,m,fn,c,mat,rev=A.determinant()<0,wind=wind,ao=ao,poles=True)

    def lathe(self,p,profile,c,mat=MATTE,n=20,R=I,wind=0,ao=1,shape=1):
        """Profile rows run bottom to top and are (z, radius[, ry, dx, dy])."""
        prev=None
        p=V(p)
        flip=R.determinant()<0
        for j,item in enumerate(profile):
            z,x=item[:2]
            y=item[2] if len(item)>2 else x
            dx=item[3] if len(item)>3 else 0
            dy=item[4] if len(item)>4 else 0
            v=j/(len(profile)-1)
            row=[]
            for i in range(n if x or y else 1):
                u=i/n;a=tau*u
                q=(dx+x*power(cos(a),shape),dy+y*power(sin(a),shape),z)
                col=c(u,v) if callable(c) else c
                row.append(self.point(p+R@V(q),col,mat,wind(u,v) if callable(wind) else wind,ao(u,v) if callable(ao) else ao))
            if len(row)==1:row*=n
            if j:self.stitch(prev,row,True,flip)
            prev=row

    def tube(self,ps,r,c,mat=MATTE,n=8,closed=False,normal=None,wind=0,ao=1,cap=True):
        """Rotation-minimizing frames keep the section stable around bends."""
        pts=list(map(V,ps))
        count=len(pts)
        basis=V(normal) if normal is not None else None
        for j,q in enumerate(pts):
            v=j/(count-int(not closed))
            if not closed and j==0:t=pts[1]-q
            elif not closed and j==count-1:t=q-pts[j-1]
            else:t=(pts[(j+1)%count]-q).normalized()+(q-pts[j-1]).normalized()
            t.normalize()
            if basis is None or abs(t.dot(basis))>.999:
                basis=Y if abs(t.y)<.9 else X
            U=(basis-t*basis.dot(t)).normalized()
            basis=U
            B=t.cross(U)
            radius=r(v) if callable(r) else r
            if isinstance(radius,(int,float)):radius=(radius,radius)
            row=[]
            for i in range(n):
                u=i/n;a=tau*u
                pt=q+U*(radius[0]*cos(a))+B*(radius[1]*sin(a))
                col=c(u,v) if callable(c) else c
                w=wind(u,v) if callable(wind) else wind
                row.append(self.point(pt,col,mat,w,ao(u,v) if callable(ao) else ao))
            if j:self.stitch(prev,row)
            else:first=row
            prev=row
        if closed:self.stitch(prev,first)
        elif cap:self.faces.extend((tuple(first[::-1]),tuple(prev)))

    def curve(self,ps,r,c,mat=MATTE,n=8,steps=4,**kw):
        self.tube(path(ps,steps,kw.get('closed',False)),r,c,mat,n,**kw)

    def hoop(self,p,s,r,c,mat=MATTE,n=24,m=8,R=I,wind=0,ao=1):
        p=V(p)
        if isinstance(s,(float,int)):s=(s,s)
        self.tube([p+R@V((s[0]*cos(tau*i/n),s[1]*sin(tau*i/n),0)) for i in range(n)],r,c,mat,m,True,R@Z,wind,ao)

    def box(self,p,s,b,c,mat=MATTE,R=I,n=3,ao=1,wind=0):
        """Beveled box by sweeping a rounded rectangle across a filleted profile."""
        p=V(p)
        x,y,z=[t/2 for t in s]
        b=min(b,x*.99,y*.99,z*.99)
        h=[]
        for j in range(n+1):
            a=pi*.5*(j/n-1)
            h.append((-z+b+b*sin(a),b*cos(a)))
        h+= [(-l,r) for l,r in reversed(h)]
        flip=R.determinant()<0
        for j,(k,r) in enumerate(h):
            row=[]
            for l,(sx,sy) in enumerate(((1,1),(-1,1),(-1,-1),(1,-1))):
                for i in range(n+1):
                    a=(l+i/n)*pi*.5
                    q=p+R@V(((x-b)*sx+max(.0001,r)*cos(a),(y-b)*sy+max(.0001,r)*sin(a),k))
                    v=(k/z+1)*.5
                    row.append(self.point(q,c(l/4,v) if callable(c) else c,mat,wind,ao(l/4,v) if callable(ao) else ao))
            if not j:self.faces.append(tuple(row if flip else row[::-1]))
            else:self.stitch(prev,row,True,flip)
            prev=row
        self.faces.append(tuple(prev[::-1] if flip else prev))

def smile_band(b, upper, lower, depth=.35, color='38132d'):
    """Sweep a painted mouth between two half contours, from midline to cheek."""
    def full(side):
        return path([(-x,y,z) for x,y,z in side[:0:-1]]+side,5)
    top,bottom=full(upper),full(lower)
    assert len(top)==len(bottom)
    prev=None
    for i in range(11):
        v=i/10
        row=[]
        for j,(a,d) in enumerate(zip(top,bottom)):
            p=a.lerp(d,v)
            p.y-=depth*sin(v*pi)*sin(j*pi/(len(top)-1))
            row.append(b.point(p,mix(color,'8b2540',.62*v*v),INK))
        if prev:b.stitch(prev,row,loop=False,rev=True)
        prev=row
    return top,bottom
