#pragma once
#include <algorithm>
#include <array>
#include <map>
#include <fstream>
#include <cstdlib>
#include <cstring>
#include <cstdint>

// Optional CT 2x replacement format. No files are loaded for a 3D renderer.
// All matching is done in source tile order, before either screen mirror.
class LegacyPixel2x {
  public:
    static constexpr int mapBase = 0x6000, layerSize = 2048;
    int room = 0;
    using Tile = std::array<uint8_t, 128>;
    using Draw = std::array<uint8_t, 1024>;
    const uint8_t* currentArt = nullptr;
    std::map<Tile, Draw> pack;
    struct Pixel {
        uint8_t color, priority;
    };
    struct Row {
        Pixel pixels[256][4];
        bool changed;
    };
    Row row{}, next{};
    bool flipY = false, compose = false;
    uint8_t ranks[4]{};
    // Entries are stored in map orientation. Zero means keep the PPU sample.
    struct Decor {
        uint16_t attr;
        uint8_t chr[32], ink[256];
    };
    // Closed curtains and daylight reuse the same cells with different
    // tilemap contents. Exactly one signature can match each visible slot.
    std::multimap<int, Decor> decor;
    const Decor* visible[2048]{};

    bool enabled() const {
        return !pack.empty();
    }
    bool needsComposite() const {
        return room && (row.changed || !decor.empty());
    }
    static bool matchesMap(int front, int back) {
        return front == mapBase && back == mapBase + layerSize;
    }
    void load() {
        if (auto path = std::getenv("M3D_PACK")) {
            std::ifstream in(path, std::ios::binary);
            Tile key;
            Draw art;
            char magic[8]{};
            in.read(magic, 8);
            if (std::memcmp(magic, "CTOBJ2X1", 8) == 0)
                while (in.read((char*)key.data(), 128) && in.read((char*)art.data(), 1024)) {
                    if (std::all_of(art.begin(), art.end(), [](uint8_t c) { return c < 16; }))
                        pack[key] = art;
                }
        }
        if (auto path = std::getenv("M3D_DECOR")) {
            std::ifstream in(path, std::ios::binary);
            char magic[8]{};
            in.read(magic, 8);
            int slot;
            Decor entry;
            static_assert(sizeof(Decor) == 290);
            if (!memcmp(magic, "CTDECOR1", 8)) {
                while (in.read((char*)&slot, 4) && in.read((char*)&entry, sizeof(entry))) {
                    if (slot >= 2048 && slot < 6144 &&
                        std::all_of(entry.ink, entry.ink + 256, [](uint8_t c) { return c < 16; }))
                        decor.emplace(slot, entry);
                }
            }
        }
    }
    void select(int id, const uint16_t* vram) {
        room = id;
        if (!room || decor.empty())
            return;
        memset(visible, 0, sizeof(visible));
        for (auto& item : decor) {
            if (item.first / 2048 != room)
                continue;
            int slot = item.first % 2048;
            int addr = mapBase + (slot / 1024) * 2048 + (slot % 1024);
            const Decor& d = item.second;
            if (vram[addr] == d.attr && !memcmp(d.chr, vram + 4096 + (d.attr & 1023) * 16, 32))
                visible[slot] = &d;
        }
    }

    void fetch(const uint16_t* vram, int base, int width, int height, int tileRow, int tileColumn,
               int rowOffset, int columnOffset) {
        // Identify the entire 16x16 object. Shared sparse 8x8 cells alone
        // are ambiguous. Fetch in source order, before horizontal/vertical flip.
        currentArt = nullptr;
        if (room && width == 16 && height == 16) {
            Tile key;
            for (int quadrant = 0; quadrant < 4; quadrant++) {
                int index = (((tileRow + (quadrant >> 1)) & 15) << 4) | ((tileColumn + (quadrant & 1)) & 15);
                memcpy(key.data() + quadrant * 32, vram + ((base + index * 16) & 0x7FFF), 32);
            }
            auto match = pack.find(key);
            if (match != pack.end()) {
                currentArt = match->second.data() + ((rowOffset & 1) * 2 + (columnOffset & 1)) * 256;
            }
        }

        if (currentArt)
            next.changed = true;
    }
    void sample(int screenX, int xOffset, int address, bool mirror, uint8_t palette, uint8_t priority,
                uint8_t color) {
        auto art = currentArt;
        if (!pack.empty()) {
            // Same fetch order and limits as OBJ. Transparent texels expose
            // the previously fetched object, including ordinary 1x objects.
            int y = (address & 7) * 2;
            for (int q = 0; q < 4; q++) {
                int u = xOffset * 2 + ((q & 1) ^ int(mirror));
                int v = y + ((q >> 1) ^ int(flipY));
                uint8_t c = art ? art[v * 16 + u] : color;
                if (c)
                    next.pixels[screenX][q] = {(uint8_t)(128 + (palette << 4) + c), priority};
            }
        }
    }
};
