#pragma once
#include "publico.h"
// Local animation clocks advance by emulated frames. All state changes are
// observations of CT's two actor lists, action scripts and displayed sprites.
inline float lengthV(V d) {return sqrtf(dot(d,d));}
inline Mat basis(V axis,V guide) {
    V z=unit(axis),x=unit(cross(guide,z));
    if(dot(x,x)<.1f)x=unit(cross(V{1,0,0},z));
    return {x,cross(z,x),z,{}};
}
inline Mat invR(const Mat& m) {return {{m.i.x,m.j.x,m.k.x},{m.i.y,m.j.y,m.k.y},{m.i.z,m.j.z,m.k.z},{}};}
inline Mat pointPart(V pivot,V oldAxis,V to,V axis,V guide={0,-1,0},V normal={0,-1,0}) {
    Mat r=basis(axis,normal)*invR(basis(oldAxis,guide));
    r.t=to-r.dir(pivot);return r;
}
inline float pulse(float t,float a,float b,float c,float d) {return smooth(a,b,t)*(1-smooth(c,d,t));}
inline float approach(float v,float t,float speed,int elapsed) {
    return mix(v,t,1-powf(1.f-speed,float(elapsed)));
}
inline V ground(V p,float h){p.y-=h*(.76f/.65f);p.z+=h;return p;}
inline float heading(V d) {return atan2f(d.x,-d.y)/deg;}
inline V upAxis(float yaw,float pitch){
    return {-sinf(yaw*deg)*sinf(pitch*deg),cosf(yaw*deg)*sinf(pitch*deg),cosf(pitch*deg)};
}
struct Cue {
    float time=1000;
    bool on=false;
    bool tick(bool active,int dt) {
        bool start=active&&!on;
        time=start?0.f:min(2000.f,time+dt);on=active;return start;
    }
};
#include "apoio.h"
struct Show {
    Footwork footwork;
    float lagWind=0,lagDrive=0,lagHit=0,lagArc=0;
    Visitors crowd;
    FairFrame f{};
    Pin pins[64]{};
    Mat mech[64]{};
    V hero{},robot{},hit{},blow{},tip{},hilt{},leftHand{},chin{};
    V before{},robotBefore{},soles[4]{};
    float flourish=0,drive=0,landing=0;
    float front=0,stance=0,breath=0,pace=0,step=0,raise=0,voice=0,look=0,shout=0;
    float predicted=54,retreat=0,hop=0,contactBlend=0,headroom=0;
    float hurt=0,incoming=0,hitTime=1000,cutTime=1000,wince=1000,highCut=0,sweepTime=1000;
    float wind=0,arc=0,back=0,lunge=0,jump=0,punch=0,lid=0,glow=0;
    float fall=0,slump=0,cheer=0,arena=0,lights=0,spin=0,dash=0,crescendo=0;
    int dt=1,rows=0,top=0,bottom=0,n=0,slashes=0;
    bool battle=false,duel=false,first=true,critical=false,counter=false;
    bool cursor=false,selected=false,playerHit=false,robotHit=false;
    int digits=-1,numberY=0,numberX=0,numberSide=0;
    bool loaded=false;
    Cue attack,flurry,piston,recital,voiceStart,prize,fallen,impact,effect;
    void rig() {
        if(loaded)return;
        auto data=readAsset("palco.bin");
        require(data.size()==sizeof(pins),"Pivos do palco");
        memcpy(pins,data.data(),sizeof(pins));
        for(int i=0;i<64;i++)require(pins[i].parent<64,"Junta do palco");
        loaded=true;
    }
    void observe(const HouseFrame& frame) {
        cursor=selected=playerHit=robotHit=false;
        digits=-1;
        int digit[4],pos[4],count=0;
        for(int i=0;i<128;++i) {
            auto* q=frame.oam+i*4;
            int x=q[0]-((frame.oam[512+(i>>2)]>>((i&3)*2))&1)*256;
            int y=q[1],id=q[2]+((q[3]&1)<<8),pal=(q[3]>>1)&7;
            if(x<0 || y>=224)continue;
            if(pal==4&&id==0x68)robotHit=true;
            if(pal==4&&id==8)playerHit=true;
            if(i==0 && x>0 && y>0 && pal==1 && (q[3]&48)==48 && id==0)cursor=true;
            if(i==0 && pal==1 && id==6)selected=true;
            if(id>=0x190 && id<=0x199 && pal==0 && count<4){
                int j=count++;
                while(j>0&&pos[j-1]>x){pos[j]=pos[j-1];digit[j]=digit[j-1];--j;}
                digit[j]=id-0x190;pos[j]=x;numberY=y;
            }
        }
        if(count>0){
            digits=0;for(int i=0;i<count;++i)digits=10*digits+digit[i];
            numberX=(pos[0]+pos[count-1]+8)/2;
            numberSide=(f.script>>8)==0xce?1:0;
        }
        int maxRow=0;
        rows=top=bottom=0;
        for(int i=0;i<224;++i)if(frame.lines[i]==16){
            ++rows;maxRow=max(maxRow,i);if(i<112)++top;else ++bottom;
        }
        if(maxRow>205 && bottom>20)bottom+=13;
    }
    void take(const HouseFrame& frame,bool reset,int delta) {
        first=reset;dt=delta;n=frame.number;
        if(reset) {
            auto keep=loaded;
            Show start{};
            if(keep){memcpy(start.pins,pins,sizeof(pins));start.loaded=true;}
            *this=start;dt=delta;n=frame.number;
        }
        rig();
        require(f.read(frame),"Quadro invalido na feira");
        duel=frame.room==5;battle=duel&&f.battle();
        observe(frame);
        float time=n/60.f;
        breath=sinf(time*2.66f);pace=sinf(time*5.31f);
        auto follow=[&](float& value,float dest,float coeff){value=first?dest:approach(value,dest,coeff,dt);};
        auto& c=f.fighter[0];auto& g=f.fighter[3];
        auto& a=f.field[1];auto& b=f.field[8];
        before=hero;robotBefore=robot;
        hero=mapPos(float(a.x+f.sx),float(a.y+f.sy));
        robot=mapPos(float(b.x+f.sx),float(b.y+f.sy));
        if(battle){
            hero=mapPos(c.x,c.y);
            robot=mapPos(g.x,g.y);
        }
        if(!duel)robot={0,0,-900};
        if(first){before=hero;robotBefore=robot;}
        // Direct page contains the current battle animation script. Sprite
        // palette changes identify the exact contact, including each critical.
        // A command can stay latched through a second ATB turn. $94 and
        // $45 indicate that the turn has actually started (or resumed).
        bool normal=battle&&f.command==0x93ee&&(f.effect==64||f.phase==255);
        if(attack.tick(normal,dt)){
            critical=false;flourish=0;slashes=0;cutTime=1000;
            float range=lengthV(hero-robot);
            predicted=43.f+10.f*smooth(42,60,range);
        }
        if(normal && f.script==0xce04)critical=true;
        // The critical flag arrives partway through the backswing.
        // Blend in the alternate wrist and leg pose instead of snapping.
        follow(flourish,critical?1.f:0.f,.285f);
        if(impact.tick(battle&&robotHit,dt)){
            ++slashes;hitTime=0;cutTime=0;
        }else{hitTime+=dt;cutTime+=dt;}
        if(effect.tick(battle&&playerHit,dt))wince=0;else wince+=dt;
        // The counter's script starts before the glove animation, and its
        // seventh connection outlasts that animation. Watch each flash.
        bool combo=battle&&f.script==0xcd7b;
        bool begin=flurry.tick(combo,dt);
        if(begin){
            counter=true;
            if(first&&!playerHit&&f.animation!=7)flurry.time=200;
        }
        if(piston.tick(battle&&f.animation==7,dt)){
            counter=combo;
            if(combo&&flurry.time>=120)flurry.time=4;
        }
        recital.tick(battle&&f.animation==6,dt);
        bool song=duel&&!battle&&b.action==6;
        voiceStart.tick(song,dt);
        prize.tick(battle&&g.hp==0,dt);
        // The game already restores 1 HP while Crono's knockdown is
        // still on screen. Look for that actual drawing across the handoff.
        bool down=false;
        if(duel&&!battle&&f.fieldHp<=1){
            uint32_t hash=2166136261u;
            for(int i=256;i<512;++i)hash=(hash^frame.tiles[i])*16777619u;
            down=hash==0xb1e69d96u;
        }
        fallen.tick((battle&&c.hp==0)||down,dt);
        follow(slump,prize.on?1.f:0.f,.105f);
        follow(fall,fallen.on?1.f:0.f,.086f);
        follow(cheer,prize.on?smooth(5,32,prize.time):0.f,.144f);
        follow(stance,battle||down?1.f:0.f,.13f);
        follow(arena,battle||down||song?1.f:0.f,.065f);
        follow(lights,recital.on?1.f:0.f,.085f);
        follow(voice,song||recital.on?1.f:0.f,.129f);
        float t=attack.time;
        bool second=critical&&slashes==1&&normal;
        float p=slashes?cutTime:min(-1.4f,t-predicted);
        if(!normal && cutTime>47)p=1000;
        wind=pulse(p,-45,-15,-8,1);
        arc=pulse(p,-8,1,5,second?19.f:27.f);
        back=pulse(p,-10,4,11,second?23.f:34.f);
        contactBlend=pulse(p,-7,-.38f,.58f,7);
        sweepTime=p;
        if(second) {
            // Recover from the first cut before raising the arm for the
            // return stroke. The second contact is observed independently.
            float ret=min(-1.4f,cutTime-43);
            if(cutTime>24)sweepTime=ret;
            wind+=pulse(ret,-34,-18,-8,1);
            arc+=pulse(ret,-8,1,6,27);
            back+=pulse(ret,-10,4,12,34);
            contactBlend+=pulse(ret,-7,-.38f,.58f,7);
        }
        float until=predicted+(critical?43.f:0.f);
        lunge=normal?pulse(t,9,33,until+14,until+35):0.f;
        jump=normal?mix(3.3f,7.4f,flourish)*pulse(t,18,predicted-9,predicted-5,predicted+11):0.f;
        hop=normal?pulse(t,until+15,until+30,until+34,until+46):0.f;
        jump+=hop*(critical?2.67f:1.23f);
        drive=normal?pulse(t,11,24,predicted-12,predicted+1):0;
        landing=normal?pulse(t,predicted+5,predicted+12,predicted+14,predicted+22):0;
        hurt=pulse(hitTime,-.74f,3.26f,5,23)*(.83f+.17f*cosf((hitTime-3)*.46f));
        glow=1-smooth(1,7.4f,hitTime);
        incoming=pulse(wince,-.69f,2.45f,3.9f,14)*(.74f+.26f*cosf((wince-2)*.43f));
        follow(lagWind,wind,.19f);
        follow(lagDrive,drive-hop,.19f);
        follow(lagHit,incoming,.18f);
        follow(lagArc,arc,.21f);
        float d=counter?flurry.time:piston.time;
        if(counter) {
            float delay=clamp(wince,0.f,16.f);
            // A short overshoot, full recoil and a second wind-up. The
            // flash edge resets the phase even if the renderer lost frames.
            float beat=1.f-.74f*pulse(delay,1,8,9,15);
            if(wince<1.5f)d=max(d,2.f);
            punch=pulse(d,0,2,101,111)*beat;
            lid=pulse(d,-.5f,2,109,118);
            if(!flurry.on)punch=lid=0;
        } else {
            punch=pulse(d,14,26,30,44);
            lid=pulse(d,0,9,42,51);
            if(!battle)punch=lid=0;
        }
        float emote=duel&&(!battle&&b.action==3)?1.f:0.f;
        float expose=(lid>.03f||fallen.on)?1.f:emote;
        follow(raise,expose,.208f);
        float stride=lengthV(robot-robotBefore);
        step+=min(stride,.67f*dt)*.29f;
        float want=duel&&stride>.3f&&stride<9.f?1.f:0.f;
        follow(retreat,duel&&!battle&&b.facing==0&&b.action==1?1.f:0.f,.163f);
        dash=first?0.f:clamp(dash+dt*(want?.25f:-.049f),0.f,1.f);
        float targetAngle=0;
        float guard=mix(35.4f,59.7f,smooth(.09f,.92f,stance));
        if(battle){
            V gap=hero-robot;
            float dist=lengthV(gap);
            V dir=dist<1?V{0,-1,0}:unit(gap);
            // The original sprites can overlap. Reserve the actual depth of
            // the rounded cover and room for the guard. During the first
            // critical stroke the right arm reaches higher and further out.
            highCut=flourish*(slashes==0?1.f:slashes==1?1-smooth(5,32,hitTime):0.f);
            float clear=mix(mix(guard,mix(52.52f,58.48f,highCut),lunge),57.3f,cheer);
            if(dist<clear)hero=robot+dir*clear;
            targetAngle=heading(dir)*.7f-16.f;
        }
        if(duel && !battle){
            V gap=hero-robot;
            // Keep his landing position while the game hands a knockout
            // back to the field script. Release it as he gets up.
            float clear=mix(guard,57.3f,cheer);
            if(lengthV(gap)<clear&&lengthV(gap)>2)hero=robot+unit(gap)*clear;
            if(lengthV(gap)<86)targetAngle=clamp(heading(gap),-32.f,32.f)*.47f;
            targetAngle=mix(targetAngle,-171.f,retreat);
        }
        // Reserve room for native result windows during the recovery
        // from an out-of-range attack, and across both reward screens.
        bool report=attack.on&&slashes&&hitTime>7&&lengthV(robot-hero)>64;
        follow(headroom,battle&&(top>=15||prize.on||report)?1.f:0.f,
               top>=15?.17f:report||prize.on?.097f:.032f);
        if(voice>.1f)targetAngle=mix(targetAngle,-24.f+8*pace,voice);
        if(punch>.04f)targetAngle=mix(targetAngle,heading(hero-robot),punch);
        follow(front,targetAngle,.148f);
        follow(look,duel?clamp(heading(hero-robot)-front,-28.f,28.f)*(1-retreat):0.f,.23f);
        shout=voice*sat(.55f+.41f*sinf(time*19)+.24f*sinf(time*30.7f));
    }

    // Rotate in the plane of the two directions, retaining the original
    // roll of each joint. Motions here are small, far from antiparallel.
    static Mat reach(Mat m,V anchor,V from,V to,V offset={}) {
        V a=unit(from-anchor),b=unit(to-anchor),axis=cross(a,b);
        float k=1.f/max(1.e-4f,1.f+dot(a,b));
        auto turn=[&](V x){V p=cross(axis,x);return x+p+cross(axis,p)*k;};
        return {turn(m.i),turn(m.j),turn(m.k),anchor+offset+turn(m.t-anchor)};
    }
    V settleWrist(Actors& actor,V hand,V target) {
        auto& arm=actor.world[5];
        auto& forearm=actor.world[7];
        V shoulder=arm.pt(actor.pivot[5].pos);
        V elbow=forearm.pt(actor.pivot[7].pos);
        float first=lengthV(elbow-shoulder),second=lengthV(hand-elbow);
        V toward=unit(target-shoulder);
        float d=clamp(lengthV(target-shoulder),abs(first-second)+.001f,first+second-.001f);
        float along=(first*first-second*second+d*d)/(2*d);
        V line=unit(hand-shoulder);
        V pole=elbow-shoulder-line*dot(elbow-shoulder,line);
        pole=unit(pole-toward*dot(pole,toward));
        if(dot(pole,pole)<.5f)return hand;
        V joint=shoulder+toward*along+pole*sqrtf(max(.0f,first*first-along*along));
        V end=shoulder+toward*d;
        arm=reach(arm,shoulder,elbow,joint);
        forearm=reach(forearm,elbow,hand,end-(joint-elbow),joint-elbow);
        return end;
    }
    void crono(Actors& actor,const HouseFrame& frame,Constants& c) {
        auto& a=actor.person[0];
        const auto& k=f.field[1];
        int dir[]={180,0,-90,90};
        int angle=dir[k.facing&3];
        auto& part=actor.world;
        for(int i=1;i<64;++i)part[i]=hide();
        actor.source.duvet=false;
        actor.source.at[0]={-1,float(k.x+f.sx),float(k.y+f.sy),angle,true,int(k.action),false};
        actor.tick(0,frame,first,dt);
        if(duel) a.point=hero;
        hero=a.point;
        actor.human(0,frame);
        const float sc=.845f;
        if(!duel||stance<=.003f)footwork.ready=false;
        // The battle stance opens the shoulders towards the camera. The head
        // then tracks the other actor independently of the swinging sword.
        if(duel&&stance>.003f) {
            float w=stance;
            float h=heading(robot-hero);
            if(h>0)h-=360;
            float angleTarget=fmodf(h+752.f+7.2f*wind-19.6f*arc,360.f);
            float az=a.yaw+angleDelta(a.yaw,angleTarget)*w;
            az+=cheer*66.5f+fall*77.f;
            float recoil=1.09f*incoming+.58f*lagHit;
            float relaxed=(1-sat(wind+arc+back+drive+hop+lunge+cheer+fall+incoming+raise));
            float settle=pulse(wince,3,7,8,16);
            float prep=attack.on?pulse(attack.time,1,12,15,25):0;
            float brace=smooth(.21f,.91f,stance)*(1-fall);
            float footYaw=a.yaw+angleDelta(a.yaw,h+32)*w+cheer*66.5f+fall*77;
            Mat stanceSpace=transform(hero,{0,0,footYaw});
            float width=mix(4.15f,3.04f,cheer);
            float depth=2.3f*(1-cheer);
            footwork.update(stanceSpace.pt({-width,depth-.86f,0}),
                            stanceSpace.pt({width,-depth-.86f,0}),
                            hero-before,jump,first||w<.74f||cheer>.02f||fall>.01f,dt);
            float side=critical?smooth(13,22,hitTime)*(slashes==1?2.f:0.f)-1.f:1.f;
            if(critical&&slashes>=2)side=1;
            side=mix(1,side,flourish);
            V p=hero+unit(hero-robot)*recoil;
            part[0]=transform(p,{0,0,az},{sc,sc,sc});
            float low=w*mix(1.37f+.61f*breath+wind*2.87f+1.37f*landing+2.16f*back+.41f*incoming,12.02f,fall);
            low+=brace*(.69f*relaxed+.91f*prep+.98f*settle+.66f*cheer);
            float plant=brace*relaxed*cosf(n*.041f+.5f);
            float delay=lagArc-arc;
            float tension=lagWind-wind;
            float twist=side*(32.f*wind-32.5f*arc);
            float bend=10.2f+5.33f*wind+15.f*back-23.f*incoming+3.76f*breath-7*cheer+10*drive-9*hop;
            actor.bone(1,{(-3.f-4.2f*back)*w+-fall*91.f,(-3.1f+3.6f*arc)*w,(-9.f+twist*.25f)*w},
                {(.4f+side*wind*.96f+.38f*plant)*w,(-1.f+2.2f*wind-2.45f*arc+.49f*prep+.36f*plant)*w,jump-low});
            actor.bone(2,{(bend+4.1f*prep+4.7f*settle)*w,(3.f-6*arc+6.8f*incoming)*w,
                (8.f+twist*.82f+4.f*breath)*w},{0,0,.12f*breath});
            actor.bone(3,{-13.1f-9.9f*w-bend*.56f*w-6.2f*incoming-6.8f*lagHit+14.8f*fall-6.1f*prep-3.1f*delay,
                -2.69f+4*side*arc+2*breath,(-26.f-twist*.77f+6*incoming-7.2f*lagArc-2.1f*plant)*w});
            for(int i=0;i<2;i++){
                float s=i?1.f:-1.f;
                float upper=i?-28.f+24*wind+55*back:-30.f-47*wind-44*arc;
                float elbow=i?-49.f+21*arc-17*wind:-53.f-35*wind+49*arc;
                float spread=i?21.f+32.f*back+25.f*wind:18.f+wind*38.f+13*arc;
                float turn=i?-20*wind+19.f*back:-43.f*wind-3*arc;
                if(!i){upper-=44.f*wind*flourish;turn+=40.f*wind*flourish;}
                if(i){
                    upper+=22.6f*drive-23.6f*hop+12.4f*delay+11.6f*tension-7.3f*lagHit;
                    elbow+=11.5f*(lagDrive-drive+hop)+5.4f*plant;
                    turn+=10.f*lagWind-11.f*lagArc;
                }
                upper-=i?14*incoming:21*incoming;
                upper=mix(upper,i?6.f:-139.f-9.f*breath,cheer);
                upper=mix(upper,11.f,fall);
                elbow=mix(elbow,i?-8.f:-12.f,cheer);elbow=mix(elbow,-17.f,fall);
                spread+=33*incoming+17*fall;
                if(!i)turn-=21*cheer;
                actor.bone(5+i,{mix(-3.f,upper,w),-s*mix(5.f,spread,w),s*4.f+turn*w});
                actor.bone(7+i,{mix(-12.f,elbow,w),s*3,0});
                float flying=smooth(0.f,1.34f,jump);
                float footLift=footwork.legs[i].lift;
                float tuck=(i?drive*3.28f+hop*.48f:hop*3.39f+drive*.6f);
                float pitch=(i?-6.f*drive+22*hop:31*drive-8*hop)+
                            (i?0.f:13.f*back)+footLift*3.6f;
                float height=sc*(actor.pivot[13+i].pos.z+Steps::soleRise(pitch)+jump);
                V sole=footwork.legs[i].point;
                V loose=stanceSpace.pt({s*(4.37f+.54f*flying),
                    -1-s*2.62f-s*3.18f*drive+s*2.97f*hop-1.82f*arc,0});
                sole=lerp(sole,loose,flying);
                sole.z=height+tuck+(1-flying)*footLift;
                // Settle into the starting pose and fold the knees on a
                // knockdown, without unparenting the shin from the thigh.
                V rest=part[0].pt(actor.pivot[13+i].pos);
                sole=lerp(rest,sole,smooth(0,.85f,w));
                V down=part[1].pt(actor.pivot[13+i].pos);
                sole=lerp(sole,down,fall);
                Footwork::place(actor,i,sole,footYaw,pitch-82*fall,sc);
            }
            actor.bone(15,{-.7f*breath-16*back-21*lagHit+10*lagDrive,twist*.31f,15*lagArc-11*lagWind+2*sinf(n*.23f)});
            actor.bone(61,{6+22*lagArc+13*lagWind-9*lagHit+15*(drive-lagDrive-hop),4*pace+7.f*back,-twist*.32f+7*pace+19*(delay-tension)});
            actor.eyes(4,16,max(a.blink,max(fall,incoming-.13f)));
            part[59]=part[60]=hide();
            actor.bone(incoming>.27f||arc>.65f||cheer>.59f?60:59);
            V hand=part[7].pt({-6.77f,-2.14f,16.14f});
            V edge={-.48f-1.f*wind+side*.91f*arc,-.84f+.58f*wind-.34f*arc,.46f+1.27f*wind-1.12f*arc+.69f*cheer};
            edge.y+=.86f*wind*flourish;
            float guard=(1-smooth(61,85,lengthV(robot-hero)))*(1-sat(wind+arc+cheer));
            // Let the blade travel outside the elbow on the way back to
            // guard. A straight interpolation would cross the front cover.
            float returnArc=pulse(cutTime,8,15,19,29)*(1-highCut);
            edge.x-=1.24f*returnArc;
            edge.z+=.79f*guard-.11f*incoming;
            edge.x-=guard*(.18f+1.31f*raise);
            edge.y+=guard*.52f*raise;
            if(fall>.01f)edge.z=mix(edge.z,0,fall);
            // Open the silhouette away from Gato on the victory salute.
            V blade=unit(lerp(unit(part[0].dir(edge)),unit(V{-.31f+.04f*pace,.098f,1.f}),smooth(.15f,.72f,cheer)));
            if(contactBlend>.001f){
                // The shoulder pose supplies the reach. Aim the wrist at
                // the moving hatch just through the contact interval.
                // Match the outside of the enamel even on a different
                // turn, with a different stance and breathing phase.
                V axis=hit-hand;
                float r=lengthV(axis)-31.794f*sc;
                float fix=contactBlend*(1-smooth(0,r>0?1.f:2.16f,sweepTime));
                hand=settleWrist(actor,hand,hand+unit(axis)*(clamp(r,-2.f,2.f)*fix));
                V towards=hit-hand;
                towards.z-=clamp(sweepTime,-4.1f,4.1f)*mix(3.53f,2.2f,highCut);
                // The carved tip curves away from the local Z axis.
                if(lengthV(towards)>2.5f){
                    V guide=part[0].dir({1,0,.15f});
                    V aim=unit(towards);
                    for(int i=0;i<2;i++)aim=unit(towards-basis(aim,guide).i*(1.66f*sc));
                    blade=unit(lerp(blade,aim,contactBlend));
                }
            }
            Mat prop=basis(blade,part[0].dir({1,0,.15f}));
            float size=sc*smooth(.18f,.79f,w)*(1-smooth(.45f,.81f,fall));
            prop.t=hand;
            part[17]=prop*transform({},{},{size,size,size});
            hilt=part[17].pt({0,0,4.46f});
            tip=part[17].pt({1.7f,0,31.5f});
            leftHand=part[8].pt({6.77f,-2.14f,16.14f});
            float sheath=smooth(.11f,.61f,stance)*(1-smooth(.19f,.39f,fall));
            if(sheath>.005f)part[18]=part[1]*transform({4.63f,1.03f,18.16f},{-106.8f+2.8f*lagArc+1.7f*lagHit,-3,-8+3.1f*(lagDrive-drive)},{sheath,sheath,sheath});
        }
        for(int i=1;i<=18;++i)c.put(i,part[i]);
        for(int i=59;i<=61;++i)c.put(i,part[i]);
        c.put(56,transform(hero));
        // Additional transforms are contact points, not renderable joints.
        for(int i=0;i<2;i++){
            V at=part[13+i].pt({i?2.81f:-2.81f,-1.27f,.17f});
            soles[i]=at;c.put(50+i,transform(at));
        }
    }
    Mat& bone(int index,V rot={},V delta={},V scale={1,1,1}) {
        const auto& p=pins[index];
        return mech[index]=mech[p.parent]*joint(p.pos,rot,delta,scale);
    }
    void arm(int i) {
        float s=i?1.f:-1.f;
        V a=pins[22+i].pos,b=pins[24+i].pos,h=pins[26+i].pos;
        float sing=i?voice:0.f;
        float rhythm=sinf(n*.123f);
        V wrist={s*(24.f+abs(pace)*.81f),-4.9f+dash*s*6*sinf(step),21.72f+.64f*breath};
        wrist=lerp(wrist,{s*22.f,-14.6f,32+1.66f*pace},stance*.77f);
        wrist=lerp(wrist,{s*26,-9.65f,43.11f+3*rhythm},hurt);
        wrist=lerp(wrist,{s*20.48f,-5.28f,56.4f+2.31f*pace},raise);
        wrist=lerp(wrist,{s*30.73f,-9.94f,38.11f+8.04f*rhythm},voice);
        wrist=lerp(wrist,{13.4f,-14.f,46.11f+2*pace},sing);
        wrist=lerp(wrist,{s*26,-2,20},slump);
        // Two-link elbow, with the bend kept outboard of the chest.
        float l=lengthV(b-a),m=lengthV(h-b);
        V line=unit(wrist-a);
        float len=clamp(lengthV(wrist-a),abs(l-m)+.01f,l+m-.1f);
        wrist=a+line*len;
        V pole={s*1.4f,.91f,-1.24f};
        V ortho=unit(pole-line*dot(pole,line));
        float q=(l*l+len*len-m*m)/(2*len);
        V elbow=a+line*q+ortho*sqrtf(max(0.f,l*l-q*q));
        Mat body=mech[20];
        mech[22+i]=body*pointPart(a,b-a,a,elbow-a);
        mech[24+i]=body*pointPart(b,h-b,elbow,wrist-elbow);
        V grip=unit(wrist-elbow);
        grip=unit(lerp(grip,unit(V{-s*.65f,.12f,1}),raise*.66f));
        grip=unit(lerp(grip,unit(V{6.94f,-12.81f,53.52f}-wrist),sing));
        // Keep the thumb and the microphone rigidly attached to the hand.
        mech[26+i]=body*pointPart(h,{0,-1.14f,-3.93f},wrist,grip);
        if(i){
            V local=mech[27].pt(pins[35].pos);
            V desired=body.pt({6.78f,-13.3f,52.42f});
            mech[35]=pointPart(pins[35].pos,{0,-3,-10.12f},local,desired-local)*
                joint(pins[35].pos,{},{},{sing,sing,sing});
            if(voice<.02f)mech[35]=hide();
        }
    }

    void gato(Constants& c) {
        if(!duel){c.put(57,hide());return;}
        float sway=pace*voice;
        float gait=sinf(step);
        float bob=.62f*breath+.96f*sway+dash*1.54f*abs(gait)+1.82f*raise;
        // Absorb the contact through the upper chassis before the feet
        // move. The higher first cut sends more weight into the hinges.
        float recoil=pulse(hitTime,0,1.32f,2.5f,14)*mix(4.27f,6.27f,highCut);
        float reaction=-13.42f*hurt+4.03f*punch+16.82f*slump;
        mech[0]=transform(robot,{0,0,front},{.957f,.957f,.957f});
        bone(20,{1.45f*breath+reaction-2.1f*sway,1.4f*pace+6*sway+3*dash*gait+6.11f*hurt,3*dash*gait+3.6f*sway},
            {.32f*pace+2*sway,2.78f*hurt+recoil-1.7f*punch,bob-4.91f*slump});
        bone(21,{mix(2.7f,-15.9f,voice)-5.1f*sway-9.67f*hurt+18*slump,
            3.83f*sway+1.02f*pace+4*hurt,look*.78f+7.2f*sway});
        float eye=1-.85f*max(slump,hurt)-.14f*shout;
        bone(36,{},{},{1,1,eye});
        bone(37,{8.8f*shout-1.1f*breath},{0,.25f*shout,-.83f*shout});
        chin=mech[21].pt({0,-9,52});
        for(int i=0;i<2;++i){
            arm(i);
            float side=i?1.f:-1.f;
            V foot=pins[30+i].pos;
            V d={0,-5.68f*side*gait*dash,max(0.f,side*cosf(step))*4.9f*dash};
            Mat base=mech[0]*joint(foot,{3.83f*dash*side*gait,0,side*7},d);
            mech[30+i]=base;
            V origin=pins[28+i].pos;
            V a=mech[20].pt(origin),b=base.pt(foot);
            Mat knee=pointPart(origin,foot-origin,a,b-a,{0,-1,0},base.j*(-1.f));
            float len=lengthV(b-a)/lengthV(foot-origin);
            mech[28+i]=knee*joint(origin,{},{},{.957f,.957f,len});
        }
        bone(32,{-125.3f*lid,0,0});
        mech[33]=mech[34]=hide();
        V mouth=mech[20].pt(pins[33].pos);
        V reach=hero+V{0,0,20.86f+1.12f*pace};
        V axis=unit(reach-mouth);
        blow=reach-axis*2.94f;
        V glove=mouth;
        if(lid>.05f||punch>.05f) {
            // The pivot is at the cuff. Reserve the full glove and the
            // padding of the tunic so the fist stops at its surface.
            float d=max(4.1f,lengthV(reach-mouth)-13.64f);
            float extend=mix(-3.8f,d,punch);
            float s=smooth(.07f,.41f,lid+punch);
            glove=mouth+axis*extend;
            V pivot=pins[33].pos;
            Mat spring=pointPart(pivot,{0,-1,0},mouth,axis,{0,0,1},{0,0,1});
            mech[33]=spring*joint(pivot,{},{},{s,max(.02f,extend/15.7f),s});
            pivot=pins[34].pos;
            mech[34]=pointPart(pivot,{0,-1,0},glove,axis,{0,0,1},{0,0,1})*joint(pivot,{0,piston.time*4,0},{},{s,s,s});
        }
        // Positions on the outer shell of the hinged enamel cover.
        hit=mech[32].pt(lerp({1.3f,-24.63f,31.f},{-1.25f,-21.84f,35.87f},highCut));
        for(int i=20;i<=37;++i)c.put(i,mech[i]);
        c.put(57,transform(robot));
        for(int i=0;i<2;i++){
            V at=mech[30+i].pt({i?10.31f:-10.31f,-2.5f,0});
            soles[i+2]=at;c.put(52+i,transform(at));
        }
    }
    void camera(const HouseFrame& frame,V& target,float& yaw,float& pitch,float& size) {
        V h=hero+V{0,0,20},g=robot+V{0,0,30};
        float a=-3.46f,p=39.f,span=248;
        V center=h;
        if(duel) {
            float intro=(1-smooth(36,118,lengthV(robot-hero)))*(1-stance);
            float staging=smooth(.01f,.97f,arena);
            float lean=voice*.68f+.14f*pace;
            a=mix(-12.f-21.6f*intro,-55.4f-7.f*lunge+5.f*lean,staging);
            p=mix(32.1f-intro*9.66f,16.8f+3.4f*voice-3.2f*lunge,staging);
            center=lerp(h,g,.39f+.18f*intro+.07f*staging+.12f*voice);
            span=mix(217.f-72.f*intro,162.f+.43f*(lengthV(g-h)-50.f)-8.41f*lunge,staging);
            if(battle){
                center=lerp(center,h+V{0,0,7},cheer*.36f);
                span+=14.f*cheer;
                p+=4.3f*cheer;
            }
        }else{
            V fixed=mapPos(128.f+f.sx,112.f+f.sy,11);
            float stairs=smooth(0,28,hero.z);
            float street=smooth(90,24,hero.x+128);
            a=frame.room==3?-8.4f+8*stairs:mix(-5.4f,7.4f,street);
            p=frame.room==3?32.45f:32.61f+stairs*2.9f;
            span=(frame.room==3?217.f:224.f)+8.f*stairs;
            center=lerp(h,fixed,.26f);
            center.z+=1.2f;
            center.y+=12.7f;
        }
        if(frame.view==1||frame.view==3){a=frame.view==1?-35.f:37.f;p=33;span=duel?198.f:265.f;}
        if(frame.view==2){a=0;p=40.54f;span=256;center=mapPos(128.f+f.sx,112.f+f.sy);}
        if(frame.view==5){a=0;p=58;span=306;}
        if(frame.view==4){center=duel?lerp(h,g,.52f):h;span=duel?143.f:141.f;p=24;a=-49;}
        if(frame.view==6){center=h+V{0,0,5};span=82;p=18;a=duel?-73.f:-9.f;}
        if((frame.view==7||frame.view==8)&&duel){center=g+V{0,0,5};span=frame.view==7?96.f:118.f;p=16;a=frame.view==7?-12.f:32.f;}
        bool orbit=(frame.view&0x80000000u)!=0;
        if(orbit) {
            a=clamp(float(frame.view&1023)*.25f-90.f,-76.f,76.f);
            p=clamp(float((frame.view>>10)&511)*.25f,15.f,78.f);
            span=clamp(float((frame.view>>19)&1023),58.f,375.f);
            unsigned subject=(frame.view>>29)&3;
            center=duel?lerp(lerp(h,g,.5f),subject?g:h,smooth(160,86,span)):h;
        }
        // Put the actors in the visible rectangle between the two native
        // battle windows. The top message is temporary; avoid a jump cut.
        if(rows&&rows<142) {
            if(duel && battle && !orbit)span+=15*headroom;
            if(duel && !battle && bottom>54 && !orbit)span+=14;
            float title=battle?24.f*headroom:float(top);
            float shift=(title-bottom)*span/551.f;
            center=center+upAxis(a,p)*shift;
        }
        float k=first?1.f:1-powf(orbit?.76f:duel?.88f:.78f,float(dt));
        float lens=first?1.f:1-powf(orbit?.76f:duel?.917f:.84f,float(dt));
        yaw=mix(yaw,a,lens);pitch=mix(pitch,p,lens);
        size=mix(size,span,lens);target=lerp(target,center,k);
        if(duel && (frame.view==0||frame.view==9)) {
            V up=upAxis(yaw,pitch);
            float margin=battle?mix(7.5f,36.f,headroom):(top>12?36.f:7.5f);
            float maxZ=max(dot(up,robot+V{0,0,68.7f}),dot(up,hero+V{0,0,46.1f+jump}));
            if(cheer>.1f)maxZ=max(maxZ,dot(up,tip)+2.23f);
            float overshoot=maxZ-dot(up,target)-(112.f-margin)*size/256.f;
            if(overshoot>0)target=target+up*overshoot;
        }
    }
    void direct(const HouseFrame& frame,Actors& actor,Constants& c,V& target,float& yaw,float& pitch,float& size) {
        c=Constants{};c.age=n/60.f;c.room=float(frame.room);c.day=1;
        for(int i=0;i<Constants::capacity;i++)c.put(i,i==0?Mat{}:hide());
        gato(c);
        crono(actor,frame,c);
        if(!duel)crowd.pose(c,f,frame.room,dt,first,hero);
        camera(frame,target,yaw,pitch,size);
        c.camera(yaw,pitch,target,size);
        c.sun.w=max(300.f,size*1.61f);
        static const bool focus=opt("CT_DOF",1)!=0;
        V light=unit({-.27f,-.79f,1.f});
        V side=unit(cross({0,0,1},light));
        c.sun.xyz=light;
        c.lightU={side,focus?1.f:0.f};
        c.lightV={cross(light,side),0};
        c.lamps[0]={robot,lights};c.lamps[1]={hero,incoming};
        c.lamps[2]={hit,glow};c.lamps[3]={target,stance};
    }
};
