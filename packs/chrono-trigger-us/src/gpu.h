#pragma once
#include <m3d/debug.h>
#include <m3d/gpu_timer.h>
#include <m3d/msh4.h>
#include <m3d/reload.h>
#include <m3d/telemetry.h>
#include <map>
#include "NormalsPS.h"
#include "DepthPS.h"
#include "CutoutPS.h"
#include "geometry.h"
#include "brush.h"
using namespace m3d::d3d11;
struct InstanceUniforms {
    uint32_t jointBase, instanceFlags;
    uint32_t reserved[2]{};
};
static_assert(sizeof(InstanceUniforms) == 16);
struct SurfaceAtlas {
    ShaderView color, mask;
    Sampler colorFilter, maskFilter;
    uint32_t flags = CT_TEXTURED;
};
struct Geometry {
    Buffer vertices, indices, uv;
    UINT count = 0;
    vector<unsigned> animated;
    vector<m3d::msh4::Run> runs;
    vector<SurfaceAtlas> atlases;
};
struct MeshResources {
    map<string, Geometry> meshes;
    ColorTarget finish;
    PixelShader cutout;
};
struct MeshUpdate {
    MeshResources& live;
    MeshResources pending;

    void operator()() noexcept {
        live.meshes.swap(pending.meshes);
        swap(live.finish, pending.finish);
        live.cutout.Swap(pending.cutout);
    }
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
    MeshResources surfaces;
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

    SurfaceAtlas uploadAtlas(const m3d::msh4::Atlas& source, MeshResources& target) {
        static constexpr D3D11_TEXTURE_ADDRESS_MODE modes[] = {
            D3D11_TEXTURE_ADDRESS_CLAMP, D3D11_TEXTURE_ADDRESS_WRAP, D3D11_TEXTURE_ADDRESS_MIRROR};
        const auto mode = modes[source.address];
        SurfaceAtlas atlas;
        atlas.color = rgba8(source.width, source.height, source.albedo, true);
        atlas.colorFilter = sampler(D3D11_FILTER_ANISOTROPIC, D3D11_COMPARISON_NEVER, mode);
        if (source.mask) {
            if (!target.finish.tex)
                target.finish = colorTarget(outputWidth * supersampling, outputHeight * supersampling,
                                            DXGI_FORMAT_R8G8_UNORM);
            atlas.mask = rgba8(source.width, source.height, source.mask, false);
            atlas.maskFilter = sampler(D3D11_FILTER_MIN_MAG_MIP_POINT, D3D11_COMPARISON_NEVER, mode);
            atlas.flags |= CT_MASKED;
        }
        if (source.cutout) {
            if (!target.cutout)
                target.cutout = pixelShader(CutoutPS, sizeof(CutoutPS));
            atlas.flags |= CT_CUTOUT;
        }
        return atlas;
    }
    void load(Geometry& geometryData, const string& name, MeshResources& target) {
        auto bytes = readAsset(name + ".mesh");
        require(bytes.size() >= 12, "Header " + name);
        const bool mapped = memcmp(bytes.data(), "MSH4", 4) == 0;
        require(mapped || memcmp(bytes.data(), "MSH3", 4) == 0, "Header " + name);
        uint32_t vertexCount, indexCount;
        memcpy(&vertexCount, bytes.data() + 4, 4);
        memcpy(&indexCount, bytes.data() + 8, 4);
        const size_t baseSize = 12ull + 44ull * vertexCount + 4ull * indexCount;
        require((mapped ? baseSize < bytes.size() : baseSize == bytes.size()) &&
                    vertexCount <= 4000000 && indexCount <= 20000000 && indexCount % 3 == 0,
                "Size " + name);
        require(vertexCount > 0 && indexCount > 0, "Empty mesh " + name);
        const auto* vertexData = bytes.data() + 12;
        const auto* indexData = vertexData + 44 * vertexCount;
        if (mapped || m3d::Environment::development() || gpuTimer) {
            bool used[Constants::meshJoints]{};
            for (uint32_t index = 0; index < vertexCount; ++index) {
                const auto* vertex = vertexData + 44 * index;
                uint32_t joints;
                std::memcpy(&joints, vertex + 40, sizeof(joints));
                if (!m3d::finiteFloats(vertex, 9) || (joints >> 8) >= Constants::meshJoints)
                    throw std::runtime_error("Coordenada ou junta inválida em " + name);
                if (mapped) {
                    float normal[3], blend;
                    std::memcpy(normal, vertex + 12, sizeof(normal));
                    std::memcpy(&blend, vertex + 32, sizeof(blend));
                    if (normal[0] == 0 && normal[1] == 0 && normal[2] == 0)
                        throw std::runtime_error("Normal nula em " + name);
                    if (vertex[39] > 31 || (joints >= 256 && (blend < 0 || blend > 1)))
                        throw std::runtime_error("Material ou peso inválido em " + name);
                }
                used[joints & 255] = used[joints >> 8] = true;
            }
            for (unsigned j = 1; j < Constants::meshJoints; j++)
                if (used[j])
                    geometryData.animated.push_back(j);
            for (uint32_t index = 0; index < indexCount; index++) {
                uint32_t vertex;
                std::memcpy(&vertex, indexData + sizeof(vertex) * index, sizeof(vertex));
                if (vertex >= vertexCount)
                    throw std::runtime_error("Index out of bounds " + name);
            }
        }
        if (mapped) {
            m3d::msh4::Extension extension(bytes.data() + baseSize, bytes.size() - baseSize,
                                           vertexCount, indexCount);
            geometryData.uv = buffer(8 * vertexCount, D3D11_BIND_VERTEX_BUFFER, extension.uv);
            geometryData.runs = std::move(extension.runs);
            for (const auto& atlas : extension.textures)
                geometryData.atlases.push_back(uploadAtlas(atlas, target));
        } else {
            // MSH3 has no material table. Resolve triangle ownership once at
            // load using the rig, preserving original depth and draw order.
            const auto* roles = RoomRegistry::roles(name);
            for (uint32_t i = 0; i < indexCount; i += 3) {
                uint32_t first;
                std::memcpy(&first, indexData + 4 * i, 4);
                if (first >= vertexCount)
                    throw std::runtime_error("Index out of bounds " + name);
                const unsigned role = roles[vertexData[44 * first + 40]];
                auto& runs = geometryData.runs;
                if (!runs.empty() && runs.back().role == role)
                    runs.back().count += 3;
                else
                    runs.push_back({3, role, 0});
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
                {"BLENDINDICES", 0, DXGI_FORMAT_R32_UINT, 0, 40, D3D11_INPUT_PER_VERTEX_DATA, 0},
                {"TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, 1, 0, D3D11_INPUT_PER_VERTEX_DATA, 0}};
            check(device->CreateInputLayout(layoutFields, 6, bytecode.data(), bytecode.size(), &layout),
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
    // Studio only. Preserve FilmPS RGB verbatim. Read multisample coverage from
    // the normals target, independent of clothing color and paper background.
    void previewPixels(uint32_t* destination) {
        D3D11_TEXTURE2D_DESC desc{};
        norm.tex->GetDesc(&desc);
        desc.Usage = D3D11_USAGE_STAGING;
        desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        Texture staging;
        check(device->CreateTexture2D(&desc, nullptr, &staging), "Preview mask");
        context->CopyResource(staging.Get(), norm.tex.Get());
        D3D11_MAPPED_SUBRESOURCE data{};
        check(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &data), "Preview readback");
        const int samples = supersampling * supersampling;
        const auto* source = pixels();
        for (int y = 0; y < outputHeight; ++y) {
            for (int x = 0; x < outputWidth; ++x) {
                int hits = 0;
                for (int v = 0; v < supersampling; ++v) {
                    const auto* row = static_cast<const uint8_t*>(data.pData) +
                                      size_t(y * supersampling + v) * data.RowPitch;
                    for (int u = 0; u < supersampling; ++u) {
                        // R16G16B16A16_FLOAT. A unit normal has at least one
                        // component >= 1/sqrt(3), irrespective of its sign.
                        const auto* half = reinterpret_cast<const uint16_t*>(row) +
                                           (x * supersampling + u) * 4;
                        hits += ((half[0] | half[1] | half[2]) & 0x7fff) != 0;
                    }
                }
                const int index = y * outputWidth + x;
                destination[index] = (source[index] & 0x00ffffffu) | (uint32_t(hits * 255 / samples) << 24);
            }
        }
        context->Unmap(staging.Get(), 0);
    }
    string adapterName() const {
        ComPtr<IDXGIDevice> dxgi;
        ComPtr<IDXGIAdapter> adapter;
        DXGI_ADAPTER_DESC desc{};
        check(device.As(&dxgi), "DXGI device");
        check(dxgi->GetAdapter(&adapter), "DXGI adapter");
        check(adapter->GetDesc(&desc), "Adapter description");
        char name[512]{};
        WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, name, sizeof(name), nullptr, nullptr);
        return name;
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
        instance = buffer(sizeof(InstanceUniforms), D3D11_BIND_CONSTANT_BUFFER);
        context->VSSetConstantBuffers(1, 1, instance.GetAddressOf());
        context->PSSetConstantBuffers(1, 1, instance.GetAddressOf());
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
    void geometry(const Instance& draw, bool sunPass = false) {
        const auto& data = surfaces.meshes.at(draw.mesh);
        if (counters) {
            counters->draws += unsigned(data.runs.size());
            counters->triangles += data.count / 3;
        }
        UINT strides[] = {44, 8}, offsets[] = {0, 0};
        ID3D11Buffer* inputs[] = {data.vertices.Get(), data.uv.Get()};
        context->IASetVertexBuffers(0, 2, inputs, strides, offsets);
        context->IASetIndexBuffer(data.indices.Get(), DXGI_FORMAT_R32_UINT, 0);
        UINT first = 0;
        for (const auto& run : data.runs) {
            InstanceUniforms constants{draw.joints.base, draw.flags | run.role};
            if (run.texture) {
                const auto& atlas = data.atlases[run.texture - 1];
                constants.instanceFlags |= atlas.flags;
                ID3D11ShaderResourceView* maps[] = {atlas.color.Get(), atlas.mask.Get()};
                ID3D11SamplerState* filters[] = {atlas.colorFilter.Get(), atlas.maskFilter.Get()};
                context->PSSetShaderResources(7, 2, maps);
                context->PSSetSamplers(2, 2, filters);
            }
            if (sunPass)
                context->PSSetShader((constants.instanceFlags & CT_CUTOUT) ? surfaces.cutout.Get() : nullptr,
                                     nullptr, 0);
            context->UpdateSubresource(instance.Get(), 0, nullptr, &constants, 0, 0);
            context->DrawIndexed(run.count, first, 0);
            first += run.count;
        }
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
        auto& geometry = surfaces.meshes[mesh];
        if (!geometry.count) {
            Geometry replacement;
            load(replacement, mesh, surfaces);
            geometry = std::move(replacement);
        }
        return geometry;
    }
    const Skylight& prepareLighting(const Room& room) {
        auto [entry, fresh] = skylights.try_emplace(room.id);
        if (fresh && room.ao)
            daylight(entry->second, room);
        return entry->second;
    }
    optional<MeshUpdate> stageMeshes(const m3d::AssetChanges& files) {
        for (const auto& file : files)
            if (file.extension() != ".mesh")
                return nullopt;
        // Keep the D3D11 device, readback buffers, light volumes and shaders.
        // The copy retains existing views by ComPtr. Only new meshes upload.
        MeshUpdate update{surfaces, surfaces};
        for (const auto& file : files) {
            const auto name = file.stem().string();
            Geometry replacement;
            load(replacement, name, update.pending);
            update.pending.meshes[name] = std::move(replacement);
        }
        return update;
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
    void cast(const Constants& scene, bool sunPass = false) {
        if (shell)
            return;
        for (size_t i = 1; i < scene.instances.size(); ++i)
            geometry(scene.instances[i], sunPass);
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
        context->PSSetShaderResources(9, 1, none);
        // The same animated geometry feeds the light's and the player's view.
        viewport(shadowSize, shadowSize);
        context->OMSetRenderTargets(0, nullptr, shadowMap.depth.Get());
        context->ClearDepthStencilView(shadowMap.depth.Get(), D3D11_CLEAR_DEPTH, 1, 0);
        context->VSSetShader(shadow.Get(), nullptr, 0);
        context->PSSetShader(nullptr, nullptr, 0);
        geometry(constants.instances.front(), true);
        cast(constants, true);
        viewport(outputWidth * supersampling, outputHeight * supersampling);
        ID3D11RenderTargetView* targets[] = {albedo.color.Get(), norm.color.Get(), surfaces.finish.color.Get()};
        context->OMSetRenderTargets(surfaces.finish.tex ? 3 : 2, targets, zbuffer.depth.Get());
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
        context->PSSetShaderResources(9, 1, surfaces.finish.srv.GetAddressOf());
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
