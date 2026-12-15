"""Sala de jantar e estar. A parede de meia altura deixa o patamar visível."""
from moveis import *
from cozinha import pie,plate,fruit

def roundbox(name,p,w,d,h,c,r=3,bev=.13,n=6):
    outline=[]
    for i in range(4):
        sx,sy=((1,1),(-1,1),(-1,-1),(1,-1))[i]
        for j in range(n+1):
            a=(i+j/n)*pi*.5
            outline.append((sx*(w*.5-r)+r*cos(a),sy*(d*.5-r)+r*sin(a)))
    rings=[[(x,y,z) for x,y in outline] for z in (-h*.5,h*.5)]
    data=ringmesh(name,rings)
    bm=bmesh.new()
    bm.from_mesh(data)
    bmesh.ops.bevel(bm,geom=[e for e in bm.edges if abs(e.verts[1].co.z-e.verts[0].co.z)<.001],offset=S*min(.46*h,bev),segments=3,affect='EDGES',clamp_overlap=True)
    for f in bm.faces:f.smooth=abs(f.normal.z)<.998
    bm.to_mesh(data);bm.free()
    return finish(name,data,p,c)

def carpet():
    local('Tapete • caminho de mesa',79.64,143.52)
    linen='eacb93:4'; ruby='a03237:4'; gold='e7ab48:4';sea='256164:4';deep='233b50:4'
    # Each border is a real layer and each tassel a short strand.
    for i,(k,c) in enumerate([(0,deep),(.8,ruby),(1.92,gold),(2.54,sea),(6.71,gold),(7.39,ruby),(8.14,linen)]):
        box('Barra tecida',(0,0,.218+i*.054),(62.91-2*k,94.39-2*k,.385),c,.144)
    def diamond(x,y,k,c,h=.627):
        pts=[(x,y+k,h),(x-k,y,h),(x,y-k,h),(x+k,y,h)]
        mesh('Losango',pts,[(0,1,2,3)],c)
    for side in [-1,1]:
        for i in range(10):
            x=(i-4.5)*5.87
            diamond(x,side*42.59,1.89,linen if i%2 else gold)
            diamond(x,side*42.59,.85,ruby,.67)
        for i in range(14):
            y=(i-6.5)*5.77
            diamond(side*26.82,y,1.91,linen if i%2 else gold)
            diamond(side*26.82,y,.85,ruby,.67)
        for i in range(41):
            u=(i-20)*1.456
            rod('Franja',(u,side*46.89,.28),(u+.22*sin(i),side*(49.33+.51*cos(i)),.22),.38,linen if i%2 else gold,6,.24)
        for i in range(8):
            x=side*19.83;y=(i-3.5)*9.09
            diamond(x,y,2.46,'c78855:4',.764)
            diamond(x,y,1.63,'fde6b2:4',.782)
    for i in range(11):
        for j in range(7):
            x=(j-3)*5.33;y=(i-5)*6.87
            if (j+i)%2==0:diamond(x,y,2.67,'f6d9a1:4',.782)

def dining():
    carpet()
    local('Mesa de jantar',79.92,139.15)
    for i in [-1,1]:
        for j in [-1,1]:spool(i*10.67,j*26.14,.61,18.27,1.87,OAK)
        box('Saia de mesa',(i*11.64,0,16.35),(1.65,54.45,4.08),OAK,.27)
        rod('Travessa',(i*10.72,-26.38,6.29),(i*10.72,26.38,6.29),.91,WALNUT)
        box('Saia de mesa',(0,i*26.14,16.35),(24.44,1.5,4.08),OAK,.27)
    roundbox('Tampo de nogueira',(0,0,18.66),29.69,62.82,2.25,WALNUT,5.79,.61)
    roundbox('Borda',(0,0,19.57),30.01,62.92,.88,HONEY,5.81,.41)
    roundbox('Superfície',(0,0,20.05),28.41,61.34,.74,'a4562c:1',5.23,.29)
    for j in range(-4,5):
        box('Junta',(0,j*6.04,20.433),(28.11,.12,.087),WALNUT,.036)
    # Linen runner, overlaid stitchwork and a scalloped edge
    box('Toalha',(6.96,0,20.51),(10.62,61.1,.21),CREAM,.09)
    for s in (-1,1):
        box('Barra',(6.96+s*4.54,0,20.65),(.39,61.1,.09),RED,.03)
        box('Barra',(6.96+s*3.92,0,20.65),(.17,61.1,.09),RED,.03)
        box('Barra curta',(6.96,s*30.45,20.65),(10.62,.44,.21),RED,.04)
    planter(6.56,.48,20.69,4.45,20)
    plate(-6.82,-3.51,20.47,5.78,BLUE)
    for i in range(4):
        a=1.57*i+.4
        fruit(-6.71+2.45*cos(a),-3.49+2.55*sin(a),20.88,1.78,[RED,CLAY,'febd24:3','dc3c37:3'][i])
    pie(-6.64,14.87,20.49)
    jug(5.92,18.56,20.68,MILK,2.74,6.82)
    plate(6.76,-18.61,20.7,3.39)
    turn('Caneca',(6.72,-18.56,21.27),[(0,1.62),(.36,1.74),(3.16,2.25),(3.16,1.96),(2.67,1.81)],BLUE)
    hoop('Asa',(8.8,-18.56,22.94),1.16,.24,BLUE,(90,0,0),16)
    cyl('Café',(6.72,-18.56,24.16),1.95,.17,'52262a:3')
    chair(72.52,101.86,0,True)
    chair(40.76,132.84,85,True)
    chair(80.29,164.87,178,True)

def settee():
    local('Sofá • capitonê vermelho',152,141.45)
    velvet='b91f37:4';seam='f39453:4';blush='da3042:4'
    for s in (-1,1):
        for t in (-1,1):
            spool(s*17.29,t*8.67,0,6,1.83,WALNUT)
    roundbox('Base',(0,0,5.76),43.24,22.43,3.48,WALNUT,4.38,.53)
    roundbox('Filete inferior',(0,0,7.31),43.4,22.63,.68,HONEY,4.49,.27)
    box('Saia',(0,.13,9.04),(40.93,21.92,4.21),velvet,1.99,seg=4)
    # The silhouette follows the red couch from the SNES background.
    wave=[(-19,18),(-17,19.53),(-14.5,22.09),(-12,23.12),(-8.7,23.32),(-5,24.76),(-2.65,27.10),(0,28.66)]
    wave+= [(-x,y) for x,y in wave[-2::-1]]
    panel('Encosto',[(-19,8),(19,8)]+wave[::-1],9.72,4.26,WALNUT,.71)
    panel('Estofo',[(-18,10),(18,10)]+[(x*.94,z-1.31) for x,z in wave[::-1]],7.62,4.75,velvet,1.11)
    for y,z,r,c in [(9.64,0,1.46,HONEY),(7.74,-.34,.77,BRASS),(5.67,-1.73,.28,seam)]:
        curl('Coroa',[(x,y,v+z) for x,v in wave],r,c,10,4)
    for i in range(-3,4):
        x=i*4.52
        top=20.78-abs(i)*1.41
        oval('Gomo',(x,5.63,15.46),(3.06,1.31,top-14.03),velvet,n=16)
        ball('Botão',(x,4.36,16.71+(i%2)*1.48),.46,BRASS)
    star('Broche',(0,4.52,23.36),2.16,BRASS)
    for s in (-1,1):
        box('Almofada de assento',(s*8.47,-3.34,11.98),(17.03,16.52,4.77),blush,2.22,seg=6)
        curl('Vivo',[(s*16.14,-10.61,12.16),(s*14.95,-11.61,12.11),(s*8.62,-11.64,12.08),(s*2.04,-11.61,12.07),(s*.41,-10.71,12.05)],.21,seam,8)
        box('Braço',(s*19.04,-.13,12.84),(5.44,21.68,9.22),velvet,2.57,seg=4)
        curl('Apoio',[(s*17.89,9.26,18.77),(s*18.47,4.57,17.12),(s*19.25,-8.52,17.44),(s*19.5,-10.7,16.54),(s*19.88,-10.63,14.73)],2.31,OAK,12)
        cyl('Voluta',(s*19.79,-12.21,15.56),2.36,1.6,HONEY,20,.38,(90,0,0))
        cyl('Rosácea',(s*19.79,-13.06,15.56),1.54,.32,BRASS,18,.13,(90,0,0))
        hoop('Tacha',(s*19.79,-13.31,15.56),1.14,.17,BRONZE,(90,0,0),14)
        box('Almofada bordada',(s*12.09,1.14,17.08),(7.32,3.92,7.27),('226b69:4' if s==-1 else 'edaa45:4'),1.78,(-23,s*19,s*12),4)
        star('Bordado',(s*12.39,-.95,17.54),1.79,'ffe2a0:4')

def sitting():
    section('04 • Sala de jantar / tapete e mesa')
    dining()
    section('05 • Sala de estar / sofá e relógio')
    settee()
    local('Relógio da família',151.58,125)
    clock(0,-1.81,34.5,5.37,True)
    picture(-14.18,-1.66,25.3,10.63,13.85,True)
    picture(14.11,-1.71,31.72,11.69,12.28)
    local('Lembranças no patamar',201,65)
    picture(-15.36,-1.89,41.11,12.88,16.95,True)
    picture(14.16,-1.84,31.17,10.69,13.71)
    lantern(0,-4.15,28.67)

