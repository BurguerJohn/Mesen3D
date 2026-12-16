#include <m3d/d3d11.h>
#include <m3d/plugin.h>
#include <m3d/reload.h>
#include "lettering.h"
#include "HudVS.h"
#include "HudPS.h"
#include "WorldVS.h"
#include "ShadowVS.h"
#include "ScreenVS.h"
#include "SkyPS.h"
#include "PaintPS.h"
#include "FinishPS.h"

namespace mq {
using namespace m3d::d3d11;
struct Uniforms {
    float x, y, dip, clock;
    float pixelX, pixelY, shadowPixel, fade;
    float interior, dof, scale, phase;
    float footX, footZ, stage, scrollY;
};
class Graphics final : private Device {
    UINT width{}, height{}, shadowSize{}, scale{}, aa{};
    bool focus = true;
    Bundle bank;
    std::unique_ptr<SceneAssembler> scene;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11RasterizerState> twoSided;
    VertexShader worldVS, shadowVS, screenVS;
    PixelShader skyPS, paintPS, finishPS;
    Sampler linear, compare;
    Buffer vertexBuffer, indexBuffer, transforms, instances, uniforms;
    ShaderView matrices, fontAtlas, letters;
    Storybook story;
    Buffer quads;
    VertexShader hudVS;
    PixelShader hudPS;
    ComPtr<ID3D11BlendState> overlay;
    ColorTarget color, meta, screen;
    DepthTarget depth, light;
    StagingReadback staging;
    void shaders() {
        const m3d::ShaderCode codeWorldVS("WorldVS", mqWorldVS);
        worldVS = vertexShader(codeWorldVS.data(), codeWorldVS.size());
        const m3d::ShaderCode codeShadowVS("ShadowVS", mqShadowVS);
        shadowVS = vertexShader(codeShadowVS.data(), codeShadowVS.size());
        const m3d::ShaderCode codeScreenVS("ScreenVS", mqScreenVS);
        screenVS = vertexShader(codeScreenVS.data(), codeScreenVS.size());
        const m3d::ShaderCode codeHudVS("HudVS", mqHudVS);
        hudVS = vertexShader(codeHudVS.data(), codeHudVS.size());
        const m3d::ShaderCode codeSkyPS("SkyPS", mqSkyPS);
        skyPS = pixelShader(codeSkyPS.data(), codeSkyPS.size());
        const m3d::ShaderCode codePaintPS("PaintPS", mqPaintPS);
        paintPS = pixelShader(codePaintPS.data(), codePaintPS.size());
        const m3d::ShaderCode codeFinishPS("FinishPS", mqFinishPS);
        finishPS = pixelShader(codeFinishPS.data(), codeFinishPS.size());
        const m3d::ShaderCode codeHudPS("HudPS", mqHudPS);
        hudPS = pixelShader(codeHudPS.data(), codeHudPS.size());
        D3D11_INPUT_ELEMENT_DESC fields[] = {
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"NORMAL", 0, DXGI_FORMAT_R8G8B8A8_SNORM, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 0, DXGI_FORMAT_R8G8B8A8_UINT, 0, 20, D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 1, DXGI_FORMAT_R32_UINT, 1, 0, D3D11_INPUT_PER_INSTANCE_DATA, 1}};
        check(device->CreateInputLayout(fields, 5, codeWorldVS.data(), codeWorldVS.size(), &layout));
        twoSided = doubleSided();
        linear = sampler(D3D11_FILTER_MIN_MAG_MIP_LINEAR);
        compare = sampler(D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT, D3D11_COMPARISON_LESS_EQUAL);
    }
    void loadHud(const std::filesystem::path& file) {
        std::vector<uint32_t> rgba;
        story.load(file, rgba);
        Texture font =
            texture(story.width, story.height, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_SHADER_RESOURCE);
        context->UpdateSubresource(font.Get(), 0, nullptr, rgba.data(), story.width * 4, 0);
        check(device->CreateShaderResourceView(font.Get(), nullptr, &fontAtlas));
        quads = buffer(Storybook::capacity * sizeof(Quad), D3D11_BIND_SHADER_RESOURCE, nullptr, sizeof(Quad));
        letters = structuredView(quads, UINT(Storybook::capacity));
        overlay = alphaBlend(false);
    }
    void geometry() {
        vertexBuffer = buffer(UINT(bank.vertices.size() * sizeof(Vertex)), D3D11_BIND_VERTEX_BUFFER,
                              bank.vertices.data());
        indexBuffer = buffer(UINT(bank.indices.size() * 4), D3D11_BIND_INDEX_BUFFER, bank.indices.data());
        bank.vertices.clear();
        bank.vertices.shrink_to_fit();
        bank.indices.clear();
        bank.indices.shrink_to_fit();
        transforms = buffer(sizeof(Joint) * jointLimit, D3D11_BIND_SHADER_RESOURCE, nullptr, sizeof(Joint));
        matrices = structuredView(transforms, UINT(jointLimit));
        instances = buffer(4 * jointLimit, D3D11_BIND_VERTEX_BUFFER);
        uniforms = buffer(sizeof(Uniforms), D3D11_BIND_CONSTANT_BUFFER);
    }
    void objects(bool shadow) {
        context->IASetInputLayout(layout.Get());
        context->VSSetShader(shadow ? shadowVS.Get() : worldVS.Get(), nullptr, 0);
        context->PSSetShader(shadow ? nullptr : paintPS.Get(), nullptr, 0);
        UINT first = 0;
        for (auto id : scene->batches) {
            const auto& shape = bank.shapes[id];
            UINT count = UINT(scene->instances[id].size());
            context->DrawIndexedInstanced(shape.count, count, shape.first, 0, first);
            first += count;
        }
    }

  public:
    Graphics() : Device(D3D11_CREATE_DEVICE_BGRA_SUPPORT) {
        const auto assets = m3d::Environment::root() / "assets";
        bank.load(assets / "treetops.mq3");
        scene = std::make_unique<SceneAssembler>(bank);
        bool lightMode = m3d::Environment::integer("M3D_SS", 2) == 1;
        scale = UINT(std::clamp(m3d::Environment::integer("MQ_SCALE", lightMode ? 3 : 5), 2, 8));
        aa = m3d::Environment::integer("MQ_AA", lightMode ? 1 : 2) == 2 ? 2 : 1;
        width = 256 * scale;
        height = 224 * scale;
        shadowSize = lightMode ? 768 : 1536;
        focus = m3d::Environment::integer("M3D_DOF", 1) != 0 && !lightMode;
        shaders();
        geometry();
        loadHud(assets / "storybook.mqi");
        color = colorTarget(width * aa, height * aa, DXGI_FORMAT_R8G8B8A8_UNORM);
        meta = colorTarget(width * aa, height * aa, DXGI_FORMAT_R16G16B16A16_FLOAT);
        screen = colorTarget(width, height, DXGI_FORMAT_B8G8R8A8_UNORM);
        depth = depthTarget(width * aa, height * aa, false);
        light = depthTarget(shadowSize, shadowSize);
        staging = StagingReadback(device.Get(), screen);
    }
    uint32_t* draw(const Game& game, const PackFrame& snapshot, UINT& outputWidth, UINT& outputHeight) {
        scene->assemble(game, snapshot);
        Uniforms parameters{scene->centerX,
                            scene->centerZ,
                            scene->dip,
                            scene->frameNumber / 60.f,
                            1.f / (width * aa),
                            1.f / (height * aa),
                            1.f / shadowSize,
                            game.light / 15.f,
                            scene->indoor,
                            float(focus),
                            float(scale),
                            scene->frameNumber,
                            float(game.actors[0].x()),
                            671.f - game.actors[0].y(),
                            float(game.stage),
                            float(game.cameraY)};
        context->UpdateSubresource(uniforms.Get(), 0, nullptr, &parameters, 0, 0);
        upload(transforms, scene->joints);
        upload(instances, scene->refs);
        context->RSSetState(twoSided.Get());
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ID3D11Buffer* streams[] = {vertexBuffer.Get(), instances.Get()};
        UINT strides[] = {sizeof(Vertex), 4}, offsets[] = {0, 0};
        context->IASetVertexBuffers(0, 2, streams, strides, offsets);
        context->IASetIndexBuffer(indexBuffer.Get(), DXGI_FORMAT_R32_UINT, 0);
        context->VSSetConstantBuffers(0, 1, uniforms.GetAddressOf());
        context->PSSetConstantBuffers(0, 1, uniforms.GetAddressOf());
        context->VSSetShaderResources(0, 1, matrices.GetAddressOf());
        ID3D11SamplerState* samplers[] = {linear.Get(), compare.Get()};
        context->PSSetSamplers(0, 2, samplers);

        viewport(shadowSize, shadowSize);
        context->OMSetRenderTargets(0, nullptr, light.depth.Get());
        context->ClearDepthStencilView(light.depth.Get(), D3D11_CLEAR_DEPTH, 1, 0);
        objects(true);

        viewport(width * aa, height * aa);
        ID3D11RenderTargetView* buffers[] = {color.color.Get(), meta.color.Get()};
        context->OMSetRenderTargets(2, buffers, depth.depth.Get());
        context->ClearDepthStencilView(depth.depth.Get(), D3D11_CLEAR_DEPTH, 1, 0);
        context->PSSetShaderResources(1, 1, light.srv.GetAddressOf());
        fullscreen(screenVS, skyPS);
        objects(false);

        context->OMSetRenderTargets(1, screen.color.GetAddressOf(), nullptr);
        ID3D11ShaderResourceView* frames[] = {color.srv.Get(), meta.srv.Get()};
        context->PSSetShaderResources(2, 2, frames);
        viewport(width, height);
        fullscreen(screenVS, finishPS);
        story.draw(game, snapshot);
        if (!story.layer.empty()) {
            upload(quads, story.layer);
            context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
            context->VSSetShaderResources(4, 1, letters.GetAddressOf());
            context->PSSetShaderResources(5, 1, fontAtlas.GetAddressOf());
            context->VSSetShader(hudVS.Get(), nullptr, 0);
            context->PSSetShader(hudPS.Get(), nullptr, 0);
            context->OMSetBlendState(overlay.Get(), nullptr, 0xffffffffu);
            context->DrawInstanced(4, UINT(story.layer.size()), 0, 0);
            context->OMSetBlendState(nullptr, nullptr, 0xffffffffu);
            ID3D11ShaderResourceView* empty = nullptr;
            context->VSSetShaderResources(4, 1, &empty);
        }
        ID3D11ShaderResourceView* none[4]{};
        context->PSSetShaderResources(0, 4, none);
        context->VSSetShaderResources(0, 1, none);
        context->OMSetRenderTargets(0, nullptr, nullptr);
        outputWidth = width;
        outputHeight = height;
        return staging.capture(context.Get(), screen);
    }
};

class Renderer {
    m3d::Reloadable<Graphics> graphics;

  public:
    m3d::Output render(const m3d::VideoFrame& input) {
        Game game;
        std::memcpy(&game, input.snapshot.tiles + MemoryReader::snapshotOffset, sizeof(game));
        graphics.refresh([] { return std::make_unique<Graphics>(); });
        m3d::Output result;
        result.pixels = graphics.get().draw(game, input.snapshot, result.width, result.height);
        return result;
    }
};
} // namespace mq
M3D_PLUGIN(mq::MemoryReader, mq::Renderer)
