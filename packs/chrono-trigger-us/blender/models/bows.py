"""Grosgrain bows with hollow loops and folded ends."""
from workshop import *
from outfit import skinned,curved_strip
from hair import silk

LINEN_TONE='ffedbe:7'
ALMOND_TONE='d9ab78:7'
BEIGE_TONE='b77b50:4'
OUTLINE_TONE='744036:15'
SHELL_TONE='fffce3:7'

def tie_bow(origin,k=1,bun=False):
    def place(x,y,z):
        return V(origin)+k*V((x,y,z))
    def knot(u,t,h=0):
        q=pi*u
        thick=.745+.132*sin(pi*t)+h
        return place(-thick*sin(q)+.419*(t-.5),.34+thick*cos(q),1.083*(1-2*t))
    for s in (-1,1):
        # The knot pinches the middle of a doubled ribbon. Its opening
        # and the return at the far side are visible in profile.
        def loop(u,t,h=0):
            a=(.013+.974*t)*2*pi
            x=.36+4.12*(.5-.5*cos(a))
            width=.56+.783*max(0,sin(a/2))**.91
            d=(u*2-1)*width
            y=.055+.992*sin(a)+.185*cos(pi*.73*d)*sin(a*.5)
            z=.023+x*(.243+.078*s)+.107*cos(a*2)+.057*sin(d*3)
            return place(s*(x-.29*d+.146*d*d-h*cos(a)),
                         y+.137*s*d+.084*x+h*sin(a),z+d)
        skinned('Bow • turn',loop,30,14,LINEN_TONE,s<0)
        for side in (0,1):
            curl('Bow • bias',[loop(side,i/36,.016) for i in range(37)],.053*k,OUTLINE_TONE,7,1)
        for pts,w,c,h in [
            ([(.32,.047),(.401,.196),(.317,.351),(.253,.494)],[.054,.088,.053,.004],ALMOND_TONE,.057),
            ([(.389,.046),(.466,.181),(.486,.297)],[.016,.031,.003],OUTLINE_TONE,.093),
            ([(.639,.19),(.652,.336),(.777,.471)],[.004,.051,.002],SHELL_TONE,.059),
            ([(.78,.638),(.717,.786),(.552,.933)],[.002,.039,.012],ALMOND_TONE,.058)]:
            curved_strip('Bow • fold',loop,pts,w,c,h)
        def section(at,across,width,depth):
            x,y,z=at
            a,b,d=across
            return (place(s*x,y,z),(s*a,b,d),k*width,k*depth)
        if bun:
            path=[section((.286,.056,-.578), (1,.244,.15),.47,.312),
                  section((1.122,.318,-1.44), (1,.314,.077),1.046,.312),
                  section((1.71,.476,-3.17), (1,-.191,.25),1.128,.317),
                  section((2.47,.264,-4.463-.335*s), (.772,-.26,.727),1.101,.313),
                  section((3.297,.129,-5.023-.57*s), (.995,-.054,.452),1.198,.198)]
        else:
            path=[section((.333,.223,-.452), (1,-.21,.321),.65,.18),
                  section((1.13,.625,-1.316), (1,-.237,.191),.957,.28),
                  section((1.91,1.192,-3.17), (.96,-.352,.159),1.182,.311),
                  section((2.291,1.881,-4.356-.292*s), (1,-.239,.26),1.167,.287),
                  section((2.873,2.129,-5.452-.544*s), (.88,.028,-.541*s),1.131,.122)]
        silk('Bow • tip',path,LINEN_TONE,ALMOND_TONE,OUTLINE_TONE)
    rows=[[knot(-2*j/24,1-i/9) for j in range(24)] for i in range(10)]
    finish('Bow • knot',ringmesh('Grosgrain',rows),(0,0,0),ALMOND_TONE)
    skinned('Bow • knot of ribbon',lambda u,t:knot(u*2,.067+.864*t,.059),9,30,LINEN_TONE,False)
    curved_strip('Bow • knot creased',knot,[(-.277,.874),(-.018,.803),(.259,.698)],
                [.002,.038,.002],BEIGE_TONE,.111)
    if bun:
        oval('Bow • medal',place(0,1.176,0),(.684*k,.232*k,.746*k),BRASS)
        oval('Bow • center',place(0,1.344,0),(.411*k,.158*k,.469*k),'277370:3')
        ball('Bow • reflection',place(.091,1.469,.18),.122*k,'dcffff:16')
