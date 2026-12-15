"""Gina with a ribbon bun, linen apron and cameo."""
from props import *
from hair import blade,face,INK_TONE,SKIN_TONE,SEPIA
from outfit import mark

SEAWEED_TONE='354335:11'
MOSS_TONE='536331:11'
OLIVE_TONE='778637:11'
LIME_TONE='b3bd54:11'
LEAF_TONE='242c1e:15'
HONEY_TONE='f6d361:4'
STROKE_TONE='bd5e3e:4'
SKIN=SKIN_TONE
WINE_TONE='602533:9'
LEATHER_TONE='9f4934:9'

def chignon():
    from bows import tie_bow
    # Dark roots, olive mid tones and short butter-coloured streaks.
    # Locks share the same brush construction as Crono, not its palette.
    inks=(LEAF_TONE,'30402c:11','97a244:11','adba52:11','fff2bb:16','dfdc79:16')
    def lock(label,p,w,c,normal,depth=1,across=1,light=1):
        blade(label,p,w,c,normal,depth,across,light,inks)
    oval('Hair • root',(-.12,1.47,31.49),(8.48,7.929,7.48),MOSS_TONE,n=38,m=22)
    oval('Hair • nape',(0,4.42,28.49),(7.31,5.34,5.795),SEAWEED_TONE,n=34,m=20)
    for s in (-1,1):
        def one(name,p,w,c,v,depth=1,across=1,light=1):
            lock(name,[(s*x,y,z) for x,y,z in p],w,c,(v[0]*s,v[1],v[2]),depth,s*across,light)
        # A sweep from low behind each ear towards the spiral bun.
        for j in range(4):
            t=j/3
            one('Hair • hairstyle',[(.79,5.44,23.202), (2.91+2.694*t,8.25-3.074*t,25.279),
                 (3.02+4.11*t,8.883-5.447*t,29.414),(2.92+3.554*t,8.492-5.132*t,33.08),
                 (2.193+2.486*t,6.92-1.462*t,35.836),(.714,6.049,37.422)],
                [1.077,1.988,2.434,2.186,1.677,.323],MOSS_TONE if j!=2 else OLIVE_TONE,(.334+t*.51,.947-.459*t,.341),.789,-1,2 if j==3 else j%2)
        one('Nape • cutout',[(3.758,7.023,26.623),(5.357,6.514,25.23),
             (5.637,5.141,23.842),(4.412,4.292,23.216)],
            [1.154,1.395,.682,.015],MOSS_TONE,(.724,.694,.181),.648,1,-1)
        one('Temple',[(4.353,-1.911,34.426),(6.728,-2.788,31.862),
             (7.146,-3.746,29.754),(7.482,-3.894,27.417),(6.538,-4.53,26.762)],
            [1.899,1.743,1.06,.572,.015],MOSS_TONE,(.589,-.91,.147),.644,1,-1)
        one('Curl • in front of ear',[(6.85,-3.278,31.836),(7.477,-3.182,29.736),
             (7.77,-3.426,28.272),(7.312,-4.3,27.146),(6.853,-4.56,27.64)],
            [.667,.708,.49,.286,.008],OLIVE_TONE,(.68,-.903,.088),.693,-1,1)
        # Separate waves. The part is off centre, the longer sweep dips
        # slightly towards the brow and turns up above the ear.
        one('Wave • crown',[(.86-1.503*s,-1.37,37.812),(3.32-1.424*s,-3.969,36.726),
             (5.29-.482*s,-4.326,35.831),(7.297,-2.659,34.535),
             (8.058,.127,33.214),(7.213,3.683,32.871)],
            [1.38,2.297,2.191,2.439,1.639,.14],MOSS_TONE,(.31,-.728,.776),.83,1,-1)
        one('Wave • volume',[(.39-1.721*s,-4.174,36.817),(1.797-1.221*s,-6.124,35.996),
             (4.58-.94*s,-6.241,34.232),(6.981-.417*s,-4.81,33.315-.42*s),
             (7.955,-2.403,33.039),(8.181,.458,33.556)],
            [1.277,2.023,2.311,2.166,1.374,.022],OLIVE_TONE,(.11,-.93,.612),.777,-1,-2)
        one('Wave • fringe',[(.242-1.669*s,-5.461,35.417),(1.472-1.443*s,-6.711,34.377),
             (4.179-1.133*s,-7.013,32.931+.137*s),(6.345-.173*s,-5.913,31.867-.352*s),
             (7.897,-3.773,31.984-.29*s),(8.361,-1.873,32.583),(7.714,.546,33.466)],
            [1.059,2.061,1.974,1.733,1.123,.682,.018],OLIVE_TONE,(.089,-.984,.544),.735,1,2)
    lock('Fringe • comma',[(-1.633,-6.426,34.774),(-2.152,-7.354,32.957),(-1.629,-7.818,31.318),
         (-.519,-7.859,30.429),(.421,-7.773,30.967)],
         [1.044,.966,.687,.351,.012],MOSS_TONE,(0,-1,.427),.61,-1,1)
    lock('Fringe • thread loose',[(-2.321,-6.676,33.571),(-2.562,-7.487,32.274),
         (-2.632,-7.479,31.157),(-3.166,-7.251,30.39)],[.541,.429,.257,.007],
         OLIVE_TONE,(0,-1,.211),.58,1,0)
    # The coil climbs towards the crown, separating from the hair at
    # the neck. The bow is tied beneath the widest point.
    oval('Bun • center',(-.56,7.58,37.72),(4.913,4.932,4.94),MOSS_TONE,n=30,m=18)
    for i in range(9):
        a=2*pi*i/9
        v=V((cos(a),sin(a),0));b=V((-sin(a),cos(a),0))
        p=V((-.51,7.586,37.726))
        path=[p+v*2.319+b*1.626+V((0,0,-3.723)),p+v*3.973+b*.572+V((0,0,-1.377)),
              p+v*4.124-b*.811+V((0,0,1.532)),p+v*2.466-b*1.834+V((0,0,3.818)),
              p-b*1.121+V((0,0,4.938)),p-v*.973-b*.224+V((0,0,4.541))]
        lock('Bun • twist',path,[1.201,1.843,1.883,1.682,1.063,.216],
             OLIVE_TONE if i%2 else MOSS_TONE,v,.856,1,-2 if i in (2,5,7) else 1)
    hoop('Ribbon of crown',(-.364,7.618,34.823),4.95,.576,CREAM,(12,-5,0),40)
    tie_bow((.11,11.675,33.594),1.061,True)

def legs(r):
    for i,s in enumerate((-1,1)):
        x=s*2.79
        r.use(8+i)
        oval('Petticoat',(x,.1,9.44),(2.076,1.957,3.712),CREAM,(-3,s*-3,0),18,12)
        r.use(10+i)
        turn('Half',(x,0,4.67),[(-1.02,1.557),(.351,1.538),(1.335,1.389),(1.737,1.106),(1.913,.633)],'334f62:4',20)
        turn('Boot',(x,.04,2.46),[(0,1.71),(.93,1.91),(2,1.84),(2.49,2.09),(2.8,1.9)],WINE_TONE,18)
        r.use(12+i)
        loft('Outsole',[(x,-1.01,.07,2.03,3.16),(x,-1.01,.26,2.31,3.41),(x,-1.01,.54,2.21,3.25)],INK_TONE)
        loft('Boot',[(x,-1.05,.38,2.21,3.29),(x,-1.07,1.13,2.22,3.52),
            (x,-.98,1.82,2.1,3.14),(x,-.32,2.36,1.87,2.54),(x,-.01,3.47,1.62,1.74)],WINE_TONE)
        curl('Bias',[(x-2.04,-1.7,1.22),(x-1.47,-2.67,2.02),(x,-2.52,2.42),
             (x+1.52,-2.44,2.01),(x+2.11,-1.91,1.22)],.175,LEATHER_TONE)
        ball('Buckle',(x,-2.61,2.47),.42,GOLD)

def arms(r):
    for i,s in enumerate((-1,1)):
        a=4.97*s;b=6.15*s;d=6.53*s
        r.use(4+i)
        rod('Arm',(a,0,19.71),(b,-.31,14.91),1.31,SKIN,end=1.16)
        rows=[]
        for z,x,y,u in [(16.48,5.91,-.18,1.91),(17.04,5.86,-.14,2.43),(17.97,5.61,-.11,2.64),
                         (19.35,5.14,0,2.56),(20.56,4.93,.12,2.07),(21.26,4.78,.17,1.31),(21.54,4.71,.16,.46)]:
            row=[]
            for k in range(36):
                t=k*pi/18
                radius=u+.09*sin(8*t+.36*z)+.13*max(0,18-z)*sin(7*t)
                row.append((x+radius*sin(t),y-radius*cos(t),z+.13*sin(4*t)))
            rows.append([(x*s,y,z) for x,y,z in row[::s]])
        finish('Sleeve puffed',ringmesh('Linen',rows),(0,0,0),PAGE)
        turn('Cuff',(5.99*s,-.23,16.49),[(-.52,1.77),(-.31,1.97),(.4,1.99),(.57,1.83)],CREAM,22,(-6,-12*s,0))
        hoop('Bias',(6.04*s,-.24,16.21),1.94,.118,STROKE_TONE,(-6,-12*s,0),22)
        for j in (-1,0,1):
            mark([(6.02+j*.69,-2.27,16.93),(6.01+j*.79,-2.79,17.58),(5.74+j*.87,-2.42,18.39+.34*j)],'8c5d46:15',.064,s=s)
        r.use(6+i)
        ball('Elbow',(b,-.31,15.04),1.19,SKIN)
        loft('Forearm',[(d,-1.51,11.04,1.04,.97),(6.49*s,-1.34,12.41,1.06,1.04),
            (6.35*s,-.74,13.87,1.38,1.41),(b,-.31,15.13,1.17,1.2)],SKIN,18)
        hoop('Bracelet',(d,-1.39,11.88),1.15,.177,BRASS,(-17,-5*s,0),22)
        from hands import hand
        hand(s,True)

def mother(r):
    r.humanoid(True)
    arms(r);legs(r)
    dress='ab452c:4'; top='c64b32:4'; trim='f69842:4'; band='284960:4'
    from dress import dress_skirt
    dress_skirt(r)
    r.use(1)
    loft('Bodice',[(0,0,12.58,4.63,3.75),(0,0,13.89,4.34,3.57),(0,0,17.09,5.13,3.84),
          (0,0,19,5.62,3.96),(0,0,20.38,4.75,3.68),(0,0,21.4,2.73,2.4)],top,24)
    cyl('Neck',(0,0,21.41),2.73,4.22,SKIN)
    for i in [-1,1]:
        pts=[(i*3.32,3.26,13.24),(i*4.16,2.36,19.73),(i*3.71,0,21.17),(i*3.73,-3.22,19.88),(i*2.67,-3.64,16.36),(i*2.37,-3.66,14.11)]
        curl('Strap of apron',pts,.84,PAGE,9,4,.46)
        oval('Collar',(i*1.88,-3.41,20.34),(2.16,.98,1.25),CREAM,(-23,i*14,0))
    bib=[];quads=[]
    for j in range(8):
        t=j/7
        for i in range(17):
            u=i/8-1
            x=(2.49+.72*t)*u
            z=13.21+t*(5.27+.89*u**2)
            y=-4.41+.98*u**2-.044*sin(11*u+t)
            k=len(bib)
            bib.append((x,y,z))
            if j and i:quads.append((k-18,k-17,k,k-1))
    mesh('Apron • bib',bib,quads,PAGE,True)
    curl('Grosgrain',bib[-17:],.148,CREAM,8,1)
    star('Sun embroidery',(0,-4.48,16.46),1.12,CLAY)
    ball('Cameo',(0,-4.16,20.33),1.04,BRASS)
    oval('Turquoise',(0,-4.86,20.33),(.61,.44,.75),BLUE)
    loft('Band',[(0,0,12.61,5.38,4.89),(0,0,13.04,5.47,4.94),(0,0,14.36,4.93,4.84)],band,24)
    for i in [-1,1]:
        box('Embroidery',(i*2.24,-4.45,13.47),(1.73,.34,.49),BRASS,.14,(0,0,i*22))
    oval('Button of mother-of-pearl',(0,-4.98,13.51),(.59,.28,.51),GOLD)
    for s in (-1,1):
        mark([(1.13,-4.51,14.55),(1.22,-4.54,15.28),(1.97,-4.34,16.22)],'a57f56:15',.06,s=s)
    r.use(14)
    for s in [-1,1]:
        oval('Bow of apron',(s*2.21,4.87,13.52),(2.61,1.18,1.45),CREAM,(-16,-18*s,0))
        curl('Bow',[(0,5.23,13.11),(s*1.64,5.98,11.44),(s*2.36,6.92,8.49),(s*3.22,7.13,7.86)],[.66,.95,.83,.62],PAGE,10,4,.41,(0,1,0))
    ball('Knot',(0,5.26,13.51),1.37,CREAM)
    face(r,True)
    chignon()
    r.finish()
