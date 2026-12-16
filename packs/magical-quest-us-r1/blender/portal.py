"""The grinning carved stone gate, used on both sides of the level transition."""
from atelier import *
from garden import leaf, curl
import random

def sculpt(lib):
    b=Brush(lib,'Gate')
    dark='58546b'
    hue='9a91a2'
    ivory='e9e1ca'
    shine='f8edde'
    flint='746e82'
    # Supporting arches around a deep mouth.
    b.box((0,22,22),(77,31,61),8,'383447',WOOD)
    b.box((0,5,18),(57,4,47),1.4,'14132b',INK)
    rng=random.Random(52)
    for s in (-1,1):
        for i in range(5):
            h=rng.uniform(11,16)
            b.box((s*31,10+i*2,h*.5+i*12),(24-i,29,15.1),3.85,
                  rng.choice([dark,hue,flint,'938a92']),MATTE,ry(rng.uniform(-4.4,4.3)))
        # Upright, curving front jamb, and paws.
        b.curve([(29*s,-2,0),(24*s,-2,12),(22*s,-3,31),(24*s,-2,49)],
                lambda t:7+1.46*sin(t*pi),hue,MATTE,16)
        b.curve([(20*s,-3,-2),(18*s,-5,14),(18*s,-5,30),(16*s,-6,38)],
                lambda t:2.71-.81*t,flint,MATTE,10)
        b.box((30*s,-3,4),(32,35,9),3.35,flint,MATTE)
        b.ball((30*s,-9,8),(14,12,9),hue,MATTE,19,9)
        for j in (-1,0,1):
            color=[flint,hue,'b5abb1'][1+j]
            b.ball(((30+j*6)*s,-19,7),(4.71,8.22,6.88),color,MATTE,15,9,rx(-9),.79)
            b.ball(((30+j*6)*s,-24.4,4.61),(3.2,4.71,2.81),'cbc0b9',SATIN,11,6)
    b.ball((0,3,59),(30.65,21,25),hue,MATTE,32,17,shape=.86)
    b.ball((0,-6,63),(27.61,18,21.62),'bfb5b0',MATTE,27,16)
    for s in (-1,1):
        R=ry(38*s)@rx(-12)
        b.lathe((21*s,0,71),[(-7,0),(-4,10.3),(1,11),(8,7.81),(31,0)],
                lambda u,v:mix(flint,'dcd4c7',v),MATTE,18,R)
        b.lathe((21*s,-7,71),[(-4,0),(-2,6.8),(4,6.43),(11,3.22),(25,0)],
                'd8cfc3',SATIN,14,R)
        b.ball((s*11,-19.62,60),(12.46,6.05,17),flint,MATTE,19,12,ry(s*12))
        b.ball((s*10.56,-21.71,60.54),(11.2,5.71,16.63),ivory,SATIN,22,14,ry(s*13))
        b.ball((s*5,-26.3,54.8),(3.3,2.1,6.1),dark,MATTE,14,8)
        b.ball((s*5.76,-28.21,56.34),.98,shine,SATIN,9,6)
        b.ball((s*20,-11.62,46.2),(11.41,11.57,8.68),'bbb2ad',MATTE,18,11,ry(s*-35))
        b.curve([(9.62*s,-24,38),(18.33*s,-20,40),(25.01*s,-20,47),(28*s,-18,48)],
                lambda v:1.72-.96*v,dark,MATTE,9)
        b.box((s*6.75,-23.71,35.77),(9.46,10.65,11.67),2.97,ivory,SATIN,ry(s*-6))
        b.ball((s*9.88,-25.7,44.51),(13.41,11.04,6.62),'d2c8ba',MATTE,19,12)
        for j in range(3):
            b.ball((s*(12.61+2.33*j),-36.67+j*.85,44+(j%2)*1.51),.69,flint,MATTE,7,5)
    b.ball((0,-36.61,48.3),(8.81,6.42,5.82),'797485',SATIN,20,12)
    b.ball((-2.91,-41,50.59),(2.69,1.48,1.07),ivory,SATIN,13,7)
    for i in range(4):
        p=i*4.34
        b.curve([(8,-7,75),(-1,-11,81),(-6-p*.7,-16,85-p*.57),(-15-p,-19,91-p)],
                lambda t:6*(1-t)+.041,'827c8a',MATTE,12)
    for s in (-1,1):
        for k in range(16):
            z=rng.uniform(12,46)
            b.ball((s*(34+rng.uniform(-1,4)),rng.uniform(-2,8),z),rng.uniform(.71,2.82),'65784a',LEAF,8,4)
        for i in range(5):
            leaf(b,(39*s,-10,8),ry(s*(34+i*15)),13,4,-2.01,'abcc56','206348',1,.33)
    curl(b,(36,-12,7),ry(24),16,'93b936')
