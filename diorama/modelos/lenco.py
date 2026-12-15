"""Lenço de algodão. Pontas dobradas com silhuetas e vincos diferentes."""
from atelier import *
from traje import skinned,faixa_curva

ACAFRAO='f3ae24:4'
OURO='ffcd37:4'
AMBAR='cc6817:4'
TRIGO='ffe884:4'
SOMBRA='a94a17:4'
LINHA='692415:15'

def gola():
    # Keep the folded lining visible through the narrow notch above
    # the knot, including the low camera angle of the wake-up scene.
    loft('Lenço • forro',[(0,0,20.32,2.95,3.04),(0,0,21.59,3.55,3.32),
                            (0,0,21.891,3.12,2.989),(0,0,22.025,1.94,1.983)],AMBAR,32)
    # A low side knot pulls the bias of the cloth towards one collarbone.
    def wrap(u,t,h=0.):
        a=u*pi
        q=sin(a);c=cos(a)
        d=max(0,cos(a+.338))**3
        high=.57-.2*sin(2*a+t)
        fold=.175*sin(4*a-.7*t)+.082*cos(9*a+2*t)
        wide=.46*sin(pi*t)+.17*cos(3*pi*(t+.03*q))+.13*sin(5*a+4*t)
        rad=4.224+.268*t+wide+fold+h-.233*t
        x=q*rad
        y=-c*(rad-.084+.184*d)
        z=22.246-2.72*t
        z+=high*q+.187*cos(3*a-2.3*t)+.089*cos(5*a+1.21*t)
        z-=d*(.747-.127*t)
        z+=(1-t)*(.154+.327*max(0,-q))
        z+=max(0,-c)*(.578+.148*q)
        return V((x,y,z))
    def ring(t,h=0,dz=0):return [wrap(i/32,t,h)+V((0,0,dz)) for i in range(64)]
    main=[ring(1,-1.3,.51),ring(1,-.403,.012)]+[ring(1-i/20) for i in range(21)]
    main+=[ring(.0,-.16,.074),ring(.0,-.56,.081),ring(.0,-2.52,-.204)]
    finish('Lenço • gola',ringmesh('Gola',main,False,True),(0,0,0),ACAFRAO)
    skinned('Lenço • debrum iluminado',lambda u,t:wrap(2*u,.014+.086*t,.041),2,68,OURO,False)
    curl('Lenço • orla',[wrap(j/36,.022,.056) for j in range(73)],.047,LINHA,7,1)
    for pts,w,c,h in [
        ([(-.166,.481),(-.324,.457),(-.456,.288)],[.002,.062,.001],OURO,.076),
        ([(-.289,.626),(-.445,.532),(-.583,.399)],[.002,.033,.002],AMBAR,.082)]:
        faixa_curva('Lenço • esquerdo',wrap,pts,w,c,h)
    # Strokes follow the paths traced by the two raised folds of the collar.
    for pts,w,c,h in [
        ([(-.154,.716),(.021,.666),(.226,.49),(.381,.188)],[.03,.122,.061,.004],AMBAR,.063),
        ([(-.151,.68),(.034,.609),(.221,.466),(.349,.24)],[.01,.027,.018,.002],LINHA,.106),
        ([(-.123,.568),(.032,.394),(.182,.29),(.321,.134)],[.016,.052,.048,.001],TRIGO,.069),
        ([(-.123,.875),(.091,.809),(.223,.675)],[.003,.048,.001],OURO,.076),
        ([(-.065,.465),(.003,.413),(.066,.321)],[.002,.018,.002],LINHA,.086),
        ([(-.169,.842),(-.228,.603),(-.392,.247)],[.026,.108,.005],AMBAR,.061),
        ([(-.168,.825),(-.231,.591),(-.358,.33)],[.006,.023,.001],LINHA,.107),
        ([(-.236,.509),(-.331,.241),(-.471,.191)],[.003,.063,.001],TRIGO,.056),
        ([(.176,.914),(.429,.734),(.591,.551),(.674,.122)],[.003,.107,.061,.001],AMBAR,.062),
        ([(.256,.893),(.417,.743),(.582,.548),(.636,.353)],[.001,.015,.017,.001],LINHA,.104),
        ([(.373,.58),(.47,.446),(.536,.252)],[.003,.044,.002],OURO,.063),
        ([(.562,.271),(.634,.376),(.796,.491),(.986,.743)],[.003,.038,.084,.004],AMBAR,.051),
        ([(.694,.364),(.838,.531),(.966,.672)],[.002,.017,.001],LINHA,.093),
        ([(-.424,.342),(-.576,.54),(-.726,.487),(-1.106,.274)],[.002,.082,.069,.002],AMBAR,.079),
        ([(-.497,.371),(-.643,.549),(-.802,.468)],[.003,.024,.001],LINHA,.104)]:
        faixa_curva('Gola • pregas',wrap,pts,w,c,h)
    # The small oblique knot gathers four layers into the collarbone.
    def knot(u,t,h=0):
        a=u*pi
        b=sin(pi*t)
        x=(.594+.466*b**.77+h)*sin(a)
        z=1.474*(.5-t)
        return V((-1.734+x-.491*z,-4.188-(.748+.411*b**.79+h)*cos(a),19.09+z+.272*x))
    rings=[[knot(i/18,1-j/10) for i in range(36)] for j in range(11)]
    finish('Lenço • nó',ringmesh('Nó',rings),(0,0,0),OURO)
    for pts,w,c,h in [
        ([(-.507,.38),(-.196,.201),(.065,.38),(.388,.744)],[.002,.129,.103,.012],ACAFRAO,.041),
        ([(-.343,.312),(-.073,.389),(.124,.609),(.21,.926)],[.002,.039,.021,.002],LINHA,.072),
        ([(-.367,.391),(-.146,.53),(-.099,.794)],[.002,.065,.007],TRIGO,.055)]:
        faixa_curva('Nó • dobra',knot,pts,w,c,h)

def ponta(name,sections,flip=False):
    # A broad folded triangle. Hand-placed corners are connected by ruled
    # facets. Only the width and thickness of the turning edge are shared.
    def cloth(u,t,h=0):
        index=max(0,min(len(sections)-2,int(t*(len(sections)-1))))
        k=t*(len(sections)-1)-index
        def cross(line):
            l,r,depth,crease=line
            a=1-min(1,abs(u-crease)/max(.01,crease if u<crease else 1-crease))
            back=sin(pi*u)
            p=V(l).lerp(V(r),u)
            p.y-=depth*(.511*back+.489*a)+h
            p.z+=depth*(.08*back+.18*a)
            p.y+=.146+.661*min(1,(19.-p.z)*.375) - .31*max(0,-p.x-4)/4
            return p
        return cross(sections[index]).lerp(cross(sections[index+1]),k)
    count=(len(sections)-1)*4
    n=16
    rows=[]
    for j in range(count+1):
        front=[cloth(i/n,j/count,.065) for i in range(n+1)]
        back=[cloth(i/n,j/count,-.065) for i in reversed(range(n+1))]
        rows.append(front+back)
    finish(name,ringmesh(name,rows),(0,0,0),OURO if flip else ACAFRAO)
    for side in (0,1):
        curl('Ponta • orla',[cloth(side,j/count,.023) for j in range(count+1)],.055,LINHA,7,1)
    def stripe(points,width,c,h):
        faixa_curva('Ponta • viés',cloth,points,width,c,h,8)
    stripe([(.525,.06),(.522,.255),(.558,.506),(.618,.746),(.56,.927)],
           [.248,.445,.515,.367,.005],ACAFRAO if flip else OURO,.126)
    stripe([(.247,.068),(.24,.287),(.21,.412),(.189,.696)],
           [.032,.161,.106,.002],OURO if flip else AMBAR,.12)
    stripe([(.417,.058),(.377,.176),(.323,.381),(.301,.62)],
           [.012,.046,.042,.002],LINHA,.167)
    stripe([(.737,.061),(.647,.255),(.593,.494),(.54,.764)],
           [.01,.111,.098,.003],TRIGO,.165)
    stripe([(.111,.091),(.299,.183),(.33,.242)],[.012,.072,.002],SOMBRA,.164)

def lenco(r):
    r.use(1);gola()
    r.use(14)
    ponta('Lenço • para o ombro',[
        ((-2.171,-4.64,19.144),(-1.45,-4.83,18.78),.317,.453),
        ((-3.64,-5.03,18.373),(-2.014,-5.16,17.811),.391,.436),
        ((-5.42,-5.41,17.617),(-2.587,-5.28,16.339),.418,.482),
        ((-6.466,-5.426,16.302),(-3.953,-5.406,15.641),.274,.384),
        ((-7.135,-5.21,15.488),(-5.164,-5.288,15.531),.181,.397),
        ((-8.227,-4.932,14.52),(-8.115,-4.934,14.492),.013,.429)])
    ponta('Lenço • sobre a lapela',[
        ((-2.22,-4.79,18.971),(-1.295,-4.91,19.025),.341,.51),
        ((-2.595,-5.331,18.011),(-1.036,-5.12,18.189),.493,.392),
        ((-2.927,-5.747,16.937),(-.648,-5.486,17.258),.378,.297),
        ((-3.262,-5.76,15.526),(-.561,-5.43,16.194),.312,.26),
        ((-1.668,-5.618,14.974),(-.436,-5.336,15.335),.184,.343),
        ((.035,-5.317,14.127),(.121,-5.335,14.122),.016,.51)],True)
