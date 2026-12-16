#include "scene.h"
#include "combat.h"
#include <m3d/d3d11.h>
#include <m3d/debug.h>
#include <m3d/joints.h>
#include <d3dcompiler.h>
#include <d3d11shader.h>
#include <cassert>
#include <iostream>

using namespace m3d::d3d11;

struct DeviceTest : Device {
    DeviceTest() : Device(0, true) {}

    void inspect(const wchar_t* shaderPath) {
        ComPtr<ID3DBlob> code, errors;
        HRESULT result = D3DCompileFromFile(shaderPath, nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE, "SceneVS",
                                            "vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
        if (errors)
            std::cerr << static_cast<const char*>(errors->GetBufferPointer());
        check(result, "SceneVS");
        ComPtr<ID3D11ShaderReflection> info;
        check(D3DReflect(code->GetBufferPointer(), code->GetBufferSize(), IID_PPV_ARGS(&info)));
        D3D11_SHADER_INPUT_BIND_DESC desc{};
        check(info->GetResourceBindingDescByName("palette", &desc));
        assert(desc.Type == D3D_SIT_STRUCTURED && desc.BindPoint == 6);
        check(info->GetResourceBindingDescByName("Instance", &desc));
        assert(desc.BindPoint == 1 && desc.Type == D3D_SIT_CBUFFER);
        auto* instance = info->GetConstantBufferByName("Instance");
        D3D11_SHADER_VARIABLE_DESC flags{};
        check(instance->GetVariableByName("instanceFlags")->GetDesc(&flags));
        assert(flags.StartOffset == 4 && flags.Size == 4);
        assert(RoomRegistry::roles("actors")[3] == 3);
        assert(RoomRegistry::roles("actors")[17] == 1);
        assert(RoomRegistry::roles("crono")[17] == 3);
        assert(RoomRegistry::roles("bedroom")[51] == 0);
        D3D11_SHADER_BUFFER_DESC world{};
        check(info->GetConstantBufferByName("World")->GetDesc(&world));
        assert(world.Size == 352);
    }

    void transfer() {
        m3d::JointStream stream;
        std::vector<m3d::JointRange> draws;
        for (unsigned i = 0; i < 48; i++) {
            auto range = stream.append(256);
            assert(range.base == i * 256);
            draws.push_back(range);
            m3d::math::LocalTransform transform;
            transform.p = {float(i), 4, -1};
            stream.at(range, 158) = m3d::JointMatrix(transform);
        }
        try {
            stream.at(draws[0], 256);
            assert(false);
        } catch (const std::out_of_range&) {
        }
        const auto count = UINT(stream.data().size());
        auto gpu = buffer(count * sizeof(m3d::JointMatrix), D3D11_BIND_SHADER_RESOURCE, nullptr,
                          sizeof(m3d::JointMatrix));
        auto srv = structuredView(gpu, count);
        upload(gpu, stream.data());
        context->VSSetShaderResources(6, 1, srv.GetAddressOf());

        D3D11_BUFFER_DESC cpu{};
        cpu.ByteWidth = gpu.size();
        cpu.Usage = D3D11_USAGE_STAGING;
        cpu.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Buffer> staging;
        check(device->CreateBuffer(&cpu, nullptr, &staging));
        context->CopyResource(staging.Get(), gpu.Get());
        D3D11_MAPPED_SUBRESOURCE data{};
        check(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &data));
        auto* rows = static_cast<const m3d::JointMatrix*>(data.pData);
        for (unsigned i = 0; i < draws.size(); i++) {
            auto base = draws[i].base;
            assert(rows[base].x.xyz.x == 1 && rows[base].x.w == 0);
            assert(rows[base + 158].x.w == float(i));
        }
        context->Unmap(staging.Get(), 0);
        stream.clear();
        assert(stream.append(2).base == 0);
    }
};

void checkMapsAndParty() {
    static_assert(sizeof(PackFrame) == 17176);
    static_assert(RoomRegistry::byMap(439)->id == 4);
    static_assert(RoomRegistry::byMap(2)->bedroom());
    static_assert(RoomRegistry::byMap(1)->kitchen());
    static_assert(RoomRegistry::byMap(6)->arena());
    static_assert(RoomRegistry::knownPose(32) && !RoomRegistry::knownPose(96));
    for (const auto& room : RoomRegistry::all) {
        assert(RoomRegistry::find(room.id) == &room);
        assert(RoomRegistry::byMap(room.map) == &room);
        assert(!room.outdoor() || room.ao);
    }
    assert(!RoomRegistry::find(99) && !RoomRegistry::byMap(65534));
    std::array<uint16_t, 512> background{};
    const auto& kitchen = *RoomRegistry::byMap(1);
    unsigned sample = 0;
    for (int cell : {168, 169, 264, 360, 361, 277, 246, 330})
        background[cell] = kitchen.signature[sample++];
    assert(RoomRegistry::interior(background.data()) == &kitchen);
    ++background[168];
    assert(!RoomRegistry::interior(background.data()));
    std::array<uint8_t, 131072> ram{};
    std::array<uint16_t, 32768> video{};
    ram[FairFrame::MapId] = 5;
    ram[FairFrame::MaxHealth] = 70;
    assert(MemoryReader::identify(video.data(), ram.data(), true).id == 3);
    assert(!MemoryReader::identify(video.data(), ram.data(), false).id);
    PackFrame frame{};
    frame.number = 42;
    frame.room = 3;
    ram[FairFrame::Party + 1] = 1;
    ram[FairFrame::Party + 2] = 0x80;
    ram[FairFrame::PositionX + 4] = 81;
    ram[FairFrame::PositionY + 4] = 107;
    MemoryReader::sample(frame, ram.data());
    FairFrame fair{};
    assert(fair.read(frame));
    PartySystem party;
    party.track(frame, RoomRegistry::get(3), &fair, false);
    assert(party.supportedLeader() && party.incomplete && !party.members[2].active());
    assert(party.members[1].id == 1 && party.members[1].visible() && party.members[1].x == 81);
    fair.fighter[1] = {32, 50, 30, 70, 3, 4};
    party.track(frame, RoomRegistry::get(3), &fair, true);
    assert(party.members[1].y == 50 && party.members[1].x == 32);
    fair.party[0] = 2;
    party.track(frame, RoomRegistry::get(3), &fair, false);
    assert(!party.supportedLeader());

    ram[FairFrame::MapId] = 2;
    frame.room = 1;
    MemoryReader::sample(frame, ram.data());
    PackFrame target{};
    target.number = 42;
    target.room = 1;
    std::memset(target.tiles, 7, sizeof(target.tiles));
    frame.copyTail(target);
    for (int i = 0; i < 16384 - 64; ++i)
        assert(target.tiles[i] == 7);
    party.track(target, RoomRegistry::get(1), nullptr, false);
    assert(party.incomplete && party.members[1].id == 1);
    target.number++;
    party.track(target, RoomRegistry::get(1), nullptr, false);
    assert(!party.incomplete && party.supportedLeader());

    using State = CombatSystem::State;
    auto& arena = RoomRegistry::get(5);
    fair.formation = 192;
    assert(CombatSystem::detect(arena, fair) == State::Field);
    fair.fighter[0] = {143, 145, 70, 70, 8, 8};
    fair.fighter[3] = {136, 111, 76, 76, 0, 0};
    for (unsigned id : {0u, 1u, 2u, 7u}) {
        fair.formation = uint8_t(id);
        assert(CombatSystem::detect(arena, fair) == (id < 2    ? State::Field
                                                     : id == 2 ? State::GatoDuel
                                                               : State::UnknownFormation));
    }
}

void checkTelemetry() {
    SetEnvironmentVariableW(L"M3D_TELEMETRY", nullptr);
    assert(!m3d::Telemetry::open("off", "v1"));
    SetEnvironmentVariableW(L"M3D_TELEMETRY", L"runtime.jsonl");
    auto journal = m3d::Telemetry::open("chrono-trigger-us", "v1");
    assert(journal);
    m3d::SceneContext scene{100, 0, 809, {0, 1, 128}};
    for (unsigned i = 0; i < 240; i++) {
        scene.frame++;
        journal->state(scene, "UnknownMap");
        journal->discover(scene, "map_id", 809);
    }
    journal->state(scene);
    journal->state(scene, "AssetError", "native", "bad \"mesh\"\nnext line");
    for (unsigned i = 0; i < 122; i++) {
        m3d::Performance perf;
        perf.render = 2;
        perf.triangles = 500000;
        journal->measure(i, perf);
    }
    journal->finish();
    SetEnvironmentVariableW(L"M3D_DEBUG_VIEW", L"anchors");
    assert(m3d::debugView() == m3d::DebugView::Anchors);
    SetEnvironmentVariableW(L"M3D_DEBUG_VIEW", nullptr);
    assert(m3d::debugView() == m3d::DebugView::Off);
    std::array<uint32_t, 1026> scratch{};
    m3d::DebugCanvas canvas(scratch.data() + 1, 32, 32);
    canvas.cross(0, 0, 8, 0xffffff);
    canvas.label(24, 27, 9, 0xff00ff);
    assert(!scratch.front() && !scratch.back() && scratch[1] == 0xffffffff);
}

int wmain(int argc, wchar_t** argv) {
    assert(argc == 2);
    checkMapsAndParty();
    checkTelemetry();
    DeviceTest gpu;
    gpu.inspect(argv[1]);
    gpu.transfer();
    std::cout << "RoomRegistry / D3D11 / 12288 joints OK\n";
}
