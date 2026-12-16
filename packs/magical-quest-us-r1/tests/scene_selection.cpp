// Run with tools\build.cmd test. Only synthetic work RAM is needed.
#include "../src/game.h"
#include <cassert>
#include <cstdio>

int main() {
    static uint8_t ram[0x20000]{};
    PackFrame frame{};
    auto sample = [&](){
        mq::snapshot(frame,ram);
        mq::Game g{};
        memcpy(&g,frame.tiles+8192,sizeof(g));
        return g;
    };
    auto put = [](int offset, int value){
        ram[offset]=uint8_t(value);
        ram[offset+1]=uint8_t(value>>8);
    };
    assert(!mq::treetops(nullptr));
    assert(!mq::treetops(ram));
    struct Map { int stage, lastX, lastY, pages[3]; };
    constexpr Map maps[]={
        {1,14,2,{0,32,33}}, {2,13,8,{37,38,35}},
        {3,14,0,{21,1,2}},  {4,2,0,{16,17,17}}
    };
    for(const Map& map:maps){
        ram[0x1ae5]=0x48;
        ram[0x1d83]=uint8_t(map.lastX);
        ram[0x1d85]=uint8_t(map.lastY);
        for(int j=0;j<3;++j)put(0x1fc22+2*j,512*map.pages[j]);
        // Scanline zero alternates 01/08 while walking. A hit can produce
        // 8c at VBlank. The camera also passes 512 at the cottage door.
        for(int state:{1,8,1,8,0x8c,1}){
            ram[0x490]=uint8_t(state);
            put(0x1af1,96);
            put(0x1af5,256*map.lastY+6);
            assert(mq::treetops(ram)==map.stage);
            auto g=sample();
            assert(g.stage==map.stage && g.stamp==mq::signature);
            assert(g.cameraX==96 && g.cameraY==256*map.lastY+6);
            assert(g.actors[0].raw[0]==state);
        }
        // Partial updates cannot send the viewport outside the map.
        put(0x1af1,0xffff);
        put(0x1af5,0x7fff);
        auto g=sample();
        assert(g.stage==map.stage && g.cameraX==0 && g.cameraY==256*map.lastY+32);
        // Reuse the frame on exit. No stale 3D snapshot may survive.
        for(int offset:{0x1ae5,0x1d83,0x1d85,0x1fc23,0x1fc25,0x1fc27}){
            ram[offset]^=1;
            assert(!mq::treetops(ram) && !sample().stamp);
            ram[offset]^=1;
        }
    }
    puts("Treetops scene selection passed");
}
