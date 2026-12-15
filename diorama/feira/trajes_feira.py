"""Figurinos da praça. A numeração dos pivôs acompanha publico.h e encenar.py."""
from retratos_feira import *

NAMES=('Anfitrião','Guarda do chafariz','Vendedor de especiarias','Florista',
       'Visitante de coque','Menina','Mochileiro','Mercador de tecidos',
       'Marle','Andarilho','Senhor de boina','Guarda do sino')
FABRIC=['315e89','465776','21757c','3f968d','78934b','78a441',
        'c56328','41467c','fff1db','335884','4b743e','ae5c26']
CRIMSON='ab233d:7'; AMBER='f1ae39:7'; NAVY='263350:7'; JADE='227571:7'
HIDE='93492a:9'; TAN='c88543:9'; DARK='44232a:9'; LACE='ffe2a0:7'
def cloth(k):return FABRIC[k]+':7'

def band(name,z,w,d,h,c,cy=0):
    loft(name,[(0,cy,z+h*t,w*u,d*u) for t,u in ((-.5,.946),(-.37,1),(.37,1),(.5,.946))],c,18)

def jewel(p,col,size=1):
    oval('Medalhão',p,(size,.49*size,1.22*size),GOLDEN,n=12,m=6)
    oval('Cabochão',pos(p,0,-.38*size,0),(.71*size,.36*size,.89*size),col,n=12,m=6)
    ball('Ponto de luz',pos(p,-.18*size,-.69*size,.32*size),.135*size,LIGHT,7)

def buckle(p,base):
    box('Fivela',p,(3.04,.63,2.18),GOLDEN,.31)
    box('Passador',pos(p,0,-.29,0),(2.01,.22,1.14),base,.11)
    box('Pino',pos(p,.61,-.48,0),(1.63,.34,.31),GOLDEN,.1)

def pocket(p,w=1,c=HIDE):
    box('Bolsa',p,(3.56*w,1.97*w,3.12*w),c,.6*w)
    box('Aba da bolsa',pos(p,0,-.67*w,.69*w),(3.63*w,1.07*w,1.89*w),TAN,.44*w)
    box('Correia',pos(p,0,-1.22*w,.19*w),(.78*w,.37*w,1.75*w),BROWN,.17*w)
    ball('Botão',pos(p,0,-1.42*w,.08*w),.32*w,GOLDEN,8)

def legs(k,root):
    dress=k in (3,4,5)
    guard=k in (1,11)
    col={0:'423851:7',2:'eed3a4:7',6:'414655:7',7:'502d47:7',8:cloth(8),10:'654139:7'}.get(k,NAVY)
    if not dress:
        oval('Calças',(0,.08,13.46),(5.22,4.19,3.62),col,n=16,m=7)
    for j,s in enumerate((-1,1)):
        G.bone=root+1+j
        x=2.85*s
        shoe=[BROWN,DARK,HIDE,'844434:9',BROWN,'a3392c:9',HIDE,'79313b:9',HIDE,'6d342a:9',HIDE,DARK][k]
        trim=TAN if k not in (1,11,3,4,5,7) else GOLDEN
        if dress:
            rod('Meia',(x,0,2),(x,0,13.2),1.48,IVORY,12,1.86)
        else:
            baggy=k in (2,7,8)
            a=3.43 if baggy else 2.79
            b=3.94 if baggy else 3.12
            loft('Calças • pregas',[(x*sx,y,z,w*a,w*b) for z,y,w,sx in (
                (4.78,-.15,.55,1),(6.2,.11,.74,1.03),(6.98,-.38,.94,1.08),
                (7.74,-.14,.86,1.1),(9.41,.05,1,1.08),(12.3,.17,.95,.98),(14.1,0,.72,.87))],col,14)
            if baggy:
                curl('Vinco',[(s*5,.16,13.55),(s*5.71,-1.61,10.47),(s*4.78,-2.56,7.56)],
                     [.14,.56,.11],col,7,3,.72)
            boot='5e7490:2' if k==1 else 'c57d37:2' if k==11 else shoe
            top=6.29 if k!=8 else 5.83
            turn('Botina',(x,0,0),[(1.51,1.58),(2.84,1.81),(3.34,2.26),
                 (3.91,2.1),(top,2.58)],boot,14)
            turn('Punho dobrado',(x,0,top),[(-1.08,2.41),(-.9,2.74),(.29,2.66),(.41,2.49)],trim,14,(4,-s*8,0))
            if guard:
                cyl('Tornozeleira',(x,0,3.05),2.37,.79,DARK,14,.13)
                oval('Joelheira',(x,-2.56,6.85),(1.82,.96,1.99),boot,n=12,m=6)
                ball('Cravo',(x,-3.42,6.91),.41,GOLDEN,8)
            else:box('Fecho da bota',(x+2.29*s,-1.03,top-.45),(.79,.88,1.22),GOLDEN,.18)
        w=2.19 if dress else 2.51
        # A sola plana e o peito curvo compartilham o mesmo pivô da perna.
        loft('Sola',[(x,-1.37,z,w*scale,3.77*scale) for z,scale in ((.08,.87),(.21,1),(.72,1),(.91,.91))],DARK,14)
        loft('Sapato',[(x,y,z,r*w,d) for z,y,r,d in ((.67,-1.4,.97,3.68),(1.14,-1.48,1,3.77),
             (1.82,-1.38,.98,3.63),(2.39,-.87,.89,3),(2.96,-.12,.82,2.13),(3.19,.12,.65,1.53))],shoe,14)
        if dress:
            oval('Fita do sapato',(x,-2.38,2.46),(1.92,.53,.45),trim,n=10,m=5)
        elif guard or k==8:
            curl('Costura',[(x-2.39,-2.65,1.21),(x-1.54,-3.42,2.39),(x,-3.61,2.66),(x+1.54,-3.42,2.39),(x+2.39,-2.65,1.21)],.18,trim,6,4)
    G.bone=root

def arms(k,extra):
    guard=k in (1,11)
    vest=k in (0,2,3,4,5,7,10)
    metal='577399:2' if k==1 else 'c78238:2'
    sleeve=NAVY if guard else IVORY if vest else cloth(k)
    glove=BROWN if guard else skin(k)
    for j,s in enumerate((-1,1)):
        G.bone=extra+2+j
        elbow=(s*7.22,-.26,16.4)
        upper=(s*5.84,0,21.44)
        wrist=(s*7.01,-2.13,13.52)
        bare=k in (3,5,6,8,9)
        col=skin(k) if bare else sleeve
        rod('Braço',upper,elbow,1.85 if k!=8 else 1.55,col,11,1.52 if bare else 1.85)
        if guard:
            turn('Ombreira',upper,[(-2.1,3.17),(-1.73,3.48),(.24,3.18),(1.61,2.51),(2.33,1.39),(2.48,.31)],metal,16,(0,-s*19,0))
            hoop('Guarnição',pos(upper,s*.57,0,-1.74),3.39,.31,GOLDEN,(0,-s*19,0),16,5)
            ball('Rebite',pos(upper,s*.43,-3.17,-.44),.57,GOLDEN,8)
        elif k==8:
            oval('Ombro',upper,(1.69,1.78,1.89),skin(k),n=14,m=8)
        else:
            p=(s*5.86,0,20.89)
            oval('Manga bufante',p,(2.74,2.95,3.19),sleeve,(0,-s*21,0),14,8)
            hem=cloth(k) if vest else LACE
            cyl('Bainha',(s*6.69,-.16,18.83),2.29,1.24,hem,14,.27,(0,-s*19,0))
            hoop('Debrum',(s*6.81,-.16,18.49),2.23,.18,GOLDEN if k in (2,7) else LACE,(0,-s*19,0),14,5)
        G.bone=extra+4+j
        ball('Cotovelo',elbow,1.64 if bare else 2.02,col,10)
        rod('Antebraço',elbow,wrist,1.52 if bare else 1.82,col,11,1.11 if bare else 1.29)
        if k==8:
            for dz in (0,.68):
                cyl('Pulseira',pos(wrist,0,dz*.63,dz),1.54,.54,GOLDEN,14,.16,(-32,0,0))
        elif k not in (3,5):
            cuff=metal if guard else BROWN if not vest else cloth(k)
            cyl('Punho',pos(wrist,0,.46,.71),1.93,2.36 if guard else 1.6,cuff,14,.27,(-32,0,0))
            hoop('Borda do punho',pos(wrist,0,.14,.14),1.89,.16,GOLDEN if guard or vest else TAN,(-32,0,0),14,5)
        hand=pos(wrist,0,-.48,-1.04)
        oval('Palma',hand,(1.42,1.51,1.83),glove,(-22,0,0),12,7)
        for f in range(4):
            oval('Dedos',pos(hand,-s*.18,-1.13+f*.69,-1.09+.11*abs(1-f)),
                 (1.04,.55,.99-.08*abs(1-f)),glove,(-18,10*s,0),8,5)
        oval('Polegar',pos(hand,-s*.85,-1.11,.29),(.72,.75,1.17),glove,(-32,s*22,0),10,6)

def skirt(k):
    short=k==5
    h=7.93 if short else 4.26 if k==3 else 3.91
    w=7.96 if short else 8.92 if k==3 else 9.72
    def folds(z,r,phase=0):
        out=[]
        for j in range(48):
            a=2*pi*j/48
            p=cos(a*12+.33*(16-z))
            f=r*(1+.059*p)
            out.append((f*cos(a),.76*f*sin(a),z+.17*p+phase*cos(a*3)))
        return out
    def sew(label,rows,c):
        finish(label,ringmesh(label,[folds(z,r) for z,r in rows]),(0,0,0),c)
    sew('Anágua',[(h-.51,w-.34),(h-.19,w+.02),(h+1,w-.41)],IVORY)
    sew('Saia rodada',[(h,w-.07),(h+.36,w),(h+2,w-.61),((h+17)*.5,w*.79),(16.8,4.04)],cloth(k))
    sew('Galão da saia',[(h+.47,w+.14),(h+1.18,w-.09)],AMBER if short else LACE)
    if k in (3,5):
        col=IVORY if k==3 else 'ffd26a:7'
        # O avental envolve a frente do saiote seguindo a cintura.
        rows=[]
        for j in range(8):
            t=j/7
            row=[]
            for m in range(17):
                a=m/8-1
                b=a*(1.01-.27*t)
                z=(h+1.71+1.64*a**4)*(1-t)+t*16.38
                r=(w+.45)*(1-t)+t*4.66
                row.append((r*sin(b),-(r*.77+.4)*cos(b),z))
            rows.append(row)
        mesh('Avental',[p for row in rows for p in row],
             [(i,i+1,i+18,i+17) for i in range(7*17) if i%17!=16],col,True)
        curl('Bainha bordada',rows[0],.26,col,7,1)
        for x in (0,-1):curl('Barra do avental',[a[x] for a in rows],.17,col,6,1)
        flower((2.64,-5.09 if short else -6.47,h+4.13),IVORY if short else 'ed7a51:7',.62)

def dresses(k):
    skirt(k)
    vest=cloth(k) if k!=4 else '873640:7'
    sash=CRIMSON if k==3 else LACE if k==4 else 'da782a:7'
    loft('Corpete',[(0,.05,15.36,4.73,3.98),(0,0,17.63,4.27,3.57),
          (0,-.09,21.81,5.67,4.26),(0,0,23.46,5.13,3.71),(0,0,24.2,2.75,2.24)],vest)
    band('Faixa',16.11,4.87,4.13,1.56,sash)
    bow((0,4.11,16.52),sash,1.15)
    for s in (-1,1):
        curl('Gola',[(s*2.68,.18,24.09),(s*4.27,-2.33,23.14),(s*2.87,-3.81,22.21),(0,-4.44,21.33)],
             [.69,1.27,1.11,.44],LACE if k==4 else IVORY,8,3,.51)
        if k!=5:
            curl('Barbatana',[(s*1.27,-3.96,16.91),(s*1.71,-3.75,18.72),(s*2.28,-3.91,21.71)],.17,LACE,6,3)
            curl('Cordão cruzado',[(s*1.34,-3.81,17.31),(-s*1.81,-4.19,18.82),(s*1.97,-4.41,20.53)],.127,LACE,6,1)
    if k==5:
        flower((0,-4.61,21.36),'ffb62f:7',.95)
        for z in (17.96,19.15):ball('Botão',(0,-4.01,z),.41,IVORY,8)
    else:jewel((0,-4.59,21.63),'bb1636:13' if k==3 else '258280:13',.96)

def marle():
    oval('Cintura',(0,0,17.58),(4.06,3.48,4.36),skin(8))
    loft('Túnica sem mangas',[(0,0,18.11,3.89,3.28),(0,-.17,18.46,4.64,3.92),
         (0,-.16,19.71,5.07,4.28),(0,-.21,21.84,5.36,4.36),
         (0,0,23.66,5.48,3.51),(0,0,24.51,3.34,2.81)],cloth(8))
    for s in (-1,1):
        curl('Ombreira de tecido',[(s*3.42,2.29,23.28),(s*4.35,.11,23.93),
             (s*4.07,-2.81,22.86),(s*3.85,-3.29,20.02),(s*3.33,-2.27,18.7)],
             [.83,1.27,.96,.47,.05],IVORY,9,3,.57)
        curl('Drapeado',[(s*3.67,1.64,24.06),(s*3.41,-2.74,23.68),(s*2.16,-4.31,22.67),
             (0,-4.72,22.31)],[.64,.81,.55,.25],IVORY,9,3,.75)
        curl('Cordão do pingente',[(s*2.99,-3.1,24.76),(s*2.36,-4.39,23.11),
             (s*.8,-4.98,21.81),(0,-4.9,21.41)],.16,GOLDEN,7,3)
    jewel((0,-4.91,20.57),'d42a36:13',1.29)
    band('Faixa',15.33,5.25,4.39,2.61,JADE)
    hoop('Dobra da faixa',(0,.01,15.99),4.29,.54,'359280:7',(3,-7,0),20,6)
    buckle((-.47,-4.57,15.49),BROWN)
    for j in (0,1):
        curl('Ponta da faixa',[(3.67,-2.91,15.63),(4.71,-3.8,13.71),
             (4.11+j*1.83,-3.78+j*2,10.21),(3.71+j*3.26,-4.74+2*j,6.24+j*1.62)],
             [.68,1.16,1.02,1.42],'358d83:7' if j==0 else JADE,8,3,.29)
    oval('Nó da faixa',(3.91,-3.09,15.68),(1.39,1.21,1.39),JADE)

def scarf(c):
    for j in (-1,1):
        curl('Lenço',[(0,3.18,23.7),(j*4.72,.51,23.7),(j*4.71,-2.22,23.29),
             (j*1.91,-4.61,22.54),(0,-4.85,22.14)],[.97,1.34,1.29,1.2,1.16],c,8,3)
    oval('Nó do lenço',(-1.83,-4.68,22.19),(1.46,1.14,1.31),c)
    curl('Ponta do lenço',[(-2,-4.96,22.21),(-3.71,-4.41,21.38),(-4.44,-4,18.56)],[.87,1.03,.21],c,8,3,.41)

def uniform(k):
    metal='577399:2' if k==1 else 'c78238:2'
    detail=CRIMSON if k==1 else '217994:7'
    loft('Túnica',[(0,0,11.84,6.19,4.92),(0,0,15.67,5.22,4.16),(0,0,23.55,5.11,3.98)],NAVY)
    band('Bainha',12.59,6.18,4.98,.92,detail)
    loft('Peitoral',[(0,0,15.51,4.91,4.11),(0,-.13,17.08,5.66,4.24),
         (0,-.42,20.14,6.56,4.78),(0,-.26,22.54,6.33,4.29),(0,0,24.25,4.33,3.2)],metal)
    for s in (-1,1):
        curl('Insígnia',[(0,-5.05,18.33),(s*2.21,-4.81,19.39),(s*4.33,-4.01,20.97)],
             [.21,.67,.07],GOLDEN,7,3,.48)
    jewel((0,-5.34,19.63),detail,1.04)
    band('Cinto',15.83,5.69,4.69,1.94,DARK)
    buckle((0,-4.78,15.81),BROWN)
    scarf(detail)
    for s in (-1,1):pocket((s*3.7,4.03,14.64),.87,BROWN)
    # Insígnia nas costas, visível ao subir as escadas.
    panel('Escudo',[(0,17.48),(-2.31,19.36),(-2.76,22.62),(2.76,22.62),(2.31,19.36)],4.29,.55,GOLDEN,.18)
    panel('Escudo • esmalte',[(0,18.02),(-1.94,19.59),(-2.18,22.28),(2.18,22.28),(1.94,19.59)],4.69,.26,detail,.12)
    panel('Losango',[(0,19.04),(-1.09,20.4),(0,21.99),(1.09,20.4)],4.94,.23,GOLDEN,.09)

def traveler(k):
    cape=JADE if k==6 else CRIMSON
    oval('Mochila',(0,5.17,18.31),(5.18,2.64,4.79),HIDE,n=16,m=8)
    box('Aba da mochila',(0,7.07,19.77),(8.56,1.96,3.98),TAN,1.02)
    for s in (-1,1):
        curl('Alça',[(s*3.49,6.81,21.91),(s*4.04,1.14,24.11),(s*4.34,-2.41,22.61),
             (s*3.39,-4.08,19.72),(s*3.37,-3.61,16.44)],[.81,.89,.74,.69,.56],BROWN,8,3,.52)
        box('Fivela da alça',(s*3.43,-4.16,19.21),(1.57,.56,1.02),GOLDEN,.16)
        box('Alça da mochila',(s*2.78,7.88,18.67),(1.13,.72,5.31),BROWN,.23)
        ball('Botão',(s*2.79,8.24,18.03),.4,GOLDEN,8)
    if k==6:
        cyl('Manta enrolada',(0,6.24,22.83),1.98,12.89,LACE,16,.33,(0,90,0))
        for s in (-1,1):
            cyl('Tira da manta',(s*3.72,6.24,22.83),2.06,1.11,BROWN,14,.12,(0,90,0))
            hoop('Rolo',(s*6.42,6.24,22.83),1.3,.16,TAN,(0,90,0),14,5)
    scarf(cape)
    band('Cinto',16.21,5.72,4.71,1.76,BROWN)
    buckle((0,-4.93,16.2),HIDE)
    pocket((-3.79,-3.61,14.61),.86)

def town(k):
    col=cloth(k)
    wide=k in (0,2,7)
    w,d=(6.87,5.49) if wide else (5.32,4.37)
    hem=12.24 if k in (2,7) else 13.61
    loft('Gibão',[(0,0,hem,w+.38,d+.14),(0,0,hem+.58,w+.44,d+.19),
        (0,-.08,16.18,w,d),(0,-.22,18.28,w+.19,d+.24),
        (0,-.16,21.26,6.31,4.81),(0,0,23.44,5.78,3.76),(0,0,24.66,3.44,3.21)],col)
    if k in (6,9):
        traveler(k)
        return
    accent=GOLDEN if k in (2,7) else '75a2c5:7' if k==0 else LACE
    band('Orla do gibão',hem+.61,w+.56,d+.28,.54,accent)
    if k in (0,10):
        curl('Camisa',[(0,-3.1,24.53),(0,-4.79,21.84),(0,-d-.42,18.79)],
             [3.86,2.24,.04],IVORY,9,3,.45)
    for s in (-1,1):
        curl('Lapela',[(s*3.18,-2.36,24.47),(s*3.24,-4.36,22.41),
             (s*1.87,-5.19,20.73),(s*.61,-d-.51,18.36),(s*.59,-d-.23,16.17)],
             [.61,.68,.49,.26,.21],accent,8,3,.52)
    if k==0:
        bow((0,-5.97,22.39),CRIMSON,.79)
        for z in (18.29,16.49,14.77):
            ball('Botão dourado',(0,-d-(.52 if z>17 else .29),z),.46,GOLDEN,8)
        curl('Corrente',[(.51,-6.07,18.3),(1.68,-6.22,16.33),(3.44,-5.53,15.94),(5,-4.12,17.07)],.164,GOLDEN,6,4)
        jewel((4.96,-4.18,16.52),'ede0a4:7',1.13)
        band('Cinta das costas',15.41,6.83,4.34,1.14,'243d62:7',1.44)
    elif k==10:
        scarf('bf7c32:7')
        band('Cinto',16.32,5.73,4.79,1.74,BROWN)
        buckle((0,-4.87,16.38),TAN)
        pocket((3.37,-3.82,14.79))
        bow((0,4.56,22.76),'bf7c32:7',.92)
    else:
        sash='b72c42:7' if k==2 else '942456:7'
        band('Faixa de seda',15.81,7.34,5.97,2.61,sash)
        band('Galão',15.09,7.46,6.04,.29,GOLDEN)
        jewel((0,-6.08,15.84),'1a9186:13' if k==7 else 'd52646:13',1.18)
        for z in (22.34,20.79,19.11):
            y=-4.91-(22.34-z)*.36
            curl('Fecho trançado',[(-1.51,y,z),(0,y-.34,z-.24),(1.51,y,z)],.171,GOLDEN,6,2)
            for s in (-1,1):ball('Botão',(s*1.51,y,z),.34,GOLDEN,8)
        for s in (-1,1):
            curl('Costura',[(s*3.01,3.29,23.52),(s*2.63,4.42,21.42),
                 (s*1.91,5.36,18.69),(s*1.12,5.38,17.16)],.21,GOLDEN,6,3)
        pocket((4.49,-4.57,14.29),1.05,HIDE if k==2 else BROWN)

def costume(k,root,extra):
    legs(k,root)
    oval('Pescoço',(0,0,24.46),(2.59,2.63,3.38),skin(k),n=14,m=7)
    if k in (1,11):uniform(k)
    elif k in (3,4,5):dresses(k)
    elif k==8:marle()
    else:town(k)
    arms(k,extra)
