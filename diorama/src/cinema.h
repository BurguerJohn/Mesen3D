#pragma once
#include <atomic>
#include <mfplay.h>
#pragma comment(lib,"user32.lib")

// Decoder thread publishes one edge. The UI owns all HWND and COM operations.
struct GatoVictory {
    bool armed=false;
    bool update(bool battle,int crono,int gato,bool reset) {
        bool won=!reset && armed && battle && crono>0 && gato==0;
        armed=battle && crono>0 && gato>0;
        return won;
    }
};
static GatoVictory victory;
static std::atomic<bool> pendingVictory{false};
extern "C" __declspec(dllexport) int TakeGatoVictory() {
    return pendingVictory.exchange(false);
}

static HWND screen=nullptr;
static IMFPMediaPlayer* film=nullptr;
static ULONGLONG started=0;
static bool playing=false;

extern "C" __declspec(dllexport) void EndFilm() {
    if(film) {
        film->Shutdown();
        film->Release();
        film=nullptr;
    }
    if(screen)DestroyWindow(screen);
    screen=nullptr;
    playing=false;
}

extern "C" __declspec(dllexport) int StartFilm(HWND parent,const wchar_t* path) {
    // Media Foundation is optional on Windows N. Keep the renderer usable there.
    static HMODULE lib=LoadLibraryExW(L"mfplay.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    static auto create=lib?reinterpret_cast<decltype(&MFPCreateMediaPlayer)>(
        GetProcAddress(lib,"MFPCreateMediaPlayer")):nullptr;
    if(!create || !IsWindow(parent) || screen)return 0;
    screen=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|SS_BLACKRECT|WS_CLIPSIBLINGS,
        0,0,1,1,parent,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!screen)return 0;
    started=GetTickCount64();
    if(FAILED(create(path,TRUE,MFP_OPTION_NONE,nullptr,screen,&film))){
        EndFilm();
        return 0;
    }
    return 1;
}

extern "C" __declspec(dllexport) int UpdateFilm(int x,int y,int width,int height) {
    if(!film || !IsWindow(screen))return 0;
    MFP_MEDIAPLAYER_STATE state;
    if(FAILED(film->GetState(&state)))return 0;
    auto elapsed=GetTickCount64()-started;
    if(state==MFP_MEDIAPLAYER_STATE_PLAYING)playing=true;
    else if(playing || elapsed>4000)return 0;
    if(elapsed>19000)return 0;
    if(playing && width>0 && height>0){
        SetWindowPos(screen,HWND_TOP,x,y,width,height,SWP_NOACTIVATE|SWP_SHOWWINDOW);
        film->UpdateVideo();
    }
    return 1;
}
