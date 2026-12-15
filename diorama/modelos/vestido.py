"""Vestido da Gina. O avental, o bolso e o bordado seguem as pregas da saia."""
from atelier import *
from traje import skinned,faixa_curva
from retratos import Paper,PELE,MARFIM
from lacos import laco

TERRACOTA='b4472d:4'
TOMATE='c94a2c:4'
CALDA='8a3026:4'
SOMBRA='662332:4'
MARROM='5d2a29:15'
SALMAO='ea7850:4'
JUTA='f4d799:7'
MARFIM_TECIDO='fff0cb:7'
CERZIDO='af7853:15'
INDIGO='224364:4'
AZUL='286078:4'
OURO='f4b049:4'
PAO='dbad76:7'
AREIA='ecce99:7'

def saia(r):
    r.use(0)
    start=len(G.parts[G.room])
    def skirt(u,t,h=0):
        a=pi*u
        b=cos(a);q=sin(a)
        # Deep folds from the waist, widening round the advancing knee.
        k=max(0,t)**.754
        vertical=sin(9*a+.82*t)+.461*sin(15*a-1.89*t)
        fold=(.098+.267*t)*vertical
        drape=.094*sin(a*5-.374*t)+.163*cos(a*7+.93*t)+.076*sin(a*12+.55)
        hem=4.21+drape
        x=5.038+3.49*k+.115*sin(1.46*t*pi)+fold
        y=4.318+2.976*k+fold*.722+.47*sin(t*pi)+.151*max(0,b)
        return V((q*(x+h),-b*(y+h),13.481+(hem-13.481)*t))
    def band(name,surface,n,tone,caps=False,segs=96):
        rows=[[surface(2*j/segs,1-i/n) for j in range(segs)] for i in range(n+1)]
        return finish(name,ringmesh(name,rows,caps),(0,0,0),tone)
    band('Saia • algodão encorpado',skirt,18,TERRACOTA,True)
    def under(u,t,h=0):
        p=skirt(u,.95+.098*t,-.178+h)
        p.z+=.112*t*cos(22*pi*u)
        return p
    band('Saiote • renda',under,4,MARFIM_TECIDO,True)
    for t,thickness,col,h in [(.864,.021,INDIGO,.058),(.901,.045,OURO,.059),
                                (.952,.014,SOMBRA,.053),(.983,.014,PAO,.04)]:
        band('Saia • galão',lambda u,v:skirt(u,t+v*thickness,h),2,col)
    for s in (-1,1):
        def sl(u,t,h):return skirt(s*u,t,h)
        for j in range(7):
            a=.228+j*.125+.013*s
            drift=.064*math.cos(4*j+1.67*s)*s
            span=.84-.187*(j%3)
            faixa_curva('Saia • entrepregas',sl,[(a,.072),(a+drift*.48,.231),(a+drift*.75,.428),(a+drift,span)],
                         [.018,.064,.054,.002],CALDA,.075)
            faixa_curva('Saia • costura',sl,[(a,.091),(a+drift*.35,.229),(a+drift*.694,.39)],
                        [.003,.011,.001],MARROM,.121)
            faixa_curva('Saia • luz',sl,[(a+.041,.277),(a+.046+drift*.746,.613),(a+.035+drift*.963,.821)],
                        [.002,.023,.002],SALMAO,.081)
        faixa_curva('Saia • fenda',sl,[(.557,.182),(.519,.553),(.532,.764),(.516,.846)],
                    [.003,.012,.013,.003],SOMBRA,.092)
    # A shallow fan open towards the floor, with the eyelets gathered
    # in the waistband. An angular raised edge catches the window light.
    def apron(u,t,h=0):
        w=2*u-1
        scallop=.0177*cos(w*pi*6)
        seam=t*(.732-.154*w*w+scallop)
        a=(.217+.037*t)*w+.008*sin(t*2+w*4)
        return skirt(a,seam,.319+.075*sin(7*w-1.78*t)+h)
    skinned('Avental • linho',apron,16,60,MARFIM_TECIDO,False)
    skinned('Avental • barra',lambda u,t:apron(u,.904+t*.096,.063),4,66,JUTA,False)
    curl('Avental • renda',[apron(j/78,1,.078) for j in range(79)],.09,'fffae2:7',8,1)
    curl('Avental • ponto atrás',[apron(j/80,.918,.086) for j in range(81)],.04,CERZIDO,6,1)
    for left in (False,True):
        def edge(u,t,h):return apron(1-u if left else u,t,h)
        curl('Avental • vivo',[edge(.008,j/28,.033) for j in range(29)],.069,AREIA,7,1)
        for pts,w,c,h in [
            ([(.086,.086),(.094,.334),(.073,.643),(.031,.836)],[.005,.072,.04,.002],AREIA,.058),
            ([(.147,.127),(.11,.318),(.096,.56)],[.003,.016,.001],CERZIDO,.115),
            ([(.334,.07),(.296,.272),(.243,.428)],[.002,.059,.001],AREIA,.067),
            ([(.348,.156),(.297,.252),(.271,.334)],[.002,.009,.001],PAO,.1),
            ([(.446,.186),(.398,.42),(.377,.654)],[.003,.062,.002],'fff8e2:7',.062)]:
            faixa_curva('Avental • dobras',edge,pts,w,c,h)
    # A real curved pocket lies a few millimetres above the pleats. A
    # folded lip covers its opening, so the angle never reveals a gap.
    def pocket(u,t,h=0):
        x=2*u-1
        a=.328+.103*x*(1-.138*t)
        b=.383+.33*t-.077*t**4*x*x+.021*x
        relief=.155+.125*(1-t)*(1-x*x)
        return apron(a,b,h+relief)
    skinned('Bolso',pocket,10,20,'fee2aa:7',False)
    skinned('Bolso • ourela',lambda u,t:pocket(u,.137*t,.061),3,22,'d7653e:4',False)
    line=[pocket(0,i/12,.04) for i in range(12)]
    line.extend(pocket(i/16,1,.05) for i in range(17))
    line.extend(pocket(1,1-i/12,.039) for i in range(1,13))
    curl('Bolso • fecho',line,.061,CERZIDO,6,1)
    for j in range(9):
        i=3+j*4
        curl('Bolso • pesponto',[p+V((0,-.075,-.005)) for p in line[i:i+2]],.035,'fff0bf:7',5,1)
    curl('Bolso • sombra',[pocket(i/12,.025,.099) for i in range(13)],.056,MARROM,6,1)
    # The hems are deliberately different: one pocket, one embroidered sprig.
    def stitch(x,z,h):
        return apron(.734+x/13.6,.746-z/6.7,h)
    pen=Paper(stitch)
    pen.line('Bordado • caule',[(-.276,-.48),(.013,.039),(.273,.58)],[.018,.054,.022],'658451:4',.119)
    for x,z,t in [(-.328,.031,-.174),(.225,-.136,.166)]:
        pen.spot('Bordado • folha',x,z,.182,.195,'728344:4',.114,14,t)
    for j in range(5):
        a=j*2*pi/5
        pen.spot('Bordado • pétala',.274+.241*sin(a),.573+.23*cos(a),.16,.16,'cc6846:4',.146,10)
    pen.spot('Bordado • pólen',.267,.579,.123,.113,'f7c241:4',.169,12)

    for ob in G.parts[G.room][start:]:ob['saia']=True

