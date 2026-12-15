#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <vector>
#include <string>
#include <array>
#include <memory>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <stdexcept>
#include "HouseFrame.h"
#include "FairFrame.h"
#include "cinema.h"
using namespace std;
static int opt(const char* k, int fallback=0) {
    auto v=getenv(k);
    return v ? atoi(v) : fallback;
}
static void report(const string& msg) {
    ofstream("Casa3D.log", ios::app)<<msg<<endl;
}
#include "runtime.h"

// Export the exact same kinematic data for Blender without rendering the GPU
// passes or accessing a live instance of the emulator.
extern "C" __declspec(dllexport) int ReadHousePose(const HouseFrame* frame, void* matrices, size_t length) {
    try {
        if(!frame||frame->version!=0x31443343||frame->room<1||frame->room>5||!matrices)return 0;
        static Director d;
        const size_t poseBytes=length>=sizeof(d.c.rows)?sizeof(d.c.rows):64*3*sizeof(Row),cameraBytes=8*sizeof(float);
        if(length!=poseBytes&&length!=poseBytes+cameraBytes)return 0;
        d.step(*frame);
        memcpy(matrices,d.c.rows,poseBytes);
        if(length>poseBytes){
            const float camera[]={d.target.x,d.target.y,d.target.z,d.yaw,d.pitch,d.size,d.day,d.c.age};
            memcpy(static_cast<uint8_t*>(matrices)+poseBytes,camera,cameraBytes);
        }
        return 1;
    } catch(...) {return 0;}
}

// One video decoder thread owns these resources while running. The host
// joins that thread before releasing Direct3D, outside the DLL loader lock.
static unique_ptr<Engine> scene;
static ofstream trace;
extern "C" __declspec(dllexport) void ReleaseHouse() {
    victory={};
    pendingVictory=false;
    if(scene) {
        scene->gpu.ctx->ClearState();
        scene->gpu.ctx->Flush();
        scene.reset();
    }
    if(trace.is_open())trace.close();
}

extern "C" __declspec(dllexport) uint32_t* DrawHouse(const HouseFrame* p,const uint32_t* native,
    uint32_t width,uint32_t height,uint32_t* outW,uint32_t* outH) {
    if (!p || p->version!=0x31443343 || p->room<1 || p->room>5 || !native || width!=256 || height!=224) return nullptr;
    try {
        static bool offline=opt("CT_PROBE")!=0, failed=false;
        static auto file=getenv("CT_ROOM_CAPTURE");
        static int start=opt("CT_FIRST"),end=opt("CT_LAST",999999),step=max(1,opt("CT_INTERVAL",1));
        if(file && p->number>=unsigned(start) && p->number<=unsigned(end) && (p->number-start)%step==0) {
            if(!trace.is_open())trace.open(file,ios::binary);
            trace.write((const char*)p,sizeof(HouseFrame)).write((const char*)native,width*height*4);
        }
        if(offline || failed) return nullptr;
        try {
            if(!scene)scene=make_unique<Engine>();
            auto pixels=scene->draw(*p,native);
            auto& s=scene->show;
            if(victory.update(p->room==5 && s.battle,s.f.fighter[0].hp,s.f.fighter[3].hp,s.first))
                pendingVictory=true;
            if(pixels){ *outW=scene->w;*outH=scene->h; }
            return pixels;
        } catch(const exception& ex) { failed=true;report(string("Erro: ")+ex.what()); }
    } catch(...) { return nullptr; }
    return nullptr;
}
