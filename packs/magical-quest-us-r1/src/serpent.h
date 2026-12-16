#pragma once
#include "scene.h"
namespace mq {
// Each plate is a separate actor. Follow the cartridge's links as they are
// shortened during the fight, including the loose scales that bounce away.
inline void serpent(SceneAssembler& stage, const Game& game) {
    const Actor* head = nullptr;
    float frameNumber = stage.frameNumber;
    int headPose = 0;
    auto anchor = [&](const Actor& actor, float depth) {
        return T(float(actor.x()), depth, 688.f - actor.y() - depth * stage.dip);
    };
    for (const auto& actor : game.actors)
        if (actor.alive() && actor.kind() == ActorType::Serpent) {
            head = &actor;
            headPose = actor.pose();
            break;
        }
    bool angry = (headPose >= 1 && headPose <= 3) || (headPose >= 8 && headPose <= 11);
    bool hit = headPose == 12;
    float glare = hit ? .5f + .5f * cosf(frameNumber * 1.31f) : 0;
    V paint = angry ? V{1.415f, .685f, .75f} : hit ? V{1.24f + glare, 1.21f + glare, 1.11f + glare} : white;
    float face = head ? float(head->look()) : -1.f;
    auto link = [&](const Actor& actor, int offset) -> const Actor* {
        int relativeAddress = word(actor.raw + offset) - int(MemoryReader::actorTable);
        if (relativeAddress < 0 || relativeAddress % Actor::Stride ||
            relativeAddress >= int(Game::actorCount * Actor::Stride))
            return nullptr;
        const Actor& linked = game.actors[relativeAddress / Actor::Stride];
        return linked.alive() && (linked.kind() == ActorType::Scale || linked.kind() == ActorType::Serpent)
                   ? &linked
                   : nullptr;
    };
    for (const auto& actor : game.actors) {
        if (!actor.visible())
            continue;
        if (actor.kind() == ActorType::Sycamore) {
            float phase = frameNumber + actor.x() * 4.2f + actor.y() * .57f;
            stage.add("Sycamore",
                      anchor(actor, 3) * ry(52 * sinf(phase * .092f)) * rz(phase * 3) * rx(16) * S(.81f),
                      SpriteFx);
        }
        if (actor.kind() != ActorType::Scale && actor.kind() != ActorType::LooseScale)
            continue;
        int segment = actor.raw[Actor::Segment];
        const bool loose = actor.kind() == ActorType::LooseScale;
        if (loose) {
            stage.add("Scute", anchor(actor, 2) * ry(sinf(frameNumber * .106f) * 18) * S(.89f), Creature);
            continue;
        }
        auto prev = link(actor, Actor::PreviousLink), next = link(actor, Actor::NextLink);
        if (!prev)
            prev = &actor;
        if (!next)
            next = &actor;
        float dx = float(prev->x() - next->x()), dy = float(prev->y() - next->y());
        float angle = clamp(atan2f(dy, std::max(fabsf(dx), 4.f)) / RAD, -68, 68);
        float size = segment < 2    ? 1.32f
                     : segment == 2 ? 1.14f
                     : segment == 3 ? .946f
                     : segment == 4 ? .77f
                                    : .61f;
        M scaleWorld = anchor(actor, 1.26f + 1.58f * actor.raw[Actor::Layer]) * S(face, 1, 1) * ry(angle);
        stage.add("Scute", scaleWorld * S(segment < 2 ? 1.43f : size, size, size), Creature, paint);
        if (segment == 5)
            stage.add("Spur", scaleWorld * T(-5, 0, 0), Creature, paint);
    }
    if (!head || !head->visible())
        return;
    float open = headPose == 2 || headPose == 10 ? 1.f : headPose == 3 || headPose == 11 ? .49f : 0.f;
    bool blink = headPose >= 16;
    float squash = smooth((head->y() - 141) / 18.f);
    M headWorld = anchor(*head, -4) * T(0, 0, 6.4f * squash) * S(face, 1, 1 - .075f * squash) *
                  rz(47 + 3 * sinf(frameNumber * .061f)) * rx(hit ? 12.f : open * 5.7f);
    M joints[6]{};
    joints[1] = blink ? S(0) : hit ? T(0, 0, 1.7f) : M{};
    joints[2] = blink ? M{} : S(0);
    joints[3] = T(0, -6, -3) * rx(41 * open) * T(0, 6, 3);
    joints[4] = open > 0 ? S(1, 1, .72f + .28f * open) : S(0);
    joints[5] = headPose >= 4 && headPose <= 7
                    ? T(0, -26, -5) * rx(8 * sinf(.51f * frameNumber)) * S(1, headPose == 4 ? .69f : 1.f, 1)
                    : S(0);
    stage.add("Serpent", headWorld, Creature, paint, joints, 6);
    if (hit)
        for (int i = 0; i < 5; ++i) {
            float spin = i * TAU / 5 + frameNumber * .11f;
            stage.add("Star",
                      anchor(*head, -15) * T(24 * cosf(spin), 11 * sinf(spin), 32 + 4 * sinf(2 * spin)) *
                          ry(-251 * spin) * S(1.04f),
                      SpriteFx);
        }
}
} // namespace mq
