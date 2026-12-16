#pragma once
#include <m3d/debug.h>
#include <m3d/gpu_timer.h>
#include <m3d/telemetry.h>
#include <map>
#include "NormalsPS.h"
#include "DepthPS.h"
#include "geometry.h"
#include "brush.h"
using namespace m3d::d3d11;
struct Geometry {
    Buffer vertices, indices;
    UINT count = 0;
    vector<unsigned> animated;
};
// Lighting is keyed by room, not by geometry. Two maps can deliberately
// share a backdrop while using distinct baked sky volumes.
struct Skylight {
    ComPtr<ID3D11ShaderResourceView> sky;
    V origin{}, invExtent{};
};
class Graphics final : private Device {
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11VertexShader> mesh, shadow, screen;
    ComPtr<ID3D11PixelShader> materials, lighting, post, occluded;
    ComPtr<ID3D11SamplerState> linear, compare;
    ComPtr<ID3D11RasterizerState> raster, wireframe;
    Buffer palette, instance;
    ShaderView skin;
    map<string, Geometry> meshes;
    map<unsigned, Skylight> skylights;
    const bool shell = m3d::Environment::integer("M3D_SHELL") != 0;
    const m3d::DebugView debug;
    unique_ptr<GpuTimer> gpuTimer;
    m3d::Performance* counters = nullptr;
    Buffer uniformBuffer;
    ColorTarget albedo, norm, light, image, veil;
    DepthTarget zbuffer, shadowMap;
    StagingReadback readback;
    int outputWidth, outputHeight, supersampling, shadowSize;

    void load(Geometry& geometryData, const string& name) {
        auto bytes = readAsset(name + ".mesh");
        require(bytes.size() >= 12 && memcmp(bytes.data(), "MSH3", 4) == 0, "Header " + name);
        uint32_t vertexCount, indexCount;
        memcpy(&vertexCount, bytes.data() + 4, 4);
        memcpy(&indexCount, bytes.data() + 8, 4);
        require(12ull + 44ull * vertexCount + 4ull * indexCount == bytes.size() && indexCount % 3 == 0,
                "Size " + name);
        require(vertexCount > 0 && indexCount > 0, "Empty mesh " + name);
        const auto* vertexData = bytes.data() + 12;
        const auto* indexData = vertexData + 44 * vertexCount;
        if (m3d::Environment::development() || gpuTimer) {
            bool used[Constants::meshJoints]{};
            for (uint32_t index = 0; index < vertexCount; ++index) {
                const auto* vertex = vertexData + 44 * index;
                uint32_t joints;
                std::memcpy(&joints, vertex + 40, sizeof(joints));
                if (!m3d::finiteFloats(vertex, 9) || (joints >> 8) >= Constants::meshJoints)
                    throw std::runtime_error("Coordenada ou junta inválida em " + name);
                used[joints & 255] = used[joints >> 8] = true;
            }
            for (unsigned j = 1; j < Constants::meshJoints; j++)
                if (used[j])
                    geometryData.animated.push_back(j);
            for (uint32_t index = 0; index < indexCount; index++) {
                uint32_t vertex;
                std::memcpy(&vertex, indexData + sizeof(vertex) * index, sizeof(vertex));
                require(vertex < vertexCount, "Index out of bounds " + name);
            }
        }
        geometryData.vertices = buffer(44 * vertexCount, D3D11_BIND_VERTEX_BUFFER, vertexData);
        geometryData.indices = buffer(4 * indexCount, D3D11_BIND_INDEX_BUFFER, indexData);
        geometryData.count = indexCount;
    }
    void daylight(Skylight& lightField, const Room& room) {
        const string name = room.ao;
        if (asset(string(room.mesh) + ".mesh").parent_path() != asset(name + ".ao3").parent_path())
            return;
        auto bytes = readAsset(name + ".ao3");
        struct Header {
            char magic[4];
            UINT width, height, depth;
            V lower;
            float cell;
        };
        static_assert(sizeof(Header) == 32);
        Header header{};
        require(bytes.size() > sizeof(header), "Light volume " + name);
        memcpy(&header, bytes.data(), sizeof(header));
        require(memcmp(header.magic, "AO31", 4) == 0 && header.width && header.height && header.depth &&
                    header.width <= 1024 && header.height <= 1024 && header.depth <= 256 &&
                    header.cell >= .1f && header.cell <= 64 &&
                    bytes.size() == sizeof(header) + size_t(header.width) * header.height * header.depth,
                "Invalid light volume " + name);
        if (!m3d::finiteFloats(&header.lower, 4))
            throw std::runtime_error("Volume de luz inválido em " + name);
        lightField.origin = header.lower;
        lightField.invExtent = {1.f / (header.cell * header.width), 1.f / (header.cell * header.height),
                                1.f / (header.cell * header.depth)};
        D3D11_TEXTURE3D_DESC description = {};
        description.Width = header.width;
        description.Height = header.height;
        description.Depth = header.depth;
        description.MipLevels = 1;
        description.Format = DXGI_FORMAT_R8_UNORM;
        description.Usage = D3D11_USAGE_IMMUTABLE;
        description.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA data = {bytes.data() + sizeof(header), header.width,
                                       header.width * header.height};
        ComPtr<ID3D11Texture3D> texture3d;
        check(device->CreateTexture3D(&description, &data, &texture3d), "Light volume");
        check(device->CreateShaderResourceView(texture3d.Get(), nullptr, &lightField.sky), "Sky SRV");
    }
    void loadVertexShader(ComPtr<ID3D11VertexShader>& shader, string name, bool model = false) {
        auto bytecode = readAsset(name + ".cso");
        shader = vertexShader(bytecode.data(), bytecode.size());
        if (model) {
            D3D11_INPUT_ELEMENT_DESC layoutFields[] = {
                {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
                {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
                {"TEXCOORD", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
                {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 36, D3D11_INPUT_PER_VERTEX_DATA, 0},
                {"BLENDINDICES", 0, DXGI_FORMAT_R32_UINT, 0, 40, D3D11_INPUT_PER_VERTEX_DATA, 0}};
            check(device->CreateInputLayout(layoutFields, 5, bytecode.data(), bytecode.size(), &layout),
                  "Layout");
        }
    }
    void loadPixelShader(ComPtr<ID3D11PixelShader>& shader, string name) {
        auto bytecode = readAsset(name + ".cso");
        shader = pixelShader(bytecode.data(), bytecode.size());
    }

  public:
    uint32_t* pixels() {
        return readback.data();
    }
    Graphics(int width, int height, int samples, m3d::DebugView view, bool profile)
        : Device(0, m3d::Environment::integer("M3D_WARP") != 0), debug(view), outputWidth(width),
          outputHeight(height), supersampling(samples), shadowSize(supersampling == 2 ? 2048 : 1536) {
        loadVertexShader(mesh, "SceneVS", true);
        loadVertexShader(shadow, "SunVS");
        loadVertexShader(screen, "ScreenVS");
        loadPixelShader(materials, "ScenePS");
        loadPixelShader(lighting, "LightPS");
        loadPixelShader(post, "FilmPS");
        loadPixelShader(occluded, "VeilPS");
        if (profile)
            gpuTimer = make_unique<GpuTimer>(device.Get());
        if (debug == m3d::DebugView::Normals)
            post = pixelShader(NormalsPS, sizeof(NormalsPS));
        if (debug == m3d::DebugView::Depth)
            post = pixelShader(DepthPS, sizeof(DepthPS));
        if (debug == m3d::DebugView::Wireframe)
            wireframe = doubleSided(true);
        uniformBuffer = buffer(sizeof(WorldUniforms), D3D11_BIND_CONSTANT_BUFFER);
        instance = buffer(16, D3D11_BIND_CONSTANT_BUFFER);
        context->VSSetConstantBuffers(1, 1, instance.GetAddressOf());
        linear = sampler(D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT);
        compare = sampler(D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT, D3D11_COMPARISON_LESS_EQUAL);
        raster = doubleSided();
        albedo = colorTarget(outputWidth * supersampling, outputHeight * supersampling,
                             DXGI_FORMAT_R8G8B8A8_UNORM);
        norm = colorTarget(outputWidth * supersampling, outputHeight * supersampling,
                           DXGI_FORMAT_R16G16B16A16_FLOAT);
        light = colorTarget(outputWidth * supersampling, outputHeight * supersampling,
                            DXGI_FORMAT_R16G16B16A16_FLOAT);
        veil = colorTarget(outputWidth * supersampling, outputHeight * supersampling,
                           DXGI_FORMAT_R8G8B8A8_UNORM);
        zbuffer = depthTarget(outputWidth * supersampling, outputHeight * supersampling);
        shadowMap = depthTarget(shadowSize, shadowSize);
        image = colorTarget(outputWidth, outputHeight, DXGI_FORMAT_B8G8R8A8_UNORM);
        readback = StagingReadback(device.Get(), image);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetConstantBuffers(0, 1, uniformBuffer.GetAddressOf());
        context->PSSetConstantBuffers(0, 1, uniformBuffer.GetAddressOf());
        context->PSSetSamplers(0, 1, linear.GetAddressOf());
        context->PSSetSamplers(1, 1, compare.GetAddressOf());
        context->RSSetState(raster.Get());
    }
    void geometry(const Instance& draw) {
        auto& geometryData = meshes.at(draw.mesh);
        UINT offsetData[4]{draw.joints.base};
        context->UpdateSubresource(instance.Get(), 0, nullptr, offsetData, 0, 0);
        if (counters) {
            ++counters->draws;
            counters->triangles += geometryData.count / 3;
        }
        UINT stride = 44, offset = 0;
        context->IASetVertexBuffers(0, 1, geometryData.vertices.GetAddressOf(), &stride, &offset);
        context->IASetIndexBuffer(geometryData.indices.Get(), DXGI_FORMAT_R32_UINT, 0);
        context->DrawIndexed(geometryData.count, 0, 0);
    }
    ComPtr<ID3D11VertexShader> stroke;
    ComPtr<ID3D11PixelShader> pigment;
    ComPtr<ID3D11BlendState> translucent;
    Buffer effects;
    ComPtr<ID3D11InputLayout> paper;
    UINT capacity = 0;
    void prepareInk() {
        if (!stroke) {
            loadVertexShader(stroke, "TrailVS");
            loadPixelShader(pigment, "TrailPS");
            auto code = readAsset("TrailVS.cso");
            D3D11_INPUT_ELEMENT_DESC elem[] = {
                {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
                {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0},
                {"TEXCOORD", 0, DXGI_FORMAT_R32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0}};
            check(device->CreateInputLayout(elem, 3, code.data(), code.size(), &paper), "Lines");
            translucent = alphaBlend(true);
        }
    }
    void marks(const vector<Mark>& batch) {
        if (batch.empty())
            return;
        prepareInk();
        if (capacity < batch.size()) {
            capacity = max(32768u, UINT(batch.size() * 2));
            effects = buffer(capacity * sizeof(Mark), D3D11_BIND_VERTEX_BUFFER, nullptr, 0, true);
        }
        upload(effects, batch, true);
        UINT stride = sizeof(Mark), offset = 0;
        context->IASetInputLayout(paper.Get());
        context->IASetVertexBuffers(0, 1, effects.GetAddressOf(), &stride, &offset);
        context->VSSetShader(stroke.Get(), nullptr, 0);
        context->PSSetShader(pigment.Get(), nullptr, 0);
        context->OMSetBlendState(translucent.Get(), nullptr, 0xffffffff);
        context->Draw(UINT(batch.size()), 0);
        if (counters) {
            ++counters->draws;
            counters->triangles += unsigned(batch.size() / 3);
        }
        context->OMSetBlendState(nullptr, nullptr, 0xffffffff);
    }
    Geometry& prepare(const char* mesh) {
        auto& geometry = meshes[mesh];
        if (!geometry.count)
            load(geometry, mesh);
        return geometry;
    }
    const Skylight& prepareLighting(const Room& room) {
        auto [entry, fresh] = skylights.try_emplace(room.id);
        if (fresh && room.ao)
            daylight(entry->second, room);
        return entry->second;
    }
    void prepareAll() {
        for (const auto& room : RoomRegistry::all) {
            prepare(room.mesh);
            prepareLighting(room);
        }
        for (auto name : {"actors", "crono", "gato"})
            prepare(name);
        prepareInk();
    }
    void uploadJoints(const m3d::JointStream& stream) {
        const auto& data = stream.data();
        const auto bytes = data.size() * sizeof(m3d::JointMatrix);
        if (palette.size() < bytes) {
            // Geometric growth. Keep the structured SRV across all three passes.
            const auto count = UINT(data.size());
            const auto capacity = count < 0x2000000u ? 2 * count : count;
            palette = buffer(UINT(capacity * sizeof(m3d::JointMatrix)), D3D11_BIND_SHADER_RESOURCE, nullptr,
                             sizeof(m3d::JointMatrix));
            skin = structuredView(palette, capacity);
        }
        upload(palette, data);
        context->VSSetShaderResources(6, 1, skin.GetAddressOf());
    }
    void cast(const Constants& scene) {
        if (shell)
            return;
        for (size_t i = 1; i < scene.instances.size(); ++i)
            geometry(scene.instances[i]);
    }
    void draw(Constants& constants, const Ink* ink, m3d::Performance* profile) {
        counters = profile;
        const auto& room = *constants.descriptor;
        const auto& stage = prepareLighting(room);
        constants.aoOrigin = {stage.origin, 0};
        constants.aoScale = {stage.invExtent, 0};
        for (size_t i = 0; i < constants.instances.size(); ++i) {
            if (i && shell)
                break;
            const auto& part = constants.instances[i];
            const auto& meshData = prepare(part.mesh);
            if (counters) {
                for (unsigned local : meshData.animated) {
                    const auto& bone = constants.joints.at(part.joints, local);
                    if (bone.z.w > -800)
                        ++counters->activeJoints;
                }
            }
        }
        if (gpuTimer)
            gpuTimer->begin(context.Get());
        uploadJoints(constants.joints);
        constants.width = float(outputWidth * supersampling);
        constants.height = float(outputHeight * supersampling);
        constants.factor = float(supersampling);
        constants.shadowSize = float(shadowSize);
        context->UpdateSubresource(uniformBuffer.Get(), 0, nullptr, static_cast<WorldUniforms*>(&constants),
                                   0, 0);
        context->IASetInputLayout(layout.Get());
        ID3D11ShaderResourceView* none[5] = {};
        context->PSSetShaderResources(0, 5, none);
        // The same animated geometry feeds the light's and the player's view.
        viewport(shadowSize, shadowSize);
        context->OMSetRenderTargets(0, nullptr, shadowMap.depth.Get());
        context->ClearDepthStencilView(shadowMap.depth.Get(), D3D11_CLEAR_DEPTH, 1, 0);
        context->VSSetShader(shadow.Get(), nullptr, 0);
        context->PSSetShader(nullptr, nullptr, 0);
        geometry(constants.instances.front());
        cast(constants);
        viewport(outputWidth * supersampling, outputHeight * supersampling);
        ID3D11RenderTargetView* targets[] = {albedo.color.Get(), norm.color.Get()};
        context->OMSetRenderTargets(2, targets, zbuffer.depth.Get());
        float clear[4] = {};
        context->ClearRenderTargetView(targets[0], clear);
        context->ClearRenderTargetView(targets[1], clear);
        context->ClearDepthStencilView(zbuffer.depth.Get(), D3D11_CLEAR_DEPTH, 1, 0);
        context->VSSetShader(mesh.Get(), nullptr, 0);
        context->PSSetShader(materials.Get(), nullptr, 0);
        if (wireframe)
            context->RSSetState(wireframe.Get());
        geometry(constants.instances.front());
        cast(constants);
        if (wireframe)
            context->RSSetState(raster.Get());
        // Keep a translucent view of the blocked pixels. Reuse the depth
        // buffer here, since the fully visible surface is retained in norm.
        context->OMSetRenderTargets(1, veil.color.GetAddressOf(), zbuffer.depth.Get());
        context->ClearRenderTargetView(veil.color.Get(), clear);
        context->ClearDepthStencilView(zbuffer.depth.Get(), D3D11_CLEAR_DEPTH, 1, 0);
        ID3D11ShaderResourceView* surfaceViews[] = {albedo.srv.Get(), norm.srv.Get(), shadowMap.srv.Get()};
        context->PSSetShaderResources(0, 3, surfaceViews);
        context->PSSetShaderResources(5, 1, stage.sky.GetAddressOf());
        context->PSSetShader(occluded.Get(), nullptr, 0);
        cast(constants);
        context->OMSetRenderTargets(1, light.color.GetAddressOf(), nullptr);
        fullscreen(screen, lighting);
        viewport(outputWidth, outputHeight);
        context->OMSetRenderTargets(1, image.color.GetAddressOf(), nullptr);
        context->PSSetShaderResources(3, 1, light.srv.GetAddressOf());
        context->PSSetShaderResources(4, 1, veil.srv.GetAddressOf());
        fullscreen(screen, post);
        if (counters) {
            counters->draws += 2;
            counters->triangles += 2;
        }
        if (ink && !wireframe && debug != m3d::DebugView::Depth && debug != m3d::DebugView::Normals)
            marks(ink->batch);
        context->OMSetRenderTargets(0, nullptr, nullptr);
        if (gpuTimer) {
            gpuTimer->end(context.Get());
            auto before = m3d::Performance::Clock::now();
            readback.capture(context.Get(), image);
            counters->readback = m3d::Performance::elapsed(before);
            counters->gpu = gpuTimer->milliseconds(context.Get());
            counters = nullptr;
        } else
            readback.capture(context.Get(), image);
    }
};
