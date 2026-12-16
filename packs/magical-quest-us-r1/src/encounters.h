#pragma once
#include "flight.h"

namespace mq {
inline void resident(SceneAssembler& stage, const Actor& actor, int index) {
    float frameNumber = stage.frameNumber;
    int poseId = actor.pose();
    const auto type = actor.kind();
    if (!actor.visible())
        return;
    const float x = float(actor.x()), z = 688.f - actor.y(), direction = float(actor.look());
    if (fabsf(x - stage.centerX) > 178 || fabsf(z - stage.centerZ) > 171)
        return;
    float tick = frameNumber + index * 19, bob = sinf(.147f * tick), walk = sinf(.34f * tick);
    M origin = T(x, 0, z), facing = origin * S(direction, 1, 1);
    M pose[16]{};
    auto burst = [&](const char* name, int particleCount, float spread, float speed, float size) {
        for (int j = 0; j < particleCount; j++) {
            float angle = frameNumber * speed + j * TAU / particleCount;
            float distance = spread * (.89f + .21f * sinf(angle * 3 + tick * .21f));
            stage.add(name,
                      origin * T(cosf(angle) * distance, -12, sinf(angle) * distance * .78f) *
                          ry(-frameNumber * 4) * S(size),
                      SpriteFx);
        }
    };
    switch (type) {
    case ActorType::Nightwing:
    case ActorType::Pip:
        bat(stage, actor, index);
        break;
    case ActorType::Tomato: {
        if (poseId < 13) {
            float turn =
                (poseId - (poseId >= 8) + (actor.action() ? 0.f : 1.f - clamp(actor.ticks() * (1.f / 16)))) *
                36.f;
            // Set the fruit behind the shoes at the point of contact. The
            // flattened crown leaves the standing height of the ROM intact.
            float shake = poseId >= 11 ? 1 + walk * .088f : 1;
            M model = origin * T(0, 8, -1.32f) * S(shake, .69f, 1 / shake) * ry(turn) * rx(31);
            stage.add("Tomato", model, Treasure, poseId >= 11 ? V{1.21f, 1.4f, 1.65f} : white);
            if (poseId >= 11)
                burst("Spark", 7, 16, .085f, .94f);
        } else {
            float age = clamp((poseId - 13) * .33f + (4 - actor.ticks()) * .074f);
            burst("Slice", 11, 15 + age * 23, .044f, 1.18f - age);
            burst("Spark", 12, 24 + age * 18, .0031f, 1.36f - age);
        }
        break;
    }
    case ActorType::Bobbin: {
        if (poseId >= 11) {
            if (poseId >= 14) {
                float angle = poseId == 14 ? -1.f : 1.f;
                for (int side : {-1, 1})
                    for (int i = 0; i < 5; ++i) {
                        float lifetime = frac(frameNumber * .061f + i * .2f);
                        stage.add(
                            "Droplet",
                            origin *
                                T((15 + lifetime * 9) * side, -3.f - i, 1 + lifetime * (1 - lifetime) * 17) *
                                ry(57.f * side * angle) * S(1 - lifetime * .70f),
                            SpriteFx);
                    }
            }
        } else {
            float angle = poseId <= 2 ? 3 * bob : (poseId - 3 + clamp(1 - actor.ticks() * .25f)) * 27;
            stage.add("Bobbin", origin * T(0, 1, 0) * ry(angle), Treasure);
        }
        break;
    }
    case ActorType::Otter: {
        pose[1] = T(0, -8, 2.26f + .65f * bob) * rx(4 * walk);
        pose[2] = T(0, 6, 0) * rx(-23 * walk) * rz(14 * bob);
        for (int i = 0; i < 4; i++) {
            float sign = i % 2 ? 1.f : -1.f;
            pose[3 + i] = T(sign * 4.46f, i < 2 ? -4.f : 4.f, -1.01f) * rz(72 * sign + 42 * walk) *
                          rx(-15 + 30 * sign * walk);
        }
        M pivot = facing * rz(poseId < 2 ? 63.f : 22.f) * ry(3 * walk);
        stage.add("Otter", pivot, Creature, white, pose, 7);
        break;
    }
    case ActorType::Springer: {
        if (poseId < 8) {
            pose[1] = poseId == 0 ? S(0) : M{};
            pose[2] = poseId >= 5 ? M{} : S(0);
            stage.add("Starfish", facing * ry(9 * walk) * rz(poseId == 0 ? 7.f : 34 + 18 * bob), Creature,
                      white, pose, 3);
            break;
        }
        bool swim = poseId >= 8 && poseId <= 10;
        bool stretch = poseId == 11;
        float kick = swim ? ((poseId - 8) * .52f + .12f * walk) : stretch ? 1 : 0;
        M head = T(0, -.97f, 4.61f) * rx(swim ? -34.f : -7.f + 4 * bob) * rz(4 * walk);
        pose[1] = head;
        pose[2] = (stretch || poseId == 13) ? head : S(0);
        for (int j = 0; j < 2; ++j) {
            float sideSign = j ? 1.f : -1.f;
            pose[j + 3] = T(3.93f * sideSign, 0, -3.01f) * S(sideSign, 1, 1) *
                          ry(-36 + 46 * kick + 9 * sideSign * walk) * rx(24 - 8 * kick) *
                          S(1, 1, .39f + .74f * kick);
        }
        M leap = facing * rz(swim ? 57.f : 39.f) * rx(swim ? 62.f : -4.f) * S(1, 1, 1 + .048f * bob);
        stage.add("Springer", leap, Creature, white, pose, 5);
        break;
    }
    case ActorType::Bubbles:
        burst("Bubble", 3, 6 + 5 * bob, .052f, .77f);
        break;
    case ActorType::HighSplash:
    case ActorType::Splash: {
        constexpr int splashFirst = 0x4b, splashLast = 0x51, highSplashFirst = 0x59;
        if (type == ActorType::HighSplash)
            poseId -= highSplashFirst - splashFirst;
        if (poseId < splashFirst || poseId > splashLast)
            break;
        float progress = clamp((poseId - splashFirst) / 6.f + (4 - actor.ticks()) * .027f);
        for (int i = 0; i < 32 && progress < 1; i++) {
            float angle = i * 2.39f;
            float radius = 3 + (13 + 8 * cosf(i * 2.14f)) * progress;
            float rise = 4 * progress * (1 - progress) * (21 + 7 * cosf(i * 3.57f));
            stage.add("Droplet",
                      origin * T(radius * cosf(angle), radius * sinf(angle), rise + 2.6f) *
                          ry(44 * cosf(angle)) * S(1.36f - progress),
                      SpriteFx);
        }
        stage.add("Ripple", origin * T(0, 0, 4) * S(4 + 21 * progress, 4 + 17 * progress, .8f), SpriteFx);
        break;
    }
    case ActorType::Door: {
        float angle = float(poseId) * -27;
        stage.add("Door", T(x + 24, 8, 33) * rz(angle), Inside);
        break;
    }
    case ActorType::Magician: {
        bool talk = poseId >= 7, explain = poseId == 6 || poseId == 0;
        float gesture = explain ? 0 : 15 * sinf(tick * .17f);
        pose[1] =
            T(-4, 1, 57.5f + .57f * bob) * rz(-36 + 2.7f * bob) * rx(6 + 2 * walk) * ry(talk ? -3.f : 0);
        pose[2] = pose[1] * T(0, 0, talk ? walk * .86f : .12f);
        pose[3] = talk ? pose[1] : S(0);
        M palm = T(-27.47f, -7.82f, 54.34f + 1.04f * bob) * ry(-12 + gesture) * rz(25);
        pose[4] = palm;
        for (int j = 0; j < 3; ++j) {
            float open = explain && j != 1 ? 1.f : (poseId == 9 && j != 1 ? .82f : 0);
            pose[5 + j] =
                palm * T((j - 1) * 3.52f, -open * 2, 3.36f) * ry((j - 1) * 18.f) * rx(6 + open * 97);
        }
        pose[8] = T(23.7f, -3.7f, 32 + bob) * ry(12);
        stage.add("Magician", T(x, 1, z - 32) * ry(bob * .56f), Creature, white, pose, 9);
        break;
    }
    case ActorType::Tumblebug: { // Red antennae, fluttering wings and the dizzy recovery cycle
        bool air = poseId >= 3 && poseId <= 5;
        bool dazed = poseId >= 7;
        float yaw = dazed ? 31 + 18 * walk : air ? 31.f : 24.f;
        for (int j = 0; j < 2; ++j) {
            float sign = j ? 1.f : -1.f;
            float stride = walk * sign;
            pose[j + 1] =
                T(sign * 3.65f, air ? sign : -1.32f, -6.57f + (air ? -1.2f : std::max(0.f, stride * 1.83f))) *
                rx(stride * 12);
            pose[j + 3] =
                air ? T(sign * 4, 1.45f, .97f) * S(sign, 1, 1) * ry(-22 - 39 * sinf(tick * .83f)) : S(0);
        }
        M model = facing * T(0, 0, air ? .67f * bob : 0) * ry(dazed ? 10 * walk : 0) * rz(yaw);
        if (dazed)
            model = model * S(1.08f, 1, .94f + .05f * bob);
        pose[5] = dazed ? S(0) : M{};
        pose[6] = dazed ? M{} : S(0);
        stage.add("Tumblebug", model, Creature, white, pose, 7);
        break;
    }
    case ActorType::Guard: {
        bool face = poseId == 8 || poseId == 9;
        float turn = face ? (poseId == 8 ? 27.f : -19.f) : 46;
        float attack = poseId == 3 || poseId == 7 || poseId == 11 ? 1.f : 0.f;
        pose[1] = T(0, 0, 7.37f + .74f * bob) * rx(5 * walk);
        pose[2] = T(0, -4 - 4 * attack, 1.13f + walk * 1.4f) * rx(-8 * bob);
        for (int j = 0; j < 2; ++j) {
            float sideSign = j ? 1.f : -1.f;
            pose[3 + j] = T(4 * sideSign, walk * 5.56f * sideSign,
                            -14.37f + std::max(0.f, sideSign * cosf(.34f * tick) * 4)) *
                          rx(27 * sideSign * walk);
            // Span the moving hip and ankle even at the widest stride.
            pose[5 + j] = span({sideSign * 3.21f, 0, -5.61f}, pose[3 + j].point({0, 0, 1.12f}));
        }
        stage.add("Guard", facing * rz(turn), Creature, white, pose, 7);
        break;
    }
    case ActorType::Dozer: {
        bool flight = poseId == 10 || poseId == 11, awake = poseId == 5 || flight;
        M head = T(.8f, -1.41f, 5.41f + bob * .56f) * rz(8) * rx(awake ? -6.f : 8.f);
        pose[1] = head;
        pose[2] = awake ? S(0) : head;
        pose[3] = awake ? head : S(0);
        for (int j = 0; j < 2; ++j) {
            float sideSign = j ? 1.f : -1.f;
            pose[j + 4] = T(sideSign * 5.81f, 0, -.54f) * S(sideSign, 1, 1) *
                          ry(flight ? 54 * sinf(frameNumber * .48f) : 48 + 2 * bob) * S(awake ? 1 : .84f);
            pose[j + 6] = awake ? T(sideSign * 3.63f, -.42f, -10.f + sideSign * walk) : S(0);
        }
        stage.add("Dozer", facing * rz(51) * S(1, 1, .966f + .035f * bob), Creature, white, pose, 8);
        if (!awake) {
            float bubbleAge = frac((tick + 23) * .015f);
            stage.add("Bubble",
                      facing * T(13 + 9 * bubbleAge, -1, 6 + 19 * bubbleAge) *
                          S(.13f + 1.78f * sin(PI * bubbleAge)),
                      SpriteFx);
        }
        break;
    }
    case ActorType::Bumble:
        pose[1] = T(0, -4, -4.12f) * rx(11 + 16 * walk);
        pose[2] = T(0, 1, -2.1f) * rz(132) * ry(-7 - 38 * sinf(tick * .88f));
        stage.add("Bumble", facing * rz(56) * ry(6 * bob), Creature, white, pose, 3);
        break;
    case ActorType::Puff:
        if (poseId <= 2)
            stage.add("Puff", origin * S(1.07f, 1, .82f + bob * .069f), Treasure);
        else
            for (int j = -3; j <= 3; ++j) {
                float age = clamp((poseId - 3) * .25f);
                stage.add("Wisp",
                          origin * T(j * 6.f, 0, float(j * j) * .67f - 4.21f - age * 5) * S(1.07f - age),
                          SpriteFx);
            }
        break;
    case ActorType::Fruit: {
        float height = poseId >= 7 ? 1.f : poseId >= 3 ? clamp((poseId - 2) * .25f) : 0;
        float fade = poseId >= 10 ? clamp(1 - (poseId - 10) * .16f) : 1.f;
        M model = facing * T(0, 1, 0) * ry(sinf(frameNumber * .18f) * 4) * S(fade);
        if (height <= 0)
            stage.add("Berry", model, Treasure);
        else {
            stage.add("Pear", model, Treasure);
            M stem = model * T(0, 0, 6.71f);
            if (poseId < 7)
                stage.add("Seedling", stem * S(height + .43f), Treasure);
            else
                stage.add("Propeller", stem * rz(frameNumber * 28.1f), Treasure);
        }
        break;
    }
    case ActorType::Crate:
        if (poseId < 1)
            stage.add("Crate", facing * T(0, 2, 0), Treasure);
        else if (poseId < 5)
            stage.add("Crate", facing * ry(-frameNumber * 14) * S(.76f), Treasure);
        else
            burst("Star", 5, 4 + (poseId - 40) * 2.f, .053f, .79f);
        break;
    case ActorType::Wisp:
        for (int j = 0; j < 3; ++j)
            stage.add("Wisp", facing * ry(frameNumber * 29 + j * 120.f) * T(4, -.3f, 0) * S(.83f), Treasure,
                      j == 0 ? V{1, .26f, .67f} : V{.96f, .9f, 1});
        break;
    case ActorType::Heart:
        stage.add("Heart", origin * rz(21 * bob) * S(.93f + .069f * walk), Treasure,
                  poseId == 18 ? V{.39f, 1.51f, 2.46f} : white);
        break;
    case ActorType::Ducat:
        if (poseId == 0x20)
            stage.add("Ducat", origin * rz(frameNumber * 5.35f), Treasure);
        break;
    case ActorType::StaticCrate:
        stage.add("Crate", origin, Treasure);
        break;
    case ActorType::Burst:
        burst(poseId < 0x40 ? "Star" : "Spark", 3, 6.41f, .098f, .54f);
        break;
    case ActorType::PickupSpark:
        if (poseId >= 22 && poseId <= 29)
            burst("Spark", 6, 6 + (poseId - 22) * 1.53f, .041f, .69f);
        break;
    case ActorType::Stars:
        burst("Star", 4, 7 + 3 * walk, .089f, .72f);
        break;
    case ActorType::Spark:
    case ActorType::SparkCluster:
        burst("Spark", 5, 6.f + 2.3f * walk, .054f, .86f);
        break;
    default:
        break;
    }
}
} // namespace mq
