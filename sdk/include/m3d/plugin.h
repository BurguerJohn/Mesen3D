#pragma once
#include "env.h"
#include "PackFrame.h"
#include <memory>

namespace m3d {
struct VideoFrame {
    const PackFrame& snapshot;
    const uint32_t* native;
    uint32_t width, height;
};
struct Output {
    uint32_t* pixels{};
    uint32_t width{}, height{};
};

// Packs can opt into diagnostics without changing any of the DLL exports.
template <class Reader> struct PluginObserver {
    static void rejected(const PackFrame*, const char*, const char* = "") noexcept {}
    static void release() noexcept {}
};

// Identify, sample and scroll run on the emulation thread. Only the decoder
// touches the renderer. The host joins it before calling ReleasePack.
template <class Reader, class Renderer> class Plugin {
    std::unique_ptr<Renderer> renderer;
    bool failed = false;

    template <class Action, class Result>
    static Result guarded(Action action, Result fallback, const PackFrame* source = nullptr) noexcept {
        try {
            return action();
        } catch (const std::exception& error) {
            PluginObserver<Reader>::rejected(source, "AssetError", error.what());
            diagnostic(error.what());
        } catch (...) {
            PluginObserver<Reader>::rejected(source, "PluginError");
            diagnostic("Unexpected exception at plugin boundary");
        }
        return fallback;
    }

  public:
    static Plugin& instance() noexcept {
        static Plugin plugin;
        return plugin;
    }
    static SceneSelection identify(const uint16_t* vram, const uint8_t* wram, bool world) noexcept {
        return guarded([&] { return Reader::identify(vram, wram, world); }, SceneSelection{});
    }
    static void sample(PackFrame& frame, const uint8_t* wram) noexcept {
        guarded(
            [&] {
                Reader::sample(frame, wram);
                return true;
            },
            false);
    }
    static void scroll(PackFrame& frame, int x, int y) noexcept {
        guarded(
            [&] {
                Reader::scroll(frame, x, y);
                return true;
            },
            false);
    }
    uint32_t* draw(const PackFrame* frame, const uint32_t* native, uint32_t width, uint32_t height,
                   uint32_t* outWidth, uint32_t* outHeight) noexcept {
        if (failed || !frame || !outWidth || !outHeight || width != 256 || height != 224 ||
            frame->version != 0x31443343) {
            PluginObserver<Reader>::rejected(frame, failed ? "RendererDisabled" : "InvalidFrame");
            return nullptr;
        }
        return guarded(
            [&]() -> uint32_t* {
                VideoFrame input{*frame, native, width, height};
                if (!Reader::accepts(input)) {
                    PluginObserver<Reader>::rejected(frame, "UnsupportedFrame");
                    return nullptr;
                }
                failed = true;
                if (!renderer)
                    renderer = std::make_unique<Renderer>();
                const Output result = renderer->render(input);
                failed = false;
                if (!result.pixels)
                    return nullptr;
                *outWidth = result.width;
                *outHeight = result.height;
                return result.pixels;
            },
            static_cast<uint32_t*>(nullptr), frame);
    }
    void release() noexcept {
        renderer.reset();
        PluginObserver<Reader>::release();
        failed = false;
    }
};
} // namespace m3d

#define M3D_EXPORT extern "C" __declspec(dllexport)
#define M3D_PLUGIN(ReaderType, RendererType)                                                                 \
    using M3DActivePlugin = m3d::Plugin<ReaderType, RendererType>;                                           \
    M3D_EXPORT SceneSelection IdentifyScene(const uint16_t* vram, const uint8_t* ram, bool world) {          \
        return M3DActivePlugin::identify(vram, ram, world);                                                  \
    }                                                                                                        \
    M3D_EXPORT void SampleScene(PackFrame& frame, const uint8_t* ram) {                                      \
        M3DActivePlugin::sample(frame, ram);                                                                 \
    }                                                                                                        \
    M3D_EXPORT void ScrollScene(PackFrame& frame, int x, int y) {                                            \
        M3DActivePlugin::scroll(frame, x, y);                                                                \
    }                                                                                                        \
    M3D_EXPORT uint32_t* DrawPack(const PackFrame* frame, const uint32_t* native, uint32_t width,            \
                                  uint32_t height, uint32_t* outWidth, uint32_t* outHeight) {                \
        return M3DActivePlugin::instance().draw(frame, native, width, height, outWidth, outHeight);          \
    }                                                                                                        \
    M3D_EXPORT void ReleasePack() {                                                                          \
        M3DActivePlugin::instance().release();                                                               \
    }
