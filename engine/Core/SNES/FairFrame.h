#pragma once
#include <cstdint>
#include <cstring>
#include "HouseFrame.h"

// Chrono Trigger USA. These three maps stream the background into VRAM
// while the camera scrolls, so static tilemap signatures do not identify them.
// The second OBJ page is not required by the fair. Reuse it only on these
// maps, keeping the old 17,176 byte movie/capture format byte-for-byte.
struct FairFrame {
    struct Actor {
        int16_t x,y; // signed screen coordinates of the feet
        uint8_t facing,action;
    };
    struct Fighter {
        int16_t x,y;
        uint16_t hp,limit,mp,maxMp;
    };
    static constexpr uint32_t Tag=0x31524946; // FIR1
    static constexpr unsigned Page=8192;
    uint32_t signature;
    int16_t sx,sy;
    uint16_t map,fieldHp,fieldMax,fieldMp;
    Actor field[40];
    Fighter fighter[4]; // party slots 0..2, Gato 3
    uint16_t script,command;
    uint8_t animation,phase,effect,pose,formation,player,foe,ready;
    uint8_t party[3],counter;
    bool battle() const {
        const auto& robot=fighter[3];
        // These registers are temporarily reused by the map loader. Require
        // an initialized formation, two anchors and the real enemy record.
        return map==6 && formation==2 && robot.limit==76 && robot.x>0 &&
            robot.x<256 && robot.y>0 && robot.y<224 && fighter[0].limit &&
            fighter[0].x>0 && fighter[0].x<256 && fighter[0].y>0 && fighter[0].y<224;
    }
    static int room(const uint8_t* ram) {
        if(!ram)return 0;
        unsigned id=ram[0x100]|(ram[0x101]<<8);
        if(id!=5 && id!=439 && id!=6)return 0;
        unsigned health=ram[0x2605]|(ram[0x2606]<<8);
        if(!health || health>999)return 0;
        return id==5?3:id==439?4:5;
    }
    void sample(const uint8_t* ram) {
        auto word=[ram](int p)->uint16_t{return uint16_t(ram[p]|(ram[p+1]<<8));};
        signature=Tag;
        map=word(0x100);
        sx=sy=0;
        fieldHp=word(0x2603);fieldMax=word(0x2605);fieldMp=word(0x2607);
        for(int i=0;i<40;++i) {
            int j=i*2;
            field[i]={int16_t(word(0xa00+j)),int16_t(word(0xa80+j)),ram[0x1600+j],ram[0x1680+j]};
        }
        for(int i=0;i<4;++i) {
            int p=0x5e30+0x100*i;
            fighter[i]={int16_t(word(0x1d0c+2*i)),int16_t(word(0x1d23+2*i)),
                word(p),word(p+2),word(p+4),word(p+6)};
        }
        // Observe the commands in progress, never the player's buttons.
        // Damage digits are read separately from the current OAM list.
        script=word(0xe7);command=word(6);animation=ram[0x72c1];
        phase=ram[0x94];effect=ram[0x45];pose=ram[0x1dc9];
        formation=ram[0x1dc3];player=ram[0x5e10];foe=ram[0x5e20];ready=ram[0];
        for(int i=0;i<3;++i)party[i]=ram[0x2980+i];
        counter=ram[0x1da1];
    }
    static int16_t scroll(int offset) {return int16_t(((offset+512)&1023)-512);}
    void write(HouseFrame& to) const {
        std::memset(to.tiles+Page,0,Page);
        std::memcpy(to.tiles+Page,this,sizeof(*this));
    }
    bool read(const HouseFrame& from) {
        if(from.room<3 || from.room>5)return false;
        std::memcpy(this,from.tiles+Page,sizeof(*this));
        return signature==Tag && map==(from.room==3?5:from.room==4?439:6);
    }
};
static_assert(sizeof(FairFrame)<=FairFrame::Page);
