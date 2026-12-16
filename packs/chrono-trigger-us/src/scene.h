#pragma once
#include "party.h"

#include <m3d/plugin.h>
class MemoryReader {
    static constexpr unsigned background = 0x6800;

  public:
    static bool accepts(const m3d::VideoFrame& input) {
        return input.native && RoomRegistry::find(input.snapshot.room);
    }
    static SceneSelection identify(const uint16_t* vram, const uint8_t* ram, bool world) {
        if (!vram)
            return {};
        auto* room = RoomRegistry::interior(vram + background);
        if (world && !room)
            room = FairFrame::streamingRoom(ram);
        if (!room)
            return {};
        return {int(room->id), room->bedroom() && vram[background + 143] == 0x1e1e, room->outdoor()};
    }
    static void unmapped(const PackFrame& frame, const uint8_t* ram) {
        if (auto* log = telemetry()) {
            m3d::SceneContext scene{frame.number, 0, FairFrame::word(ram, FairFrame::MapId)};
            std::copy_n(ram + FairFrame::Party, 3, scene.party.begin());
            bool known = RoomRegistry::byMap(scene.map) != nullptr;
            if (!known)
                log->discover(scene, "map_id", scene.map);
            log->state(scene, known ? "MapNotReady" : "UnknownMap");
        }
    }
    static void sample(PackFrame& frame, const uint8_t* wram) {
        if (!wram)
            return;
        const auto* room = RoomRegistry::find(frame.room);
        if (!room)
            return unmapped(frame, wram);
        if (room->outdoor()) {
            FairFrame fair{};
            fair.sample(wram);
            fair.write(frame);
        } else
            PartySystem::sampleInterior(frame, *room, wram);
        const auto offset = room->heroSlot * 2;
        auto word = [&](int base) { return wram[base + offset] | (wram[base + offset + 1] << 8); };
        const int x = word(FairFrame::PositionX), y = word(FairFrame::PositionY);
        const int facing = wram[FairFrame::Facing + offset], action = wram[FairFrame::Action + offset];
        if (x >= 256 || y >= 224 || facing > 3 || action > 31)
            return;
        frame.heroX = uint8_t(x);
        frame.heroY = uint8_t(y);
        frame.heroMotion = uint8_t(PackFrame::HeroValid | (action << 2) | facing);
    }

    static void scroll(PackFrame& frame, int x, int y) {
        auto data = frame.tiles + FairFrame::Page;
        int16_t offsets[] = {FairFrame::scroll(x), FairFrame::scroll(y)};
        memcpy(data + offsetof(FairFrame, sx), offsets, sizeof(offsets));
    }
};

template <> struct m3d::PluginObserver<MemoryReader> {
    static void rejected(const PackFrame* frame, const char* reason, const char* error = "") noexcept {
        if (auto* log = telemetry())
            log->state(frame ? PartySystem::snapshot(*frame) : m3d::SceneContext{}, reason, "native", error);
    }
    static void release() noexcept {
        if (auto* log = telemetry())
            log->finish();
    }
};
