"""Visitors that follow individual game objects."""
from fair_costumes import *
EYE_TONE='261926:15'

def person(k,slot,x,y,z,model_scale=.87):
    # Assign bones 20, 23, 26 and so on to the same map slots.
    i=20+3*(k%8)
    extra=64+6*(k%8)
    g=group('Visitor • '+NAMES[k],terrain(x,y,z))
    g.scale=(model_scale,)*3
    G.bone=i
    costume(k,i,extra)
    G.bone=extra
    portrait(k)
    use()
    return (slot,i,*terrain(x,y,z),model_scale,0)

def kitten(i,slot,x,y):
    group('Kitten lost',P(x,y));G.bone=i
    c='eba144:4'
    oval('Body',(0,1.7,5.2),(3.36,5.58,3.82),c)
    extra=64+(i-20)//3*6
    G.bone=extra
    oval('Head',(0,-2.83,8.68),(4.45,3.72,3.79),c)
    for s in (-1,1):
        turn('Ear',(s*2.81,-2.44,11.11),[(0,1.73),(2.68,.16)],c,9)
        oval('Eye',(s*1.64,-6.15,9.25),(.66,.44,.91),EYE_TONE)
        oval('Moustache',(s*.92,-6.28,7.54),(1.43,.69,.97),CREAM_TONE)
        G.bone=i
        for y1 in (-1,4.65):oval('Paw',(s*2.1,y1,2),(1.38,1.47,1.95),c)
        G.bone=extra
    G.bone=extra+1
    curl('Tail',[(0,5,5),(1.33,7,6),(3.31,8,10),(5.84,7.73,11.41)],[1.31,1.21,1,.32],c)
    use()
    return (slot,i,*P(x,y),1,0)

def create(room,do_export=True):
    section('16 • People of fair')
    if room==3:
        vec=[person(0,15,120,79,0),
             person(1,14,184,-81,0),
             person(2,16,48,-44,0),
             person(3,17,146,-1,0,.82),
             person(4,21,216,-65,0,.84),
             person(5,22,88,-9,0,.66),
             person(6,23,168,-168,0,.81),
             person(7,12,256,-44,0)]
    else:
        vec=[person(8,3,184,68,28,1.014),
             person(9,10,-152,-17,0,.91),
             person(10,11,-104,123,0,.91),
             person(11,30,64,4,28),
             kitten(32,13,-72,47)]
    if not do_export:return
    with (OUT/f'visitors{room}.bin').open('wb') as out:
        for row in vec:out.write(struct.pack('<II5f',*row))
