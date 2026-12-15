"""Gato. Escultura, pintura e pivôs para a arena do festival."""
from atelier import *
from personagens import Rig
RUBI='bc233e:13'
VINHO='841934:13'
GOIABA='e44852:13'
PESSEGO='f57b68:13'
CORAL='fb9980:13'
TINTO='542235:9'
LINHA='331f30:15'
PRETO='1a1925:15'
CHAPA='dfd9b5:2'
CROMO='fff4ce:2'
CINZA='898382:2'
ACO='55505a:2'
PINO='f2b540:2'
OURO='ffe078:2'
LARANJA='ba5b2e:2'
LED='ffcb34:16'
FRENTE=(90,0,0)
COSTAS=(-90,0,0)

def cabeca(r):
    r.add(1,0,'Pescoço',(0,-1,47))
    turn('Colar de aço',(0,-1,46),[(-3,7.4),(1,7.9),(2,7.35),(3.5,6.6)],ACO,32)
    for z in (47.8,49):
        hoop('Anel do colar',(0,-1,z),6.87,.55,LINHA,n=32)
    # Polished rim above and below the wraparound visor.
    p=(0,-1.84,53.8)
    turn('Máscara de vidro fumê',p,[(-4.3,7.2),(-3,8.52),(-1.4,9),(1.1,9.18),(3.5,8.32)],'262130:13',48)
    turn('Filete sob o capacete',p,[(1.34,9.1),(1.55,9.54),(2.5,9.5)],LINHA,48)
    turn('Capacete • esmalte salmão',p,[(1.75,9.54),(1.95,9.85),(2.5,9.88),(4.1,9.62),
        (5.9,8.91),(7.43,7.66),(8.6,6.21),(9.44,4.26),(9.91,2.1),(10.08,.14)],PESSEGO,48)
    hoop('Virola clara',pos(p,0,0,2.16),9.84,.142,CORAL,n=48)
    for x,z,c in [(0,.138,LINHA),(.44,.116,CORAL)]:
        path=[(x,p[1]+y,z+p[2]+a) for y,a in ((-9.89,2.18),(-9.79,3.8),(-9.12,5.7),(-7.91,7.29),
            (-6.17,8.69),(-3.7,9.7),(0,10.04),(3.7,9.7),(6.17,8.69),(7.91,7.29),(9.12,5.7),(9.82,2.24))]
        curl('Friso do topo',path,.23 if not x else .13,c,n=7,steps=3,front=(1,0,0))
    for s in (-1,1):
        # Broad cat ears with chamfered sides and inset enamel.
        q=[(s*x,z) for x,z in ((3.7,61.2),(8.7,59.65),(9.47,60.54),(9.57,66.94),(8.99,67.36),(3.98,63.06))]
        panel('Orelha • aba externa',q,-2.9,3.93,LINHA,.39)
        panel('Esmalte da orelha',[(s*(6.8+(abs(x)-6.8)*.91),62.5+(z-62.5)*.91) for x,z in q],-3,4.06,GOIABA,.27)
        panel('Vincos da orelha',[(s*5.7,62.09),(s*8.65,61.44),(s*8.76,65.86)],-5.12,.34,'742331:13',.18)
        panel('Rebaixo de marfim',[(s*6.72,62.56),(s*8.03,62.23),(s*8.18,64.51)],-5.36,.21,'ffcc92:13',.09)
        side=(0,90*s,0)
        cyl('Fone • base',(s*8.64,-.76,54.5),3.15,1.89,LINHA,20,.15,side)
        cyl('Fone • disco',(s*9.61,-.76,54.5),2.83,1.16,CHAPA,20,.13,side)
        cyl('Fone • miolo',(s*10.22,-.76,54.5),1.79,.47,RUBI,20,.19,side)
        cyl('Eixo do fone',(s*10.5,-.76,54.5),.91,.26,OURO,12,.07,side)
        for k in range(3):
            a=.7+.195*k
            x=s*9.49*sin(a);y=-1.86-9.49*cos(a)
            rod('Rebite do capacete',(x,y,57.65),(x*1.042,(y+1.86)*1.042-1.86,57.79),.24,CROMO,8)
        curl('Reflexo no visor',[(s*6.02,-8.65,54.29),(s*7.15,-7.54,54.02),(s*7.88,-6.32,53.92)],[.02,.22,.04],'645262:15',steps=3)
    r.add(16,1,'Olhar',(0,-10.8,53.17))
    for s in (-1,1):
        posi=(s*3.2,-10.37,53.07)
        oval('Anel âmbar',posi,(1.52,.46,1.73),'c07821:15',(0,0,20*s),24,12)
        oval('Olho aceso',pos(posi,0,-.18,.13),(1.35,.49,1.51),LED,(0,0,20*s),24,12)
        oval('Brilho do olho',pos(posi,-.31,-.57,.57),(.44,.17,.49),'fff8c5:16',n=12,m=8)
    r.add(17,1,'Queixo',(0,-1.8,50.9))
    turn('Mandíbula • sombra',p,[(-6.29,6.02),(-4.27,8.77),(-2.93,9.3),(-2.4,9.2)],LINHA,42)
    turn('Mandíbula • sorriso',p,[(-6.28,6.96),(-5.87,7.67),(-4.94,8.74),(-3.53,9.25),(-2.91,9.39),(-2.73,9.26)],CHAPA,42)
    for i in (-2,-1,0,1,2):
        a=i*.243
        curl('Ranhura do alto-falante',[(rr*sin(a),-1.84-rr*cos(a),53.8+z)
             for z,rr in [(-5.31,8.48),(-4.55,8.99),(-3.27,9.37)]],[.04,.116,.084],ACO,n=6,steps=2)

def casco(r):
    r.add(0,-1,'Carcaça',(0,0,29))
    # One continuous pear-shaped chassis. Raised seams follow the shell.
    loft('Carroceria • vermelho cereja',[(0,0,z,x,y) for z,x,y in [
        (13.4,9,8),(14.7,13.6,11.9),(18,17,13.8),(21.1,19,15.45),
        (24,19.1,16.26),(29.5,18.54,16.56),(36.2,18.2,15.7),(40,17.48,14.37),
        (43.5,15.7,12.72),(46.16,13.2,10.44),(47.88,9.9,8.1),(48.3,7.81,7.1)]],RUBI,48)
    turn('Gola rebitada',(0,-1,46),[(-1,9.3),(1.1,9.64),(1.55,9.42),(1.98,8.89)],VINHO,32)
    hoop('Aro do pescoço',(0,-1,47.7),8.85,.41,LINHA,n=32)
    for s in (-1,1):
        oval('Flanco • aba do quadril',(s*13.8,-1.4,19.5),(6.45,11.8,5.66),GOIABA,(0,-s*8,0),24,12)
        oval('Saia • prata antiga',(s*13.5,-1.57,18.49),(6.69,12.05,4.48),CHAPA,(0,-s*8,0),24,12)
        oval('Anel de borracha',(s*12.64,-1,15.76),(5.82,10.3,2.38),LINHA,n=20,m=10)
        # Torso panel lines and highlight streaks.
        for dx,col,rad in [(0,LINHA,.19),(.37,GOIABA,.099)]:
            curl('Emenda do torso',[(s*(x+dx),y,z) for x,y,z in [(8.4,-6.1,47.24),(10.07,-9.75,44.18),
                (12.9,-10.6,39.33),(14.56,-9.56,33.87),(15.27,-9.4,27.6),(15.98,-8.83,21.17)]],rad,col,n=6)
        for i in range(3):
            x=13.16+i*.51
            oval('Respiro lateral',(s*x,-10.36+i*.53,36.55-i*1.47),(1.53,.42,.43),TINTO,(0,s*11,s*43),10,6)
        for xyz in ((12.24,-11.18,38.94),(14.05,-10.12,31.64),(15.6,-9.24,23.86)):
            x,y,z=xyz;ball('Cravo',(s*x,y,z),.49,PINO)
        cyl('Pivô do quadril',(s*17.74,-8.48,18.8),1.48,1.12,ACO,14,.2,(90,0,41*s))
        oval('Reflexo no ombro',(s*11.24,-10.91,40.73),(.7,.18,1.46),'ff8870:13',(0,26*s,s*38),12,8)
    # Heavy flanged hatch. It opens up to reveal the striped bellows.
    p=(0,-14.72,27.35)
    cyl('Cinta do tambor',p,12.4,3.75,LINHA,44,.41,FRENTE)
    turn('Coroa do tambor',p,[(.53,12.06),(1.96,12.26),(2.69,11.94),(3.15,11.02),(3.21,9.61)],CHAPA,48,FRENTE)
    hoop('Relevo do tambor',pos(p,0,-3.09),10.36,.32,CROMO,FRENTE,48)
    cyl('Fundo do tambor',pos(p,0,-3.26),9.84,.61,ACO,42,.21,FRENTE)
    cyl('Furo do tambor',pos(p,0,-3.67),8.66,.51,PRETO,40,.18,FRENTE)
    for i in range(12):
        a=i*pi/6+.134
        q=pos(p,sin(a)*11.16,-2.98,cos(a)*11.16)
        cyl('Parafuso • bacia',q,.58,.46,ACO,8,.08,FRENTE)
        cyl('Cabeça do parafuso',pos(q,0,-.23),.44,.18,CROMO,6,.03,FRENTE)
    rod('Dobradiça • eixo',(-4.5,-16.34,38.23),(4.5,-16.34,38.23),1.16,ACO,16)
    for x in (-3.87,0,3.87):
        cyl('Mancal',(x,-16.34,38.23),1.61,1.58,PINO,16,.18,(0,90,0))
    r.add(12,0,'Escotilha',(0,-16.34,38.23))
    turn('Tampa • perfil escuro',p,[(3.3,9.6),(3.92,9.83),(4.63,9.63)],LINHA,42,FRENTE)
    turn('Tampa • cobre rosa',p,[(4.61,9.63),(5.42,9.47),(6.65,8.93),(7.91,7.78),
          (9.08,5.93),(9.78,3.86),(10.16,1.95),(10.26,.08)],PESSEGO,42,FRENTE)
    hoop('Tampa • rebordo',pos(p,0,-4.9),9.56,.23,CORAL,FRENTE,42)
    box('Fecho da barriga',pos(p,0,-8.87,-4.66),(5.84,2.31,3.24),RUBI,.77,(25,0,0),3)
    box('Fecho • filete',pos(p,0,-10.27,-4.31),(3.36,.28,.51),CORAL,.1,(25,0,0))
    # Brass throat plate below the belly.
    r.use(0)
    for s,y,c in [(1.17,-11.56,LINHA),(1,-12.18,PINO),(.73,-12.96,LARANJA)]:
        panel('Escudo do festival',[(x*s,9+z*s) for x,z in ((-5.18,6),(5.18,6),(4.32,1.17),(1.62,-5.78),(0,-6.64),(-1.62,-5.78),(-4.32,1.17))],y,1.73,c,.43)
    curl('Brasão dourado',[(-2.5,-13.98,11.24),(0,-14.12,8.5),(2.5,-13.98,11.24)],[.66,.83,.66],OURO)
    # Rear speaker and cooling fins seen when Gato walks north.
    p=(0,14.57,31)
    for y,rad,c in [(0,9.53,LINHA),(1.57,9.07,CHAPA),(2.49,8.22,ACO),(2.91,7.68,PRETO)]:
        cyl('Saída de som',pos(p,0,y),rad,1.86,c,32,.36,COSTAS)
    for i in range(-3,4):
        l=sqrt(7.51**2-(i*1.94)**2)
        box('Grelha do alto-falante',pos(p,0,4,i*1.94),(l*2,.86,1.18),CHAPA,.36,(-18,0,0))
    hoop('Friso traseiro',pos(p,0,3),7.98,.56,OURO,COSTAS,36)
    for x in (-3,0,3):
        box('Saída de ar',(x,13.03,42.21),(1.44,1.13,4.3),VINHO,.34,(27,0,0))

def bracos(r):
    for i,s in enumerate((-1,1)):
        nome=' D' if s<0 else ' E'
        p=(19*s,0,40.2)
        r.add(2+i,0,'Ombro'+nome,p)
        oval('Ombreira',(17.6*s,0,40.8),(6.73,7.4,6.47),RUBI,n=24,m=14)
        q=(22.8*s,-.44,39.9)
        rot=(0,s*94,0)
        cyl('Anel de ombro',q,5.83,1.32,LINHA,24,.18,rot)
        cyl('Carretel',(23.72*s,-.44,39.84),5.36,1.93,PESSEGO,24,.38,rot)
        cyl('Anilha',(24.78*s,-.44,39.76),3.08,.35,TINTO,24,.17,rot)
        cyl('Chaveta',(25.22*s,-.44,39.72),2.58,.72,CHAPA,12,.19,rot)
        cyl('Parafuso',(25.69*s,-.44,39.65),1.42,.52,PINO,6,.13,rot)
        q=(24*s,-.72,30.5)
        rod('Tubo do braço',p,q,3.54,LINHA,18,2.66)
        for j in range(4):
            a=V(p).lerp(V(q),.43+.141*j)
            rod('Lamelas do braço',a,a+unit(V(q)-V(p))*.88,3.58-.21*j,CHAPA if j%2 else ACO,14)
        r.add(4+i,2+i,'Cotovelo'+nome,q)
        ball('Esfera do cotovelo',q,3.39,ACO,16)
        w=(s*24,-3.4,20.8)
        v=unit(V(w)-V(q))
        rot=axis(q,w)
        turn('Braçadeira esmaltada',q,[(-.9,2.84),(-.52,3.75),(1.77,4.23),(5.17,5.48),
            (7.93,5.91),(9.05,5.84),(9.83,5.33)],PESSEGO,28,rot)
        for j,rad,col in ((.67,4.11,VINHO),(1.17,4.13,CORAL),(8.59,5.83,GOIABA),(9.53,5.44,LINHA)):
            hoop('Friso da braçadeira',V(q)+v*j,rad,.23,col,rot,n=26)
        for j in range(7):
            a=2*pi*j/7
            ball('Fivela de punho',V(q)+rot@V((5.74*cos(a),5.74*sin(a),7.81)),.32,CROMO,8)
        r.add(6+i,4+i,'Punho'+nome,w)
        cyl('Aro do punho',w,4.66,1.66,ACO,22,.17,rot)
        oval('Palma',pos(w,0,-.42,-2.53),(4.07,3.7,3.45),LINHA,n=16,m=10)
        for j in range(-1,2):
            q=pos(w,s*j*2.31,-1.74,-3.38+abs(j)*.28)
            box('Dedos • falange',q,(2.09,4.08,4.49),CHAPA,.72,(-8,0,j*3))
            box('Dedos • ponta',pos(q,0,-1.78,.51),(1.95,2.14,2.98),CROMO,.64,(-17,0,0))
        oval('Polegar',pos(w,-s*3.39,-2.09,-1.95),(1.69,2.17,2.22),CHAPA,(8,s*35,0))
    # Hand microphone with a real cage, rings, cable and switch.
    p=(23.8,-5.12,18.49)
    r.add(15,7,'Microfone',p)
    q=pos(p,0,-3,-10.12)
    rod('Cabo de baquelite',pos(p,0,1.71,5.34),q,1.31,ACO,16,1.51)
    rod('Botão',pos(p,0,-1.25,-4.1),pos(p,0,-2.54,-7.62),1.71,LINHA,14)
    rod('Gola do microfone',pos(p,0,-2.1,-7),pos(p,0,-2.98,-10),1.89,PINO,14)
    ball('Grelha do microfone',q,3.39,'434153:2',20)
    for j in range(-2,3):
        hoop('Aro acústico',pos(q,0,0,j*1.08),sqrt(3.44**2-(j*1.08)**2),.17 if j else .31,CHAPA,n=20,m=5)
    for i in range(5):
        hoop('Arame do microfone',q,3.39,.116,CINZA,(90,0,36*i),n=18,m=5)
    curl('Fio do microfone',[pos(p,0,1.71,5.29),pos(p,1.34,3.64,8.8),pos(p,4.26,5.77,5.2),
        pos(p,6.56,6.56,1.34),pos(p,7.29,5.57,4.12),pos(p,4.17,4.69,6.62),pos(p,1.39,3.63,1.17)],.34,LINHA,n=7,steps=5)

def pernas(r):
    for i,s in enumerate((-1,1)):
        nome=' D' if s<0 else ' E'
        p=(10.31*s,0,16.94)
        r.add(8+i,0,'Quadril'+nome,p)
        turn('Perna • biela',p,[(-11,2.3),(-8.72,2.84),(-4,3.74),(-1.61,4.18),(-.2,3.46)],LINHA,16)
        for j in range(3):
            cyl('Fole • perna',pos(p,0,0,-7.16+1.87*j),3.46+.34*j,1.05,CHAPA,16,.21)
        p=(10.31*s,0,6.36)
        r.add(10+i,8+i,'Passo'+nome,p)
        oval('Tornozelo',pos(p,0,.27,1.42),(4.36,4.89,3.66),VINHO,n=20)
        oval('Bota',pos(p,0,-.93,-.43),(5.03,6.37,4.28),GOIABA,n=20)
        oval('Emenda da bota',pos(p,0,-2.28,-3.17),(5.06,6.73,2.11),LINHA,n=18)
        box('Sola',pos(p,0,-1.98,-5.18),(8.56,10.48,2.29),ACO,1.06,(0,0,6*s))
        q=pos(p,.27*s,-4.82,-1.81)
        turn('Bota • bico',q,[(-.64,3.21),(.81,4.28),(1.34,4.33),(2.16,4.05),(6.71,2.16),
             (8.49,.91),(8.92,.48)],CHAPA,20,(101,0,s*9))
        hoop('Rebordo da biqueira',q,4.22,.38,LINHA,(101,0,s*9))
        for j,c,d in ((0,LINHA,2.42),(.29,PINO,2.11),(.81,ACO,.97)):
            cyl('Fivela da bota',pos(p,(4.48+j)*s,-.82,-.14),d,.59,c,12,.17,(0,90,0))

def mola(r):
    p=(0,-18.31,27.35)
    r.add(13,0,'Mola',p)
    helix=[pos(p,3.46*cos(i*pi/6),-.37-i*15/96,3.46*sin(i*pi/6)) for i in range(97)]
    curl('Mola saltitante',helix,.64,CHAPA,8,1)
    rod('Mola • borracha',p,pos(p,0,-15.67),1.84,TINTO,14)
    for i in range(8):
        cyl('Mola • bucha',pos(p,0,-1.88*i),2.14,.97,ACO,12,.13,FRENTE)
    p=pos(p,0,-15.7)
    r.add(14,0,'Luva',p)
    cyl('Pulso da luva',p,4.11,3.47,LINHA,18,.38,FRENTE)
    cyl('Munhequeira',pos(p,0,-1.73),4.11,2.48,CHAPA,18,.29,FRENTE)
    hoop('Costura',pos(p,0,-1.58),4.2,.33,PINO,FRENTE,22)
    oval('Luva • couro',pos(p,0,-5.94,.65),(5.57,5.16,5.19),'ee303b:9',(0,-12,0),24,16)
    oval('Luva • dobra',pos(p,.3,-5.74,-1.8),(4.57,4.75,2.73),VINHO,n=20)
    oval('Luva • polegar',pos(p,-4.09,-4.73,-1.31),(2.56,3.08,2.93),RUBI,(28,-24,0),20)
    curl('Pesponto da luva',[pos(p,x,y,z) for x,y,z in [(4.65,-7.46,-1.26),(3.48,-9.12,-2.15),(.68,-10.62,-2.11),(-2.64,-9.67,-1.8),(-4.17,-7.6,-.36)]],.21,LINHA,n=7)

def gato():
    r=Rig(20,'Gato',136,111)
    casco(r);cabeca(r);bracos(r);pernas(r);mola(r)
    r.finish()
    return r
