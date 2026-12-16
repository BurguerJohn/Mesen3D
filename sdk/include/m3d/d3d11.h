#pragma once
#include "env.h"
#include "validation.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <vector>

namespace m3d::d3d11 {
using Microsoft::WRL::ComPtr;
using Texture = ComPtr<ID3D11Texture2D>;
using ShaderView = ComPtr<ID3D11ShaderResourceView>;
using VertexShader = ComPtr<ID3D11VertexShader>;
using PixelShader = ComPtr<ID3D11PixelShader>;
using Sampler = ComPtr<ID3D11SamplerState>;

inline void check(HRESULT result, const char* operation = "Direct3D 11") {
    if (FAILED(result)) {
        char message[192]{};
        sprintf_s(message, "%s (HRESULT 0x%08lx)", operation, result);
        throw std::runtime_error(message);
    }
}

class Buffer {
    ComPtr<ID3D11Buffer> buffer;
    UINT capacity = 0;

  public:
    Buffer() = default;
    Buffer(ID3D11Device* device, UINT bytes, UINT bind, const void* source = nullptr, UINT stride = 0,
           bool dynamic = false)
        : capacity(bytes) {
        if (!bytes || (dynamic && source) || (stride && bytes % stride))
            throw std::invalid_argument("Invalid buffer layout");
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = bytes;
        desc.BindFlags = bind;
        desc.Usage = dynamic ? D3D11_USAGE_DYNAMIC : source ? D3D11_USAGE_IMMUTABLE : D3D11_USAGE_DEFAULT;
        if (dynamic)
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (stride) {
            desc.StructureByteStride = stride;
            desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        }
        D3D11_SUBRESOURCE_DATA initial{source, 0, 0};
        check(device->CreateBuffer(&desc, source ? &initial : nullptr, &buffer), "CreateBuffer");
    }
    ID3D11Buffer* Get() const noexcept {
        return buffer.Get();
    }
    ID3D11Buffer* const* GetAddressOf() const noexcept {
        return buffer.GetAddressOf();
    }
    UINT size() const noexcept {
        return capacity;
    }
};

struct ColorTarget {
    Texture tex;
    ComPtr<ID3D11RenderTargetView> color;
    ShaderView srv;
};
struct DepthTarget {
    Texture tex;
    ComPtr<ID3D11DepthStencilView> depth;
    ShaderView srv;
};

class StagingReadback {
    Texture staging;
    UINT width{}, height{};
    std::vector<uint32_t> pixels;

  public:
    StagingReadback() = default;
    StagingReadback(ID3D11Device* device, const ColorTarget& target) {
        D3D11_TEXTURE2D_DESC desc{};
        target.tex->GetDesc(&desc);
        if (desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM && desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM)
            throw std::invalid_argument("Readback needs a four-byte pixel");
        desc.Usage = D3D11_USAGE_STAGING;
        desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        width = desc.Width;
        height = desc.Height;
        pixels.resize(size_t(width) * height);
        check(device->CreateTexture2D(&desc, nullptr, &staging), "Staging texture");
    }
    uint32_t* data() noexcept {
        return pixels.data();
    }
    uint32_t* capture(ID3D11DeviceContext* context, const ColorTarget& target) {
        context->CopyResource(staging.Get(), target.tex.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        check(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped), "Staging readback");
        for (UINT row = 0; row < height; ++row) {
            const auto* source = static_cast<const uint8_t*>(mapped.pData) + size_t(mapped.RowPitch) * row;
            std::memcpy(pixels.data() + size_t(row) * width, source, size_t(width) * sizeof(uint32_t));
        }
        context->Unmap(staging.Get(), 0);
        return data();
    }
};

// Each renderer owns its immediate context and the resources it binds to it.
class Device {
  protected:
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;

  public:
    explicit Device(UINT flags = 0, bool allowWarp = false) {
        auto initialize = [&](D3D_DRIVER_TYPE type) {
            D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
            return D3D11CreateDevice(nullptr, type, nullptr, flags, &level, 1, D3D11_SDK_VERSION, &device,
                                     nullptr, &context);
        };
        HRESULT result = initialize(D3D_DRIVER_TYPE_HARDWARE);
        if (FAILED(result) && allowWarp)
            result = initialize(D3D_DRIVER_TYPE_WARP);
        check(result, "Create device");
    }
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;
    ~Device() {
        if (context) {
            context->ClearState();
            context->Flush();
        }
    }
    Buffer buffer(UINT bytes, UINT bind, const void* source = nullptr, UINT stride = 0,
                  bool dynamic = false) const {
        return Buffer(device.Get(), bytes, bind, source, stride, dynamic);
    }
    template <class T>
    void upload(const Buffer& destination, const std::vector<T>& values, bool discard = false) {
        if (values.empty())
            return;
        if (values.size() > destination.size() / sizeof(T))
            throw std::length_error("Buffer overflow");
        UINT bytes = UINT(values.size() * sizeof(T));
        if (discard) {
            D3D11_MAPPED_SUBRESOURCE mapped{};
            check(context->Map(destination.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped), "Dynamic buffer");
            std::memcpy(mapped.pData, values.data(), bytes);
            context->Unmap(destination.Get(), 0);
        } else {
            D3D11_BOX region{0, 0, 0, bytes, 1, 1};
            context->UpdateSubresource(destination.Get(), 0, &region, values.data(), 0, 0);
        }
    }
    ShaderView structuredView(const Buffer& source, UINT elements) const {
        D3D11_SHADER_RESOURCE_VIEW_DESC desc{};
        desc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
        desc.Buffer.NumElements = elements;
        ShaderView view;
        check(device->CreateShaderResourceView(source.Get(), &desc, &view), "Structured view");
        return view;
    }
    Texture texture(UINT width, UINT height, DXGI_FORMAT format, UINT flags) const {
        Texture texture;
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = format;
        desc.BindFlags = flags;
        check(device->CreateTexture2D(&desc, nullptr, &texture), "2D texture");
        return texture;
    }
    ColorTarget colorTarget(UINT width, UINT height, DXGI_FORMAT format) const {
        ColorTarget target;
        target.tex = texture(width, height, format, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE);
        check(device->CreateRenderTargetView(target.tex.Get(), nullptr, &target.color), "Color target");
        check(device->CreateShaderResourceView(target.tex.Get(), nullptr, &target.srv), "Color view");
        return target;
    }
    DepthTarget depthTarget(UINT width, UINT height, bool sampled = true) const {
        DepthTarget target;
        target.tex = texture(width, height, DXGI_FORMAT_R32_TYPELESS,
                             D3D11_BIND_DEPTH_STENCIL | (sampled ? D3D11_BIND_SHADER_RESOURCE : 0));
        D3D11_DEPTH_STENCIL_VIEW_DESC desc{};
        desc.Format = DXGI_FORMAT_D32_FLOAT;
        desc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        check(device->CreateDepthStencilView(target.tex.Get(), &desc, &target.depth), "Depth target");
        if (sampled) {
            D3D11_SHADER_RESOURCE_VIEW_DESC view{};
            view.Format = DXGI_FORMAT_R32_FLOAT;
            view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            view.Texture2D.MipLevels = 1;
            check(device->CreateShaderResourceView(target.tex.Get(), &view, &target.srv), "Depth view");
        }
        return target;
    }
    ComPtr<ID3D11RasterizerState> doubleSided(bool wireframe = false) const {
        D3D11_RASTERIZER_DESC desc{};
        desc.FillMode = wireframe ? D3D11_FILL_WIREFRAME : D3D11_FILL_SOLID;
        desc.CullMode = D3D11_CULL_NONE;
        desc.DepthClipEnable = TRUE;
        ComPtr<ID3D11RasterizerState> raster;
        check(device->CreateRasterizerState(&desc, &raster), "Rasterizer");
        return raster;
    }
    // Hardware decodes sRGB before interpolation and mip generation. Data maps
    // keep their original bytes, including integer IDs in individual channels.
    ShaderView rgba8(UINT width, UINT height, const void* rgba, bool srgb) const {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = srgb ? 0 : 1;
        desc.ArraySize = 1;
        desc.Format = srgb ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (srgb) {
            desc.BindFlags |= D3D11_BIND_RENDER_TARGET;
            desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
        }
        Texture texture;
        check(device->CreateTexture2D(&desc, nullptr, &texture), "Atlas texture");
        context->UpdateSubresource(texture.Get(), 0, nullptr, rgba, width * 4, 0);
        ShaderView view;
        check(device->CreateShaderResourceView(texture.Get(), nullptr, &view), "Atlas view");
        if (srgb)
            context->GenerateMips(view.Get());
        return view;
    }
    Sampler sampler(D3D11_FILTER filter, D3D11_COMPARISON_FUNC comparison = D3D11_COMPARISON_NEVER,
                    D3D11_TEXTURE_ADDRESS_MODE address = D3D11_TEXTURE_ADDRESS_CLAMP) const {
        D3D11_SAMPLER_DESC desc{};
        desc.Filter = filter;
        desc.AddressU = desc.AddressV = desc.AddressW = address;
        desc.MaxLOD = D3D11_FLOAT32_MAX;
        desc.MaxAnisotropy = filter == D3D11_FILTER_ANISOTROPIC ? 4 : 1;
        desc.ComparisonFunc = comparison;
        Sampler state;
        check(device->CreateSamplerState(&desc, &state), "Sampler");
        return state;
    }
    ComPtr<ID3D11BlendState> alphaBlend(bool preserveAlpha) const {
        D3D11_BLEND_DESC desc{};
        auto& target = desc.RenderTarget[0];
        target.BlendEnable = TRUE;
        target.SrcBlend = D3D11_BLEND_SRC_ALPHA;
        target.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        target.BlendOp = target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
        target.SrcBlendAlpha = preserveAlpha ? D3D11_BLEND_ZERO : D3D11_BLEND_ONE;
        target.DestBlendAlpha = preserveAlpha ? D3D11_BLEND_ONE : D3D11_BLEND_INV_SRC_ALPHA;
        target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        ComPtr<ID3D11BlendState> state;
        check(device->CreateBlendState(&desc, &state), "Alpha blend");
        return state;
    }
    VertexShader vertexShader(const void* data, size_t bytes) const {
        if (Environment::development())
            validateShader(data, bytes);
        VertexShader shader;
        check(device->CreateVertexShader(data, bytes, nullptr, &shader), "Vertex shader");
        return shader;
    }
    PixelShader pixelShader(const void* data, size_t bytes) const {
        if (Environment::development())
            validateShader(data, bytes);
        PixelShader shader;
        check(device->CreatePixelShader(data, bytes, nullptr, &shader), "Pixel shader");
        return shader;
    }
    void viewport(UINT width, UINT height) {
        D3D11_VIEWPORT view{0, 0, float(width), float(height), 0, 1};
        context->RSSetViewports(1, &view);
    }
    void fullscreen(const VertexShader& vertex, const PixelShader& pixel) {
        context->IASetInputLayout(nullptr);
        context->VSSetShader(vertex.Get(), nullptr, 0);
        context->PSSetShader(pixel.Get(), nullptr, 0);
        context->Draw(3, 0);
    }
};
} // namespace m3d::d3d11
