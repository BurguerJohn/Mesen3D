"""Mobiliário e tecidos. Todas as medidas locais partem do piso de colisão."""
from objetos import *

def local(name,x,y,z=0,yaw=0):return group(name,P(x,y,z),yaw)
def pleat(side,left,z0,h,closed=False):
    # Sill-height pleated fabric, gathered around a brass tieback in the open pose.
    n=32;m=16
    first=len(G.parts[G.room])
    G.bone=(49 if closed else 47)+(1 if side>0 else 0)
    def sample(u,t,lift=0):
        # t=0 rod, t=1 hem
        f=math.exp(-((t-.63)/.245)**2)
        W=left+.39 if closed else (13-8.78*f)
        a=side*(left+(0 if closed else 2.8*t*(1-t)*4*f)-u*W)
        b=-4.05-(2.06 if closed else 0)-.73*t-(.95-.43*f)*cos(8*pi*u+t*(u-.5))-.24*sin(4*pi*u)+lift
        c=z0+h*(1-t)+(.25-.42*cos(8*pi*u))*(.2+.8*t)+t*t*(1.31*u-.78*sin(pi*u))
        return V((a,b,c))
    v=[sample(i/n,j/m) for j in range(m+1) for i in range(n+1)]
    q=[((j*(n+1)+i),(j*(n+1)+i+1),((j+1)*(n+1)+i+1),((j+1)*(n+1)+i)) for j in range(m) for i in range(n)]
    mesh('Cortina • pregas',v,q,'327f7b:4' if not closed else '29726d:4',True)
    for u in (.03,.964):curl('Galão',[sample(u,j/m,-.11) for j in range(m+1)],.195,CREAM,7,1)
    for t,r,c in [(.91,.185,CREAM),(.949,.19,'ebac51:4'),(.995,.136,CREAM),(.053,.16,'ebac51:4')]:
        curl('Bainha',[sample(i/n,t,-.09) for i in range(n+1)],r,c,7,1)
    if not closed:
        a=sample(.5,.63)
        for dz in [-.36,.23]:oval('Abraçadeira de cortina',pos(a,0,0,dz),(2.81,1.67,.52),BRASS)
        a=pos(a,0,-1.66,-.49)
        curl('Cordão',[a,pos(a,-side*.9,-.3,-1),pos(a,-side*.97,-.73,-3.35)],.19,GOLD)
        turn('Borla de seda',pos(a,-side*.97,-.73,-5.1),[(0,.81),(.23,.82),(1.59,.32),(1.85,.38)],'ffc760:4',10)
    else:
        for ob in G.parts[G.room][first:]:
            ob.hide_render=True
    G.bone=0
def window(large):
    w=34 if large else 16
    h=34 if large else 27
    z=18.6 if large else 23.9
    x=136 if large else 103
    local('Janela • manhã',x,76 if large else 61)
    box('Marco externo',(0,-.9,z+h/2),(w+5,1.88,h+3.73),OAK,.39)
    box('Rebaixo',(0,-1.96,z+h/2),(w+1.65,.64,h+1.95),WALNUT,.22)
    for i in (-1,1):
        for j,col in enumerate(['fff29c:5','fffac9:5','b3e7fb:5']):
            box('Vidro iluminado',(i*w*.25,-2.36,z+(j+.5)*h/3),(w*.5,.32,h/3),col,.15)
    for i in (-1,0,1):
        box('Caixilho',(i*w*.5,-2.83,z+h/2),(1.17 if i==0 else 1.65,.99,h+2.24),HONEY,.18)
    for i in range(4):
        box('Travessa',(0,-2.79,z+h*i/3),(w+1.48,1.3,.95 if i in (1,2) else 1.88),HONEY,.18)
    sill=10.84 if large else 6.9
    box('Peitoril',(0,-sill*.5,z-.7),(w+7,sill,1.32),WALNUT,.33)
    box('Borda envernizada',(0,-sill*.5,z-.11),(w+7.5,sill+.28,.71),HONEY,.3)
    if large:
        rod('Varão',(-25.43,-4.06,z+h+2.83),(25.43,-4.06,z+h+2.83),.58,BRASS,14)
        for side in (-1,1):
            ball('Ponteira',(side*25.68,-4.06,z+h+2.83),1.15,BRASS)
            for i in range(7):
                hoop('Argola',(side*(22.35-i*2.1),-4.07,z+h+2.35),1.07,.18,BRASS,(0,90,0),14,6)
            pleat(side,22.47,z-1.6,h+5.36)
            pleat(side,22.47,z-1.6,h+5.36,True)
        for i in (-1,1):planter(i*5.14,-9.05,z+.23,2.15,11,flowers=True)
    else:
        for i in range(9):
            x=(i-4)*2.06
            box('Sanefa',(x,-4.1,z+h-1.33),(2.12,1,5.29),['bd4c3f:4','ffdeb0:4'][i%2],.39)
            oval('Bico',(x,-4.14,z+h-3.69),(1.07,.55,1.23),['bd4c3f:4','ffdeb0:4'][i%2],n=10)
        planter(0,-4.68,z+.23,2.24,9,flowers=True)

def lantern(x,y,z,free=False):
    if not free:
        box('Placa de apoio',(x,y+2.7,z+2),(4,1.55,8),WALNUT,.67)
        curl('Braço',[(x,y+2,z+.57),(x,y-1.6,z+.09),(x,y-2,z+2)],.56,BRONZE)
        y-=2
        z+=1.6
    turn('Base da lamparina',(x,y,z),[(0,2.1),(.28,2.34),(.59,2.12),(.96,1.78),(1.69,1.92),(2.42,1.23),(2.6,1.6)],BRASS)
    turn('Chaminé de vidro',(x,y,z+2.61),[(0,1.19),(.89,1.76),(2.16,1.82),(3.84,1.21),(4.81,.86),(6,1.05)],'ffcf71:14')
    for a in (-1,1):
        curl('Alça',[(x+a*1.54,y,z+1.73),(x+a*2.51,y,z+3.47),(x+a*2.43,y,z+6.48),(x+a*1.12,y,z+7.43)],.22,IRON,7)
    for dz,rr in [(2.61,1.54),(8.47,1.29)]:hoop('Rosca',(x,y,z+dz),rr,.2,BRASS)
    if not free:
        turn('Chapéu',(x,y,z+8.41),[(0,2.69),(.47,2.71),(1.27,1.5),(1.51,.95),(2.1,.76)],PINE)
        ball('Pomo',(x,y,z+10.68),.52,BRASS)
def chair(x,y,yaw=0,red=False):
    local('Cadeira de encosto',x,y,0,yaw)
    for i in [-1,1]:
        for j in [-1,1]:
            spool(i*5.87,j*5.47,.07,10.92,1.26)
        beam('Travessa',(i*5.85,-5.42,3.55),(i*5.85,5.42,3.84),.95,.98,HONEY)
        beam('Espaldar',(i*6.07,5.52,10.2),(i*6.07,6.84,24),1.54,1.62,OAK,.24)
        ball('Pomo',(i*6.07,6.84,24.13),1.06,HONEY)
    for i in [-1,0,1]:
        beam('Ripa',(i*3.13,5.54,12.5),(i*3.13,6.83,23.22),1.67,1,HONEY,.26)
    curl('Encosto',[(-6.55,6.63,22.85),(-3.4,6.78,24.14),(0,6.88,24.63),(3.4,6.78,24.14),(6.55,6.63,22.85)],1.48,OAK,9,2,.72)
    box('Assento',(0,0,11.4),(14.8,14.2,2.14),HONEY,.76,seg=3)
    box('Almofada',(0,-.61,12.88),(13.83,12.17,2.13),RED if red else TEAL,1.02,seg=4)
    for dx in [-3.4,3.4]:
        for dy in [-3.47,2.46]:oval('Botão',(dx,dy,13.95),(.31,.31,.09),BRASS,n=8,m=5)

def low_stool(x,y):
    local('Banquinho',x,y)
    for a in (0,2*pi/3,4*pi/3):
        rod('Pé',(5.41*cos(a),5.41*sin(a),.13),(4.36*cos(a),4.36*sin(a),9.62),1.11,OAK,10,.73)
    hoop('Aro de apoio',(0,0,3.79),5.15,.48,BRONZE)
    cyl('Banco',(0,0,9.64),7.17,2.18,HONEY,28,.44)
    turn('Couro costurado',(0,0,10.65),[(0,6.89),(.49,7),(.99,6.65),(1.46,5.3),(1.72,2.74),(1.78,.44)],'9f4930:9',32)
    hoop('Costura',(0,0,11.32),6.97,.14,BRASS,n=32)

def ship(x,y,z):
    box('Base da maquete',(x,y,z+.46),(11.7,4.71,.91),WALNUT,.19)
    oval('Casco do veleiro',(x,y,z+2.21),(6.78,2.3,1.73),BLUE)
    oval('Convés',(x,y,z+3.03),(6.34,2,.47),HONEY)
    rod('Mastro',(x+.79,y,z+2.81),(x+.79,y,z+13.67),.22,WALNUT)
    panel('Vela',[(x+.36,z+12.98),(x-.11,z+4.43),(x-5.82,z+4.63),(x-2.69,z+8)],y-.25,.25,PAGE)
    panel('Vela',[(x+1.3,z+10.95),(x+1.3,z+4.45),(x+5.61,z+4.56)],y-.06,.25,CREAM)
    panel('Flâmula',[(x+.72,z+13.58),(x-2.6,z+13.1),(x+.86,z+12.28)],y-.03,.25,RED)
    for i in range(-2,3):ball('Vigia',(x+1.56*i,y-1.97,z+2.48),.28,GOLD,8)
def machine(x,y,z):
    # Old black typewriter with individual keys, roller and a sheet of paper.
    box('Máquina de escrever',(x,y,z+1.46),(13.65,9.64,2.69),IRON,.73)
    box('Chassi',(x,y+1.87,z+3.25),(13.37,5.8,3.62),BLACK,.89)
    rod('Carro',(x-7.18,y+2.16,z+5.73),(x+7.18,y+2.16,z+5.73),.89,IRON)
    for i in [-1,1]:cyl('Manopla',(x+i*7.12,y+2.16,z+5.73),1.14,.9,BRASS,16,.12,(0,90,0))
    box('Papel',(x,y+3.29,z+7.01),(9.95,.24,7.22),PAGE,.09,(-17,0,0))
    for i in range(4):
        box('Texto',(x-.15,y+3.44-i*.17,z+9.21-i*.56),(7.11 if i<3 else 5.18,.08,.12),IRON,.025)
    for k in range(3):
        for i in range(9):
            cyl('Tecla',(x-4.86+i*1.2+.21*k,y-3.69+k*1.12,z+2.86+k*.44),.441,.59,PAGE if k else BRASS,10)
    box('Barra',(x,y-4.52,z+2.96),(6,.68,.51),WALNUT,.11)
def library():
    local('Estante do quarto',175.8,85.44)
    storage(0,0,0,30.9,23.5,17.8,1,2)
    box('Fundo da estante',(0,10.45,36),(30.5,1.7,36.4),EDGE,.23)
    for i in (-1,1):
        box('Montante',(i*14.67,6.34,36.11),(1.44,10.45,36.86),OAK,.25)
    for z in [22,37.57,52.21]:
        box('Prateleira',(0,6.06,z),(30.92,10.88,1.66),HONEY,.26)
        box('Beirada',(0,.63,z-.34),(31,.81,1.28),OAK,.14)
    box('Cornija',(0,5.91,53.86),(32.54,12.91,1.84),WALNUT,.32)
    R=random.Random(355)
    for k,(z,amount) in enumerate([(22.89,8),(38.44,9)]):
        start=-13.41
        for i in range(amount):
            w=R.uniform(1.92,3.17);h=R.uniform(8.39,12.78)
            book(start+w*.5,5.18,z,w,R.uniform(6.53,8.55),h,BOOKS[R.randrange(8)])
            start+=w+.15
        if start<10:book(11.33,5.91,z,2.36,7.76,10.4,BOOKS[(k+1)*3],-13)
    machine(-7.34,-5.38,18.49)
    ship(7.65,-6.17,18.49)


def writing(x,y,z):
    for s in (-1,1):
        box('Capa de couro',(x+s*3.53,y,z+.32),(7.1,10.88,.63),'692533:9',.18,(0,s*5,0))
        box('Miolo',(x+s*3.44,y,z+.79),(6.62,10.24,.79),PAGE,.17,(0,s*4,0))
        # The pages arch near the spine.
        pts=[]
        for i in range(13):
            t=i/12;h=z+1.18+.55*sin((t+.08)*pi)
            for off in [-5,5]:
                pts.append((x+s*(.12+t*6.68),y+off,h))
        mesh('Página',pts,[(2*i,2*i+2,2*i+3,2*i+1) for i in range(12)],'fff5d1:7',True)
        for i in range(10):
            if i<3 and s==-1:continue
            end=.81-(i%3)*.074
            line=[(x+s*(.13+6.67*t),y+3.76-i*.84,z+1.26+.55*sin((t+.08)*pi)) for t in [.14,.33,.54,end]]
            curl('Caligrafia',line,.055,'684235',5,2)
    star('Rosa dos ventos',(x-3.21,y+2.56,z+1.87),1.55,CLAY,horizontal=True)
    curl('Marcador',[(x-.2,y+4,z+1.38),(x-.05,y-4,z+1.38),(x+.11,y-5.55,z+.98),(x+.66,y-6.71,z+.26)],.25,RED,6,3,.4,(0,0,1))
    x+=11;y+=3
    turn('Tinteiro',(x,y,z),[(0,1.72),(.3,1.9),(1.9,1.76),(2.42,1.09),(3.22,1.32)],BLUE,10)
    hoop('Tampa',(x,y,z+3.29),1.17,.2,BRASS)
    cyl('Tinta',(x,y,z+3.21),.98,.18,BLACK,12)
    p=[(x,y,z+3.14),(x+.71,y+.61,z+5.72),(x+2.16,y+1.12,z+9.43),(x+5.11,y+1.9,z+13.26)]
    curl('Pena de ganso',p,[.03,.67,1.7,.022],MILK,10,5,.24)
    curl('Raque',[pos(a,0,-.34,0) for a in p],[.13,.14,.11,.03],BRASS,6,4)
def desk():
    local('Escrivaninha de Crono',82.65,85.17)
    storage(-10.66,0,0,14.33,21.28,18.71,2,1)
    chest(-10.72,0,19.46,-12)
    for y in (-9,9):spool(25.13,y,0,17.72,1.64)
    box('Travessa da mesa',(25.11,.11,4.84),(1.92,19.17,1.3),WALNUT)
    box('Saia',(10.91,.11,15.93),(30.92,20.46,3.6),OAK,.2)
    box('Gaveta',(10.92,-10.19,15.98),(24,.88,3.29),HONEY,.17)
    for dx in [-1,1]:pull(11.11+dx*7.34,-10.82,16.38,.67)
    box('Mesa',(11.76,0,18.47),(32.95,23.17,1.84),HONEY,.41)
    box('Forro de couro',(11.68,.15,19.43),(30.3,20.46,.15),'99462f:9',.06)
    for d in [-1,1]:
        box('Filete',(11.68,d*9.38+.15,19.53),(28.66,.15,.06),BRASS,.024)
        box('Filete',(11.68+d*14.24,.15,19.53),(.16,18.9,.06),BRASS,.024)
    writing(5.45,-2.81,19.55)
    lantern(21.18,5.61,19.56,True)
    chair(95.36,105.92,172)
    low_stool(120,89.65)
def blanket():
    # A gently billowing stitched quilt. The side returns drape over the mattress.
    def quilt(u,t,lift=0):
        angle=max(0,abs(u)-.80)*pi/.4
        x=math.copysign(18.37*min(.8,abs(u))+2.47*sin(angle),u)
        y=11.75-39.39*t+(.39+.81*(1-t))*cos(5*u-1.4*t)
        z=12.87+1.04*cos(u*1.79)+1.21*math.exp(-10*(t-.13)**2)
        z-=5.06*(1-cos(angle))
        z+=.14*cos(15.65*u+19.3*t)*cos(15.65*u-19.3*t)
        z+=.41*sin(21*u+t*5)*(1-t)**2
        return V((x+math.copysign(lift*sin(angle),u),y,z+lift*cos(angle)))
    def sheet(name,a,b,col,dz):
        n=54;m=max(4,round((b-a)*52))
        v=[quilt(i*2/n-1,a+j/m*(b-a),dz) for j in range(m+1) for i in range(n+1)]
        f=[(i+j*(n+1),i+(j+1)*(n+1),i+1+(j+1)*(n+1),i+1+j*(n+1)) for i in range(n) for j in range(m)]
        mesh(name,v,f,col,True)
    sheet('Colcha • losangos',0,1,'f6dba8:4',0)
    sheet('Manta de lã',.626,.929,'307471:4',.29)
    sheet('Dobra do lençol',-.036,.107,'fff1d0:7',.38)
    for t,r,c,d in [(.012,.22,'b24b36:4',.43),(.087,.22,'b24b36:4',.43),(-.036,.47,CREAM,.39),(.107,.37,CREAM,.35),
                  (.626,.22,CREAM,.34),(.655,.27,'f7bf63:4',.34),(.898,.27,'f7bf63:4',.34),(.925,.22,CREAM,.34),(1,.32,CREAM,.01)]:
        curl('Pesponto',[quilt(i/24-1,t,d) for i in range(49)],r,c,7,1)
    for dx in range(-3,4):
        u=dx*.223
        v=[quilt(u+du,.776+dt,.44) for du,dt in [(0,-.09),(.107,0),(0,.09),(-.107,0),(0,-.09)]]
        curl('Losango',v,.179,'eeb95e:4',6,1)
        star('Sol bordado',quilt(u,.776,.53),1.16,CREAM,horizontal=True)
    for j in range(3):
        for k in range(-2,3):
            t=.196+j*.144;u=k*.26+.08*(j%2)
            star('Flor bordada',quilt(u,t,.155),.79,'d28f5e:4',horizontal=True)
def bed():
    local('Cama • sol nascente',168,122.29)
    box('Estrado',(0,0,5.97),(31.57,59,4.1),OAK,.66)
    for s in (-1,1):
        box('Longarina',(s*15.52,0,5.86),(1.9,58.67,3.79),WALNUT,.4)
        box('Filete',(s*16.18,0,7.48),(.7,58.84,.72),HONEY,.25)
        for t in (-1,1):
            h=16.1 if t<0 else 24.26
            spool(s*14.13,t*28.77,0,h,1.91,WALNUT)
            ball('Pinha',(s*14.13,t*28.77,h+.29),1.52,HONEY)
            ball('Gota de ouro',(s*14.13,t*28.77,h+1.52),.63,BRASS)
    for i in (-1,1):
        h=23.97 if i>0 else 15.14
        def wave(x):return h+4.72*cos(x/14.01*pi*.5)
        pts=[(-14,4),(14,4)]+[(x,wave(x)) for x in range(14,-15,-1)]
        panel('Cabeceira' if i>0 else 'Peseira',pts,i*28.9,2.25,OAK,.31)
        pts=[(-11,6.45),(11,6.45)]+[(x,wave(x)-2.73) for x in range(11,-12,-1)]
        panel('Painel',pts,i*28.9-1.2,.46,HONEY,.21)
        for delta,r,c in [(0,1.34,WALNUT),(-1,.49,BRASS)]:
            curl('Arco',[ (x,i*28.89-1.07,wave(x)+delta) for x in range(-14,15,2)],r,c,10,2)
        star('Estrela de latão',(0,i*28.9-1.56,h-1.34),3.06,BRASS)
        for j in [-1,1]:star('Estrela',(j*6.06,i*28.9-1.56,h-1.53),1.36,BRASS)
    box('Colchão',(0,.2,9.7),(31.78,55.31,6.51),CREAM,2.85,seg=5)
    box('Travesseiro',(0,19.37,14.79),(22.03,14.1,5.26),PAGE,2.58,seg=6)
    for side in (-1,1):
        for dx in [7.89,8.72]:
            box('Fita',(side*dx,19.38,17.4),(.43,10.69,.22),RED,.08)
    G.bone=51
    blanket()
    G.bone=0
def quarto():
    section('03 • Marcenaria / escrivaninha e estante')
    desk()
    library()
    section('04 • A luz da manhã / janela e quadros')
    window(True)
    local('Memórias de Truce',88,76)
    clock(15.77,-1.88,45.24,5.67)
    picture(.09,-1.91,44.37,11.86,14.22,True)
    picture(-2.42,-1.87,27.82,11.59,11.83)
    section('05 • A cama e a colcha')
    bed()
def sala():
    from cozinha import kitchen
    kitchen()
    from sala import sitting
    sitting()
