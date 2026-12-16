// Developer-only proxy. Loaded in a disposable copy of the console player.
// The real pack owns identification, sampling, rendering and every returned pixel.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <vector>
#include "PackFrame.h"

namespace {
using Clock = std::chrono::steady_clock;

// In A/B runs, unsampled frames still need an exact comparison. Store a
// fingerprint instead of a second set of multi-megabyte screenshots.
class FrameDigest {
    BCRYPT_ALG_HANDLE provider = nullptr;
    std::vector<uint32_t> rgb;

  public:
    FrameDigest() = default;
    FrameDigest(const FrameDigest&) = delete;
    FrameDigest& operator=(const FrameDigest&) = delete;
    ~FrameDigest() {
        if (provider)
            BCryptCloseAlgorithmProvider(provider, 0);
    }

    bool write(std::ostream& output, const uint32_t* pixels, size_t count) noexcept {
        try {
            if (!provider && BCryptOpenAlgorithmProvider(&provider, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
                return false;
            rgb.resize(count);
            for (size_t i = 0; i < count; ++i)
                rgb[i] = pixels[i] & 0xffffff;
            unsigned char digest[32];
            if (BCryptHash(provider, nullptr, 0, reinterpret_cast<PUCHAR>(rgb.data()),
                           static_cast<ULONG>(count * sizeof(uint32_t)), digest, sizeof(digest)) < 0)
                return false;
            output.write(reinterpret_cast<const char*>(digest), sizeof(digest));
            return output.good();
        } catch (...) {
            return false;
        }
    }
};

class Monitor {
    HMODULE dll = nullptr;
    std::ofstream stream;
    uint32_t stride = 1;
    DWORD settleMs = 0;
    bool verify = false;
    FrameDigest fingerprint;
    void (*release)() = nullptr;

    template <class T> void write(const T& data) {
        stream.write(reinterpret_cast<const char*>(&data), sizeof(data));
    }

    template <class T> bool bind(T& fn, const char* name) {
        auto proc = GetProcAddress(dll, name);
        static_assert(sizeof(fn) == sizeof(proc));
        memcpy(&fn, &proc, sizeof(fn));
        return fn != nullptr;
    }

  public:
    PackHooks hooks{};
    PackRender draw = nullptr;
    bool ready = false;

    Monitor() {
        // Resolve only the adjacent DLL placed here by the studio, never a path
        // provided by a trace, manifest, cartridge, or asset folder.
        HMODULE self = nullptr;
        wchar_t file[32768]{};
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                reinterpret_cast<LPCWSTR>(thisModule), &self))
            return;
        const auto len = GetModuleFileNameW(self, file, 32768);
        if (!len || len >= 32768)
            return;
        const auto path = std::filesystem::path(file).parent_path() / L"target.dll";
        dll = LoadLibraryExW(path.c_str(), nullptr,
                             LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!dll || !bind(hooks.identify, "IdentifyScene") || !bind(hooks.sample, "SampleScene") ||
            !bind(hooks.scroll, "ScrollScene") || !bind(draw, "DrawPack") || !bind(release, "ReleasePack"))
            return;

        wchar_t value[16]{};
        const auto size = GetEnvironmentVariableW(L"M3D_STUDIO_STRIDE", value, 16);
        if (!size || size >= 16)
            return;
        stride = wcstoul(value, nullptr, 10);
        if (!stride)
            return;
        const auto delay = GetEnvironmentVariableW(L"M3D_STUDIO_SETTLE_MS", value, 16);
        if (delay && delay < 16) {
            const auto ms = wcstoul(value, nullptr, 10);
            if (ms <= 2000)
                settleMs = ms;
        }
        // Console TestRunner has no MainWindow to apply the camera preset.
        // Call the same core API as SetPackPreset before the first snapshot.
        if (GetEnvironmentVariableW(L"M3D_VIEW", value, 16) == 1 && value[0] >= L'1' && value[0] <= L'9') {
            const auto core = GetModuleHandleW(L"MesenCore.dll");
            if (!core)
                return;
            auto api = GetProcAddress(core, "SetPackView");
            if (!api)
                return;
            void(__stdcall * setView)(uint32_t) = nullptr;
            static_assert(sizeof(setView) == sizeof(api));
            memcpy(&setView, &api, sizeof(api));
            setView(uint32_t(value[0] - L'0'));
        }
        stream.open("monitor.bin", std::ios::binary);
        verify =
            stride > 1 && GetEnvironmentVariableW(L"M3D_STUDIO_VERIFY", value, 16) == 1 && value[0] == L'1';
        stream.write(verify ? "M3DMON03" : "M3DMON02", 8);
        write(stride);
        write(uint32_t(sizeof(PackFrame)));
        ready = stream.good();
    }

    static void thisModule() {}

    uint32_t* frame(const PackFrame* f, const uint32_t* snes, uint32_t w, uint32_t h, uint32_t* outW,
                    uint32_t* outH) {
        // Exactly one video decoder writes records. Nothing is retained after return.
        auto start = Clock::now();
        auto pixels = draw(f, snes, w, h, outW, outH);
        auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start);
        const bool ok = pixels && *outW && *outH;
        const uint32_t record[] = {
            f->number, f->room,  ok ? *outW : 0, ok ? *outH : 0, uint32_t(elapsed.count()),
            f->view,   f->heroX, f->heroY,       f->heroMotion};
        write(record);
        // Animation solvers may depend on every intervening VBlank, even
        // when only one image out of six is kept for the visual review.
        write(*f);
        if (w != 256 || h != 224 || (ok && (*outW > 4096 || *outH > 4096))) {
            stream.setstate(std::ios::failbit);
            return pixels;
        }
        if (f->number % stride == 0) {
            stream.write(reinterpret_cast<const char*>(snes), 4 * w * h);
            if (ok)
                stream.write(reinterpret_cast<const char*>(pixels), 4 * *outW * *outH);
        } else if (verify && ok && !fingerprint.write(stream, pixels, size_t(*outW) * *outH))
            stream.setstate(std::ios::failbit);
        // Some drivers change the precision of a shader shortly after first use.
        // Give both A/B processes the same startup interval, outside the timer.
        // Keep every image, including this one. Never redraw or advance an input.
        if (ok && settleMs) {
            Sleep(settleMs);
            settleMs = 0;
        }
        return pixels;
    }

    void close() {
        if (ready) {
            release();
            write(UINT32_MAX);
            stream.close();
        }
        ready = false;
        if (dll)
            FreeLibrary(dll);
        dll = nullptr;
    }
};

Monitor& monitor() {
    static Monitor instance;
    return instance;
}
} // namespace

#define API extern "C" __declspec(dllexport)
API SceneSelection IdentifyScene(const uint16_t* vram, const uint8_t* ram, bool world) {
    auto& m = monitor();
    return m.ready ? m.hooks.identify(vram, ram, world) : SceneSelection{};
}
API void SampleScene(PackFrame& f, const uint8_t* ram) {
    auto& m = monitor();
    if (m.ready)
        m.hooks.sample(f, ram);
}
API void ScrollScene(PackFrame& f, int x, int y) {
    auto& m = monitor();
    if (m.ready)
        m.hooks.scroll(f, x, y);
}
API uint32_t* DrawPack(const PackFrame* f, const uint32_t* snes, uint32_t w, uint32_t h, uint32_t* outW,
                       uint32_t* outH) {
    auto& m = monitor();
    return m.ready ? m.frame(f, snes, w, h, outW, outH) : nullptr;
}
API void ReleasePack() {
    monitor().close();
}
