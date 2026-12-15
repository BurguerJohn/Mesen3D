#pragma once
#include "FairFrame.h"

extern "C" __declspec(dllexport) SceneSelection IdentifyScene(const uint16_t* vram,const uint8_t* ram,bool world) {
        int room=0;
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
        if(world && !room) room=FairFrame::room(ram);
        return {room, room==1 && vram[0x6800+143]==0x1e1e, room>=3};
}

extern "C" __declspec(dllexport) void SampleScene(PackFrame& frame,const uint8_t* wram) {
        auto sceneId=frame.room;
        if(!wram || !sceneId)return;
        if(sceneId>=3){ FairFrame fair{}; fair.sample(wram); fair.write(frame); }
        // Chrono Trigger USA, opening visit. Each actor occupies two bytes
        // per array. Crono has different slots in the two map object lists.
        const int offset=sceneId==2?4:2;
        auto word=[&](int base){return wram[base+offset] | (wram[base+offset+1]<<8);};
        const int x=word(0xa00), y=word(0xa80);
        const int facing=wram[0x1600+offset], action=wram[0x1680+offset];
        if(x>=256 || y>=224 || facing>3 || action>31)return;
        frame.heroX=uint8_t(x);
        frame.heroY=uint8_t(y);
        frame.heroMotion=uint8_t(PackFrame::HeroValid | (action<<2) | facing);
    }

extern "C" __declspec(dllexport) void ScrollScene(PackFrame& frame,int x,int y) {
    auto data=frame.tiles+FairFrame::Page;
    int16_t offsets[]={FairFrame::scroll(x),FairFrame::scroll(y)};
    memcpy(data+offsetof(FairFrame,sx),offsets,sizeof(offsets));
}
