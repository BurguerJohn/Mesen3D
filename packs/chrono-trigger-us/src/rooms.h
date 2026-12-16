#pragma once
#include <m3d/math.h>
#include <stdexcept>
#include <string_view>
#include "room_effects.h"

enum class Terrain { Flat, Plaza, Bell };
enum class Interior { None, Bedroom, Kitchen };
enum class Encounter { None, Gato };

struct CameraPreset {
    float x, y, yaw, pitch, span, oblique;
};
struct Lamp {
    float x, y, z, power;
};

struct Room {
    unsigned id, map;
    const char* mesh;
    const char* ao;
    unsigned effects;
    unsigned heroSlot;
    Terrain terrain;
    Interior interior;
    Encounter encounter;
    CameraPreset camera;
    m3d::math::Vec3 sun;
    Lamp lamps[4]{};
    m3d::math::Vec3 clock{};
    const uint16_t* signature = nullptr;
    const char* visitors = nullptr;
    const char* motion = nullptr;

    constexpr bool outdoor() const {
        return effects & CT_OUTDOOR;
    }
    constexpr bool bedroom() const {
        return interior == Interior::Bedroom;
    }
    constexpr bool kitchen() const {
        return interior == Interior::Kitchen;
    }
    constexpr bool arena() const {
        return encounter == Encounter::Gato;
    }
    constexpr bool plaza() const {
        return terrain == Terrain::Plaza;
    }
    constexpr bool bell() const {
        return terrain == Terrain::Bell;
    }
};

// IDs are stable keys in recorded PackFrames. They need not be contiguous or
// ordered like the map IDs in WRAM. Static BG signatures also serve --pixel.
class RoomRegistry {
  public:
    // Generated in the native build directory. The shipping DLL needs no JSON reader.
#include "room_table.inc"
    static constexpr const Room* byMap(unsigned map) {
        for (const auto& room : all)
            if (room.map == map)
                return &room;
        return nullptr;
    }
    static constexpr const Room* find(unsigned id) {
        for (const auto& room : all)
            if (room.id == id)
                return &room;
        return nullptr;
    }
    static const Room& get(unsigned id) {
        if (const auto* room = find(id))
            return *room;
        throw std::out_of_range("Sala ausente do RoomRegistry");
    }
    static const Room* interior(const uint16_t* background) {
        static constexpr int cells[] = {168, 169, 264, 360, 361, 277, 246, 330};
        for (const auto& room : all) {
            if (!room.signature)
                continue;
            unsigned i = 0;
            while (i < 8 && background[cells[i]] == room.signature[i])
                ++i;
            if (i == 8)
                return &room;
        }
        return nullptr;
    }
};
