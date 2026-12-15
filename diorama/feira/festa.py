"""Tecidos, insígnias e ornamentos da Feira do Milênio."""
from jardim import *
PAPEL='ffe5a2:7';CORDAO='754128:9';CASTANHA='8e5233:1';VERMELHO='ce294d:7'
GELO='ffe7bd:13';ALECRIM='225264:13';AZULEJO='346a94:7';CREME='fff0c3:7'
CEREJA='e23857:7';BARRA='ffbf45:2';LINHA='412438:15';PESSEGO='ff8258:7'

def estrela(p,r,cor,rot=0,n=5):
    path=[]
    for i in range(2*n):
        t=i*pi/n+radians(rot)
        rad=r*(.41 if i%2 else 1)
        path.append((p[0]+sin(t)*rad,p[2]+cos(t)*rad))
    panel('Estrela',path,p[1],.24,cor,.083)
def tarja(p,c,rad=4):
    cyl('Medalha • borda',p,rad,.72,'633137:9',22,.23,(90,0,0))
    cyl('Medalha • esmalte',pos(p,0,-.43),rad-.38,.57,c,22,.18,(90,0,0))
    hoop('Medalha • filete',pos(p,0,-.77),rad*.87,.26,BARRA,(90,0,0),24,5)
def pata(p,r):
    oval('Carimbo do Gato',pos(p,0,0,-.14*r),(.49*r,.64,.35*r),GELO,n=16,m=8)
    for s in (-1,1):
        for x,z in [(.235,.474),(.586,.19)]:
            oval('Carimbo do Gato',pos(p,x*s*r,0,z*r),(.171*r,.66,.217*r),GELO,(0,23*s,0),12,6)
def gomo(name,nlin,ncol,calc,c,smooth=True):
    vs=[calc(i/nlin,j/ncol) for i in range(nlin+1) for j in range(ncol+1)]
    f=[]
    for i in range(nlin):
        for j in range(ncol):
            k=i*(ncol+1)+j;f.append((k,k+1,k+ncol+2,k+ncol+1))
    return mesh(name,vs,f,c,smooth=smooth)

def tenda(x,y,z=0,r=28,cor=AZULEJO,b=CREME,logo='star',rot=0):
    # Radial cloth gores with overlapping valances. The horseshoe entrance
    # remains open from the ground all the way to the lintel.
    g=group('Tenda',terrain(x,y,z),rot)
    g.scale=(r/28,)*3
    r=28
    cyl('Estrado',(0,0,.41),r*.92,.82,'a97651:1',24,.35)
    cyl('Tapete',(0,-.14,.96),r*.83,.26,'662b41:4',22,.11)
    for i in range(12):
        a,beta=(i-1.5)*pi/6,(i-.5)*pi/6
        def wall(t,s):
            h=t*35
            ra=r*(1.007-.153*t)-.93*cos(6*pi*s)-1.17*sin(pi*s)
            return (ra*sin(a+s*pi/6),-ra*cos(a+s*pi/6),h)
        if i>=3:
            gomo('Fole da tenda',4,12,wall,cor if i%2 else b)
            rod('Vareta de madeira',(r*sin(a),-r*cos(a),.7),(.84*r*sin(a),-.84*r*cos(a),36),.67,CASTANHA,8)
        color=cor if i%2 else b
        def cap(t,s):
            h=34.66+t*29
            ra=(1.16+26.8*(1-t**1.26)**.76)*(1+.047*sin(s*pi))
            return (ra*sin(a+s*pi/6),-ra*cos(a+s*pi/6),h+1.23*sin(pi*t)*sin(pi*s))
        gomo('Setor do toldo',10,6,cap,color)
        if i%2:curl('Galão do toldo',[cap(j/6,0) for j in range(7)],.35,BARRA,n=5,steps=2)
        def aba(t,s):
            ra=28.26+t*1.75+1.18*sin(s*pi)
            u=a+s*pi/6
            return (ra*sin(u),-ra*cos(u),35-t*(5.71+3.52*sin(pi*s)))
        gomo('Franja',2,7,aba,color)
        curl('Franja • ouro',[aba(1,j/7) for j in range(8)],.47,BARRA,n=6,steps=1)
        ball('Conta de ouro',aba(1,0),.91,BARRA,10)
    for s in (-1,1):
        p=(s*19.8,-19.8,0)
        cyl('Mastro lateral',pos(p,0,0,17),1.02,34,CASTANHA,14)
        for j in range(4):
            q=pos(p,s*(j-1.5)*1.76,-.38*abs(j-2),0)
            curl('Cortina aberta',[q,pos(q,.91*s,-1,3.6),pos(q,1.52*s,-.42,13.37),
                 pos(q,-.37*s,-1.62,22.4),pos(q,-4.28*s,-2.18,30.46)],[2.39,2.65,.92,2.97,3.01],
                 cor if j!=1 else b,n=8)
        hoop('Laço',pos(p,1.27*s,-.73,13.44),3.9,.8,BARRA,n=16)
        curl('Cordão de seda',[pos(p,-1*s,-2.21,13.5),pos(p,-2.52*s,-3.18,11.33),pos(p,-3.31*s,-2.89,7.6)],.37,BARRA)
        turn('Borla',pos(p,-3.31*s,-2.89,7.6),[(-3.08,1.22),(-.41,.48),(0,.58)],BARRA,10)
    hoop('Faixa',(0,0,34.65),28.6,.84,BARRA,n=36)
    cyl('Pináculo',(0,0,66),.77,12,CASTANHA,12)
    ball('Ponteira',(0,0,72.4),1.44,BARRA)
    fanion((0,0,70.5),14,7,'d23342')
    p=(0,-29.83,36.7)
    if logo=='paw':
        tarja(p,VERMELHO,8.33);pata(pos(p,0,-1.05),7.7)
        for s in (-1,1):
            estrela((13.8*s,-26.35,38.27),4.14,BARRA,12*s)
    else:
        tarja(p,cor,6.54)
        estrela(pos(p,0,-1.1),4.45,BARRA)
    use()

def fanion(p,w,h,c):
    p=V(p)
    def f(t,s):
        return p+V((s*w,s*1.78*sin(5.6*s),-h*t*(1-s)-s*h*.48+.71*s*sin(5.4*s)))
    gomo('Flâmula',2,8,f,tinta(c,20))

def lamp(p,h=28):
    p=V(p)
    cyl('Pedestal',pos(p,0,0,1.93),3.17,3.86,IRON,12,.26)
    cyl('Poste',pos(p,0,0,h*.5),1.06,h,'313d4e:2',12)
    for j,r in [(3.02,3),(6.4,1.58),(h-2,1.4),(h,2.6)]:
        cyl('Poste • friso',pos(p,0,0,j),r,1.07,BRASS,12,.15)
    turn('Base do lampião',pos(p,0,0,h),[(0,1.88),(2.12,3.91),(2.71,3.87)],IRON,8)
    cyl('Vidros',pos(p,0,0,h+6.1),3.67,6.78,'ffe8a0:16',8,.13)
    for j in range(6):
        a=j*pi/3
        cyl('Chumbo',pos(p,3.54*cos(a),3.54*sin(a),h+6.1),.23,7.12,IRON,6)
    turn('Chapéu do lampião',pos(p,0,0,h+9),[(0,4.32),(.9,4.52),(4.77,1.03)],IRON,8)
    ball('Ponteira',pos(p,0,0,h+14.03),1.05,BRASS)

def baloes(p,pal=None,r=1):
    if not pal:pal=['e43960','fb6184','ea284c']
    p=V(p)
    for j in range(len(pal)):
        t=j*2.43
        q=pos(p,r*(4.9*cos(t)+1.42),r*4.55*sin(t),r*(28+j*6))
        tar=q-V((0,0,r*6.28))
        start=len(G.parts[G.room])
        fio=tinta('754128',21) if G.room in (3,4) else CORDAO
        curl('Barbante',[p,p.lerp(tar,.5)+V((1.33*r,.82*r,0)),tar],.141*r,fio,n=5)
        oval('Balão',q,(5.42*r,5.21*r,6.34*r),tinta(pal[j],21),(3,13*cos(t),1),18,12)
        turn('Nó do balão',tar,[(-1.42*r,.97*r),(0,.35*r)],tinta(pal[j],21),9)
        if G.room in (3,4):
            for ob in G.parts[G.room][start:]:ob['vento']=list(p)
def fileira(a,b,n=9,d=6):
    # Hand-sewn pennants with sagging twine between two posts.
    a,b=V(a),V(b)
    def pt(t):return a.lerp(b,t)-V((0,0,sin(t*pi)*d))
    curl('Fio de bandeirinhas',[pt(j/8)for j in range(9)],.21,CORDAO,6,2)
    for j in range(n):
        color=['d3404a','ffd076','257587','f97663','fff0c2'][j%5]
        def tri(t,s):
            x=(j+.5+(.86-.84*t)*(s-.5))/n
            return pt(x)+V((.45*t,-.83*t+t*sin(1+j*.76)*1.7,-t*8.44))
        gomo('Bandeirinha',4,3,tri,tinta(color,20))

def bandeira(p,s=1,h=49):
    p=V(p)
    turn('Pé da bandeira',p,[(0,3.41),(2.13,3.56),(2.5,3),(4.43,2.62),(5,1.24)],'414956:2',12)
    cyl('Lança de estandarte',pos(p,0,0,h*.5),.81,h,'493d4c:2',12)
    for j in (6,8,h-2,h):
        cyl('Argola',pos(p,0,0,j),1.16,1.11,BARRA,12)
    ball('Remate',pos(p,0,0,h+.87),1.83,BARRA,12)
    rod('Ponta',pos(p,0,0,h+2),pos(p,0,0,h+6.1),1.17,BARRA,8,.12)
    def flag(t,u):
        return pos(p,s*(.8+u*16.77+t*.98),sin(u*4.78)*2.67,-t*(18.2+abs(2*u-1)*6.53)+h-2.52+2.68*u)
    start=len(G.parts[G.room])
    gomo('Estandarte',5,12,flag,tinta('cf254a',20))
    for y in (.09,.93):
        curl('Fio de ouro',[flag(y,j/10) for j in range(11)],.36,tinta('ffbe57',20),n=5,steps=1)
    estrela(pos(flag(.46,.48),0,-2.16),3.4,tinta('ffd56c',20),12)
    if G.room in (3,4):
        for ob in G.parts[G.room][start:]:ob['vento']=[p.x,p.y,1]

