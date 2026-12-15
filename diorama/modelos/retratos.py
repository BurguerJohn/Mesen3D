"""Traços de nanquim desenhados em coordenadas da superfície do rosto.
Sem texturas, imagens frontais ou peças viradas para a câmera.
"""
from atelier import *

NANQUIM='1a1320:15'
SEPIA='50202a:15'
CORAL='b04c3c:15'
MARFIM='fff8e4:16'
PELE='ffcfb0:10'
LUZ='ffefd8:16'

def spline(pts,n=4):
    """Catmull-Rom para caminhos com pontos de controle e larguras variáveis."""
    q=[V(p) for p in pts]
    result=[]
    for j in range(len(q)-1):
        a,b,c,d=q[max(j-1,0)],q[j],q[j+1],q[min(j+2,len(q)-1)]
        for i in range(n):
            t=i/n
            result.append(b+((c-a)*t+(a*2-b*5+c*4-d)*t*t+(-a+b*3-c*3+d)*t**3)*.5)
    return result+[q[-1]]

class Paper:
    """Desenho vetorial sobre um volume paramétrico curvo."""
    def __init__(self,project):
        self.project=project
    def line(self,name,points,w,c=NANQUIM,h=.095,steps=5):
        v=[];faces=[]
        if isinstance(w,(float,int)):w=[w]*len(points)
        path=spline([(x,z,u) for (x,z),u in zip(points,w)],steps)
        for i,(x,z,r) in enumerate(path):
            a=path[min(i+1,len(path)-1)]-path[max(0,i-1)]
            size=max(.003,r)/max(.0001,sqrt(a.x*a.x+a.y*a.y))
            for side in (1,-1):
                v.append(self.project(x-a.y*side*size,z+a.x*side*size,h))
            if i:faces.append((2*i-2,2*i-1,2*i+1,2*i))
        return mesh(name,v,faces,c,True)
    def fill(self,name,poly,c,h=.05,steps=5,center=None):
        q=[V(p) for p in poly]
        p=center or sum(q,V((0,0)))/len(q)
        # Subdivide both the border and its radial fan to follow the cheeks.
        edge=[]
        for i,x in enumerate(q):
            y=q[(i+1)%len(q)]
            m=max(1,round(1.9*(x-y).length))
            edge.extend(x.lerp(y,j/m) for j in range(m))
        v=[self.project(*p,h)];faces=[]
        n=len(edge)
        for i in range(steps):
            for j,pt in enumerate(edge):
                x,z=V(p).lerp(pt,(i+1)/steps)
                v.append(self.project(x,z,h))
                a=i*n+1+j;b=i*n+1+(j+1)%n
                faces.append((a,b,0) if i==0 else (a,b,b-n,a-n))
        return mesh(name,v,faces,c,True)
    def spot(self,name,x,z,dx,dz,c,h,n=22,tilt=0):
        return self.fill(name,[(x+dx*cos(2*pi*i/n)+tilt*sin(2*pi*i/n),z+dz*sin(2*pi*i/n)) for i in range(n)],c,h,3)

def face_shape(mom):
    # Moving the centre forward at the jaw preserves the small angular chin
    # in three-quarter and side views. Forehead is flatter than the temples.
    rows=[(20.94,-3.87,1.01,1.77),(21.18,-2.51,2.04,3.55),
          (21.73,-1.64,3.52,4.82),(22.93,-.95,5.12,5.65),
          (24.11,-.42,6.22,6.26),(25.74,-.12,7.03,6.81),
          (26.67,.03,7.25,7.02),(28.41,.14,7.37,7.04),
          (30.34,.28,7.54,7.17),(32.22,.53,7.04,6.83),
          (33.73,.51,5.54,5.11),(34.79,.52,3.4,3.24),(35.32,.6,.65,.6)]
    if mom:
        rows=[(z-.161*max(0,25.8-z),y-.092*max(0,24-z),a+.122*max(0,min(1,(26-z)/2.1)),
               b+.046*max(0,24-z)) for z,y,a,b in rows]
    else:
        # Planes of the cheek, the slight concavity below the lower lip
        # and the cut of the jaw continue around to the profile.
        rows=[(20.98,-4.28,.66,1.68),(21.19,-3.44,1.74,2.96),
              (21.57,-2.39,2.71,4.31),(22.28,-1.62,4.25,5.07),
              (22.91,-1.04,5.06,5.54),(23.67,-.76,5.79,5.96),
              (24.45,-.34,6.41,6.47),(25.59,-.08,6.91,6.81),
              (26.48,.04,7.12,6.88),(27.5,.12,7.18,6.89),
              (28.72,.19,7.27,7.1),(30.21,.26,7.36,7.17),
              (32.4,.38,6.98,6.74),(33.73,.51,5.54,5.11),
              (34.79,.52,3.4,3.24),(35.32,.6,.65,.6)]
    exponent=2.18 if not mom else 2.219
    def sp(t):return math.copysign(abs(t)**(2/exponent),t)
    rings=[[(rx*sp(cos(2*pi*i/80)),y+ry*sp(sin(2*pi*i/80)),z) for i in range(80)] for z,y,rx,ry in rows]
    finish('Rosto • queixo e maçãs',ringmesh('Retrato',rings),(0,0,0),PELE)
    def surface(x,z,h=0):
        for lo,hi in zip(rows,rows[1:]):
            if z<=hi[0]:break
        t=(z-lo[0])/(hi[0]-lo[0])
        cy,a,b=[lo[i]+(hi[i]-lo[i])*t for i in (1,2,3)]
        return (x,cy-b*max(.002,1-abs(x/a)**exponent)**(1/exponent)-h,z)
    return surface

def ear_shell(s,mom):
    # The opening faces slightly outwards. All ink is on the inner
    # surface of this shell, including in a true side view.
    theta=radians(43 if not mom else 39)
    x0,y0=(7.43,-.64) if not mom else (7.7,-.77)
    def local(u,v,z):
        return (s*(x0+u*cos(theta)+v*sin(theta)),y0+u*sin(theta)-v*cos(theta),z)
    spec=[(24.04,-.75,.13,.52,.39),(24.35,-.55,.19,1.16,.59),
          (24.89,-.21,.16,1.47,.76),(25.6,.06,.18,1.62,.86),
          (26.63,.26,.12,1.77,.93),(27.55,.35,.10,1.67,.92),
          (28.24,.42,.07,1.36,.86),(28.56,.43,.06,1.07,.56),
          (28.72,.52,.04,.62,.38),(28.78,.6,.01,.24,.14)]
    rings=[]
    for z,u,v,w,b in spec:
        row=[]
        for i in range(32):
            t=s*pi*i/16
            row.append(local(u+w*sin(t),v+b*cos(t),z))
        rings.append(row)
    finish('Orelha • pavilhão',ringmesh('Cartilagem',rings),(0,0,0),PELE)
    def at(x,z,h=.0):
        for l,r in zip(spec,spec[1:]):
            if z<=r[0]:break
        t=(z-l[0])/(r[0]-l[0])
        u,v,w,b=[l[i]+(r[i]-l[i])*t for i in range(1,5)]
        return local(x,v+b*sqrt(max(.003,1-((x-u)/w)**2))+h,z)
    d=Paper(at)
    d.fill('Concha • sombra',[(-1.15,26.64),(-.28,27.82),(.72,28.04),(1.38,27.5),(1.43,26.8),(.72,25.86),(-.42,24.95),(-.91,25.4)],'d47758:10',.05)
    d.line('Hélice',[(-1.21,26.17),(-.86,27.26),(.19,27.98),(1,27.93),(1.47,27.21),(1.38,26.57),(.93,26.11)],
           [.017,.126,.099,.091,.115,.058,.011],'331522:15',.114)
    d.line('Hélice • luz',[(-.49,27.72),(.49,28.29),(1.22,28.07),(1.63,27.45)],[.012,.088,.059,.01],LUZ,.084)
    d.fill('Concha • cavidade',[(-1.16,26.46),(-.09,26.77),(.48,26.5),(-.23,26.24),(-.07,25.86),(-.52,25.23),(-.86,25.63)],'8e4135:15',.089)
    d.line('Anti-hélice',[(.66,26.7),(-.17,26.73),(-.81,26.36),(-.15,25.91),(-.63,25.21)],[.01,.09,.169,.124,.02],SEPIA,.138)
    d.line('Lóbulo',[(1.01,25.69),(.36,25.22),(-.32,24.91)],[.008,.056,.01],CORAL,.085)
    if mom:
        x,y,z=at(-.35,24.66,.13)
        ball('Brinco • engaste',(x,y,z),.391,BRASS)
        ball('Brinco • ouro',(x+.152*s,y-.18,z+.036),.235,GOLD)
        rod('Haste',(x,y,z-.076),(x+.144*s,y-.106,23.948),.115,BRASS,12)
        oval('Brinco • pérola',(x+.153*s,y-.178,23.652),(.503,.46,.636),'ffecd9:3',n=20,m=12)
        oval('Brinco • luz',(x+.103*s,y-.569,23.852),(.167,.094,.157),MARFIM)

def eyes(r,d,s,mom=False):
    if mom:
        upper=[(1.36,26.662),(2.25,27.978),(3.46,28.777),(4.764,28.658),(5.738,27.537)]
        lower=[(1.36,26.662),(2.418,25.921),(3.633,25.846),(4.888,26.182),(5.738,27.537)]
        brow=[(1.226,29.73),(2.642,30.259),(4.022,30.161),(5.495,29.472)]
        base=d.project
        def cornea(x,z,h):
            u=min(1,max(0,(x-1.38)/4.356))
            t=min(1,max(0,(z-25.79)/3.146))
            return base(x,z,h+.199*sin(pi*u)**.763*sin(pi*t)**.743)
        d=Paper(cornea)
    else:
        # The inner lid sits lower than the outer corner. The cornea
        # gently wraps the temple, so the iris has depth from the side.
        upper=[(1.04,27.08),(2.31,27.91),(3.79,28.58),(5.04,28.86),(5.59,28.89)]
        lower=[(1.04,27.08),(1.51,26.26),(2.14,25.99),(4.65,25.94),(5.16,26.25),(5.59,28.89)]
        brow=[(.49,27.39),(1.53,28.13),(3.06,29.17),(4.69,29.61),(5.94,29.61)]
        base=d.project
        def arc(x,z,h):
            a=min(1,max(0,(x-1.05)/4.54))
            b=min(1,max(0,(z-25.9)/3.04))
            return base(x,z,h+.263*sin(pi*a)**.83*sin(pi*b)**.75)
        d=Paper(arc)
    r.use(3)
    d.fill('Branco do olho',spline(upper,4)+spline(lower,3)[-2:0:-1],MARFIM,.052)
    if mom:
        d.fill('Pálpebra • sombra',[(1.58,26.938),(2.43,28.088),(3.52,28.758),(4.51,28.693),
               (5.678,27.734),(4.594,28.311),(3.44,28.431),(2.512,27.895)],'ceb9ab:15',.077,3,(3.91,28.524))
        iris=[(2.281,27.91),(2.766,28.384),(3.529,28.721),(4.01,28.458),(4.179,27.491),
              (4.017,26.648),(3.595,26.097),(2.964,25.99),(2.453,26.308),(2.209,26.963)]
        d.fill('Olho • contorno',iris,NANQUIM,.104)
        d.spot('Olho • âmbar',3.218,27.174,.803,1.023,'81402a:15',.135,26,.051)
        d.fill('Olho • cor de mel',[(2.498,27.116),(2.887,26.847),(3.509,26.871),(3.92,27.116),
                 (3.68,26.548),(3.392,26.275),(2.98,26.279),(2.684,26.575)],'c47a2e:15',.162)
        d.spot('Pupila',3.212,27.577,.527,.813,'18101e:15',.186,22,.06)
        d.spot('Luz • janela',3.17-s*.287,27.851,.178,.236,MARFIM,.21,21,-.043)
        d.spot('Luz • reflexo',3.211+s*.254,26.575,.094,.077,'ffe7b5:16',.204,13)
        d.line('Cílios superiores',upper,[.023,.144,.202,.258,.18],NANQUIM,.244)
        d.line('Pálpebra',lower,[.015,.066,.074,.081,.194],NANQUIM,.107)
        d.line('Canto',[(4.623,28.649),(5.611,27.944),(6.132,28.066)],[.029,.174,.004],NANQUIM,.235)
        for j in range(3):
            x=4.328+j*.426;z=28.702-j*.203
            d.line('Cílio',[(x,z),(x+.445,z+.378-.09*j),(x+.546+.136*j,z+.788-.116*j)],[.118,.061,.006],NANQUIM,.234)
        d.line('Sobrancelha',brow,[.046,.201,.156,.017],'412820:15',.16)
        d.line('Arco',[(1.639,28.317),(2.734,29.099),(3.859,29.213)],[.013,.05,.008],SEPIA,.127)
        d.line('Vinco',[(4.153,25.696),(4.907,25.773),(5.455,26.026)],[.009,.05,.004],'92402d:15',.091)
        d=Paper(base)
    else:
        # Straight cut under the top eyelid and a pool of blue at the
        # bottom, without a circular pupil climbing above the lash line.
        d.fill('Olho • sombra da pálpebra',[(1.13,27.11),(2.59,28.01),(3.93,28.55),(5.48,28.78),
              (5.39,28.39),(4.03,28.24),(2.44,27.72)],'b3aeac:15',.081,3,(3.62,28.22))
        iris=[(2.18,27.88),(2.99,28.25),(3.61,28.48),(3.86,28.11),(3.91,27.5),
              (3.8,26.81),(3.54,26.33),(3.16,26.1),(2.77,26.15),(2.42,26.42),(2.23,26.81),(2.12,27.32)]
        # Set the iris a fraction proud of the sclera at the outer plane.
        d=Paper(lambda x,z,h:arc(x+.097,z,h+.042))
        d.fill('Íris • contorno',iris,'181628:15',.113)
        d.spot('Íris • azul',3.03,27.13,.704,.878,'255173:15',.148,22,.073)
        d.fill('Íris • azul claro',[(2.37,27.02),(2.84,26.74),(3.39,26.84),(3.65,27.01),
               (3.48,26.56),(3.15,26.28),(2.78,26.33),(2.51,26.57)],'4fa7bf:15',.179,3)
        d.spot('Pupila',3.018,27.53,.491,.784,'110f1a:15',.185,24,.044)
        d.spot('Reflexo • janela',2.997-.267*s,27.71,.169,.192,MARFIM,.211,16,-.034)
        d.spot('Reflexo • íris',3.085+.201*s,26.59,.08,.059,'c7f4f4:16',.215,12)
        d=Paper(arc)
        d.line('Pálpebra',lower,[.035,.059,.049,.083,.133,.105],NANQUIM,.117)
        d.line('Olhar',upper,[.137,.165,.173,.185,.082],NANQUIM,.251)
        d.line('Canto',[(4.28,28.66),(5.36,28.88),(6.01,28.91)],[.044,.117,.009],NANQUIM,.217)
        d.line('Supercílio',brow,[.059,.318,.342,.274,.022],NANQUIM,.136)
        d.line('Sobrancelha ruiva',brow,[.008,.211,.217,.149,.008],'9b3524:15',.165)
        d.line('Testa',[(.24,27.78),(.54,28.29),(.94,28.67)],[.007,.041,.005],SEPIA)
        d.line('Vinco',[(3.39,25.68),(4.29,25.53),(5.11,25.53)],[.007,.071,.007],SEPIA)
        d=Paper(base)
    r.use(15)
    start=len(G.parts[G.room])
    d.line('Sonho',[(1.23,26.67),(2.81,26.12),(4.51,26.27),(5.57,26.91)],[.025,.162,.141,.016])
    d.line('Sobrancelha • repouso',[(1.24,28.58),(2.69,29.34),(4.11,29.44),(5.46,29.18)],[.038,.178,.161,.011],SEPIA if mom else '982925:15')
    for ob in G.parts[G.room][start:]:ob.hide_render=True
    r.use(2)

def face(r,mom=False):
    r.use(2)
    surface=face_shape(mom)
    for sign in (-1,1):
        d=Paper(lambda x,z,h:surface(x*sign,z,h))
        ear_shell(sign,mom)
        eyes(r,d,sign,mom)
        if not mom:
            d.fill('Maçã • tom coral',[(3.01,25.43),(4.57,25.62),(5.97,25.53),(5.7,24.82),(4.65,24.61),(3.12,25.08)],'fcb794:10',.032)
        else:
            d.fill('Sardas • pêssego',[(2.877,25.296),(4.007,25.461),(5.653,25.487),(6.076,25.075),
                     (5.343,24.49),(4.243,24.574),(3.105,24.963)],'ffb391:10',.039)
            d.line('Sorriso • maçã',[(1.914,23.978),(2.063,23.765),(2.116,23.594)],[.002,.034,.004],'c96e4c:15',.057)
        for j in range(3):
            x=3.84+j*.57
            d.line('Hachura da face',[(x+.51,25.25+.06*j),(x,24.68+j*.04)],[.053,.016],SEPIA if j==0 and not mom else CORAL,.083,3)
        d.line('Luz na face',[(3.6,25.3),(4.39,25.37),(5.57,25.37)],[.007,.108,.023],LUZ,.051)
    d=Paper(surface)
    # Straight bridge and upturned tip with a pen stroke under one side.
    tip=(0,-8.29 if not mom else -7.93,25.48)
    nas=[surface(0,27.3,-.08),surface(-.76,25.17,-.15),surface(.06,24.66,-.13),surface(.71,25.11,-.14),tip]
    mesh('Nariz',nas,[(0,1,4),(4,3,0),(1,2,4),(4,2,3)],PELE)
    curl('Nariz • sombra',[(-.16,-7.22,24.84),(-.1,-7.64,25.04),tip,(.24,-7.67,25.21)],[.021,.089,.063,.006],SEPIA,7,2)
    if not mom:
        mesh('Nariz • retorno',[tip,surface(.08,24.71,.027),surface(.54,25.1,.03)],[(0,1,2)],'b36656:15')
        d.line('Filtrum',[(-.56,24.98),(-.4,24.87),(-.29,24.81)],[.008,.048,.004],SEPIA,.042)
    mouth=(62 if mom else 59)-r.id
    r.use(mouth)
    if mom:
        d.fill('Lábio • tom',[(-1.312,23.503),(-.419,23.599),(.092,23.519),(.524,23.613),
               (1.438,23.579),(.723,23.159),(-.084,22.976),(-.706,23.135)],'d97860:10',.045,3)
        d.line('Sorriso',[(-1.809,23.812),(-.872,23.425),(.22,23.381),(1.137,23.549),(1.766,23.932)],
               [.006,.119,.089,.088,.007],SEPIA,.106)
        d.line('Lábio • reflexo',[(-.507,23.16),(-.11,23.128),(.295,23.208)],[.009,.061,.007],LUZ,.088)
        d.line('Vinco do lábio',[(-.596,22.889),(.026,22.803),(.396,22.911)],[.007,.059,.004],CORAL,.085)
    else:
        d.line('Meio sorriso',[(-1.544,23.57),(-.684,23.639),(.52,23.56),(1.237,23.72),(1.723,24.006)],[.012,.11,.098,.078,.012])
        d.line('Queixo',[(-.54,23.01),(.04,22.949),(.475,22.984)],[.012,.069,.008],SEPIA)
    r.use(mouth+1)
    start=len(G.parts[G.room])
    if mom:
        d.fill('Boca aberta',[(-1.555,24.051),(-.75,23.979),(.532,23.952),(1.52,24.141),(.982,23.067),(.079,22.673),(-.763,22.97)],NANQUIM)
        d.line('Dentes',[(-1.131,23.951),(.047,23.783),(1.157,23.942)],[.016,.11,.021],MARFIM,.085)
        d.spot('Língua',.035,23.123,.709,.297,'d96656:15',.109)
    else:
        d.fill('Bocejo',[(-1.64,23.14),(-1.44,23.93),(-.94,24.41),(.14,24.55),(1.07,24.43),(1.54,23.91),
                 (1.7,23.06),(1.39,22.55),(.51,22.39),(-.61,22.39),(-1.46,22.54)],NANQUIM)
        d.line('Dentes',[(-1.22,23.9),(-.69,24.18),(.35,24.27),(1.21,23.96)],[.071,.16,.15,.059],MARFIM,.106)
        d.spot('Língua',.04,22.91,1.23,.404,'d76965:15',.108)
        d.line('Luz',[(-1.76,23.89),(-1.41,24.38),(-.98,24.54)],[.004,.065,.021],SEPIA)
    for ob in G.parts[G.room][start:]:ob.hide_render=True
    r.use(2)
