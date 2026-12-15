"""Sleeve volumes and arm anatomy for Crono."""
from outfit import (BLUE_TONE,INDIGO,SKY_TONE,SEAM_TONE,curved_strip,SKIN_TONE,
                   SEPIA,SOLE_TONE)
from workshop import *
from hands import hand

GLOSS_TONE='efad7f:9'
SHIRT_TONE='35272b:4'
CARAMEL='865939:7'
SHADOW_TONE='563331:4'
CLOTH_LIGHT_TONE='c78c5b:7'
BISTRE='452631:15'
PINK_TONE='ea9677:10'
WALNUT_TONE='8b4030:9'

def arm(r,i,s):
    r.use(4+i)
    # Slightly flattened faces where the biceps plays against the elbow.
    def flex(u,t,h=0):
        a=u*pi
        c=cos(a);q=sin(a)
        belly=max(0,sin(pi*t))**.77
        sweep=.19*max(0,c)**3*belly
        triceps=.16*max(0,-c)**3*belly
        radius=1.16+.22*(1-t)+.346*belly+h
        return (s*(5.61+.57*t+(radius+.06*belly)*q),
                -.115-.21*t-(radius+sweep+triceps)*c,
                18.08-3.12*t+.045*q)
    def volume(name,fn,n,m,colour,close=True):
        rows=[[fn(2*s*j/n,i/m) for j in range(n)] for i in reversed(range(m+1))]
        finish(name,ringmesh(name,rows,close),(0,0,0),colour)
    volume('Arm • biceps and triceps',flex,28,11,SKIN_TONE)
    for path,w,c,h in [
        ([(.31,.325),(.236,.536),(.227,.722),(.142,.862)],[.002,.049,.036,.002],PINK_TONE,.034),
        ([(.284,.409),(.228,.58),(.22,.674),(.158,.799)],[.003,.016,.02,.002],SEPIA,.056),
        ([(.656,.356),(.724,.646),(.617,.865)],[.004,.026,.002],SEPIA,.045),
        ([(.273,.705),(.305,.787),(.308,.845)],[.003,.012,.002],PINK_TONE,.046)]:
        curved_strip('Arm • shape',flex,path,w,c,h)
    # Cuffed undershirt. A flared inner edge gives it thickness even
    # when that arm points at the camera during the morning stretch.
    def cuff(u,t,h=0):
        a=u*pi
        d=sin(a);q=cos(a)
        shift=sin(a+.53*t)
        wide=1.673+.74*t+.187*sin(pi*t)+.066*sin(3*a+.84*t)
        z=18.07-1.79*t+.33*d+.176*shift+.08*cos(a*3-2*t)
        return (s*(5.71+.241*t+d*(wide+h)),-.061-.061*t-q*(wide+h-.045),z)
    volume('Sleeve • lining',lambda u,t:cuff(u,t,-.063),32,6,SHIRT_TONE)
    volume('Sleeve • welt of twill',lambda u,t:cuff(u,.052+.896*t,.06),36,8,CARAMEL,False)
    for path,w,c,h in [
        ([(-.35,.39),(-.075,.49),(.226,.355),(.43,.148)],[.014,.177,.106,.002],SHADOW_TONE,.107),
        ([(-.197,.497),(.014,.534),(.28,.315)],[.005,.027,.001],BISTRE,.158),
        ([(.068,.85),(.246,.701),(.42,.578)],[.004,.071,.003],CLOTH_LIGHT_TONE,.119),
        ([(.344,.646),(.503,.507),(.622,.43)],[.002,.027,.002],BISTRE,.114),
        ([(.541,.613),(.726,.469),(1.04,.58)],[.003,.09,.005],SHADOW_TONE,.117),
        ([(.664,.796),(.759,.753),(.808,.66)],[.003,.041,.005],CLOTH_LIGHT_TONE,.137)]:
        curved_strip('Sleeve • welt',cuff,path,w,c,h)
    # The edge of the blue fabric is bell-shaped. The back droops over
    # the tan layer, the outside rolls up in a sharp crescent.
    def sleeve(u,t,h=0):
        a=u*pi
        q=sin(a);c=cos(a)
        span=1.04+1.647*max(.0,t)**.61+.156*sin(2.19*pi*t)
        fold=t*t*(.149*sin(4*a-1.31*t)+.066*cos(7*a+1.86*t))
        z=20.95-3.57*t+.55*t*q+.22*t*sin(2*a-.82)+.151*c*t
        return (s*(4.34+1.21*t+q*(span+fold+h)),
                .072-.064*t-c*(span+.304*sin(pi*t)+h+fold),z)
    volume('Sleeve • cotton blue',sleeve,42,14,BLUE_TONE)
    volume('Sleeve • edge turn',lambda u,t:sleeve(u,.935+.063*t,.033),42,2,INDIGO,False)
    curl('Sleeve • border',[sleeve(j/28,1,.053) for j in range(57)],.064,SEAM_TONE,7,1)
    for path,w,c,h in [
        ([(-.174,.31),(.028,.568),(.197,.651),(.337,.806)],[.002,.104,.072,.001],INDIGO,.049),
        ([(-.118,.451),(.058,.612),(.187,.691),(.347,.839)],[.002,.018,.025,.002],SEAM_TONE,.094),
        ([(.131,.474),(.216,.585),(.326,.683)],[.002,.054,.002],SKY_TONE,.054),
        ([(.222,.898),(.319,.849),(.405,.846)],[.003,.039,.003],SKY_TONE,.065),
        ([(.657,.34),(.742,.544),(.834,.645),(.994,.781)],[.002,.044,.061,.001],INDIGO,.047),
        ([(.692,.411),(.807,.63),(.96,.745)],[.003,.019,.001],SEAM_TONE,.084),
        ([(.552,.56),(.659,.729),(.774,.819)],[.002,.048,.002],SKY_TONE,.064)]:
        curved_strip('Sleeve • pleats blue',sleeve,path,w,c,h)
    r.use(6+i)
    oval('Elbow',(6.19*s,-.265,15.09),(1.24,1.247,1.165),SKIN_TONE)
    def forearm(u,t,h=0):
        a=pi*u
        q=sin(a);c=cos(a)
        b=math.exp(-14.08*(t-.398)**2)
        radius=1.096+.421*b+.016*cos(3*a-2*t)+h
        return (s*(6.16+.72*t+(radius+.091*b)*q),-.235-1.297*t-(radius+.063*b)*c,
                15.45-3.89*t+.13*q-.161*c)
    volume('Forearm • muscles',forearm,30,12,SKIN_TONE)
    for path,w,col,h in [
        ([(.242,.083),(.132,.252),(.12,.397),(.075,.557)],[.001,.036,.027,.002],PINK_TONE,.042),
        ([(.247,.077),(.158,.247),(.131,.401),(.083,.52)],[.002,.013,.018,.001],SEPIA,.075),
        ([(.316,.427),(.286,.537),(.261,.689)],[.002,.038,.002],'ffedce:10',.052),
        ([(.627,.302),(.649,.487),(.62,.734)],[.002,.018,.002],SEPIA,.047),
        ([(.606,.447),(.601,.527),(.567,.611)],[.001,.013,.002],PINK_TONE,.058),
        ([(.951,.208),(.911,.319),(.857,.376)],[.003,.019,.002],SEPIA,.061)]:
        curved_strip('Forearm • tension',forearm,path,w,col,h)
    # Flared leather wristband. The cuffs leave enough of the forearm
    # bare to see the tension in the elbow, even at the gameplay scale.
    def bracer(u,t,h=0):
        a=pi*u
        q=sin(a);c=cos(a)
        r=1.537-.166*t-.061*sin(t*pi)+h
        return (s*(6.577+.304*t+r*q),-1.042-.484*t-r*c,
                13.185-1.62*t-.256*c+.136*q+.048*sin(2*a+.62*t))
    volume('Wristband • thickness',bracer,28,7,SOLE_TONE)
    volume('Wristband • hide',lambda u,t:bracer(u,.064+.87*t,.053),32,6,WALNUT_TONE,False)
    for path,w,col,h in [
        ([(.41,.196),(.432,.632),(.35,.86)],[.005,.048,.005],'6c2b2a:9',.083),
        ([(.015,.189),(.094,.337),(.209,.717),(.263,.815)],[.004,.075,.042,.003],GLOSS_TONE,.105),
        ([(.171,.293),(.206,.382),(.274,.598)],[.003,.028,.002],'d27c4d:9',.101),
        ([(.851,.131),(.886,.503),(.816,.882)],[.002,.035,.003],BISTRE,.114)]:
        curved_strip('Wrist • leather',bracer,path,w,col,h)
    hand(s)

def build_arms(r):
    for i,s in enumerate((-1,1)):arm(r,i,s)
