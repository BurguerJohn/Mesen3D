#pragma once
#include "telemetry.h"
#include <chrono>
#include <map>
#include <memory>
#include <optional>
#include <utility>

namespace m3d {
// No timer, directory iteration or timestamp checks in a player session.
class AssetWatcher {
    using Clock = std::chrono::steady_clock;
    using Stamp = std::pair<std::filesystem::file_time_type, uintmax_t>;
    using Revision = std::map<std::filesystem::path, Stamp>;
    std::filesystem::path folder;
    Revision last;
    Clock::time_point next;
    std::chrono::milliseconds interval;
    Revision scan() const {
        Revision result;
        for (const auto& file : std::filesystem::directory_iterator(folder)) {
            const auto extension = file.path().extension();
            if (extension == ".mesh" || extension == ".mq3" || extension == ".mqi" || extension == ".ao3" ||
                extension == ".cso") {
                result.emplace(file.path().filename(), Stamp{file.last_write_time(), file.file_size()});
            }
        }
        return result;
    }

  public:
    explicit AssetWatcher(std::filesystem::path assets,
                          std::chrono::milliseconds period = std::chrono::milliseconds(500))
        : folder(std::move(assets)), last(scan()), next(Clock::now() + period), interval(period) {}
    bool changed() {
        const auto now = Clock::now();
        if (now < next)
            return false;
        next = now + interval;
        if (std::filesystem::exists(folder / ".m3d-writing"))
            return false;
        auto current = scan();
        if (current == last)
            return false;
        last = std::move(current);
        return true;
    }
    bool stable() const {
        return last == scan() && !std::filesystem::exists(folder / ".m3d-writing");
    }
};

template <class T> class Reloadable {
    std::unique_ptr<T> live;
    std::optional<AssetWatcher> watch;

  public:
    template <class... Args>
    explicit Reloadable(Args&&... args) : live(std::make_unique<T>(std::forward<Args>(args)...)) {
        if (Environment::development())
            watch.emplace(Environment::root() / "assets");
    }
    T& get() noexcept {
        return *live;
    }
    // Prepare a complete replacement in isolation. Re-read the revision after
    // upload, so a writer changing a second file cannot invalidate live views.
    template <class Factory> bool refresh(Factory create, Telemetry* log = nullptr) noexcept {
        if (!watch)
            return false;
        Performance::Time start{};
        auto finish = [&](const char* reason, const char* error = "") {
            if (log)
                log->activity("reload", "end", reason,
                              start == Performance::Time{} ? 0 : Performance::elapsed(start), error);
        };
        try {
            if (!watch->changed())
                return false;
            if (log) {
                start = Performance::Clock::now();
                log->activity("reload", "start", "FilesChanged");
            }
            auto candidate = create();
            if (!candidate || !watch->stable())
                throw std::runtime_error("Arquivos em gravação");
            live.swap(candidate);
            finish("Applied");
            diagnostic("Recarga concluída.");
            return true;
        } catch (const std::exception& error) {
            finish("PreviousKept", error.what());
            diagnostic("Falha na recarga. Versão anterior preservada.");
            diagnostic(error.what());
        } catch (...) {
            finish("PreviousKept", "Unexpected exception");
            diagnostic("Erro inesperado na recarga. Versão anterior preservada.");
        }
        return false;
    }
};

class ShaderCode {
    std::vector<uint8_t> external;
    const void* fallback;
    size_t length;

  public:
    template <class Byte, size_t Count>
    ShaderCode(const char* name, const Byte (&compiled)[Count])
        : fallback(compiled), length(sizeof(compiled)) {
        if (Environment::development()) {
            const auto path = Environment::root() / "assets" / (std::string(name) + ".cso");
            if (std::filesystem::exists(path))
                external = readFile(path, 16777216);
        }
    }
    const void* data() const {
        return external.empty() ? fallback : external.data();
    }
    size_t size() const {
        return external.empty() ? length : external.size();
    }
};
} // namespace m3d
