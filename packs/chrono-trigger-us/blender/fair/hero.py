"""Crono and props for the battle sequence."""
from workshop import *
from characters import Rig,crono

def accessories(r):
    # Pivot 17 is driven from Crono's right wrist during a battle.
    r.add(16,-1,'Katana of wood',(0,0,0))
    cyl('Handle',(0,0,-.55),.84,8.73,'463044:9',14,.15)
    for j in range(9):
        cyl('Braid',(0,0,-4.03+j*.88),.88,.42,'883939:4',12,.065,(0,16,0))
    cyl('Pommel',(0,0,-4.67),.98,.94,'d6a854:2',16,.13)
    cyl('Guard dark',(0,0,3.88),2.47,.61,'3b2b36:2',20,.16)
    cyl('Ring of guard',(0,0,4.19),2.31,.24,'f9cc67:2',20,.09)
    for j in range(8):
        a=j*.7854
        ball('Stud',(1.87*cos(a),1.87*sin(a),4.26),.18,'fff3bb:2',8)
    # Hand-painted light and dark facets read from either side of the camera.
    rod('Root',(0,0,3.81),(0,0,5.26),1.13,'c47738:2',12)
    for s in (-1,1):
        for k,c in ((-1,'e0a664:1'),(1,'ffd792:1')):
            vs=[];f=[]
            for j in range(18):
                t=j/17
                x=t**2*1.66
                size=(1.05-.41*t)*(1-max(0,(t-.878)/.124)**1.58)
                vs.extend([(x,s*size*.46,5.02+t*26.73),(x+size*k,0,5.02+t*26.73)])
                if j:f.append((2*j-2,2*j-1,2*j+1,2*j))
            mesh('Grain bright',vs,f,c,True)
    curl('Reflection in curve',[(1.05,0,5.08),(1.06,0,12),(1.24,0,19),(1.81,0,28),(1.69,0,31.67)],
        [.12,.14,.15,.16,.01],'fff5cc:16',6,3)
    r.add(17,-1,'Hem',(0,0,0))
    turn('Hem lacquered',(0,0,0),[(0,1.28),(.9,1.33),(9,1.21),(26,.95),(27,.76)],'5d3040:9',16)
    for z,rad in ((.68,1.42),(2.16,1.37),(7,1.36),(26.5,1.03)):
        cyl('Ferrule of belt',(0,0,z),rad,.83,'e6b765:2',14,.15)
    for z in (3.1,3.8,4.5):hoop('Strip',(0,0,z),1.29,.23,'342637:9',n=14)
    use();G.actor=0

def create():
    r=Rig(1,'Crono',143,145,160)
    crono(r)
    G.actor=1
    accessories(r)
    return r
