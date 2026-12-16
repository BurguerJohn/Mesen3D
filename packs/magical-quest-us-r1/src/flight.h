#pragma once
#include "scene.h"
namespace mq {
inline M span(V start, V end) {
    V length = end - start;
    V lateral = cross(length, V{0, 1, 0}).unit();
    if (lateral.len() < .01f)
        lateral = {1, 0, 0};
    return {lateral, cross(length, lateral).unit(), length, start};
}
inline void bat(SceneAssembler& stage, const Actor& actor, int index) {
    float tick = stage.frameNumber + index * 11;
    int poseId = actor.pose();
    float direction = float(actor.look());
    float wave = sinf(tick * .29f), bob = sinf(tick * .104f);
    M origin = T(float(actor.x()), 1, 688.f - actor.y());
    M joints[18]{};
    if (actor.kind() == ActorType::Pip) {
        bool running = poseId > 2;
        for (int j = 0; j < 2; ++j) {
            float side = j ? 1.f : -1.f;
            joints[1 + j] = T(6 * side, 1, 2) * S(side, 1, 1) * ry(47 * sinf(tick * .67f)) * S(.86f);
            joints[3 + j] =
                T(5 * side, side * 4 * sinf(tick * .38f), -10.31f + 2 * side * wave) * S(side, 1, 1);
        }
        stage.add("Pip", origin * S(direction, 1, 1) * rz(38) * ry(5 * bob) * S(running ? .71f : .65f),
                  Creature, white, joints, 5);
        return;
    }
    bool upset = poseId == 3, face = poseId == 4 || poseId == 5, hang = poseId >= 7 && poseId <= 16,
         unfurl = poseId >= 12 && poseId <= 16;
    float flap = hang ? 0 : ((poseId == 0 ? 22 : poseId == 2 ? -34.f : -7) + 11 * wave);
    float spin = 0;
    if (hang) {
        // The charge winds through 12, 13, 15, 16 and 14 before the final pose.
        float phase = poseId == 12   ? 0.f
                      : poseId == 13 ? 1.f
                      : poseId == 15 ? 2.f
                      : poseId == 16 ? 3.f
                      : poseId == 14 ? 4.f
                                     : 5.f;
        if (unfurl)
            phase += 1 - clamp(actor.ticks() * .12f);
        spin = 36 * phase;
    }
    float yaw = face ? 7 : hang ? 16 : upset ? 34.f : 42;
    float tilt = upset ? -14 : hang ? 0 : 3.71f * wave;
    M flight = origin * S(direction, 1, 1) * ry(spin + tilt) * rz(yaw);
    M head = T(0, -3.11f, 10.13f + bob * .49f + (poseId == 2 ? 1.31f : 0)) * rz(face ? -9.f : 5.f) *
             rx(upset ? -13.f : 5.f);
    joints[1] = head;
    joints[2] = upset || poseId == 10 || poseId == 11 ? S(0) : head;
    joints[3] = upset || poseId == 10 || poseId == 11 ? head : S(0);
    for (int j = 0; j < 2; ++j) {
        float side = j ? 1.f : -1.f;
        float leg = side * wave;
        joints[4 + j] = T(6.34f * side, 5.46f, 3.16f) * S(side, 1, 1) * ry(flap) * rz(9) *
                        S(hang ? .61f : 1.24f, 1, hang ? .81f : 1.13f);
        V shoulder = {10.92f * side, -.6f, 3.24f};
        V elbow = {(hang ? 13.f : 16.42f) * side, -4.1f, upset ? 2.41f : 1.67f + wave * 2.71f};
        V hand = {(hang ? 10 : 14.f) * side, -10.54f, upset ? 2.f : -4.38f + 2.07f * wave};
        if (hang) {
            elbow.y = 2;
            hand.y = -5;
            hand.z = 6.4f;
        }
        joints[6 + j] = T(hand) * S(side, 1, 1) * rx(upset ? 62.f : 15.f);
        joints[10 + j] = span(shoulder, elbow);
        joints[12 + j] = span(elbow, hand);
        V hip = {6.41f * side, 1.32f, -10.05f};
        V knee = {(poseId == 2 ? 7.43f : 10.05f) * side, -2.5f + leg * 3, -13.83f};
        V foot = {(hang ? 4.03f : poseId == 2 ? 6.6f : 10.65f) * side, leg * 3.9f, -17.26f + leg * 1.94f};
        if (upset) {
            foot.x *= 1.45f;
            foot.z += 3.1f;
            foot.y -= 5;
        }
        joints[8 + j] = T(foot) * S(side, 1, 1) * rz(26) * rx(leg * 27 + (poseId == 2 ? 34 : 0));
        joints[14 + j] = span(hip, knee);
        joints[16 + j] = span(knee, foot);
    }
    V paint = actor.flashing() && frac(tick * .14f) < .49f ? V{1.54f, 1.51f, 1.6f} : white;
    stage.add("Nightwing", flight, Creature, paint, joints, 18);
    if (upset) {
        stage.add("Spark", origin * T(18 * direction, -17, 13) * ry(tick * 8) * S(2.13f), SpriteFx);
        for (int i = 0; i < 3; ++i) {
            float theta = tick * .136f + i * TAU / 3;
            stage.add("Star",
                      origin * T(9 * cosf(theta), 9 * sinf(theta), 24 + 1.4f * bob) * ry(-tick * 5) * S(.77f),
                      SpriteFx);
        }
    }
}
} // namespace mq
