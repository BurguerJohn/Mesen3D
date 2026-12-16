#include <m3d/reload.h>
#include <cassert>
#include <thread>
#include <iostream>

using namespace std::chrono_literals;
struct Resource {
    std::string geometry;
    Resource() {
        auto bytes = m3d::readFile("assets/actor.mesh");
        if (bytes.size() < 4 || m3d::readFile("assets/film.cso").size() < 4)
            throw std::runtime_error("truncated");
        geometry.assign(bytes.begin(), bytes.end());
    }
};

int main() {
    SetEnvironmentVariableW(L"M3D_ASSET_ROOT", L".");
    SetEnvironmentVariableW(L"M3D_DEV_LOG", L"reload.log");
    std::filesystem::create_directory("assets");
    std::ofstream("assets/actor.mesh") << "good";
    std::ofstream("assets/film.cso") << "good";
    SetEnvironmentVariableW(L"M3D_DEV_RELOAD", L"0");
    m3d::Reloadable<Resource> player;
    SetEnvironmentVariableW(L"M3D_DEV_RELOAD", L"1");
    SetEnvironmentVariableW(L"M3D_TELEMETRY", L"reload.jsonl");
    auto journal = m3d::Telemetry::open("test", "v1");
    assert(journal);
    m3d::Reloadable<Resource> dev;
    auto refresh = [&] {
        std::this_thread::sleep_for(520ms);
        assert(!player.refresh([] { return std::make_unique<Resource>(); }));
        assert(player.get().geometry == "good");
        return dev.refresh([] { return std::make_unique<Resource>(); }, journal.get());
    };
    std::ofstream("assets/actor.mesh") << "changed";
    assert(refresh());
    assert(dev.get().geometry == "changed");
    std::ofstream("assets/actor.mesh") << "x";
    assert(!refresh());
    assert(dev.get().geometry == "changed");
    std::ofstream("assets/actor.mesh") << "repaired";
    std::ofstream("assets/film.cso") << "x";
    assert(!refresh());
    assert(dev.get().geometry == "changed");
    std::ofstream("assets/film.cso") << "compiled";
    std::ofstream("assets/.m3d-writing") << "writing";
    assert(!refresh());
    std::filesystem::remove("assets/.m3d-writing");
    assert(refresh());
    assert(dev.get().geometry == "repaired");
    assert(std::filesystem::file_size("reload.log") > 0);
    std::cout << "M3D reload OK\n";
}
