"""Square animation and flight paths."""
from festival import *

def pigeon(j,p,lighter_tone):
    group('Pigeon • pearl' if lighter_tone else 'Pigeon • slate',p)
    G.bone=j
    feather_part,chest_shape,tip,collar=(('fff2d7','fff9ed','b197a4','f7c7a0') if lighter_tone else
                          ('98abc5','d3d9e0','454564','45948a'))
    feather_part,chest_shape,tip,collar=[x+':7' for x in (feather_part,chest_shape,tip,collar)]
    paw='f68042:9'
    for s in (-1,1):
        rod('Leg',(s*.88,0,2.16),(s*.88,-.16,.39),.28,paw,7)
        oval('Foot',(s*.88,-.63,.34),(.52,.88,.3),paw,n=8,m=5)
    for k in (-1,0,1):
        oval('Fan of tail',(k*.77,3.78,3.57),(.86,2.99,.38),tip,(16,0,-k*11),9,5)
    oval('Chest',(0,.23,3.37),(2.54,3.91,2.39),chest_shape,( -10,0,0),13,8)
    oval('Back',(0,1,4.02),(2.45,3.59,1.87),feather_part,n=11,m=7)
    G.bone=j+1
    oval('Necklace',(0,-1.92,4.83),(1.99,2,2.35),collar,(18,0,0),11,7)
    oval('Head',(0,-2.47,6.43),(2.12,2.19,2.17),feather_part,n=12,m=8)
    rod('Tip',(0,-4.29,6.28),(0,-5.93,5.84),.7,'f7aa39:3',8,.07)
    for s in (-1,1):
        ball('Eye',(s*1.39,-3.92,6.81),.55,'261833:15',9)
        ball('Shine',(s*1.47,-4.34,6.98),.176,'fffae1:16',7)
    for side,s in enumerate((-1,1)):
        G.bone=j+2+side
        oval('Wing',(s*4.11,.38,4.52),(2.98,2.03,.73),feather_part,n=11,m=6)
        for x in (4.43,5.52):
            oval('Stripe',(s*x,1.15,4.83),(.37,1.31,.36),tip,(0,0,-s*13),8,5)
        G.bone=j+4+side
        for k in range(4):
            x=8.66-k*.41
            oval('Feather',(s*x,-.85+k*.93,4.55),(3.36-k*.31,.74,.4),tip if k==3 else feather_part,
                (0,0,s*(k*8-4)),9,5)
    use()

def pinwheel(j,p,color_set):
    group('Pinwheel-wind',p)
    cyl('Shaft',(0,1.79,-6.28),.49,15.57,'995135:1',9)
    ball('Cap',(0,1.79,1.68),.71,'efb741:2',9)
    rod('Pin',(0,2,0),(0,-.94,0),.56,'bb7140:2',9)
    G.bone=j
    for k in range(4):
        a=k*pi/2
        def tip(x,z):return x*cos(a)-z*sin(a),x*sin(a)+z*cos(a)
        panel('Paper', [tip(x,z) for x,z in ((0,0),(2.2,4.8),(-2.45,7.5),(-2.74,3.6))],0,.46,color_set[k%2]+':7',.11)
        panel('Fold',[tip(x,z) for x,z in ((0,0),(-2.45,7.5),(-2.74,3.6))],-.26,.22,'fff0b9:7',.046)
    ball('Center',(0,-.64,0),1.39,'ffc13e:2',11)
    use()

def animated_props(room,do_export):
    section('17 • O flight of pigeons')
    # Positions use the same compensated terrain coordinates as the visitors.
    # Perches at z=34.5 are relative to the ground under each awning.
    if room==3:
        flights=[(117,119,0,48,80,53,34.5),(152,106,0,-62,168,53,34.5),(157,131,0,-106,181,53,34.5),
              (145,25,0,-39,168,-83,34.5),(175,-25,0,61,154,-83,34.5),(123,-54,0,70,96,-83,34.5)]
        stalls=[(80,53,0,-1),(176,53,0,1),(96,-83,0,-1),(160,-83,0,1),(240,34,0,1)]
    else:
        flights=[(112,81,28,68,99,40,0),(155,74,28,-40,169,42,0),(130,55,28,-117,122,33,0),
              (-151,124,0,32,-128,75,34.5),(-166,88,0,-72,-114,-11,34.5),(-146,71,0,-12,-78,5,34.5)]
        stalls=[(16,3,28,-1),(236,3,28,1),(-128,75,0,-1),(-70,89,0,1),(-128,111,0,1),
                (-70,125,0,-1),(-114,-11,0,-1),(-78,5,0,1)]
    rows=[]
    for i,(x,y,z,a,u,v,h) in enumerate(flights):
        p=terrain(x,y,z)
        j=112+6*i
        pigeon(j,p,i in (1,3))
        rows.append((j,*p,*pos(terrain(u,v,z),0,0,h),a))
    if room==4:
        rows.append((148,*pos(terrain(136,22,28),0,-1.7,52),0,0,0,0))
    section('18 • Toys of paper')
    for i,(x,y,z,s) in enumerate(stalls):
        p=pos(terrain(x,y,z),s*14.4,-11.25,39.96)
        pinwheel(150+i,p,[('e63c58','3985bb'),('289b92','f38933'),('6e56ae','dd4084')][i%3])
        rows.append((150+i,*p,0,0,0,0))
    if do_export:
        with (OUT/f'motion{room}.bin').open('wb') as out:
            for row in rows:out.write(struct.pack('<I7f',*row))
