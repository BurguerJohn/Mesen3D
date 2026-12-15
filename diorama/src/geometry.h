#pragma once
#include <cstring>
struct V {
    float x=0,y=0,z=0;
    V operator+(V b)const{return{x+b.x,y+b.y,z+b.z};}
    V operator-(V b)const{return{x-b.x,y-b.y,z-b.z};}
    V operator*(float a)const{return{x*a,y*a,z*a};}
};
static constexpr float deg=.01745329252f;
inline float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline V unit(V a){return a*(1.f/sqrtf(max(1.e-10f,dot(a,a))));}
inline float sat(float x){return clamp(x,0.f,1.f);}
inline float mix(float a,float b,float f){return a+(b-a)*f;}
inline V lerp(V a,V b,float f){return a+(b-a)*f;}
inline V mapPos(float x,float y,float height=0){return {x-128,(112-y)/.65f,height};}
struct Row { V xyz; float w=0; };
struct Mat {
    V i={1,0,0},j={0,1,0},k={0,0,1},t={};
    V dir(V a)const{return i*a.x+j*a.y+k*a.z;}
    V pt(V a)const{return dir(a)+t;}
    Mat operator*(const Mat& b)const{return {dir(b.i),dir(b.j),dir(b.k),pt(b.t)};}
};
inline Mat transform(V pos,V r={}, V scale={1,1,1}) {
    float sx=sinf(r.x*deg),cx=cosf(r.x*deg),sy=sinf(r.y*deg),cy=cosf(r.y*deg),sz=sinf(r.z*deg),cz=cosf(r.z*deg);
    return { V{cy*cz,cy*sz,-sy}*scale.x,
        V{sx*sy*cz-cx*sz,sx*sy*sz+cx*cz,sx*cy}*scale.y,
        V{cx*sy*cz+sx*sz,cx*sy*sz-sx*cz,cx*cy}*scale.z,pos };
}
inline Mat joint(V pivot,V r={},V delta={},V scale={1,1,1}) {
    Mat a=transform(pivot+delta,r,scale);
    a.t=a.t-a.dir(pivot);return a;
}
inline Mat hide(){return transform({0,0,-900},{},{.00001f,.00001f,.00001f});}
struct Constants {
    Row side,up,eye,lightU,lightV,sun;
    float span,age,room,day;
    float width,height,factor,shadowSize;
    Row lamps[4]{};
    static constexpr int capacity=160;
    Row rows[capacity*3];
    void put(unsigned index, const Mat& m) {
        rows[index*3]={{m.i.x,m.j.x,m.k.x},m.t.x};
        rows[index*3+1]={{m.i.y,m.j.y,m.k.y},m.t.y};
        rows[index*3+2]={{m.i.z,m.j.z,m.k.z},m.t.z};
    }
    void camera(float yaw,float pitch,V target,float size) {
        span=size;
        V f={sinf(yaw*deg)*cosf(pitch*deg),-cosf(yaw*deg)*cosf(pitch*deg),sinf(pitch*deg)};
        V x={cosf(yaw*deg),sinf(yaw*deg),0};
        V y=cross(f,x);
        side={x,dot(x,target)};up={y,dot(y,target)};eye={f,dot(f,target)};
        V l=unit({-.42f,-.38f,1.f});
        V u=unit(cross({0,0,1},l));
        sun={l,360};lightU={u,0};lightV={cross(l,u),0};
    }
};
static_assert(sizeof(Constants)==192+48*Constants::capacity);
inline filesystem::path asset(const string& s) {
    static const auto root=[] {
        if(const auto path = _wgetenv(L"CT_ASSET_ROOT"); path && *path)
            return filesystem::path(path);
        HMODULE self=nullptr;
        wchar_t path[32768]={};
        if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
           reinterpret_cast<LPCWSTR>(&asset),&self) && GetModuleFileNameW(self,path,32768))
            return filesystem::path(path).parent_path().parent_path()/"diorama";
        throw runtime_error("Pasta do renderizador indisponivel");
    }();
    bool edit=opt("CT_CUSTOM_MESH")!=0 && filesystem::path(s).extension()==".mesh";
    if(edit && (s=="praca.mesh"||s=="sino.mesh"||s=="arena.mesh"||s=="crono.mesh"||s=="gato.mesh") &&
       !filesystem::exists(root/"edicao"/s))edit=false;
    return root/(edit?"edicao":"game")/s;
}
inline void require(bool b,const string& msg) {if(!b)throw runtime_error(msg);}
inline vector<uint8_t> readAsset(const string& path) {
    ifstream f(asset(path),ios::binary|ios::ate);
    auto len=f.tellg();
    require(len>0 && len<300000000,"Arquivo ausente ou invalido: "+path);
    vector<uint8_t> data(size_t(len),0);
    f.seekg(0);
    require((bool)f.read((char*)data.data(),len),"Leitura incompleta: "+path);return data;
}
