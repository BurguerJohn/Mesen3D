"""Animações da praça. Os destinos dos voos são pontos de pouso na própria maquete."""
from festa import *

def pombo(j,p,claro):
    group('Pombo • pérola' if claro else 'Pombo • ardósia',p)
    G.bone=j
    pena,peito,ponta,gola=(('fff2d7','fff9ed','b197a4','f7c7a0') if claro else
                          ('98abc5','d3d9e0','454564','45948a'))
    pena,peito,ponta,gola=[x+':7' for x in (pena,peito,ponta,gola)]
    pata='f68042:9'
    for s in (-1,1):
        rod('Perninha',(s*.88,0,2.16),(s*.88,-.16,.39),.28,pata,7)
        oval('Pé',(s*.88,-.63,.34),(.52,.88,.3),pata,n=8,m=5)
    for k in (-1,0,1):
        oval('Leque da cauda',(k*.77,3.78,3.57),(.86,2.99,.38),ponta,(16,0,-k*11),9,5)
    oval('Peito',(0,.23,3.37),(2.54,3.91,2.39),peito,( -10,0,0),13,8)
    oval('Dorso',(0,1,4.02),(2.45,3.59,1.87),pena,n=11,m=7)
    G.bone=j+1
    oval('Colar',(0,-1.92,4.83),(1.99,2,2.35),gola,(18,0,0),11,7)
    oval('Cabeça',(0,-2.47,6.43),(2.12,2.19,2.17),pena,n=12,m=8)
    rod('Bico',(0,-4.29,6.28),(0,-5.93,5.84),.7,'f7aa39:3',8,.07)
    for s in (-1,1):
        ball('Olho',(s*1.39,-3.92,6.81),.55,'261833:15',9)
        ball('Brilho',(s*1.47,-4.34,6.98),.176,'fffae1:16',7)
    for side,s in enumerate((-1,1)):
        G.bone=j+2+side
        oval('Asa',(s*4.11,.38,4.52),(2.98,2.03,.73),pena,n=11,m=6)
        for x in (4.43,5.52):
            oval('Listra',(s*x,1.15,4.83),(.37,1.31,.36),ponta,(0,0,-s*13),8,5)
        G.bone=j+4+side
        for k in range(4):
            x=8.66-k*.41
            oval('Rêmige',(s*x,-.85+k*.93,4.55),(3.36-k*.31,.74,.4),ponta if k==3 else pena,
                (0,0,s*(k*8-4)),9,5)
    use()

def catavento(j,p,cores):
    group('Cata-vento',p)
    cyl('Haste',(0,1.79,-6.28),.49,15.57,'995135:1',9)
    ball('Ponteira',(0,1.79,1.68),.71,'efb741:2',9)
    rod('Pino',(0,2,0),(0,-.94,0),.56,'bb7140:2',9)
    G.bone=j
    for k in range(4):
        a=k*pi/2
        def ponta(x,z):return x*cos(a)-z*sin(a),x*sin(a)+z*cos(a)
        panel('Papel', [ponta(x,z) for x,z in ((0,0),(2.2,4.8),(-2.45,7.5),(-2.74,3.6))],0,.46,cores[k%2]+':7',.11)
        panel('Dobra',[ponta(x,z) for x,z in ((0,0),(-2.45,7.5),(-2.74,3.6))],-.26,.22,'fff0b9:7',.046)
    ball('Miolo',(0,-.64,0),1.39,'ffc13e:2',11)
    use()

def animados(room,exportar):
    section('17 • O voo dos pombos')
    # Positions use the same compensated terrain coordinates as the visitors.
    # Perches at z=34.5 are relative to the ground under each awning.
    if room==3:
        voos=[(117,119,0,48,80,53,34.5),(152,106,0,-62,168,53,34.5),(157,131,0,-106,181,53,34.5),
              (145,25,0,-39,168,-83,34.5),(175,-25,0,61,154,-83,34.5),(123,-54,0,70,96,-83,34.5)]
        bancas=[(80,53,0,-1),(176,53,0,1),(96,-83,0,-1),(160,-83,0,1),(240,34,0,1)]
    else:
        voos=[(112,81,28,68,99,40,0),(155,74,28,-40,169,42,0),(130,55,28,-117,122,33,0),
              (-151,124,0,32,-128,75,34.5),(-166,88,0,-72,-114,-11,34.5),(-146,71,0,-12,-78,5,34.5)]
        bancas=[(16,3,28,-1),(236,3,28,1),(-128,75,0,-1),(-70,89,0,1),(-128,111,0,1),
                (-70,125,0,-1),(-114,-11,0,-1),(-78,5,0,1)]
    rows=[]
    for i,(x,y,z,a,u,v,h) in enumerate(voos):
        p=terrain(x,y,z)
        j=112+6*i
        pombo(j,p,i in (1,3))
        rows.append((j,*p,*pos(terrain(u,v,z),0,0,h),a))
    if room==4:
        rows.append((148,*pos(terrain(136,22,28),0,-1.7,52),0,0,0,0))
    section('18 • Brinquedos de papel')
    for i,(x,y,z,s) in enumerate(bancas):
        p=pos(terrain(x,y,z),s*14.4,-11.25,39.96)
        catavento(150+i,p,[('e63c58','3985bb'),('289b92','f38933'),('6e56ae','dd4084')][i%3])
        rows.append((150+i,*p,0,0,0,0))
    if exportar:
        with (OUT/f'movimento{room}.bin').open('wb') as out:
            for row in rows:out.write(struct.pack('<I7f',*row))
