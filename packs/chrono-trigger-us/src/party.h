#pragma once
#include "FairFrame.h"
#include <m3d/telemetry.h>

inline m3d::Telemetry* telemetry() {
    static const auto stream = m3d::Telemetry::open("chrono-trigger-us", "MSH3+4/UV04/AO31/POS3/FIR1/skin-v3");
    return stream.get();
}

// The house uses both OBJ pages for the family sprites (tiles 0..159
// in page two). The last two tiles are free for a tagged party snapshot.
// Legacy studies lack this tag and retain the original solo default.
struct InteriorParty {
    static constexpr uint32_t Tag = 0x31595450;
    uint32_t tag = Tag, number = 0;
    uint16_t map = 0;
    uint8_t party[3]{0, 128, 128};
    FairFrame::Actor field[3]{};

    bool read(const PackFrame& frame) {
        std::memcpy(this, frame.tiles + sizeof(frame.tiles) - sizeof(*this), sizeof(*this));
        return tag == Tag && number == frame.number;
    }
};
static_assert(sizeof(InteriorParty) <= 64);

class PartySystem {
  public:
    static constexpr uint8_t empty = 0x80, crono = 0;
    struct Member {
        unsigned slot = 0, id = empty, fieldSlot = 0;
        int x = 0, y = 0;
        bool active() const {
            return id != empty;
        }
        bool visible() const {
            return x > 0 && x < 256 && y > 0 && y < 224;
        }
        bool modeled() const {
            return id == crono && slot == 0;
        }
    };
    std::array<Member, 3> members{};
    m3d::SceneContext context{};
    bool incomplete = false;

    static void sampleInterior(PackFrame& frame, const Room& room, const uint8_t* ram) {
        const auto* party = ram + FairFrame::Party;
        if (party[0] == crono && party[1] == empty && party[2] == empty && !telemetry())
            return;
        InteriorParty data{};
        data.number = frame.number;
        data.map = FairFrame::word(ram, FairFrame::MapId);
        for (unsigned i = 0; i < 3; i++) {
            data.party[i] = party[i];
            unsigned offset = 2 * (room.heroSlot + i);
            data.field[i] = {int16_t(FairFrame::word(ram, FairFrame::PositionX + offset)),
                             int16_t(FairFrame::word(ram, FairFrame::PositionY + offset)),
                             ram[FairFrame::Facing + offset], ram[FairFrame::Action + offset]};
        }
        frame.stageTail(data);
    }
    static m3d::SceneContext snapshot(const PackFrame& frame) {
        m3d::SceneContext state{frame.number, frame.room};
        const auto* room = RoomRegistry::find(frame.room);
        if (!room)
            return state;
        state.map = int(room->map);
        state.party = {crono, empty, empty};
        if (room->outdoor()) {
            FairFrame fair;
            if (fair.read(frame)) {
                state.map = fair.map;
                std::copy_n(fair.party, 3, state.party.begin());
            }
        } else {
            InteriorParty party;
            if (party.read(frame)) {
                state.map = party.map;
                std::copy_n(party.party, 3, state.party.begin());
            }
        }
        return state;
    }
    void track(const PackFrame& frame, const Room& room, const FairFrame* fair, bool fighting) {
        context = {frame.number, frame.room, int(room.map), {crono, empty, empty}};
        incomplete = false;
        InteriorParty house;
        if (fair) {
            context.map = fair->map;
            std::copy_n(fair->party, 3, context.party.begin());
        } else if (house.read(frame)) {
            context.map = house.map;
            std::copy_n(house.party, 3, context.party.begin());
        } else {
            house = {};
            house.field[0] = {frame.heroX, frame.heroY, 0, 0};
        }
        for (unsigned slot = 0; slot < members.size(); slot++) {
            auto& member = members[slot];
            member = {slot, unsigned(context.party[slot]), room.heroSlot + slot};
            if (!member.active())
                continue;
            const auto& field = fair ? fair->field[member.fieldSlot] : house.field[slot];
            member.x = fighting ? fair->fighter[slot].x : field.x;
            member.y = fighting ? fair->fighter[slot].y : field.y;
            if (!member.modeled())
                incomplete = true;
        }
    }
    bool supportedLeader() const {
        return members.front().modeled();
    }
    void report(m3d::Telemetry& log) const {
        for (const auto& member : members)
            if (member.active() && !member.modeled())
                log.discover(context, "actor_id", member.id);
    }
};
