#pragma warning(push)
#pragma warning(disable : 4996)
#pragma once
#include <algorithm>
#include <array>
#include <memory>
#include "LegacyPixel2x.h"
#include "DevelopmentTrace.h"
#include <fstream>
#include <cstdlib>
#include <cstring>
#include "PackFrame.h"

bool PackDrawingEnabled();

struct PackGraphics {
    LegacyPixel2x legacy;
    std::unique_ptr<DevelopmentTrace> wram;
    std::ofstream trace, frames, background;
    int sceneId = 0;
    bool world = false, closed = false;
    uint8_t lines[224]{};
    PackFrame snapshots[2]{};
    PackFrame sample{};
    bool extended = false;
    bool observeUnmapped = false, telemetry = false;
    uint32_t index = 0;
    void sampleScene(uint32_t number, const uint8_t* ram) {
        sample.number = number;
        sample.room = sceneId;
        if(!extended) std::memset(sample.tiles, 0, sizeof(uint32_t));
        sample.heroX = sample.heroY = sample.heroMotion = 0;
        if (packHooks.sample)
            packHooks.sample(sample, ram);
    }
    void copyScene(PackFrame& frame) const {
        frame.heroX = sample.heroX;
        frame.heroY = sample.heroY;
        frame.heroMotion = sample.heroMotion;
        if (extended)
            memcpy(frame.tiles + 8192, sample.tiles + 8192, 8192);
    }
    static void copyObjTiles(uint8_t* dest, const uint16_t* vram, int bank) {
        // A character page may wrap around the 32K-word VRAM address space.
        int start = bank & 0x7fff;
        int first = std::min(4096, 0x8000 - start);
        memcpy(dest, vram + start, first * 2);
        if (first < 4096)
            memcpy(dest + first * 2, vram, (4096 - first) * 2);
    }
    void beginFrame(const uint16_t* vram, const uint8_t* ram) {
        legacy.room = sceneId = 0;
        observeUnmapped = false;
        if ((!world && !legacy.enabled()) || !PackDrawingEnabled())
            return;
        if (!packHooks.identify)
            return;
        const auto scene = packHooks.identify(vram, ram, world);

        extended = scene.extended;
        if (world) {
            sceneId = scene.id;
            observeUnmapped = !sceneId && telemetry;
            closed = scene.closed;
            if (sceneId)
                memset(lines, 16, sizeof(lines));
            return;
        }
        legacy.select(scene.id, vram);
    }
    int start = 0, end = 0, step = 1;
    static int number(const char* key, int fallback) {
        auto value = std::getenv(key);
        return value ? std::atoi(value) : fallback;
    }
    PackGraphics() {
        world = number("M3D_DIORAMA", 0) == 1;
        if(const auto* file = std::getenv("M3D_TELEMETRY"))
            telemetry = world && *file;
        if (auto path = std::getenv("M3D_BG_TRACE"))
            background.open(path, std::ios::binary);
        if (!world)
            legacy.load();
        if (auto path = std::getenv("M3D_TRACE"))
            trace.open(path, std::ios::binary);
        if (trace.is_open()) {
            if (auto path = std::getenv("M3D_WRAM_TRACE"))
                wram = std::make_unique<DevelopmentTrace>(path);
        }
        if (auto path = std::getenv("M3D_FRAMES"))
            frames.open(path, std::ios::binary);
        start = number("M3D_START", 0);
        end = number("M3D_END", 6000);
        step = std::max(1, number("M3D_STEP", 1));
    }
    bool captures(int n) const {
        return n >= start && n <= end && (n - start) % step == 0;
    }
    void capture(int n, int mode, int base, int offset, uint8_t* oam, uint16_t* cg, uint16_t* vram,
                 uint16_t* screen, bool hires) {
        if (!captures(n))
            return;
        if (trace.is_open()) {
            int h[] = {n, mode, base, offset};
            trace.write((char*)h, sizeof(h)).write((char*)oam, 544).write((char*)cg, 512);
            uint8_t page[8192];
            for (int bank : {base, base + offset}) {
                copyObjTiles(page, vram, bank);
                trace.write((char*)page, sizeof(page));
            }
        }
        if (frames.is_open()) {
            int h[] = {n, hires ? 512 : 256};
            frames.write((char*)h, sizeof(h)).write((char*)screen, hires ? 489472 : 122368);
        }
    }
};

#pragma warning(pop)
