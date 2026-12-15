"""Botas de viagem com costura no peito, vira de couro e polaina de sarja."""
from atelier import *
from traje import faixa_curva

CASTANHA='89412e:9'
COBRE='ac5b3b:9'
SELIM='74302a:9'
CHOCOLATE='4f2427:9'
CAMURCA='cb774c:9'
LUZ='fdba73:9'
ANIL='321929:15'
MEIA='58412f:4'
LONA='846044:4'
TERRA='382731:4'
SOLA='35202a:9'

def botas(r,i,s):
    r.use(10+i)
    x=2.81*s
    def band(name,surf,n,tone,closed=True):
        rows=[[surf(2*s*j/40,i/n) for j in range(40)] for i in range(n+1)]
        finish(name,ringmesh(name,rows,closed),(0,0,0),tone)
    # Woven puttee, tucked under the wide leg and pulled diagonally.
    def wrap(u,t,h=0):
        a=u*pi
        g=sin(a);b=cos(a)
        f=sin(7.3*t+2*g+.28*b)
        radius=1.815+.21*t+.14*f+.078*cos(4*a-3*t)+h-1.13*max(0,(t-.589)/.411)
        return (x+s*g*radius,-b*(radius+.13),3.67+3.335*t+.138*g+.064*sin(5*a+t))
    band('Polaina de sarja',wrap,16,MEIA)
    for pts,w,c,h in [
        ([(-.521,.614),(-.153,.463),(.15,.414),(.459,.492)],[.002,.094,.078,.002],TERRA,.054),
        ([(-.245,.667),(-.081,.495),(.098,.455)],[.003,.032,.004],LONA,.094),
        ([(.043,.443),(.214,.497),(.436,.665)],[.002,.029,.001],ANIL,.087),
        ([(.27,.447),(.36,.536),(.497,.72)],[.002,.05,.001],LONA,.048),
        ([(.765,.342),(.924,.544),(1.115,.585),(1.32,.712)],[.001,.059,.044,.002],TERRA,.055)]:
        faixa_curva('Polaina • prega',wrap,pts,w,c,h)
    turn('Cano de couro',(x,.02,1.11),[(-.02,1.64),(.39,1.83),(1.12,1.851),(1.741,1.94),(2.39,1.89),(2.95,2.11)],SELIM,28)
    # The top is turned out in a loose fold. Its lower edge pulls in
    # around the ankle, with a ridge sloping towards the heel.
    def cuff(u,t,h=0):
        a=pi*u;g=sin(a);b=cos(a)
        fold=.09*sin(3*a-.8*t)+.081*cos(6*a+3*t)
        k=.116*math.cos(pi*(t-.16*g)*2.14)
        radius=2.051+.468*t+fold+k+h
        z=2.734+1.764*t+.207*g+.142*b+.116*sin(2*a+t)+.06*cos(3*a+.48)
        return (x+s*g*radius,-b*(radius+.124),z)
    def row(t,h):return [cuff(s*j/20,t,h) for j in range(40)]
    rows=[row(.02,-.389),row(.0,-.12)]+[row(i/12,.0) for i in range(13)]
    rows.extend((row(.99,-.109),row(.91,-.39),row(.801,-.645)))
    finish('Vira dobrada',ringmesh('Couro',rows,False,True),(0,0,0),COBRE)
    for t,h,w,c in [(.951,.037,.044,CHOCOLATE),(.054,.023,.051,SELIM)]:
        curl('Vira • debrum',[cuff(j/32,t,h) for j in range(65)],w,c,7,1)
    for pts,w,c,h in [
        ([(-.455,.623),(-.204,.46),(.079,.297),(.365,.203),(.589,.27)],[.008,.142,.103,.074,.004],SELIM,.063),
        ([(-.336,.541),(-.135,.399),(.081,.289),(.396,.225)],[.002,.042,.041,.002],ANIL,.092),
        ([(-.261,.706),(-.127,.626),(.021,.504),(.18,.447)],[.003,.077,.042,.001],CAMURCA,.094),
        ([(-.211,.774),(-.066,.672),(.094,.56)],[.002,.033,.003],LUZ,.115),
        ([(.262,.474),(.381,.502),(.567,.748)],[.003,.059,.001],CASTANHA,.071),
        ([(.63,.646),(.834,.493),(1.071,.43),(1.22,.329)],[.002,.102,.084,.002],SELIM,.064),
        ([(.81,.558),(.954,.483),(1.179,.357)],[.003,.036,.003],CHOCOLATE,.097),
        ([(.57,.759),(.697,.748),(.92,.628)],[.003,.042,.001],CAMURCA,.069)]:
        faixa_curva('Vira • couro gasto',cuff,pts,w,c,h)
    r.use(12+i)
    # Wide soles, with a low heel and a slightly raised toe.
    rows=[]
    for z,a,b,y in [(.066,2.18,3.48,-1.41),(.13,2.31,3.62,-1.46),(.43,2.32,3.65,-1.46),(.52,2.22,3.54,-1.41)]:
        rows.append([(x+a*sin(t*pi/14)+s*.61*cos(t*pi/14),y-b*cos(t*pi/14),z+.09*cos(t*pi/14)) for t in range(28)])
    finish('Solado',ringmesh('Solado',rows),(0,0,0),SOLA)
    # The broad toe points slightly outwards, like the existing sole.
    # The contact surface and centre of rotation are unchanged.
    profile=[(.359,2.214,3.485,-1.419,.56),(.525,2.26,3.558,-1.478,.536),
             (.714,2.272,3.609,-1.48,.47),(.926,2.252,3.532,-1.434,.398),
             (1.213,2.136,3.336,-1.351,.373),(1.487,2.049,3.071,-1.111,.291),
             (1.647,2.004,2.811,-.837,.236),(1.744,1.983,2.516,-.612,.196),
             (1.927,1.907,2.24,-.294,.141),(2.19,1.877,2.047,-.127,.076),
             (2.451,1.867,1.959,-.071,.061),(2.762,1.829,1.891,-.012,.02)]
    def shoe(u,t,h=0):
        a=pi*u;g=sin(a);b=cos(a)
        k=t*(len(profile)-1)
        j=max(0,min(len(profile)-2,int(k)))
        z,rx,ry,y,shift=[a+(k-j)*(b-a) for a,b in zip(profile[j],profile[j+1])]
        side=1+.144*g*g
        f=.104*(1-t)*b
        return (x+s*((rx+h)*g*(1+.118*b*b)+shift*b),y-(ry+h)*b*side,z+f)
    band('Bota • biqueira',shoe,22,CASTANHA)
    # Welt and heel counter. A raised iron-dark seam separates the two
    # leather panels on each side of the instep.
    band('Bota • vira da sola',lambda u,t:shoe(u,.114+.064*t,.074),2,COBRE,False)
    curl('Bota • beira',[shoe(j/32,.123,.098) for j in range(65)],.049,CHOCOLATE,7,1)
    def counter(u,t):
        edge=.613+.212*t+.034*sin(pi*t)
        return shoe(edge+(1.-edge)*u*2,.098+.765*t,.041)
    from traje import skinned
    skinned('Contraforte',counter,9,18,SELIM,s>0)
    for side in (-1,1):
        def wing(u,t,h=0):return shoe(u*side,t,h)
        for pts,w,c,h in [
            ([(.177,.611),(.313,.48),(.426,.319),(.467,.155)],[.002,.039,.037,.002],SELIM,.063),
            ([(.19,.673),(.328,.483),(.412,.343),(.468,.143)],[.003,.022,.018,.002],ANIL,.102),
            ([(.316,.581),(.381,.475),(.445,.322)],[.003,.038,.002],CAMURCA,.109),
            ([(.371,.481),(.404,.4),(.448,.276)],[.002,.016,.002],LUZ,.115),
            ([(.644,.183),(.705,.362),(.761,.682),(.808,.846)],[.002,.038,.024,.002],CHOCOLATE,.091),
            ([(.639,.245),(.678,.387),(.726,.507)],[.002,.024,.002],COBRE,.091)]:
            faixa_curva('Bota • peça lateral',wing,pts,w,c,h)
    for pts,w,c,h in [
        ([(-.268,.519),(-.134,.594),(.026,.648),(.226,.6),(.307,.503)],[.002,.048,.031,.029,.002],SELIM,.072),
        ([(-.261,.536),(-.128,.607),(.059,.653),(.272,.56)],[.002,.018,.018,.002],ANIL,.123),
        ([(-.189,.706),(-.085,.726),(.061,.708)],[.002,.032,.002],COBRE,.129),
        ([(-.273,.234),(-.159,.343),(-.076,.405),(.024,.393)],[.004,.049,.039,.001],CAMURCA,.064),
        ([(-.178,.323),(-.102,.401),(-.036,.421)],[.003,.025,.003],LUZ,.113),
        ([(.036,.287),(.076,.418),(.101,.501)],[.003,.025,.001],CHOCOLATE,.083),
        ([(.075,.286),(.102,.373),(.141,.458)],[.002,.017,.001],SELIM,.095)]:
        faixa_curva('Bota • gáspea',shoe,pts,w,c,h)

