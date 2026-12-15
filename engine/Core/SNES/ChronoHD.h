#pragma warning(push)
#pragma warning(disable:4996)
#pragma once
#include <algorithm>
#include <array>
#include <map>
#include <fstream>
#include <cstdlib>
#include <cstring>
#include "HouseFrame.h"
#include "FairFrame.h"

bool ChronoDrawingEnabled();

struct ChronoHD {
    using Tile = std::array<uint8_t,128>;
    using Draw = std::array<uint8_t,1024>;
    const uint8_t* currentArt = nullptr;
    std::map<Tile,Draw> pack;
    struct Pixel { uint8_t color, priority; };
    struct Row { Pixel pixels[256][4]; bool changed; };
    Row row{}, next{};
    bool flipY=false, compose=false;
    uint8_t ranks[4]{};
    std::ofstream trace, frames, background;
    // Entries are stored in map orientation. Zero means keep the PPU sample.
    struct Decor {
        uint16_t attr;
        uint8_t chr[32], ink[256];
    };
    // Closed curtains and daylight reuse the same cells with different
    // tilemap contents. Exactly one signature can match each visible slot.
    std::multimap<int, Decor> decor;
    const Decor* visible[2048]{};
    int room=0, houseRoom=0;
    bool world=false, closed=false;
    uint8_t lines[224]{};
    HouseFrame snapshots[2]{};
    FairFrame fair{};
    uint32_t index=0;
    // The game prepares the next display list before the NMI. Keep the
    // coordinates and direction together even when video frames are skipped.
    struct HeroSample {
        uint32_t number=0,room=0;
        uint8_t x=0,y=0,motion=0;
        bool matches(uint32_t n,uint32_t r) const {return number==n && room==r;}
    } hero;
    void sampleHero(uint32_t number,const uint8_t* wram) {
        hero={number,uint32_t(houseRoom)};
        if(!wram || !houseRoom)return;
        if(houseRoom>=3)fair.sample(wram);
        // Chrono Trigger USA, opening visit. Each actor occupies two bytes
        // per array. Crono has different slots in the two map object lists.
        const int offset=houseRoom==2?4:2;
        auto word=[&](int base){return wram[base+offset] | (wram[base+offset+1]<<8);};
        const int x=word(0xa00), y=word(0xa80);
        const int facing=wram[0x1600+offset], action=wram[0x1680+offset];
        if(x>=256 || y>=224 || facing>3 || action>31)return;
        hero.x=uint8_t(x);
        hero.y=uint8_t(y);
        hero.motion=uint8_t(HouseFrame::HeroValid | (action<<2) | facing);
    }
    void copyHero(HouseFrame& frame) const {
        if(!hero.matches(frame.number,frame.room)) {
            frame.heroX=frame.heroY=frame.heroMotion=0;
            return;
        }
        frame.heroX=hero.x;
        frame.heroY=hero.y;
        frame.heroMotion=hero.motion;
    }
    static void copyObjTiles(uint8_t* dest,const uint16_t* vram,int bank) {
        // A character page may wrap around the 32K-word VRAM address space.
        int start=bank&0x7fff;
        int first=std::min(4096,0x8000-start);
        memcpy(dest,vram+start,first*2);
        if(first<4096)memcpy(dest+first*2,vram,(4096-first)*2);
    }
    void beginFrame(const uint16_t* vram,const uint8_t* ram) {
        room=houseRoom=0;
        if((!world && pack.empty()) || !ChronoDrawingEnabled()) return;
        // Eight cells in independent regions of BG2 in Crono's house.
        static constexpr int address[]={168,169,264,360,361,277,246,330};
        static constexpr uint16_t expected[2][8]={
            {0x610,0x611,0xf8a,0xfba,0xfbb,0xf85,0xfa2,0x15a4},
            {0xebd,0xebe,0xd66,0x15b0,0x15b1,0x46b9,0x5e73,0x1584}
        };
        for(int r=0;r<2;r++) {
            int i=0;
            while(i<8 && vram[0x6800+address[i]]==expected[r][i]) i++;
            if(i==8) room=r+1;
        }
        if(world) {
            houseRoom=room?room:FairFrame::room(ram);
            room=0;
            closed=houseRoom==1 && vram[0x6800+143]==0x1e1e;
            if(houseRoom) memset(lines,16,sizeof(lines));
            return;
        }
        if(!room || decor.empty()) return;
        memset(visible,0,sizeof(visible));
        for(auto& item:decor) {
            if(item.first/2048!=room) continue;
            int slot=item.first%2048;
            int addr=0x6000+(slot/1024)*2048+(slot%1024);
            const Decor& d=item.second;
            if(vram[addr]==d.attr && !memcmp(d.chr,vram+4096+(d.attr&1023)*16,32)) visible[slot]=&d;
        }
    }
    int start=0, end=0, step=1;
    static int number(const char* key, int fallback) {
        auto value=std::getenv(key);
        return value ? std::atoi(value) : fallback;
    }
    ChronoHD() {
        world=number("CT_DIORAMA",0)==1;
        if(auto path=std::getenv("CT_PACK")) {
            std::ifstream in(path,std::ios::binary);
            Tile key;
            Draw art;
            char magic[8]{};
            in.read(magic,8);
            if(std::memcmp(magic,"CTOBJ2X1",8)==0)
            while(in.read((char*)key.data(),128) && in.read((char*)art.data(),1024)) {
                if(std::all_of(art.begin(),art.end(),[](uint8_t c){return c<16;})) pack[key]=art;
            }
        }
        if(auto path=std::getenv("CT_BG_TRACE")) background.open(path,std::ios::binary);
        if(auto path=std::getenv("CT_DECOR")) {
            std::ifstream in(path,std::ios::binary);
            char magic[8]{};
            in.read(magic,8);
            int slot;
            Decor entry;
            static_assert(sizeof(Decor)==290);
            if(!memcmp(magic,"CTDECOR1",8)) {
                while(in.read((char*)&slot,4) && in.read((char*)&entry,sizeof(entry))) {
                    if(slot>=2048 && slot<6144 && std::all_of(entry.ink,entry.ink+256,[](uint8_t c){return c<16;}))
                        decor.emplace(slot,entry);
                }
            }
        }
        if(auto path=std::getenv("CT_TRACE")) trace.open(path,std::ios::binary);
        if(auto path=std::getenv("CT_FRAMES")) frames.open(path,std::ios::binary);
        start=number("CT_START",0);
        end=number("CT_END",6000);
        step=std::max(1,number("CT_STEP",1));
    }
    void capture(int n,int mode,int base,int offset,uint8_t* oam,uint16_t* cg,uint16_t* vram,uint16_t* screen,bool hires) {
        if(n<start || n>end || (n-start)%step) return;
        if(trace.is_open()) {
            int h[]={n,mode,base,offset};
            trace.write((char*)h,sizeof(h)).write((char*)oam,544).write((char*)cg,512);
            uint8_t page[8192];
            for(int bank : {base,base+offset}) {
                copyObjTiles(page,vram,bank);
                trace.write((char*)page,sizeof(page));
            }
        }
        if(frames.is_open()) {
            int h[]={n,hires?512:256};
            frames.write((char*)h,sizeof(h)).write((char*)screen,hires?489472:122368);
        }
    }
};

#pragma warning(pop)
