#include <m3d/reload.h>
#include <m3d/d3d11.h>
#include <m3d/msh4.h>
#include <cassert>
#include <thread>
#include <iostream>

using namespace std::chrono_literals;
namespace {
struct TextureRevision {
    m3d::d3d11::ShaderView albedo, mask;
    uint8_t red;
    explicit TextureRevision(m3d::d3d11::Device& device) {
        auto file = m3d::readFile("assets/uv.mesh");
        m3d::msh4::Extension ext(file.data(), file.size(), 3, 3);
        const auto& atlas = ext.textures.at(0);
        albedo = device.rgba8(atlas.width, atlas.height, atlas.albedo, true);
        mask = device.rgba8(atlas.width, atlas.height, atlas.mask, false);
        red = atlas.albedo[0];
    }
};

void textureReload() {
    // A single extension with three UVs, one hero run, one RGBA pixel
    // and its non-color material mask. Only the texture bytes change.
    auto publish = [](uint8_t red, bool broken = false, bool truncate = false) {
        uint32_t words[] = {0x34305655, 1, 1, 0, 0, 0, 0, 0, 0, 0, 3, 3, 1, 1, 1, 1, 0,
                            0xff112200u | red, 0xffcc880au};
        auto data = reinterpret_cast<uint8_t*>(words);
        words[3] = m3d::msh4::checksum(data + 16, sizeof(words) - 16);
        if (broken)
            data[sizeof(words) - 1] ^= 1;
        std::ofstream("assets/uv.mesh", std::ios::binary)
            .write(reinterpret_cast<const char*>(data), sizeof(words) - (truncate ? 3 : 0));
    };
    m3d::d3d11::Device device(0, true);
    publish(12);
    m3d::Reloadable<TextureRevision> texture(device);
    assert(texture.get().red == 12);
    struct TextureUpdate {
        TextureRevision& target;
        TextureRevision pending;
        void operator()() noexcept {
            target = std::move(pending);
        }
    };
    m3d::AssetChanges staged;
    int rebuilt = 0;
    auto reload = [&] {
        std::this_thread::sleep_for(540ms);
        return texture.refresh(
            [&] {
                ++rebuilt;
                return std::make_unique<TextureRevision>(device);
            },
            nullptr, [&](TextureRevision& current, const m3d::AssetChanges& changes)
                         -> std::optional<TextureUpdate> {
                staged = changes;
                for (const auto& name : changes)
                    if (name.extension() != ".mesh")
                        return std::nullopt;
                return TextureUpdate{current, TextureRevision(device)};
            });
    };
    publish(77);
    assert(reload() && texture.get().red == 77);
    assert(rebuilt == 0 && staged.size() == 1 && staged[0] == "uv.mesh");
    auto previous = texture.get().albedo;
    auto control = texture.get().mask;
    publish(81, true);
    assert(!reload() && texture.get().albedo.Get() == previous.Get());
    // A second file cannot hide a corruption that is still on disk.
    std::ofstream("assets/sibling.mesh") << "valid";
    assert(!reload() && texture.get().albedo.Get() == previous.Get());
    assert(staged.size() == 2);
    publish(92, false, true);
    assert(!reload() && texture.get().mask.Get() == control.Get());
    publish(123);
    assert(reload() && texture.get().red == 123);
    assert(texture.get().albedo.Get() != previous.Get());
    assert(rebuilt == 0 && staged.size() == 2);
    std::ofstream("assets/film.cso") << "second revision";
    assert(reload() && rebuilt == 1 && staged.size() == 1 && staged[0] == "film.cso");
    std::cout << "MSH4 texture reload OK\n";
}
} // namespace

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
    textureReload();
    std::cout << "M3D reload OK\n";
}
