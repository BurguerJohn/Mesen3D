"""Silhuetas da feira. Cada visitante pode seguir um objeto do mapa do SNES."""
from trajes_feira import *
OLHO='261926:15'

def pessoa(k,slot,x,y,z,escala=.87):
    # Os mesmos locais de cada mapa recebem os ossos 20, 23, 26...
    i=20+3*(k%8)
    extra=64+6*(k%8)
    g=group('Visitante • '+NAMES[k],terrain(x,y,z))
    g.scale=(escala,)*3
    G.bone=i
    costume(k,i,extra)
    G.bone=extra
    portrait(k)
    use()
    return (slot,i,*terrain(x,y,z),escala,0)

def bichano(i,slot,x,y):
    group('Gatinho perdido',P(x,y));G.bone=i
    c='eba144:4'
    oval('Corpo',(0,1.7,5.2),(3.36,5.58,3.82),c)
    extra=64+(i-20)//3*6
    G.bone=extra
    oval('Cabeça',(0,-2.83,8.68),(4.45,3.72,3.79),c)
    for s in (-1,1):
        turn('Orelha',(s*2.81,-2.44,11.11),[(0,1.73),(2.68,.16)],c,9)
        oval('Olho',(s*1.64,-6.15,9.25),(.66,.44,.91),OLHO)
        oval('Bigode',(s*.92,-6.28,7.54),(1.43,.69,.97),CREME)
        G.bone=i
        for y1 in (-1,4.65):oval('Patinha',(s*2.1,y1,2),(1.38,1.47,1.95),c)
        G.bone=extra
    G.bone=extra+1
    curl('Cauda',[(0,5,5),(1.33,7,6),(3.31,8,10),(5.84,7.73,11.41)],[1.31,1.21,1,.32],c)
    use()
    return (slot,i,*P(x,y),1,0)

def criar(room,exportar=True):
    section('16 • Pessoas da feira')
    if room==3:
        vec=[pessoa(0,15,120,79,0),
             pessoa(1,14,184,-81,0),
             pessoa(2,16,48,-44,0),
             pessoa(3,17,146,-1,0,.82),
             pessoa(4,21,216,-65,0,.84),
             pessoa(5,22,88,-9,0,.66),
             pessoa(6,23,168,-168,0,.81),
             pessoa(7,12,256,-44,0)]
    else:
        vec=[pessoa(8,3,184,68,28,1.014),
             pessoa(9,10,-152,-17,0,.91),
             pessoa(10,11,-104,123,0,.91),
             pessoa(11,30,64,4,28),
             bichano(32,13,-72,47)]
    if not exportar:return
    with (OUT/f'visitantes{room}.bin').open('wb') as out:
        for row in vec:out.write(struct.pack('<II5f',*row))
