#pragma once
#include "env.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <iomanip>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <tuple>

namespace m3d {
struct SceneContext {
    uint32_t frame{}, room{};
    int map = -1;
    std::array<int, 3> party{-1, -1, -1};
};
struct Performance {
    using Clock = std::chrono::steady_clock;
    using Time = Clock::time_point;
    static double elapsed(Time since) {
        return std::chrono::duration<double, std::milli>(Clock::now() - since).count();
    }
    double pose{}, scene{}, readback{}, gpu = -1, render{};
    unsigned activeJoints{}, draws{}, triangles{};
};

// The emulation, video and window threads share one stream per plug-in.
// No files, clocks, queries, locks or formatting are used without opt-in.
// A broken diagnostic sink must never abort a draw or a movie.
class Telemetry {
    std::ofstream file;
    std::mutex mutex;
    Performance::Time start = Performance::Clock::now();
    uint64_t session = GetTickCount64();
    std::set<std::pair<std::string, int64_t>> unknown;
    SceneContext previous{};
    std::string fallback, policy;
    unsigned repeats = 0;
    std::array<Performance, 120> samples{};
    unsigned count = 0;
    uint32_t lastFrame = 0, failedWrites = 0;

    static std::string quotedText(std::string_view value) {
        std::string result = "\"";
        constexpr char hex[] = "0123456789abcdef";
        for (unsigned char c : value) {
            if (c == '"' || c == '\\')
                result += '\\';
            if (c < 32) {
                result += "\\u00";
                result += hex[c >> 4];
                result += hex[c & 15];
            } else
                result += char(c);
        }
        return result + '"';
    }
    static std::string flag(const char* key) {
        char value[160]{};
        DWORD n = GetEnvironmentVariableA(key, value, sizeof(value));
        return n && n < sizeof(value) ? value : "";
    }
    template <class Write> void emit(const char* name, Write fields) {
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out << std::fixed << std::setprecision(4) << "{\"event\":\"" << name << "\",\"session\":" << session
            << ",\"ms\":" << uint64_t(Performance::elapsed(start));
        fields(out);
        out << "}\n";
        file << out.str();
        file.flush();
        if (!file && failedWrites++ == 0)
            diagnostic("Falha ao gravar M3D_TELEMETRY.");
    }
    static void context(std::ostream& out, const SceneContext& state) {
        out << ",\"frame\":" << state.frame << ",\"room\":" << state.room << ",\"map_id\":" << state.map
            << ",\"party\":[" << state.party[0] << ',' << state.party[1] << ',' << state.party[2] << ']';
    }
    template <class F> void locked(F f) noexcept {
        try {
            std::lock_guard<std::mutex> lock(mutex);
            f();
        } catch (...) {
            diagnostic("Falha interna na telemetria.");
        }
    }
    void endFallback() {
        if (fallback.empty())
            return;
        if (repeats > 1)
            emit("fallback_summary", [&](auto& out) {
                context(out, previous);
                out << ",\"reason\":" << quotedText(fallback) << ",\"frames\":" << repeats;
            });
        repeats = 0;
        fallback.clear();
    }
    void summarize() {
        if (!count)
            return;
        Performance total{};
        total.gpu = 0;
        unsigned gpuCount = 0;
        std::array<double, 120> times{};
        uint64_t faces = 0;
        for (unsigned i = 0; i < count; ++i) {
            const auto& frame = samples[i];
            times[i] = frame.render;
            total.pose += frame.pose;
            total.scene += frame.scene;
            total.readback += frame.readback;
            total.render += frame.render;
            total.activeJoints += frame.activeJoints;
            total.draws += frame.draws;
            faces += frame.triangles;
            if (frame.gpu >= 0) {
                total.gpu += frame.gpu;
                ++gpuCount;
            }
        }
        std::sort(times.begin(), times.begin() + count);
        emit("perf", [&](auto& out) {
            out << ",\"frame\":" << lastFrame << ",\"samples\":" << count
                << ",\"pose_ms\":" << total.pose / count << ",\"scene_ms\":" << total.scene / count
                << ",\"readback_ms\":" << total.readback / count << ",\"gpu_samples\":" << gpuCount
                << ",\"gpu_ms\":";
            if (gpuCount)
                out << total.gpu / gpuCount;
            else
                out << "null";
            out << ",\"render_ms\":" << total.render / count
                << ",\"median_ms\":" << (times[(count - 1) / 2] + times[count / 2]) * .5
                << ",\"p95_ms\":" << times[(count * 95 - 1) / 100]
                << ",\"active_joints\":" << double(total.activeJoints) / count
                << ",\"draw_calls\":" << double(total.draws) / count
                << ",\"triangles\":" << double(faces) / count;
        });
        count = 0;
    }
    explicit Telemetry(const std::filesystem::path& path) : file(path, std::ios::binary | std::ios::app) {
        if (!file)
            throw std::runtime_error("Não foi possível abrir M3D_TELEMETRY.");
    }

  public:
    static std::unique_ptr<Telemetry> open(const char* pack, const char* assetVersion) noexcept {
        try {
            auto path = Environment::path(L"M3D_TELEMETRY");
            if (path.empty())
                return {};
            std::unique_ptr<Telemetry> sink(new Telemetry(path));
            sink->emit("session_start", [&](auto& out) {
                out << ",\"pack\":" << quotedText(pack) << ",\"asset_version\":" << quotedText(assetVersion)
                    << ",\"asset_sha256\":" << quotedText(flag("M3D_ASSET_SHA256")) << ",\"flags\":{";
                bool first = true;
                for (auto key : {"M3D_SS", "M3D_DOF", "M3D_DEBUG_VIEW", "M3D_DEV_RELOAD", "M3D_SHELL",
                                 "M3D_WARP", "M3D_PROBE", "M3D_CUSTOM_MESH", "M3D_DIORAMA", "M3D_VIEW"}) {
                    auto value = flag(key);
                    if (value.empty())
                        continue;
                    if (!first)
                        out << ',';
                    out << quotedText(key) << ':' << quotedText(value);
                    first = false;
                }
                out << '}';
            });
            return sink;
        } catch (const std::exception& error) {
            diagnostic(error.what());
        }
        return {};
    }
    void state(const SceneContext& scene, std::string_view reason = {}, std::string_view action = "native",
               std::string_view error = {}) noexcept {
        locked([&] {
            if (reason.empty()) {
                endFallback();
                return;
            }
            bool same = reason == fallback && action == policy && previous.room == scene.room &&
                        previous.map == scene.map && previous.party == scene.party &&
                        scene.frame >= previous.frame;
            if (same) {
                ++repeats;
                previous = scene;
                return;
            }
            endFallback();
            fallback = reason;
            policy = action;
            repeats = 1;
            previous = scene;
            emit("fallback", [&](auto& out) {
                context(out, scene);
                out << ",\"reason\":" << quotedText(reason) << ",\"policy\":" << quotedText(action);
                if (!error.empty())
                    out << ",\"error\":" << quotedText(error);
            });
        });
    }
    void discover(const SceneContext& scene, const char* field, int64_t id) noexcept {
        locked([&] {
            if (!unknown.emplace(field, id).second)
                return;
            emit("discovery", [&](auto& out) {
                context(out, scene);
                out << ",\"kind\":" << quotedText(field) << ",\"value\":" << id;
            });
        });
    }
    void measure(uint32_t frame, const Performance& counters) noexcept {
        locked([&] {
            samples[count++] = counters;
            lastFrame = frame;
            if (count == samples.size())
                summarize();
        });
    }
    void activity(const char* type, std::string_view phase, std::string_view reason, double duration = 0,
                  std::string_view error = {}, int status = -1, double position = -1,
                  double expected = -1) noexcept {
        locked([&] {
            emit(type, [&](auto& out) {
                out << ",\"phase\":" << quotedText(phase) << ",\"reason\":" << quotedText(reason)
                    << ",\"duration_ms\":" << duration;
                if (!error.empty())
                    out << ",\"error\":" << quotedText(error);
                if (status >= 0)
                    out << ",\"player_state\":" << status;
                if (position >= 0)
                    out << ",\"position_ms\":" << position;
                if (expected > 0)
                    out << ",\"expected_ms\":" << expected;
            });
        });
    }
    void finish() noexcept {
        locked([&] {
            endFallback();
            summarize();
        });
    }
};
} // namespace m3d
