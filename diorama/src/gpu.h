#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include "geometry.h"
#include "pincel.h"
using Microsoft::WRL::ComPtr;
static void dx(HRESULT h, const char* msg) {
    if(FAILED(h))throw runtime_error(string(msg)+" ("+to_string(unsigned(h))+")");
}
struct Geometry {
    ComPtr<ID3D11Buffer> v,i;
    UINT count=0;
    // Optional outdoor skylight field for this static mesh.
    ComPtr<ID3D11ShaderResourceView> sky;
    V origin{},invExtent{};
};
struct Target {
    ComPtr<ID3D11Texture2D> tex;
    ComPtr<ID3D11RenderTargetView> color;
    ComPtr<ID3D11DepthStencilView> depth;
    ComPtr<ID3D11ShaderResourceView> srv;
};
struct GPU {
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11VertexShader> mesh,shadow,screen;
    ComPtr<ID3D11PixelShader> materials,lighting,post,occluded;
    ComPtr<ID3D11SamplerState> linear,compare;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11Buffer> buffer;
    Target albedo,norm,light,image,zbuffer,shadowMap,veil;
    ComPtr<ID3D11Texture2D> readback;
    int w,h,ss,sh;
    vector<uint32_t> out;
    Geometry rooms[5],people,hero,opponent;
    void makeBuffer(ComPtr<ID3D11Buffer>& obj,UINT flags,UINT length,const void* src=nullptr){
        D3D11_BUFFER_DESC d={};d.ByteWidth=length;d.BindFlags=flags;
        d.Usage=src?D3D11_USAGE_IMMUTABLE:D3D11_USAGE_DEFAULT;
        D3D11_SUBRESOURCE_DATA data={src,0,0};
        dx(dev->CreateBuffer(&d,src?&data:nullptr,&obj),"Buffer");
    }
    void load(Geometry& g,const string& name) {
        auto bytes=readAsset(name+".mesh");
        require(bytes.size()>=12 && memcmp(bytes.data(),"MSH3",4)==0,"Cabecalho "+name);
        uint32_t nv,ni;memcpy(&nv,bytes.data()+4,4);memcpy(&ni,bytes.data()+8,4);
        require(12ull+44ull*nv+4ull*ni==bytes.size() && ni%3==0,"Tamanho "+name);
        makeBuffer(g.v,D3D11_BIND_VERTEX_BUFFER,44*nv,bytes.data()+12);
        makeBuffer(g.i,D3D11_BIND_INDEX_BUFFER,4*ni,bytes.data()+12+44*nv);g.count=ni;
    }
    void daylight(Geometry& g,const string& name) {
        if(asset(name+".mesh").parent_path()!=asset(name+".ao3").parent_path())return;
        auto bytes=readAsset(name+".ao3");
        struct Header { char magic[4]; UINT w,h,d; V lower; float cell; };
        static_assert(sizeof(Header)==32);
        Header v{};
        require(bytes.size()>sizeof(v),"Volume de luz "+name);
        memcpy(&v,bytes.data(),sizeof(v));
        require(memcmp(v.magic,"AO31",4)==0 && v.w && v.h && v.d &&
            v.w<=1024 && v.h<=1024 && v.d<=256 && v.cell>=.1f && v.cell<=64 &&
            bytes.size()==sizeof(v)+size_t(v.w)*v.h*v.d,"Volume de luz invalido "+name);
        g.origin=v.lower;
        g.invExtent={1.f/(v.cell*v.w),1.f/(v.cell*v.h),1.f/(v.cell*v.d)};
        D3D11_TEXTURE3D_DESC d={};
        d.Width=v.w;d.Height=v.h;d.Depth=v.d;d.MipLevels=1;
        d.Format=DXGI_FORMAT_R8_UNORM;d.Usage=D3D11_USAGE_IMMUTABLE;
        d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA data={bytes.data()+sizeof(v),v.w,v.w*v.h};
        ComPtr<ID3D11Texture3D> tex;
        dx(dev->CreateTexture3D(&d,&data,&tex),"Volume de luz");
        dx(dev->CreateShaderResourceView(tex.Get(),nullptr,&g.sky),"SRV do ceu");
    }
    void target(Target& dst,int width,int height,DXGI_FORMAT fmt,bool asDepth=false) {
        D3D11_TEXTURE2D_DESC d={};
        d.Width=width;d.Height=height;d.MipLevels=1;d.ArraySize=1;d.Format=fmt;
        d.SampleDesc.Count=1;d.Usage=D3D11_USAGE_DEFAULT;
        d.BindFlags=D3D11_BIND_SHADER_RESOURCE|(asDepth?D3D11_BIND_DEPTH_STENCIL:D3D11_BIND_RENDER_TARGET);
        dx(dev->CreateTexture2D(&d,nullptr,&dst.tex),"Surface");
        if(asDepth){
            D3D11_DEPTH_STENCIL_VIEW_DESC ds={};
            ds.Format=DXGI_FORMAT_D32_FLOAT;ds.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2D;
            dx(dev->CreateDepthStencilView(dst.tex.Get(),&ds,&dst.depth),"DSV");
            D3D11_SHADER_RESOURCE_VIEW_DESC s={};s.Format=DXGI_FORMAT_R32_FLOAT;s.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;s.Texture2D.MipLevels=1;
            dx(dev->CreateShaderResourceView(dst.tex.Get(),&s,&dst.srv),"Depth SRV");
        } else {
            dx(dev->CreateRenderTargetView(dst.tex.Get(),nullptr,&dst.color),"RTV");
            dx(dev->CreateShaderResourceView(dst.tex.Get(),nullptr,&dst.srv),"SRV");
        }
    }
    void vs(ComPtr<ID3D11VertexShader>& shader,string name,bool model=false){
        auto b=readAsset(name+".cso");
        dx(dev->CreateVertexShader(b.data(),b.size(),nullptr,&shader),"Vertex");
        if(model){
            D3D11_INPUT_ELEMENT_DESC f[]={
                {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
                {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},
                {"TEXCOORD",0,DXGI_FORMAT_R32G32B32_FLOAT,0,24,D3D11_INPUT_PER_VERTEX_DATA,0},
                {"COLOR",0,DXGI_FORMAT_R8G8B8A8_UNORM,0,36,D3D11_INPUT_PER_VERTEX_DATA,0},
                {"BLENDINDICES",0,DXGI_FORMAT_R32_UINT,0,40,D3D11_INPUT_PER_VERTEX_DATA,0}};
            dx(dev->CreateInputLayout(f,5,b.data(),b.size(),&layout),"Layout");
        }
    }
    void ps(ComPtr<ID3D11PixelShader>& shader,string name){
        auto b=readAsset(name+".cso");dx(dev->CreatePixelShader(b.data(),b.size(),nullptr,&shader),"Pixel");
    }
    GPU(int width,int height,int samples):w(width),h(height),ss(samples),sh(ss==2?2048:1536),out(w*h) {
        D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0;
        auto hr=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,&level,1,D3D11_SDK_VERSION,&dev,nullptr,&ctx);
        if(FAILED(hr) && opt("CT_WARP"))hr=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,&level,1,D3D11_SDK_VERSION,&dev,nullptr,&ctx);
        dx(hr,"Direct3D 11");
        vs(mesh,"SceneVS",true);vs(shadow,"SunVS");vs(screen,"ScreenVS");
        ps(materials,"ScenePS");ps(lighting,"LightPS");ps(post,"FilmPS");ps(occluded,"VeilPS");
        makeBuffer(buffer,D3D11_BIND_CONSTANT_BUFFER,sizeof(Constants));
        D3D11_SAMPLER_DESC sm={};sm.AddressU=sm.AddressV=sm.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;sm.MaxLOD=D3D11_FLOAT32_MAX;
        sm.Filter=D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;sm.ComparisonFunc=D3D11_COMPARISON_NEVER;
        dx(dev->CreateSamplerState(&sm,&linear),"Linear");
        sm.Filter=D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;sm.ComparisonFunc=D3D11_COMPARISON_LESS_EQUAL;
        dx(dev->CreateSamplerState(&sm,&compare),"PCF");
        D3D11_RASTERIZER_DESC rs={};rs.CullMode=D3D11_CULL_NONE;rs.FillMode=D3D11_FILL_SOLID;rs.DepthClipEnable=TRUE;
        dx(dev->CreateRasterizerState(&rs,&raster),"Raster");
        target(albedo,w*ss,h*ss,DXGI_FORMAT_R8G8B8A8_UNORM);
        target(norm,w*ss,h*ss,DXGI_FORMAT_R16G16B16A16_FLOAT);
        target(light,w*ss,h*ss,DXGI_FORMAT_R16G16B16A16_FLOAT);
        target(veil,w*ss,h*ss,DXGI_FORMAT_R8G8B8A8_UNORM);
        target(zbuffer,w*ss,h*ss,DXGI_FORMAT_R32_TYPELESS,true);
        target(shadowMap,sh,sh,DXGI_FORMAT_R32_TYPELESS,true);
        target(image,w,h,DXGI_FORMAT_B8G8R8A8_UNORM);
        D3D11_TEXTURE2D_DESC read={};image.tex->GetDesc(&read);
        read.BindFlags=0;read.Usage=D3D11_USAGE_STAGING;read.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        dx(dev->CreateTexture2D(&read,nullptr,&readback),"Leitura GPU");
        load(rooms[0],"quarto");load(rooms[1],"sala");
        if(!opt("CT_SHELL"))load(people,"atores");
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetConstantBuffers(0,1,buffer.GetAddressOf());ctx->PSSetConstantBuffers(0,1,buffer.GetAddressOf());
        ctx->PSSetSamplers(0,1,linear.GetAddressOf());ctx->PSSetSamplers(1,1,compare.GetAddressOf());
        ctx->RSSetState(raster.Get());
    }
    void viewport(int x,int y) {
        D3D11_VIEWPORT v={0,0,float(x),float(y),0,1};
        ctx->RSSetViewports(1,&v);
    }
    void geometry(Geometry& g) {
        if(!g.count)return;
        UINT stride=44,offset=0;
        ctx->IASetVertexBuffers(0,1,g.v.GetAddressOf(),&stride,&offset);
        ctx->IASetIndexBuffer(g.i.Get(),DXGI_FORMAT_R32_UINT,0);
        ctx->DrawIndexed(g.count,0,0);
    }
    ComPtr<ID3D11VertexShader> stroke;
    ComPtr<ID3D11PixelShader> pigment;
    ComPtr<ID3D11BlendState> translucent;
    ComPtr<ID3D11Buffer> effects;
    ComPtr<ID3D11InputLayout> paper;
    UINT capacity=0;
    void marks(const vector<Mark>& batch) {
        if(batch.empty())return;
        if(!stroke) {
            vs(stroke,"TrailVS");ps(pigment,"TrailPS");
            auto code=readAsset("TrailVS.cso");
            D3D11_INPUT_ELEMENT_DESC elem[]={
                {"POSITION",0,DXGI_FORMAT_R32G32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
                {"COLOR",0,DXGI_FORMAT_R8G8B8A8_UNORM,0,8,D3D11_INPUT_PER_VERTEX_DATA,0},
                {"TEXCOORD",0,DXGI_FORMAT_R32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0}};
            dx(dev->CreateInputLayout(elem,3,code.data(),code.size(),&paper),"Linhas");
            D3D11_BLEND_DESC b={};
            auto& r=b.RenderTarget[0];
            r.BlendEnable=TRUE;r.SrcBlend=D3D11_BLEND_SRC_ALPHA;r.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;
            r.BlendOp=r.BlendOpAlpha=D3D11_BLEND_OP_ADD;
            r.SrcBlendAlpha=D3D11_BLEND_ZERO;r.DestBlendAlpha=D3D11_BLEND_ONE;
            r.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
            dx(dev->CreateBlendState(&b,&translucent),"Tinta");
        }
        if(capacity<batch.size()){
            capacity=max(32768u,UINT(batch.size()*2));
            effects.Reset();
            D3D11_BUFFER_DESC d={};
            d.ByteWidth=capacity*sizeof(Mark);d.BindFlags=D3D11_BIND_VERTEX_BUFFER;
            d.Usage=D3D11_USAGE_DYNAMIC;d.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
            dx(dev->CreateBuffer(&d,nullptr,&effects),"Tracos");
        }
        D3D11_MAPPED_SUBRESOURCE mapped={};
        dx(ctx->Map(effects.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped),"Tinta");
        memcpy(mapped.pData,batch.data(),batch.size()*sizeof(Mark));
        ctx->Unmap(effects.Get(),0);
        UINT stride=sizeof(Mark),offset=0;
        ctx->IASetInputLayout(paper.Get());
        ctx->IASetVertexBuffers(0,1,effects.GetAddressOf(),&stride,&offset);
        ctx->VSSetShader(stroke.Get(),nullptr,0);
        ctx->PSSetShader(pigment.Get(),nullptr,0);
        ctx->OMSetBlendState(translucent.Get(),nullptr,0xffffffff);
        ctx->Draw(UINT(batch.size()),0);
        ctx->OMSetBlendState(nullptr,nullptr,0xffffffff);
    }
    void cast(int room) {
        if(room<=2)geometry(people);
        else {
            geometry(hero);
            if(room==5)geometry(opponent);
        }
    }
    void draw(Constants& c,int room,const Ink* ink=nullptr) {
        if(room>=3 && !rooms[room-1].count) {
            string mapName=room==5?"arena":room==4?"sino":"praca";
            load(rooms[room-1],mapName);
            daylight(rooms[room-1],mapName);
            if(!hero.count&&!opt("CT_SHELL"))load(hero,"crono");
            if(room==5&&!opt("CT_SHELL"))load(opponent,"gato");
        }
        auto& stage=rooms[room-1];
        if(room>=3){
            c.rows[54*3]={stage.origin,0};
            c.rows[54*3+1]={stage.invExtent,0};
        }
        c.width=float(w*ss);c.height=float(h*ss);c.factor=float(ss);c.shadowSize=float(sh);
        ctx->UpdateSubresource(buffer.Get(),0,nullptr,&c,0,0);
        ctx->IASetInputLayout(layout.Get());
        ID3D11ShaderResourceView* none[5]={};
        ctx->PSSetShaderResources(0,5,none);
        // The same animated geometry feeds the light's and the player's view.
        viewport(sh,sh);
        ctx->OMSetRenderTargets(0,nullptr,shadowMap.depth.Get());
        ctx->ClearDepthStencilView(shadowMap.depth.Get(),D3D11_CLEAR_DEPTH,1,0);
        ctx->VSSetShader(shadow.Get(),nullptr,0);ctx->PSSetShader(nullptr,nullptr,0);
        geometry(rooms[room-1]);cast(room);
        viewport(w*ss,h*ss);
        ID3D11RenderTargetView* g[]={albedo.color.Get(),norm.color.Get()};
        ctx->OMSetRenderTargets(2,g,zbuffer.depth.Get());
        float clear[4]={};
        ctx->ClearRenderTargetView(g[0],clear);ctx->ClearRenderTargetView(g[1],clear);
        ctx->ClearDepthStencilView(zbuffer.depth.Get(),D3D11_CLEAR_DEPTH,1,0);
        ctx->VSSetShader(mesh.Get(),nullptr,0);ctx->PSSetShader(materials.Get(),nullptr,0);
        geometry(rooms[room-1]);cast(room);
        // Keep a translucent view of the blocked pixels. Reuse the depth
        // buffer here, since the fully visible surface is retained in norm.
        ctx->OMSetRenderTargets(1,veil.color.GetAddressOf(),zbuffer.depth.Get());
        ctx->ClearRenderTargetView(veil.color.Get(),clear);
        ctx->ClearDepthStencilView(zbuffer.depth.Get(),D3D11_CLEAR_DEPTH,1,0);
        ID3D11ShaderResourceView* s[]={albedo.srv.Get(),norm.srv.Get(),shadowMap.srv.Get()};
        ctx->PSSetShaderResources(0,3,s);
        ctx->PSSetShaderResources(5,1,stage.sky.GetAddressOf());
        ctx->PSSetShader(occluded.Get(),nullptr,0);cast(room);
        ctx->IASetInputLayout(nullptr);
        ctx->VSSetShader(screen.Get(),nullptr,0);
        ctx->OMSetRenderTargets(1,light.color.GetAddressOf(),nullptr);
        ctx->PSSetShader(lighting.Get(),nullptr,0);ctx->Draw(3,0);
        viewport(w,h);
        ctx->OMSetRenderTargets(1,image.color.GetAddressOf(),nullptr);
        ctx->PSSetShaderResources(3,1,light.srv.GetAddressOf());
        ctx->PSSetShaderResources(4,1,veil.srv.GetAddressOf());
        ctx->PSSetShader(post.Get(),nullptr,0);ctx->Draw(3,0);
        if(ink)marks(ink->batch);
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        ctx->CopyResource(readback.Get(),image.tex.Get());
        D3D11_MAPPED_SUBRESOURCE map={};
        dx(ctx->Map(readback.Get(),0,D3D11_MAP_READ,0,&map),"GPU");
        for(int y=0;y<h;y++) memcpy(out.data()+y*w,(uint8_t*)map.pData+size_t(map.RowPitch)*y,w*4);
        ctx->Unmap(readback.Get(),0);
    }
};
