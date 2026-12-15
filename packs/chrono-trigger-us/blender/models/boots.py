"""Travel boots with stitched uppers and leather soles."""
from workshop import *
from outfit import curved_strip

CHESTNUT_TONE='89412e:9'
COPPER_TONE='ac5b3b:9'
SADDLE_TONE='74302a:9'
CHOCOLATE='4f2427:9'
SUEDE_TONE='cb774c:9'
LIGHT_TONE='fdba73:9'
INDIGO_TONE='321929:15'
SOCK_TONE='58412f:4'
CANVAS_TONE='846044:4'
EARTH_TONE='382731:4'
SOLE_TONE='35202a:9'

def boots(r,i,s):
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
    band('Gaiter of twill',wrap,16,SOCK_TONE)
    for pts,w,c,h in [
        ([(-.521,.614),(-.153,.463),(.15,.414),(.459,.492)],[.002,.094,.078,.002],EARTH_TONE,.054),
        ([(-.245,.667),(-.081,.495),(.098,.455)],[.003,.032,.004],CANVAS_TONE,.094),
        ([(.043,.443),(.214,.497),(.436,.665)],[.002,.029,.001],INDIGO_TONE,.087),
        ([(.27,.447),(.36,.536),(.497,.72)],[.002,.05,.001],CANVAS_TONE,.048),
        ([(.765,.342),(.924,.544),(1.115,.585),(1.32,.712)],[.001,.059,.044,.002],EARTH_TONE,.055)]:
        curved_strip('Gaiter • pleat',wrap,pts,w,c,h)
    turn('Shaft of leather',(x,.02,1.11),[(-.02,1.64),(.39,1.83),(1.12,1.851),(1.741,1.94),(2.39,1.89),(2.95,2.11)],SADDLE_TONE,28)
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
    finish('Welt folded',ringmesh('Leather',rows,False,True),(0,0,0),COPPER_TONE)
    for t,h,w,c in [(.951,.037,.044,CHOCOLATE),(.054,.023,.051,SADDLE_TONE)]:
        curl('Welt • piping',[cuff(j/32,t,h) for j in range(65)],w,c,7,1)
    for pts,w,c,h in [
        ([(-.455,.623),(-.204,.46),(.079,.297),(.365,.203),(.589,.27)],[.008,.142,.103,.074,.004],SADDLE_TONE,.063),
        ([(-.336,.541),(-.135,.399),(.081,.289),(.396,.225)],[.002,.042,.041,.002],INDIGO_TONE,.092),
        ([(-.261,.706),(-.127,.626),(.021,.504),(.18,.447)],[.003,.077,.042,.001],SUEDE_TONE,.094),
        ([(-.211,.774),(-.066,.672),(.094,.56)],[.002,.033,.003],LIGHT_TONE,.115),
        ([(.262,.474),(.381,.502),(.567,.748)],[.003,.059,.001],CHESTNUT_TONE,.071),
        ([(.63,.646),(.834,.493),(1.071,.43),(1.22,.329)],[.002,.102,.084,.002],SADDLE_TONE,.064),
        ([(.81,.558),(.954,.483),(1.179,.357)],[.003,.036,.003],CHOCOLATE,.097),
        ([(.57,.759),(.697,.748),(.92,.628)],[.003,.042,.001],SUEDE_TONE,.069)]:
        curved_strip('Welt • leather worn',cuff,pts,w,c,h)
    r.use(12+i)
    # Wide soles, with a low heel and a slightly raised toe.
    rows=[]
    for z,a,b,y in [(.066,2.18,3.48,-1.41),(.13,2.31,3.62,-1.46),(.43,2.32,3.65,-1.46),(.52,2.22,3.54,-1.41)]:
        rows.append([(x+a*sin(t*pi/14)+s*.61*cos(t*pi/14),y-b*cos(t*pi/14),z+.09*cos(t*pi/14)) for t in range(28)])
    finish('Outsole',ringmesh('Outsole',rows),(0,0,0),SOLE_TONE)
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
    band('Boot • toe_cap',shoe,22,CHESTNUT_TONE)
    # Welt and heel counter. A raised iron-dark seam separates the two
    # leather panels on each side of the instep.
    band('Boot • welt of sole',lambda u,t:shoe(u,.114+.064*t,.074),2,COPPER_TONE,False)
    curl('Boot • edge',[shoe(j/32,.123,.098) for j in range(65)],.049,CHOCOLATE,7,1)
    def counter(u,t):
        edge=.613+.212*t+.034*sin(pi*t)
        return shoe(edge+(1.-edge)*u*2,.098+.765*t,.041)
    from outfit import skinned
    skinned('Buttress',counter,9,18,SADDLE_TONE,s>0)
    for side in (-1,1):
        def wing(u,t,h=0):return shoe(u*side,t,h)
        for pts,w,c,h in [
            ([(.177,.611),(.313,.48),(.426,.319),(.467,.155)],[.002,.039,.037,.002],SADDLE_TONE,.063),
            ([(.19,.673),(.328,.483),(.412,.343),(.468,.143)],[.003,.022,.018,.002],INDIGO_TONE,.102),
            ([(.316,.581),(.381,.475),(.445,.322)],[.003,.038,.002],SUEDE_TONE,.109),
            ([(.371,.481),(.404,.4),(.448,.276)],[.002,.016,.002],LIGHT_TONE,.115),
            ([(.644,.183),(.705,.362),(.761,.682),(.808,.846)],[.002,.038,.024,.002],CHOCOLATE,.091),
            ([(.639,.245),(.678,.387),(.726,.507)],[.002,.024,.002],COPPER_TONE,.091)]:
            curved_strip('Boot • piece lateral',wing,pts,w,c,h)
    for pts,w,c,h in [
        ([(-.268,.519),(-.134,.594),(.026,.648),(.226,.6),(.307,.503)],[.002,.048,.031,.029,.002],SADDLE_TONE,.072),
        ([(-.261,.536),(-.128,.607),(.059,.653),(.272,.56)],[.002,.018,.018,.002],INDIGO_TONE,.123),
        ([(-.189,.706),(-.085,.726),(.061,.708)],[.002,.032,.002],COPPER_TONE,.129),
        ([(-.273,.234),(-.159,.343),(-.076,.405),(.024,.393)],[.004,.049,.039,.001],SUEDE_TONE,.064),
        ([(-.178,.323),(-.102,.401),(-.036,.421)],[.003,.025,.003],LIGHT_TONE,.113),
        ([(.036,.287),(.076,.418),(.101,.501)],[.003,.025,.001],CHOCOLATE,.083),
        ([(.075,.286),(.102,.373),(.141,.458)],[.002,.017,.001],SADDLE_TONE,.095)]:
        curved_strip('Boot • vamp',shoe,pts,w,c,h)
