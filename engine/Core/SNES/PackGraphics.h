#pragma warning(push)
#pragma warning(disable:4996)
#pragma once
#include <algorithm>
#include <array>
#include <map>
#include <fstream>
#include <cstdlib>
#include <cstring>
#include "PackFrame.h"


bool PackDrawingEnabled();

struct PackGraphics {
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
    int room=0, sceneId=0;
    bool world=false, closed=false;
    uint8_t lines[224]{};
    PackFrame snapshots[2]{};
    PackFrame sample{};
    bool extended=false;
    uint32_t index=0;
    void sampleScene(uint32_t number,const uint8_t* ram) {
        sample.number=number;
        sample.room=sceneId;
        sample.heroX=sample.heroY=sample.heroMotion=0;
        if(packHooks.sample) packHooks.sample(sample,ram);
    }
    void copyScene(PackFrame& frame) const {
        frame.heroX=sample.heroX;
        frame.heroY=sample.heroY;
        frame.heroMotion=sample.heroMotion;
        if(extended) memcpy(frame.tiles+8192,sample.tiles+8192,8192);
    }
    static void copyObjTiles(uint8_t* dest,const uint16_t* vram,int bank) {
        // A character page may wrap around the 32K-word VRAM address space.
        int start=bank&0x7fff;
        int first=std::min(4096,0x8000-start);
        memcpy(dest,vram+start,first*2);
        if(first<4096)memcpy(dest+first*2,vram,(4096-first)*2);
    }
    void beginFrame(const uint16_t* vram,const uint8_t* ram) {
        room=sceneId=0;
        if((!world && pack.empty()) || !PackDrawingEnabled()) return;
        if(!packHooks.identify)return;
        const auto scene=packHooks.identify(vram,ram,world);
        room=scene.id;
        extended=scene.extended;
        if(world) {
            sceneId=room;
            room=0;
            closed=scene.closed;
            if(sceneId) memset(lines,16,sizeof(lines));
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
    PackGraphics() {
        world=number("M3D_DIORAMA",0)==1;
        if(auto path=std::getenv("M3D_PACK")) {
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
        if(auto path=std::getenv("M3D_BG_TRACE")) background.open(path,std::ios::binary);
        if(auto path=std::getenv("M3D_DECOR")) {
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
        if(auto path=std::getenv("M3D_TRACE")) trace.open(path,std::ios::binary);
        if(auto path=std::getenv("M3D_FRAMES")) frames.open(path,std::ios::binary);
        start=number("M3D_START",0);
        end=number("M3D_END",6000);
        step=std::max(1,number("M3D_STEP",1));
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
