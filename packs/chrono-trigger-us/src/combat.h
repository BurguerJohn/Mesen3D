#pragma once
#include "FairFrame.h"

class CombatSystem {
    enum class Formation : uint8_t { Loading = 0, Setup = 1, Gato = 2 };
    static bool placed(const FairFrame::Fighter& actor) {
        return actor.limit > 0 && actor.limit <= 9999 && actor.x > 0 && actor.x < 256 && actor.y > 0 &&
               actor.y < 224;
    }

  public:
    enum class State { Field, GatoDuel, UnknownFormation };
    // Outside battle these registers belong to the map loader. The formation
    // byte alone (often 192 or 224) is not evidence of a new encounter.
    static State detect(const Room& room, const FairFrame& data) {
        if (room.encounter == Encounter::None || !placed(data.fighter[0]) || !placed(data.fighter[3]))
            return State::Field;
        // The first visible frame of the encounter has valid anchors and
        // HP but still uses the field pose while the command list is built.
        if (data.formation == unsigned(Formation::Loading) || data.formation == unsigned(Formation::Setup))
            return State::Field;
        if (room.encounter == Encounter::Gato && data.formation == unsigned(Formation::Gato) &&
            data.fighter[3].limit == 76)
            return State::GatoDuel;
        return State::UnknownFormation;
    }
};
