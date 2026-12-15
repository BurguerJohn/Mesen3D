from atelier import *
def at(title,x,y,z=0,rot=0):return group(title,P(x,y,z),rot)
def matbox(name,x1,x2,y1,y2,z1,z2,c,b=.12):
    return box(name,P((x1+x2)/2,(y1+y2)/2,(z1+z2)/2),(x2-x1,(y2-y1)*DEPTH,z2-z1),c,b)
def peg(p,c=BRASS,r=.23):ball('Pino',p,r,c,n=8)
def join(x,z,y,L):
    for a in [x-L/2+1.6,x+L/2-1.6]:peg((a,y,z),BRONZE,.34)
class Grain:
    """Tapered pen strokes, grouped into a single mesh for each wash."""
    def __init__(self,horizontal=True):
        self.horizontal=horizontal
        self.batches={}
    def line(self,pts,width,color='6c412d:15'):
        v,faces=self.batches.setdefault(color,([],[]))
        for i,p in enumerate(pts):
            t=V(pts[min(i+1,len(pts)-1)])-V(pts[max(0,i-1)])
            n=V((-t.y,t.x,0)) if self.horizontal else V((-t.z,0,t.x))
            n.normalize()
            w=width*(.032+.968*abs(sin(pi*i/(len(pts)-1)))**.56)
            for side in (-1,1):v.append(V(p)+n*side*w)
            if i:
                k=len(v)
                faces.append((k-4,k-3,k-1,k-2))
    def finish(self):
        for c,(v,faces) in self.batches.items():
            mesh('Veios de madeira • pincel',v,faces,c,True)

def floor_ink(brush,seed,x,y,w,depth):
    if depth<3:return
    R=seed
    # Long irregular grain and short, interrupted runs near the ends.
    for j in range(int(depth/7.6)+1):
        a=R.uniform(.56,w-.56)
        h=R.uniform(2.1,min(depth-1,17))
        off=R.uniform(.47,depth-h-.44)
        phase=R.uniform(0,6)
        pts=[pos(P(x+a,y,.038),.083*sin(.95*i+phase)+.087*sin(.21*i+phase),-off-h*i/6) for i in range(7)]
        brush.line(pts,R.uniform(.032,.072),R.choice(['754734:15','f4c58f:15','81523e:15']))
    if R.random()<.28:
        p=pos(P(x+R.uniform(1.7,w-1.7),y,.043),0,-R.uniform(3.2,depth-3.2))
        for k in range(3):
            b=.22+.25*k
            pts=[pos(p,b*sin(j*pi/7)+.13*cos(j*pi/7),b*2.63*cos(j*pi/7)) for j in range(4 if k==2 else 0,14+k)]
            brush.line(pts,.075 if not k else .047)
    if R.random()<.56:
        a=x+R.uniform(.81,w-1.23)
        for j in range(R.randint(2,5)):
            t=R.uniform(.53,2.35)
            p=pos(P(a+.39*j,y,.051),0,-.26-R.uniform(0,.65))
            brush.line([p,pos(p,-.19,-.45*t),pos(p,-.42,-t)],.063)
def floor(room):
    section('01 • Estrutura / assoalho de cedro')
    R=random.Random(42);pen=random.Random(1309);brush=Grain()
    blocks=([(47,193,76,159.4),(47,80,159,193),(144,193,127,144)] if room==1 else
             [(31,128,61,193),(128,175,117,193),(175,225,63,193),(144,175,63,117),(158,192,193,198)])
    # Stair cutout, rear nook and soffit are independent solids.
    if room==1:blocks=[(47,193,76,128),(47,128,128,159.5),(47,80,159.5,193),(144,193,128,144)]
    for a,b,top,d in blocks:
        t=top
        matbox('Rodapé em nogueira',a-.26,b+.26,t-.22,d+.22,-9.7,-1.15,EDGE,.48)
        matbox('Filete de mel',a-.5,b+.5,t-.38,d+.38,-4.5,-3.6,HONEY,.18)
        matbox('Base biselada',a-.6,b+.6,t-.4,d+.4,-10.1,-8.3,WALNUT,.4)
        matbox('Travessa escura',a,b,t,d,-1.55,-.35,'37212a:1',.15)
        w=b-a;count=round(w/8);dx=w/count
        for i in range(count):
            x=a+i*dx
            end=t+R.uniform(11,32)
            while t<d-.01:
                u=min(end,d)
                if u>d-6:u=d
                matbox('Tábua encerada',x+.05,x+dx-.05,t+.055,u-.055,-1.25,0,R.choice(WOODS),.105)
                floor_ink(brush,pen,x,t,dx,(u-t)*DEPTH)
                if u<d and (i%2==0 or room==1):
                    for px in [x+1.6,x+dx-1.6]:cyl('Cravo',P(px,u-.8,.015),.117,.034,BRONZE,7,0)
                t=u;end+=R.uniform(25,46)
            t=top
    brush.finish()
    if room==2:
        # The little oak sill below the inward-facing door.
        for i in range(3):
            matbox('Degrau da entrada',158-i*.6,192+i*.6,193+i*1.8,194.8+i*1.8,-10,-.7-i*1.7,HONEY,.21)
def wall(x1,x2,y,h,kind=0):
    at('Fachada de enxaimel',.5*(x1+x2),y)
    w=x2-x1
    box('Reboco de cal',(0,1.1,h/2),(w,3.2,h),('e0bb86:6','f0ca90:6','d39864:6')[kind],.22)
    for j in range(5):
        box('Lambril',(0,-.63,2+j*3.25),(w,.85,3.18),['915134:1','aa6036:1','a05930:1'][j%3],.09)
    pen=Grain(False)
    R=random.Random(int(x1+y))
    count=round((h-21)/5.1)
    for j in range(count):
        size=(h-21)/count
        z=17.5+(j+.5)*size
        color=R.choice(['d69c67:1','ddb078:1','d7a675:1','cc9665:1'])
        box('Prancha de freixo',(0,-.56,z),(w-.14,.59,size-.073),color,.129)
        for _ in range(round(w/11)):
            a=R.uniform(-w*.5+3,w*.5-3)
            b=min(a+R.uniform(2,16),w*.5-2)
            dz=R.uniform(-size*.43,size*.43)
            pen.line([(a+(b-a)*i/7,-.891,z+dz+.087*cos(.61*i)+.1*sin(1.64*i)) for i in range(8)],R.uniform(.04,.085),R.choice(['694137:15','fbe2b3:15']))
        for sign in (-1,1):
            for i in range(5):
                p=(sign*(w*.5-3.67-.51*i),-.913,z-1.83)
                pen.line([p,pos(p,-.52*sign,0,.67),pos(p,-1.22*sign,0,R.uniform(1.5,3.44))],.075)
            peg((sign*(w*.5-4.32),-.97,z+1.06),WALNUT,.201)
    pen.finish()
    for z,depth,height,col in [(1.3,2.6,2.6,WALNUT),(16.6,2.1,1.65,WALNUT),(17.65,2.2,.55,HONEY),(h-4.2,2.2,1.2,OAK),(h-.7,5.1,3.4,WALNUT),(h+1.25,5.2,.65,HONEY)]:
        box('Viga',(0,-.7,z),(w+1,depth,height),col,.18)
    for x in [-w/2+1,w/2-1]:
        box('Pilar',(x,-.2,h/2),(4.8,5.5,h+3),OAK,.33)
        box('Cunhal',(x,-.2,h+.8),(5.36,6,1.6),WALNUT,.27)
        box('Espiga',(x,-.2,h+1.72),(3.9,4.5,.4),HONEY,.12)
        for z in (4,h-5):
            box('Abraçadeira',(x,-.2,z),(4.96,5.6,1.1),IRON,.145)
            peg((x,-3.1,z))
def sidewall(x,y1,y2,h,dir=1):
    at('Parede lateral',x,(y1+y2)/2)
    w=(y2-y1)*DEPTH
    box('Reboco',(0,0,h/2),(2.6,w,h),'dfb27e:6',.3)
    for z,l,d,c in [(2,4,4,WALNUT),(13,2.3,4,OAK),(h-4,1,4,OAK),(h-.4,3,5,WALNUT),(h+1.23,.6,5.1,HONEY)]:
        box('Travessa',(0,0,z),(d,w,l),c,.14)
    box('Fim da parede',(0,-w/2,h/2),(4,4,h+3),OAK,.3)
    for z in (4,h-4):box('Cinta',(0,-w/2,z),(4.3,4.3,1.3),BRONZE,.16)
def post(x,y,z=0,h=19):
    p=P(x,y,z)
    for a,d,c in [(0,3.8,EDGE),(1.8,3.7,HONEY),(3.1,3.15,OAK),(h-4,3.67,HONEY),(h-3,4.7,WALNUT)]:
        box('Balaústre',pos(p,0,0,a+.65),(d,d,1.35),c,.18)
    box('Pontalete',pos(p,0,0,h*.46),(3,3,h*.92),OAK,.18)
    ball('Pomo de latão',pos(p,0,0,h-.58),1.95,BRASS,14)
def stairs(r):
    section('02 • Escada e guarda-corpo')
    if r==1:
        for i in range(8):
            x=80+i*6; z=-max(0,i-2)*6
            matbox('Espelho',x,x+6,159.5,193,-43,z-.8,WALNUT,.12)
            matbox('Pisada',x-.06,x+6.2,159.5,193,z-1.6,z,WOODS[(i+4)%7],.25)
            matbox('Borda do degrau',x+5.36,x+6.35,159.5,193,z-1,z+.05,HONEY)
        for y,h in [(159,21),(192.5,16)]:
            decline=y>160
            for x,z in [(81,0),(126,-30 if decline else 0)]:post(x,y,z,h)
            for x1,x2,z1,z2 in ([(81,96,0,0),(96,126,0,-30)] if decline else [(81,126,0,0)]):
                for dz,w,t,c in [(h-3.6,3.3,2.5,WALNUT),(h-2.25,.47,2.31,HONEY),(1,2.69,2.7,OAK)]:
                    beam('Corrimão',P(x1,y,z1+dz),P(x2,y,z2+dz),w,t,c,min(w*.45,.27))
            for i in range(1,8):
                x=81+i*5.625
                turn('Balaústre torneado',P(x,y,min(0,96-x) if decline else 0),[(1,1.25),(3,1.3),(h*.34,.68),(h*.5,1.1),(h*.6,1.23),(h*.72,.72),(h-3,1.0)],HONEY,10)
        matbox('Capa lateral',80,128,191.7,193.6,-43,-40.74,EDGE,.35)
    else:
        for i in range(9):
            x=190-5.1*(i+1); z=5.1*(i+1)*1.24
            matbox('Espelho da escada',x,x+5.1,69,112,.08,z-.55,OAK,.15)
            matbox('Pisada de carvalho',x-.18,x+5.55,69,112,z-1.27,z,WOODS[(i+1)%7],.28)
            matbox('Testeira',x+4.85,x+5.62,69,112,z-1.2,z+.08,HONEY)
            matbox('Painel lateral',x,x+5.1,112,113,0,z-.94,WALNUT,.1)
        for x in (145,190):post(x,111.4,(190-x)*1.24,17.5)
        for i in range(8):
            x=149.5+i*5.15; z=(190-x)*1.24
            turn('Balaústre',P(x,111.5,z),[(-1,1.2),(3,1.24),(6,.65),(9,1.18),(10,1.13),(12,.65),(14.1,.98)],HONEY,10)
        for z,w,c in [(2,3.6,WALNUT),(13.1,3,WALNUT),(15,2,HONEY)]:
            beam('Corrimão',P(144,111.6,z+57.04),P(190,111.6,z),w,w,c,.24)
def casa(room):
    floor(room)
    section('01 • Estrutura / paredes')
    if room==1:
        wall(48,192,76,61)
        sidewall(48,76,99,60)
        sidewall(192,76,91,60,-1)
    else:
        wall(32,127,61,58)
        sidewall(32,61,81,58)
        wall(144,224,65,56,1)
        sidewall(224,65,81,56,-1)
        wall(128,176,125,44,1)
        sidewall(128,112,125,44)
    stairs(room)

    from moveis import quarto,sala
    if room==1:quarto()
    else:sala()
