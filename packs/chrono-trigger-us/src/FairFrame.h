#pragma once
#include <cstdint>
#include <cstring>
#include "PackFrame.h"
#include "rooms.h"

// Chrono Trigger USA. Outdoor maps stream the background into VRAM
// while the camera scrolls, so static tilemap signatures do not identify them.
// The second OBJ page is not required by the fair. Reuse it only on these
// maps, keeping the old 17,176 byte movie/capture format byte-for-byte.
struct FairFrame {
    enum Offset : unsigned {
        MapId = 0x100,
        Health = 0x2603,
        MaxHealth = 0x2605,
        Magic = 0x2607,
        PositionX = 0xa00,
        PositionY = 0xa80,
        Facing = 0x1600,
        Action = 0x1680,
        Combatants = 0x5e30,
        CombatantStride = 0x100,
        CombatX = 0x1d0c,
        CombatY = 0x1d23,
        Script = 0xe7,
        Command = 6,
        Animation = 0x72c1,
        Phase = 0x94,
        Effect = 0x45,
        Pose = 0x1dc9,
        Formation = 0x1dc3,
        Player = 0x5e10,
        Opponent = 0x5e20,
        Ready = 0,
        Party = 0x2980,
        Counter = 0x1da1
    };

    struct Actor {
        int16_t x, y; // signed screen coordinates of the feet
        uint8_t facing, action;
    };
    struct Fighter {
        int16_t x, y;
        uint16_t hp, limit, mp, maxMp;
    };
    static constexpr uint32_t Tag = 0x31524946; // FIR1
    static constexpr unsigned Page = 8192;
    uint32_t signature;
    int16_t sx, sy;
    uint16_t map, fieldHp, fieldMax, fieldMp;
    Actor field[40];
    Fighter fighter[4]; // party slots 0..2, Gato 3
    uint16_t script, command;
    uint8_t animation, phase, effect, pose, formation, player, foe, ready;
    uint8_t party[3], counter;
    static uint16_t word(const uint8_t* ram, unsigned offset) {
        return uint16_t(ram[offset] | (ram[offset + 1] << 8));
    }
    static const Room* streamingRoom(const uint8_t* ram) {
        if (!ram)
            return nullptr;
        const auto* room = RoomRegistry::byMap(word(ram, MapId));
        unsigned health = word(ram, MaxHealth);
        return room && room->outdoor() && health && health <= 999 ? room : nullptr;
    }
    void sample(const uint8_t* ram) {
        auto word = [ram](int p) -> uint16_t { return uint16_t(ram[p] | (ram[p + 1] << 8)); };
        signature = Tag;
        map = word(MapId);
        sx = sy = 0;
        fieldHp = word(Health);
        fieldMax = word(MaxHealth);
        fieldMp = word(Magic);
        for (int i = 0; i < 40; ++i) {
            int j = i * 2;
            field[i] = {int16_t(word(PositionX + j)), int16_t(word(PositionY + j)), ram[Facing + j],
                        ram[Action + j]};
        }
        for (int i = 0; i < 4; ++i) {
            int p = Combatants + CombatantStride * i;
            fighter[i] = {int16_t(word(CombatX + 2 * i)),
                          int16_t(word(CombatY + 2 * i)),
                          word(p),
                          word(p + 2),
                          word(p + 4),
                          word(p + 6)};
        }
        // Observe the commands in progress, never the player's buttons.
        // Damage digits are read separately from the current OAM list.
        script = word(Script);
        command = word(Command);
        animation = ram[Animation];
        phase = ram[Phase];
        effect = ram[Effect];
        pose = ram[Pose];
        formation = ram[Formation];
        player = ram[Player];
        foe = ram[Opponent];
        ready = ram[Ready];
        for (int i = 0; i < 3; ++i)
            party[i] = ram[Party + i];
        counter = ram[Counter];
    }
    static int16_t scroll(int offset) {
        return int16_t(((offset + 512) & 1023) - 512);
    }
    void write(PackFrame& to) const {
        std::memset(to.tiles + Page, 0, Page);
        std::memcpy(to.tiles + Page, this, sizeof(*this));
    }
    bool read(const PackFrame& from) {
        const auto* room = RoomRegistry::find(from.room);
        if (!room || !room->outdoor())
            return false;
        std::memcpy(this, from.tiles + Page, sizeof(*this));
        return signature == Tag && map == room->map;
    }
};
static_assert(sizeof(FairFrame) <= FairFrame::Page);
