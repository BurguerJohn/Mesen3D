#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <vector>
#include <string>
#include <array>
#include <memory>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <stdexcept>
#include "PackFrame.h"
#include "scene.h"
#include "cinema.h"
using namespace std;
#include <m3d/reload.h>
#include "runtime.h"
#include "preview.h"

// Export the exact same kinematic data for Blender without rendering the GPU
// passes or accessing a live instance of the emulator.
extern "C" __declspec(dllexport) int ReadPackPose(const PackFrame* frame, void* matrices, size_t length) {
    try {
        if (!frame || frame->version != 0x31443343 || !RoomRegistry::find(frame->room) || !matrices)
            return 0;
        static SceneAssembler timeline;
        constexpr size_t cameraBytes = 8 * sizeof(float);
        size_t poseBytes = 0;
        for (unsigned count : {64u, 160u, Constants::meshJoints}) {
            size_t bytes = count * sizeof(m3d::JointMatrix);
            if (length == bytes || length == bytes + cameraBytes)
                poseBytes = bytes;
        }
        if (!poseBytes || !timeline.read(*frame))
            return 0;
        static array<m3d::JointMatrix, Constants::meshJoints> exported = [] {
            array<m3d::JointMatrix, Constants::meshJoints> zero;
            for (auto& matrix : zero)
                matrix.x = matrix.y = matrix.z = Row{};
            return zero;
        }();
        timeline.c.study = exported.data();
        timeline.step(*frame);
        memcpy(matrices, exported.data(), poseBytes);
        if (length > poseBytes) {
            const float camera[] = {timeline.camera.target.x,
                                    timeline.camera.target.y,
                                    timeline.camera.target.z,
                                    timeline.camera.yaw,
                                    timeline.camera.pitch,
                                    timeline.camera.size,
                                    timeline.day,
                                    timeline.c.age};
            memcpy(static_cast<uint8_t*>(matrices) + poseBytes, camera, cameraBytes);
        }
        return 1;
    } catch (...) {
        return 0;
    }
}

// The host joins the video decoder thread before ReleasePack, outside the DLL loader lock.
class Renderer {
    unique_ptr<FrameComposer> scene;
    GatoVictory victory;
    ofstream trace;
    const bool probe = m3d::Environment::integer("M3D_PROBE") != 0;
    const filesystem::path recording = m3d::Environment::path(L"M3D_ROOM_CAPTURE");
    const unsigned first = max(0, m3d::Environment::integer("M3D_FIRST"));
    const unsigned last = max(0, m3d::Environment::integer("M3D_LAST", 999999));
    const unsigned interval = max(1, m3d::Environment::integer("M3D_INTERVAL", 1));

    void record(const m3d::VideoFrame& input) {
        const auto& frame = input.snapshot;
        if (recording.empty() || frame.number < first || frame.number > last ||
            (frame.number - first) % interval)
            return;
        if (!trace.is_open())
            trace.open(recording, ios::binary);
        trace.write(reinterpret_cast<const char*>(&frame), sizeof(frame));
        trace.write(reinterpret_cast<const char*>(input.native),
                    input.width * input.height * sizeof(uint32_t));
    }

  public:
    ~Renderer() {
        FilmSession::active().pending = false;
    }
    m3d::Output render(const m3d::VideoFrame& input) {
        record(input);
        if (probe) {
            if (auto* log = telemetry())
                log->state(PartySystem::snapshot(input.snapshot), "ProbeOnly");
            return {};
        }
        if (!scene)
            scene = make_unique<FrameComposer>();
        auto pixels = scene->draw(input.snapshot, input.native);
        const auto& show = scene->show;
        if (victory.update(pixels && RoomRegistry::get(input.snapshot.room).arena() && show.battle,
                           show.f.fighter[0].hp, show.f.fighter[3].hp, show.first))
            FilmSession::active().pending = true;
        return {pixels, FrameComposer::width, FrameComposer::height};
    }
};

M3D_PLUGIN(MemoryReader, Renderer)
