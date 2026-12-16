#pragma once
#include "telemetry.h"
#include <chrono>
#include <map>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

namespace m3d {
using AssetChanges = std::vector<std::filesystem::path>;

// No timer, directory iteration or timestamp checks in a player session.
class AssetWatcher {
    using Clock = std::chrono::steady_clock;
    using Stamp = std::pair<std::filesystem::file_time_type, uintmax_t>;
    using Revision = std::map<std::filesystem::path, Stamp>;
    std::filesystem::path folder;
    Revision last, installed;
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
        : folder(std::move(assets)), last(scan()), installed(last), next(Clock::now() + period),
          interval(period) {}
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
    AssetChanges changes() const {
        // A failed upload must stay in the next transaction even if only a
        // different asset changes. Compare with the live revision.
        AssetChanges result;
        for (const auto& [name, stamp] : last) {
            const auto before = installed.find(name);
            if (before == installed.end() || before->second != stamp)
                result.push_back(name);
        }
        for (const auto& file : installed)
            if (!last.count(file.first))
                result.push_back(file.first);
        return result;
    }
    void confirm() {
        auto current = scan();
        if (last != current || std::filesystem::exists(folder / ".m3d-writing"))
            throw std::runtime_error("Arquivos em gravação");
        installed.swap(current);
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
    // A pack can stage an isolated patch and return a no-throw commit, or
    // decline it to rebuild the complete resource. Both paths check for
    // concurrent writes after upload and before changing live state.
    template <class Factory, class Stage = std::nullptr_t>
    bool refresh(Factory create, Telemetry* log = nullptr, Stage stage = nullptr) noexcept {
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
            bool patched = false;
            if constexpr (!std::is_same_v<Stage, std::nullptr_t>) {
                auto commit = stage(*live, watch->changes());
                if (commit) {
                    static_assert(noexcept((*commit)()), "Asset commit must be noexcept");
                    watch->confirm();
                    (*commit)();
                    patched = true;
                }
            }
            if (!patched) {
                auto candidate = create();
                if (!candidate)
                    throw std::runtime_error("Revisão vazia");
                watch->confirm();
                live.swap(candidate);
            }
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
