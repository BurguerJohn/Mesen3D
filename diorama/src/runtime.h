#include "gpu.h"
#include "animacao.h"
#include "duelo.h"
#include "brilho.h"
struct Director {
    Constants c{};
    Actors actors;
    Show show;
    uint32_t last=0, level=0;
    float day=1,yaw=-7,pitch=40.54f,size=232,moving=0,quiet=0;
    V target={};
    // Use current poses to frame the scene. No assumptions about the frame
    // at which a player dismisses a message, loads a state or starts walking.
    void follow(const HouseFrame& f,bool first,int dt,V& center,float& a,float& p,float& width) {
        const auto& h=actors.person[0];
        const auto& m=actors.person[1];
        if(!h.live)return;
        if(first){moving=h.walk;quiet=100;}
        quiet=h.walk>.42f?0.f:quiet+dt;
        float amount=(quiet<17?1:1-smooth(17,88,quiet));
        moving=mix(moving,amount,1-powf(.937f,float(dt)));
        V hero=actors.world[3].pt({0,0,26});
        center=lerp(hero,h.point,.19f*moving);
        if(f.room==1) {
            if(h.bed>.04f) {
                V pillow=actors.world[3].pt({0,0,33});
                V mother=m.live?actors.world[19].pt({0,0,24}):pillow;
                V d=mother-pillow;
                float gap=sqrtf(dot(d,d));
                float distanceToBed=smooth(48,122,gap);
                float curtain=m.live?1-smooth(90,113,m.y):0;
                center=lerp(pillow,mother,m.live?mix(.52f,.45f,distanceToBed):0);
                center.z+=8*curtain;
                a=m.live?mix(-19,3,day):-12;
                p=m.live?31+6*distanceToBed:29;
                width=m.live?max(119+27*curtain+12*(1-day),72+1.24f*gap):85;
                // Stay with both until Gina starts to leave. Transfer attention
                // back to the pillow as she goes down, not when a timer expires.
                float leave=m.live?smooth(137,173,m.y):1;
                float sit=smooth(167,154,h.x);
                V bedside=lerp(pillow,hero,.24f+.72f*sit);
                bedside.x-=7.f-3.f*sit;
                bedside.z-=2.f*sit;
                center=lerp(center,bedside,leave);
                a=mix(a,-34.f+9.f*sit,leave);
                p=mix(p,33.f-9.5f*sit,leave);
                width=mix(width,89.f+10.f*sit,leave);
            } else {
                float stairs=smooth(126,174,h.y);
                float detail=1-smooth(0,1,moving);
                a=mix(-9,-23,detail)+18*stairs;
                p=mix(18,33,moving)+6*stairs;
                width=69+56*moving+17*stairs;
                if(actors.person[2].live&&h.y<140&&h.x>128){
                    center=lerp(center,actors.person[2].point,.17f);
                    width+=14;
                }
            }
        }else{
            float kitchen=smooth(155,95,h.x);
            a=13-41*kitchen;
            p=31+6*moving;
            width=102+43*moving;
            if(m.live){
                V mother=actors.world[19].pt({0,0,25});
                V gap=mother-hero;float dist=sqrtf(dot(gap,gap));
                float pair=1-smooth(43,107,dist)*moving;
                center=lerp(center,mother,.48f*pair);
                // Keep both speakers in view, widening as Gina crosses the room.
                width=max(width,(77.f+dist*1.16f)*pair);
                float wide=smooth(51,123,dist)*pair;
                a=mix(a,5,wide);
                // In the conversation near the landing, frame the two faces
                // across the screen instead of hiding one behind the other.
                float landing=smooth(152,187,h.x)*smooth(138,118,h.y)*smooth(55,30,dist);
                a=mix(a,31.f,landing);
                p=mix(p,38.f,wide);
            }
        }
    }
    void step(const HouseFrame& f) {
        bool first=!last || level!=f.room || f.number<last || f.number>last+14;
        int dt=first?1:clamp(int(f.number-last),1,8);
        if(f.room>=3){
            show.take(f,first,dt);
            show.direct(f,actors,c,target,yaw,pitch,size);
            last=f.number;level=f.room;day=1;
            return;
        }
        bool bed=f.room==1;
        day=clamp(first?(f.closed?0.f:1.f):day+(f.closed?-.052f:.052f)*dt,0.f,1.f);
        c.age=f.number/60.f;c.room=float(f.room);c.day=day;
        c.lamps[0]={bed?mapPos(136,81,37):mapPos(103,66,33),day*(bed?1650.f:910.f)};
        float flame=1+.059f*sinf(c.age*4.53f)+.045f*sinf(c.age*7.61f)+.023f*sinf(c.age*13.62f);
        c.lamps[1]={bed?mapPos(103.83f,82,25):mapPos(201,71,33),flame*(bed?223.f:410.f)};
        c.lamps[2]={bed?mapPos(179,87,27):mapPos(143,134,26),bed?64.f:100.f};
        c.lamps[3]={bed?mapPos(97,169,7):mapPos(67,137,21),65.f};
        for(int i=0;i<64;i++)c.put(i,Mat{});
        for(int i=0;i<2;i++) {
            V hinge=mapPos(i?158.47f:113.53f,76,54);
            c.put(47+i,day<.31f?hide():joint(hinge,{0,(i?1:-1)*.44f*sinf(c.age*1.87f+i*.6f),0}));
            c.put(49+i,day>.97f?hide():joint(hinge,{},{},{1-.95f*day,1,1}));
        }
        V focus=actors.animate(c,f,first,dt);
        c.put(51,transform({actors.person[0].bed*(1+.037f*sinf(c.age*2.57f)),0,0}));
        V clock=bed?mapPos(103.77f,76,45.24f):mapPos(151.58f,125,34.5f);
        c.put(52,joint(clock,{0,16.8f*sinf(c.age*4.31f),0}));
        c.put(53,joint(clock,{0,fmodf(c.age/10,360.f),0}));
        c.put(54,joint(clock,{0,fmodf(c.age/120,360.f),0}));
        c.put(55,joint(clock,{0,6.f*float((f.number/60)%60),0}));
        for(int i=0;i<3;i++) {
            auto& actor=actors.person[i];
            c.put(56+i,actor.live?transform(actor.point):hide());
        }
        bool close=f.view==4;
        if(f.view>=6 && f.view<=8 && actors.person[f.view-6].live) {
            close=true;
            focus=actors.world[3+16*(f.view-6)].pt({0,0,f.view==8?8.f:26.f});
        }
        V center=close?focus:mapPos(bed?120.f:128.f,bed?121.f:108.f);
        float a=f.view==1?-27.f:f.view==3?28.f:f.view==2?0.f:f.view==5?0.f:bed?-7.f:6.f;
        float p=close?34.f:f.view==5?58.f:40.54f;
        float width=close?117.f:f.view==5?316.f:f.view==1||f.view==3?(bed?282.f:310.f):bed?256.f:260.f;
        if(f.view==6){p=18;a=10;width=65;}
        if(f.view==7&&close){p=22;a=6;width=64;}
        if(f.view==8&&close){p=24;a=43;width=57;}
        if(f.view==9)follow(f,first,dt,center,a,p,width);
        bool orbit=(f.view&0x80000000u)!=0;
        if(orbit){
            int subject=(f.view>>29)&3u;
            if(subject>2 || !actors.person[subject].live)subject=0;
            a=clamp(float(f.view&1023)*.25f-90.f,-76.f,76.f);
            p=clamp(float((f.view>>10)&511)*.25f,15.f,78.f);
            width=clamp(float((f.view>>19)&1023),subject==2?34.f:58.f,375.f);
            V portrait=focus;
            if(subject)
                portrait=actors.world[3+16*subject].pt({0,0,subject==2?8.f:26.f});
            else if(actors.person[0].live)
                portrait=lerp(focus,actors.world[3].pt({0,0,26}),smooth(118,62,width));
            center=lerp(center,portrait,smooth(268,112,width));
        }
        // Frame the actors in the space remaining above or below the text.
        int textRows=0,balance=0;
        for(int i=0;i<224;i++)if(f.lines[i]==16){
            textRows++;balance+=i<112?1:-1;
        }
        if(textRows>0 && textRows<118){
            V top={-sinf(a*deg)*sinf(p*deg),cosf(a*deg)*sinf(p*deg),cosf(p*deg)};
            center=center+top*(balance*width/256.f*mix(.19f,.51f,smooth(239,118,width)));
        }
        float blend=first?1.f:1-powf(orbit?.74f:f.view==9?.91f:.84f,float(dt));
        float lens=f.view==9&&!first?1-powf(.959f,float(dt)):blend;
        target=lerp(target,center,blend);yaw=mix(yaw,a,lens);pitch=mix(pitch,p,lens);size=mix(size,width,lens);
        c.camera(yaw,pitch,target,size);
        last=f.number;level=f.room;
    }
};
struct Engine : Director {
    int w=1024,h=896;
    GPU gpu;
    Flourish overlay;
    Engine():gpu(w,h,clamp(opt("CT_SS",2),1,2)){}
    uint32_t* draw(const HouseFrame& f,const uint32_t* native) {
        // Other parties have different actor lists and command windows.
        // Keep their complete native image until those actors are mapped.
        if(f.room>=3){
            FairFrame fair;
            if(!fair.read(f)||fair.party[0]!=0||fair.party[1]!=0x80||fair.party[2]!=0x80){
                last=0;return nullptr;
            }
        }
        int intensity=0;
        for(auto x:f.lines)if(x<16)intensity=max(intensity,int(x));
        // For two frames at the curtain reveal, the game momentarily shows
        // only one BG. That is still the bedroom, not a full-screen menu.
        bool reveal=false;
        if(!intensity && f.room==1 && !f.closed && count(begin(f.lines),end(f.lines),16)>=210) {
            actors.source.sample(f);
            auto& seen=actors.source;
            reveal=seen.duvet && seen.at[0].present && seen.at[0].x>155 && seen.at[1].id==10;
            if(reveal)intensity=15;
        }
        if(!intensity)return nullptr;
        step(f);
        if(f.room>=3)overlay.paint(show,c);
        gpu.draw(c,f.room,f.room>=3?&overlay:nullptr);
        const bool shift=f.room>=3 && f.lines[210]==16 && f.lines[209]==16 && show.bottom>16 &&
            !show.battle && show.rows<120;
        for(int y=0;y<224;y++) {
            int sourceY=shift&&y>105?y-13:y;
            int value=reveal?15:f.lines[sourceY];
            // The SNES leaves the last 13 lines blank for DMA. Continue the
            // diorama there while retaining the source brightness during fades.
            if(y>=211 && !value)value=intensity;
            auto row=gpu.out.data()+4*y*w;
            if(value==16) {
                for(int x=0;x<256;x++)fill_n(row+x*4,4,0xff000000|native[sourceY*256+x]);
                for(int j=1;j<4;j++)memcpy(row+j*w,row,w*4);
            } else if(value==0)fill_n(row,w*4,0xff000000);
            else if(value<15) {
                uint32_t k=uint32_t(value*256/15);
                for(int j=0;j<w*4;j++){
                    uint32_t pix=row[j];
                    row[j]=0xff000000|((((pix&0xff00ff)*k)>>8)&0xff00ff)|((((pix&0xff00)*k)>>8)&0xff00);
                }
            }
        }
        return gpu.out.data();
    }
};
