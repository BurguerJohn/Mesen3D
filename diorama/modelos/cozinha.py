"""A cozinha de Gina, com bancada de azulejos, fogão e louça esmaltada."""
from moveis import *
ENAMEL='f3ddac:13'
RANGE='264d5e:13'
COPPER='cf6534:2'
def pie(x,y,z):
    for r,h,col in [(3.54,.26,MILK),(3.32,.62,'bf5a22:7'),(2.92,.85,'9e2229:7')]:
        cyl('Torta',(x,y,z+h),r,.47,col,24,.19)
    hoop('Massa',(x,y,z+1.1),2.93,.47,'f19d43:7')
    for s in (-1,1):
        for i in (-1.93,-.71,.71,1.93):
            d=sqrt(2.68**2-i*i)
            rod('Trama',(x+.707*(i-d),y+s*.707*(i+d),z+1.27+.045*s),(x+.707*(i+d),y+s*.707*(i-d),z+1.27+.045*s),.27,'efae54:7',7)
def loaf(x,y,z,r=1):
    oval('Pão caseiro',(x,y,z+1.37*r),(4.4*r,2.41*r,1.98*r),'c87927:7',n=16)
    for i in range(3):
        u=(i-1)*1.86*r
        pts=[(x+u+.54*cos(j*pi/6)*r,y+cos(j*pi/6)*1.91*r,z+r*(1.76+1.67*sin(j*pi/6)-.18*(i-1)**2)) for j in range(7)]
        curl('Farinha',pts,.24*r,'ffe19c:7',8,1)
def plate(x,y,z,r=2.57,col=MILK):
    turn('Prato',(x,y,z),[(0,.59*r),(.16,.68*r),(.66,r),(.79,.98*r),(.73,.79*r),(.31,.58*r),(.31,.25*r)],col,24)
    hoop('Esmalte',(x,y,z+.78),.93*r,.087,BLUE,n=24,m=5)
def pot(x,y,z,r=3,d=3,col=BLUE):
    turn('Panela',(x,y,z),[(0,r*.68),(.32,r*.91),(.83,r),(d-.21,r),(d,r*1.05)],col,24)
    for i in (-1,1):
        hoop('Alça',(x+i*r,y,z+d*.78),r*.46,.24,BRASS,n=16,m=6)
    turn('Tampa',(x,y,z+d),[(0,r*1.07),(.27,r*1.11),(.46,r),(.83,r*.81),(.95,r*.39)],col,24)
    hoop('Borda',(x,y,z+d+.06),r*1.055,.14,BRASS)
    ball('Pega',(x,y,z+d+1.2),r*.27,BRASS)
def teapot(x,y,z,r=2.49):
    turn('Chaleira',(x,y,z),[(0,r*.7),(.52,r*.92),(1.35,r),(2.71,r*.89),(3.38,r*.72),(3.57,r*.57)],COPPER)
    hoop('Borda',(x,y,z+3.61),r*.61,.14,BRASS)
    curl('Bico',[(x-r*.73,y,z+.84),(x-r*1.29,y,z+1.31),(x-r*1.51,y,z+3.15),(x-r*1.76,y,z+3.43)],[.89,.78,.49,.57],COPPER,10)
    cyl('Tampa',(x,y,z+3.72),r*.57,.35,BRASS)
    ball('Pega',(x,y,z+4.26),.47,BLACK)
    pts=[(x+r*.88*cos(t*pi/12),y,z+2.43+4.07*sin(t*pi/12)) for t in range(13)]
    curl('Alça',pts,.27,IRON,9,1)
    curl('Madeira',pts[3:-3],.44,WALNUT,9,1)
def fruit(x,y,z,r,c):
    turn('Maçã',(x,y,z),[(r*dz,r*b) for dz,b in [(0,.33),(.23,.63),(.78,.95),(1.18,1),(1.65,.81),(1.78,.48),(1.58,.11)]],c,12)
    rod('Talo',(x,y,z+r*1.58),(x+.21*r,y,z+r*2.07),.122,WALNUT,6,.081)
    oval('Folha',(x+.49*r,y,z+1.88*r),(.41*r,.21*r,.09*r),'578d3b:8',(-33,-19,24),9,5)
def basket(x,y,z):
    local('Cesto de maçãs',x,y,z,-14)
    turn('Fundo da cesta',(0,0,0),[(0,4.83),(.47,5.28),(6,6.65),(7.8,6.7)],'926535:7',20)
    for j in range(8):
        pts=[]
        for i in range(41):
            a=2*pi*i/40
            r=5.31+min(j,6)*.232+.24*cos(i*pi+j*pi)
            pts.append((r*cos(a),r*sin(a),j*.93+.66))
        curl('Vime',pts,.47,'d48e44:7' if j%3 else 'ad6732:7',7,1)
    for i in range(20):
        a=pi*.1*i
        rod('Trama',(5.3*cos(a),5.3*sin(a),.3),(6.89*cos(a),6.89*sin(a),7.5),.28,'d99848:7',7)
    hoop('Aro',(0,0,7.52),6.69,.66,'d7994f:7',n=32)
    curl('Alça',[(6.47*cos(pi*j/16),1.93*sin(pi*j/16),7.18+7.52*sin(pi*j/16)) for j in range(17)],.42,'b16b2e:7',7,1)
    for i in range(7):
        a=2*pi*i/7
        fruit(cos(a)*4.41,sin(a)*4.41,7.12,1.94,['ab1723:3','dc4122:3','ff9d1e:3','bc1428:3'][i%4])
    for i in range(3):
        a=2*pi*i/3
        fruit(cos(a)*2.03,sin(a)*2.03,8.67,2.01,['ec2a26:3','b91028:3','e68a20:3'][i])
def fridge():
    local('Geladeira de época',55.83,69.88)
    for i in (-1,1):
        for j in (-1,1):cyl('Pé',(i*5.63,j*7.87,.89),.94,1.79,IRON)
    box('Gabinete',(0,1.24,18.19),(15.56,19.93,34.24),'ddd1ad:13',1.91,seg=5)
    for z,h in [(11.52,20.14),(28.31,12.75)]:
        box('Junta',(0,-9,z),(15.28,1.73,h),IRON,.75,seg=3)
        box('Porta',(0,-9.91,z),(15.56,3.89,h-.45),ENAMEL,1.68,seg=5)
        for j in (-.27,.27):
            box('Dobradiça',(7.69,-9.11,z+j*h),(1.06,2.97,1.36),BRASS,.37)
        for i in (-1,1):ball('Rebite',(-5.2+i*1.67,-11.89,z+h*.19),.43,BRONZE)
        curl('Maçaneta',[(-6.86,-11.77,z+h*.19),(-6.17,-12.61,z+h*.19),(-4.28,-12.68,z+h*.19),(-3.51,-11.77,z+h*.19)],.39,BRASS,10)
    oval('Emblema',(3.84,-11.94,31.7),(1.63,.19,1.07),TEAL)
    star('Brilho',(3.84,-12.18,31.7),.9,BRASS)
    for j in range(3):
        box('Veneziana',(0,-11.85,4.86+j*.86),(8.28,.18,.36),BRONZE,.14)
    for i in range(2):
        jug(-3.29+6.2*i,2,35.36,BLUE if i else MILK,2.12,4.81+i*1.38)
def basin():
    local('Pia e torneira',72.33,70.14)
    storage(0,.7,0,16.23,20.67,17.46,2,1)
    box('Pedra',(0,.25,18.36),(16.68,22.16,1.92),LIME,.37)
    box('Cuba',(0,-1.21,19.39),(14.35,14.17,.72),IRON,.35,seg=3)
    box('Esmalte',(0,-1.19,19.69),(12.29,11.89,.25),'708795:13',.12)
    cyl('Ralo',(0,.31,19.86),1.22,.11,IRON,16)
    for i in (-1,1):
        box('Borda',(i*6.97,-1.21,19.82),(.81,14.13,1.06),MILK,.36)
        box('Borda',(0,-1.21+i*6.81,19.82),(14.31,.82,1.06),MILK,.36)
        cyl('Registro',(i*3.07,7.29,20.76),.74,2.61,BRASS)
        box('Manípulo',(i*3.07,7.29,22.14),(2.66,.66,.7),CLAY if i<0 else BLUE,.2,(0,0,i*19))
    cyl('Base da torneira',(0,7.18,20.61),1.34,2.35,BRASS)
    curl('Torneira',[(0,7.18,20.41),(0,7.21,26.31),(0,6.27,27.93),(0,4.13,28.38),(0,1.43,27.77),(0,1.05,25.37)],.64,BRASS,12)
    cyl('Bico',(0,1.03,25.44),.86,.94,BRONZE)
    for i in range(2):plate(-1.84,-1.71,19.84+i*.56,3.69)
def stove():
    local('Fogão a lenha',103.64,70.11)
    box('Fogão',(0,.44,9.53),(16.15,21.21,18.86),RANGE,.9,seg=4)
    box('Chapa',(0,.22,18.98),(16.44,21.99,1.16),ENAMEL,.48)
    box('Portinhola',(0,-10.31,7.91),(13.81,1.44,11.83),BRONZE,.67)
    box('Vidro de forno',(0,-11.03,7.94),(12.77,1.41,10.86),IRON,.64)
    box('Câmara',(0,-11.76,7.26),(10.43,.46,6.07),BLACK,.21)
    for z in [5.48,6.68,7.88]:
        box('Grelha',(0,-12.03,z),(8.92,.29,.27),BRONZE,.12)
    rod('Trinco',(-5.43,-12.74,12.16),(5.43,-12.74,12.16),.5,BRASS,10)
    for x in (-5.36,5.36):ball('Pino',(x,-12.27,12.16),.71,BRASS)
    for x in (-5.23,-1.79,1.79,5.23):
        cyl('Ajuste',(x,-10.34,16.64),1.07,1.82,BRASS,16,.15,(90,0,0))
        box('Botão',(x,-11.29,16.64),(.7,.45,1.46),WALNUT,.22,(0,x*11,0))
    for x in (-3.83,3.83):
        for y in (-4.49,4.49):
            cyl('Boca',(x,y,19.72),2.81,.53,IRON,18)
            for dx,dy in [(1,0),(0,1)]:
                rod('Grade',(x-3.14*dx,y-3.14*dy,20.04),(x+3.14*dx,y+3.14*dy,20.04),.18,BLACK)
            hoop('Coroinha',(x,y,20.07),2.21,.27,IRON,n=16)
    teapot(3.74,-4.42,20.31,2.35)
    pot(-3.73,4.62,20.31,3.18,3.4,CLAY)
def wall_unit():
    local('Prateleiras de temperos',75,61)
    for j in range(4):
        for i in range(7):
            x=-10.4+i*4.65;z=20.71+j*4.18
            box('Azulejo',(x,-1.03,z),(4.56,.54,4.08),['98c5bb:3','d9e7cd:3'][(j+i)%2],.18)
            if (i-j)%4==0:star('Flor de azulejo',(x,-1.38,z),1.06,BLUE)
    for j,z in enumerate([34.26,45.14]):
        box('Prateleira',(3.33,-4.66,z),(29.83,8.33,1.36),HONEY,.3)
        for x in [-9.76,16.8]:
            box('Montante',(x,-1.75,z+3.76),(1.67,1.72,16.47),WALNUT,.28)
            beam('Mão francesa',(x,-1.46,z-5.14),(x,-7.87,z-.51),1.26,1.22,OAK,.21)
    for k in range(4):plate(-6.21,-5,34.98+.68*k,3.34)
    jug(1.58,-5.43,34.97,CLAY)
    for i,col in enumerate(['357b5e:3','944334:3','235576:3','5a9347:3']):
        bottle(6.38+i*2.87,-5.93,34.95,col,1.19,[6.21,5.66,6.61,6.25][i])
    for i,c in enumerate([BLUE,CLAY,'427f69:3',MILK,BLUE]):
        r=2.16
        cyl('Pote',(-7.76+i*5.21,-5.94,49.07),r,6.43,c,16,.28)
        cyl('Tampa',(-7.76+i*5.21,-5.94,52.54),r+.16,.8,CORK,16,.25)
        ball('Pega',(-7.76+i*5.21,-5.94,53.28),.57,BRASS)
    rod('Suporte de tachos',(-7.32,-3.19,31.67),(15.71,-3.19,31.67),.33,BRASS)
    for i,x in enumerate([3.64,10.52]):
        r=2.62+i*.58
        hoop('Gancho',(x,-3.25,31.51),.73,.17,BRASS,(0,90,0),14,6)
        rod('Cabo',(x,-3.82,31.11),(x,-3.84,26.31),.42,IRON)
        cyl('Frigideira',(x,-3.79,24.85),r,1.62,IRON if i else COPPER,24,.29,(90,0,0))
        hoop('Borda',(x,-4.58,24.85),r-.2,.22,BRONZE,(90,0,0))
def kitchen():
    section('03 • Cozinha / gabinete e louça')
    window(False)
    wall_unit()
    local('Temperos e corte',88.05,70.1)
    storage(0,.22,0,15.65,21.23,18.34,2,2)
    box('Bancada',(0,0,19.13),(15.94,21.91,.95),LIME,.32)
    box('Tábua',(0,-2.97,19.91),(11.7,9.38,.67),HONEY,.26,(0,0,-9))
    loaf(0,-2.97,20.36)
    jug(4.43,6.78,19.62,'518a7d:3',1.86,4.21)
    local('Despensa',119.46,70.29)
    storage(0,0,0,15.29,21.13,18.35,2,1)
    chest(0,.85,19.06,13)
    fridge()
    basin()
    stove()
    basket(119.66,89.43,0)
    local('Loureiro',40.93,74.36)
    planter(0,0,0,6.61,54,True)

