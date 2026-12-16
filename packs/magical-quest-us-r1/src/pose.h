#pragma once
#include "math3.h"

namespace mq {
struct Motion {
    int pose = 0, ticks = 0, direction = 1;
    float frame = 0;
    // Optional controls for the Blender model sheet.
    float angle = -1;
};
constexpr int bones = 73;

enum class Pose : int {
    Crouch = 1,
    Run = 2,
    Crawl = 8,
    CrawlEnd = 13,
    Takeoff = 0xe,
    Rise = 0xf,
    Apex = 0x10,
    Fall = 0x11,
    Bounce = 0x12,
    BounceEnd = 0x13,
    Reach = 0x14,
    ReachEnd = 0x25,
    Throw = 0x26,
    ThrowEnd = 0x29,
    Leap = 0x2e,
    Swim = 0x2f,
    SwimBreath = 0x30,
    SwimTurn = 0x31,
    SwimTurnEnd = 0x32,
    Stroke = 0x33,
    StrokeEnd = 0x35,
    Hit = 0x36,
    Knockback = 0x37,
    Cover = 0x38,
    Shake = 0x39,
    ShakeEnd = 0x3a,
    Stunned = 0x44,
    Smile = 0x46,
    SmileEnd = 0x47,
    Tumble = 0x5a
};
class PoseSolver {
  public:
    static void solve(M* joint, Motion motion) {
        const float frameNumber = motion.frame;
        Pose pose = static_cast<Pose>(motion.pose);
        const bool reach = pose >= Pose::Reach && pose <= Pose::ReachEnd;
        const bool throwIt = pose >= Pose::Throw && pose <= Pose::ThrowEnd;
        if (reach)
            pose = static_cast<Pose>(motion.pose - static_cast<int>(Pose::Reach));
        const bool run = pose >= Pose::Run && pose <= Pose::CrawlEnd;
        const bool duck =
            pose == Pose::Crouch || (pose >= Pose::Crawl && pose <= Pose::CrawlEnd) || pose == Pose::Cover;
        const bool shake = pose == Pose::Shake || pose == Pose::ShakeEnd;
        const bool hurt = pose == Pose::Hit || pose == Pose::Knockback || pose == Pose::Stunned;
        const bool jump = (pose >= Pose::Takeoff && pose <= Pose::BounceEnd) || pose == Pose::Leap ||
                          pose == Pose::Tumble || hurt;
        const bool bounce = pose == Pose::Bounce || pose == Pose::BounceEnd;
        const float breathe = sinf(frameNumber * .081f), idle = sinf(frameNumber * .054f),
                    wiggle = sinf(frameNumber * .46f);
        float stride = 0;
        if (run) {
            // The six drawings have different hold times. Keep the weight
            // transfer tied to the cartridge timer, including slow motion.
            int strideFrame = (static_cast<int>(pose) - static_cast<int>(Pose::Run)) % 6;
            float duration = duck ? 5.f : ((strideFrame == 2 || strideFrame == 3) ? 7.f : 6.f);
            stride = TAU * (strideFrame + clamp(1 - motion.ticks / duration) - 1.4f) / 6.f;
        }
        float phase = cosf(stride);
        float flight = run ? sq(phase) : 0;
        float yaw = 42, hat = -3, tilt = -3, lean = 6, waist = 31;
        float roll = 0;
        V hip = {-.98f, 0, 12.12f + breathe * .26f};
        bool shut = shake || pose == Pose::Cover || hurt ||
                    (!run && !jump && !reach && std::fmod(frameNumber, 207.f) > 200.f);
        int lip = 0;
        if (pose == Pose::Smile || pose == Pose::SmileEnd || pose == Pose::Apex || pose == Pose::Fall ||
            pose == Pose::Hit || duck || shake)
            lip = 1;
        if (pose == Pose::Knockback || pose == Pose::Stunned || pose == Pose::Tumble || pose == Pose::Leap)
            lip = 2;
        if (run) {
            hip = {-1.27f, 0, 11.62f + 1.79f * flight};
            lean = 18 - 6 * flight;
            waist = 46 + phase * 13;
            yaw = 48 + phase * 2;
            tilt = 2 - 4 * flight;
        }
        if (duck) {
            hip = {-3.85f, 0, run ? 9 + flight : 8.17f};
            lean = run ? 68.f : 62.f;
            yaw = 47;
            tilt = 7;
        } else if (shake) {
            lean = 12;
            hat = wiggle * 14;
            tilt = 8 + wiggle * 4;
            yaw = 47 + wiggle * 18;
        } else if (jump) {
            hip = {-2.1f, 0, 11.9f};
            if (pose == Pose::Takeoff) {
                hip.z = 11;
                lean = 33;
                tilt = 12;
                lip = 1;
            } else if (pose == Pose::Rise) {
                hip.z = 12.65f;
                lean = 9;
                tilt = -9;
            } else if (pose == Pose::Apex) {
                hip.z = 11.75f;
                lean = 5;
                tilt = 3;
            } else if (pose == Pose::Fall) {
                lean = 21;
                tilt = 15;
            } else if (bounce) {
                lean = 42;
                hip = {-4.09f, 0, 16.26f};
                tilt = 14;
                yaw = 41;
                lip = 1;
            } else {
                lean = -13;
                tilt = -8;
                hip.z = 11;
                yaw = 43;
            }
            if (hurt) {
                lean = -18;
                tilt = pose == Pose::Hit ? 12.f : -25.f;
                yaw = 38;
            }
        }
        const bool swimming = pose >= Pose::Swim && pose <= Pose::StrokeEnd;
        const bool stroke = pose >= Pose::Stroke && pose <= Pose::StrokeEnd;
        float paddle = sinf(frameNumber * .302f);
        if (swimming) {
            hip = stroke ? V{-6.51f, 0, 14.21f + paddle * .71f} : V{-5.3f, 0, 17.07f + breathe * .77f};
            lean = stroke ? 81 + 5 * paddle : 64 + 3 * idle;
            waist = 45 + 8 * paddle;
            yaw = pose == Pose::SwimTurn || pose == Pose::SwimTurnEnd ? 4.f : 43.f;
            tilt = stroke ? -8 + 6 * paddle : 9;
            lip = pose == Pose::SwimBreath || pose == Pose::SwimTurn ? 2 : 1;
            shut = false;
        }
        float whip = 0;
        if (throwIt) {
            whip = clamp(
                (static_cast<int>(pose) - static_cast<int>(Pose::Throw) + (1 - clamp(motion.ticks * .30f))) /
                3.6f);
            waist = 18 + 111 * whip;
            yaw = 24 + 21 * whip;
            lean = -6 + 29 * whip;
            hip.x = 1.47f * whip;
            hip.z += 2 * whip;
        }
        if (motion.angle >= 0) {
            waist = yaw = motion.angle;
            lean = 4 * sinf(yaw * RAD);
            tilt = 0;
            hat = -2;
        }
        M shorts = T(hip) * ry(lean * .56f) * rz(waist) * S(.95f, .96f, .93f);
        M body = T(hip) * ry(lean) * rz(waist + roll);
        V crown = hip + ry(lean).dir({0, 0, 14.29f + (run ? 0 : breathe * .19f)});
        if (duck)
            crown.z -= 2.52f;
        if (!run && !jump && !duck && !throwIt && !shake)
            tilt += 1.9f * idle;
        M head = T(crown) * ry(tilt) * rz(yaw) * rx(hat);
        joint[0] = shorts;
        joint[1] = body;
        joint[2] = head;
        for (int i = 3; i <= 7; ++i)
            joint[i] = ((i == 3 + lip) || (i == (shut ? 7 : 6))) ? head : S(0);

        // In a turn, keep the far eye visible like the printed profile.
        if (!shut && yaw > 50)
            joint[6] = T(crown) * ry(tilt) * rz(yaw - 13 * clamp((yaw - 50) / 26)) * rx(hat);
        const float u = clamp(yaw / 82);
        // The ears slide along an arc on top of the skull instead of turning
        // edge-on. The far ear always clears the forehead.
        for (int i = 0; i < 2; ++i) {
            float sign = i ? 1.f : -1.f;
            V ear = {i ? 7.04f - 10.97f * u : -7.04f - 2.74f * u, i ? 1.19f : .08f,
                     i ? 7.34f + 1.61f * u : 7.34f - 9.02f * u};
            ear.z += .26f * (run ? cosf(stride * 2 - 1.2f) : idle) * sign;
            joint[8 + i] = T(crown) * ry(tilt * .73f - 4.5f * u) * T(ear) * ry(14 * sign) * rz(sign * 9 + 4) *
                           rx(hat * .6f);

            V shoe = {sign * 3.18f - .64f, sign * 2.71f, 0};
            V hand = {i ? 6.09f : -6.81f, sign * 3.23f - 1.47f, 13.22f + idle * sign * .38f};
            float toe = 0, swivel = sign * 31 - 44, handAngle = i ? 61.f : 105.f,
                  handTurn = i ? -47.f : -18.f;
            float gloveRoll = 0;
            float elbow = i ? 1.41f : -1.68f;
            if (motion.angle >= 0) {
                hand.x = sign * 6.86f;
                handAngle = i ? 73.f : 107.f;
                handTurn = -8;
                swivel = sign * 28 - 90 + motion.angle;
                shoe.y = sign * sinf(motion.angle * RAD) * 2.77f;
            }
            int glove = 0;
            if (run) {
                // Heel strike, supported contact, toe off and recovery.
                const float t = stride + (i ? PI : 0), swing = cosf(t), arc = sinf(t);
                shoe = {swing * 8.79f - 1.85f, sign * 2.88f, 0};
                float lift = clamp(-arc);
                toe = -31.f * swing + lift * 29;
                shoe.z = std::max(0.f, 8.12f * sinf(toe * RAD)) + std::max(0.f, -2.97f * sinf(toe * RAD)) +
                         2.56f * lift + flight * .49f;
                swivel = sign * 9 - 10;
                hand = {-swing * 9.5f + 2.23f, sign * 5.79f,
                        hip.z + .75f + 2.66f * sq(swing) - .81f * swing + .68f * arc};
                handAngle = 41 + swing * 88;
                handTurn = -14;
                glove = 1;
                elbow = -2.61f - 1.31f * arc;
                if (duck) {
                    shoe.x -= 2;
                    shoe.z *= .84f;
                    hand = {2.64f - 6.57f * swing, sign * 4.12f, 6 + 1.7f * sq(swing)};
                    handAngle = 80;
                }
            } else if (duck) {
                shoe.x -= 2.56f;
                hand = {5.34f + sign * 3, sign * 3.11f, 5.8f};
                glove = 1;
                handAngle = 71;
            } else if (jump) {
                handAngle = i ? -15.f : 147.f;
                handTurn = -24;
                elbow = sign * .61f;
                hand = {sign * 9.36f + 1.82f, sign * 3.63f, 18.49f + sign * .81f};
                if (pose == Pose::Takeoff) {
                    shoe = {sign * 4 - 6, sign * 2.34f, i ? 2.87f : 5.73f};
                    toe = i ? 4.f : 37.f;
                    swivel = sign * 22 - 28;
                    hand = {sign * 5.41f + 7.61f, sign * 4.33f, 12.28f};
                    handAngle = 40;
                    glove = 1;
                } else if (pose == Pose::Rise) {
                    shoe = {sign * 3.4f - 3.11f, sign * 2.63f, i ? 4.22f : .47f};
                    swivel = sign * 23 - 42;
                    toe = i ? -13.f : 4.f;
                    if (!i)
                        hand.z += 1.4f;
                } else if (pose == Pose::Apex || bounce) {
                    shoe = {i ? 6.49f : .68f, sign * 3.91f, (i ? 7.27f : 4.92f) + (bounce ? 3.26f : 0.f)};
                    toe = -46;
                    swivel = sign * 12 - 33;
                    hand = {sign * 8.62f + .61f, sign * 5.28f, 16.09f};
                    handAngle = i ? 21.f : 6.f;
                    glove = 1;
                    if (bounce) {
                        hand = {1.72f + sign * 3.23f, sign * 4.89f, 7.26f};
                        handAngle = 83;
                        glove = 2;
                        shoe = {i ? 8.28f : 1.52f, sign * 5.91f, i ? 11.7f : 10.22f};
                        toe = -48;
                        swivel = sign * 6 - 60;
                    }
                } else if (pose == Pose::Fall) {
                    shoe = {sign * 3.73f, sign * 3.22f, 3.0f};
                    toe = -23;
                    hand.z = 16;
                    swivel = sign * 18 - 26;
                    handAngle = i ? 13.f : 130.f;
                    glove = 2;
                } else {
                    shoe = {sign * 3.f + 4.f, sign * 2.33f, i ? 9.f : 5.f};
                    toe = -48;
                    hand = {sign * 8.96f - 2, sign * 2.9f, 26.85f};
                    handAngle = i ? -56.f : -132.f;
                    handTurn = 0;
                    glove = 2;
                    swivel = sign * 19 - 25;
                    if (pose == Pose::Hit) {
                        hand.z = 12;
                        handAngle = i ? 36.f : 122.f;
                        glove = 0;
                    }
                }
            }
            if (swimming) {
                float beat = paddle * sign;
                V kick = stroke ? V{-14.02f, sign * 2.43f, 12.17f + beat * 5.31f}
                                : V{-9.42f + sign * 2.41f, sign * 3.11f, 7.22f + beat * 1.52f};
                shoe = kick;
                toe = stroke ? 11 - 24 * beat : 14.f;
                swivel = stroke ? 167 + sign * 16 : sign * 17 - 21;
                if (stroke) {
                    float t = frameNumber * .183f + PI * i;
                    hand = {3 + 13.7f * cosf(t), sign * 5.71f, 8.55f + .46f * cosf(t) + 3.17f * sinf(t)};
                    // The near palm sweeps down below the chin on the catch.
                    if (!i)
                        hand.z -= 3.49f * clamp(.24f + cosf(t)) * clamp(.23f + sinf(t));
                    handAngle = 76 - 73 * cosf(t);
                    elbow = -2.47f;
                    gloveRoll = sign * 21;
                } else {
                    hand = {sign * 3.47f + 2.1f + 1.5f * beat, sign * 4.38f, 10.11f + beat * 1.32f};
                    handAngle = 75 + beat * 12;
                }
                glove = 2;
                handTurn = -22;
            }
            if (reach) {
                hand = {9.77f + (duck ? 4.96f : 0), sign * 2.78f - 1, duck ? 6.2f : hip.z + 4.82f};
                handAngle = -7 + sign * 3;
                handTurn = -12.f;
                glove = 2;
                elbow = -.34f;
            } else if (throwIt) {
                float theta = clamp(whip * 1.49f - .16f - sign * .23f) * PI;
                float arc = sinf(theta);
                hand = {cosf(theta) * 10.41f + 1.6f, sign * (4.74f + arc * 5.1f),
                        hip.z + 6.13f - 2.65f * arc + sign * 2.62f};
                handAngle = -theta / RAD + sign * 13;
                handTurn = 0;
                glove = 2;
                elbow = 0;
                shoe.x += sign * 1.56f;
                shoe.z += whip * (i ? 1.51f : 4.f);
                toe = -23 * whip;
                swivel = sign * 22 - 42 + 32 * whip;
            }
            M foot = T(shoe) * rz(swivel) * ry(toe);
            joint[10 + i] = foot;
            V ankle = foot.point({-.38f, 0, 4.73f});
            V thigh = shorts.point({sign * 2.14f, 0, -1.72f});
            V knee = {run ? 1.9f : (jump ? 1.7f : .67f), sign * .88f, run ? -.73f : 0};
            if (bounce)
                knee = {.95f, sign * 2.32f, 1.49f};
            if (duck)
                knee.x += .86f;
            sweep(joint + 38 + 9 * i, 8, thigh, mix(thigh, ankle, .33f) + knee,
                  mix(thigh, ankle, .74f) + knee * .33f, ankle);

            V shoulder = body.point({sign * 2.09f, 0, 6.56f});
            V bend = {elbow, sign * 2.31f, run ? -3.68f : 1.14f};
            V accent = run ? V{-.41f, sign * .73f, -.51f} : V{.47f, sign * .4f, -1.31f};
            if (stroke) {
                bend.z = -4.78f;
                accent.z = -.24f;
            }
            sweep(joint + 18 + 10 * i, 9, shoulder, mix(shoulder, hand, .36f) + bend - accent,
                  mix(shoulder, hand, .69f) + bend + accent, hand);
            M arm = T(hand) * rz(handTurn) * ry(handAngle) * rx(gloveRoll) * S(1, -sign, 1) *
                    S(glove == 2 ? .88f : .96f);
            for (int j = 0; j < 3; ++j)
                joint[12 + j * 2 + i] = glove == j ? arm : S(0);
        }
        V tailRoot = shorts.point({0, 3.47f, -.77f});
        float wave = sinf(.144f * frameNumber);
        V tailTip = {-15.4f + 1.4f * wave, 2.44f, 1.06f + .49f * idle};
        V tailStart = tailRoot + V{-7.71f, 1.83f, 1.38f}, tailEnd = tailTip + V{7.41f, 0, -.4f};
        if (run || jump || duck || throwIt) {
            tailTip.z = hip.z + (jump ? 3.4f : -2.61f) + wave * 2.69f;
            tailTip.x -= 3;
            tailStart.z += run ? 1.6f : -6.f;
            tailEnd = tailTip + V{1.5f, 1.2f, wave * 5.92f};
        }
        if (swimming) {
            tailStart.z += 4.33f;
            tailTip.z = hip.z + (stroke ? 3.12f : 12.35f) + wave * 1.84f;
            tailTip.x = stroke ? -24.21f : -11.52f;
            tailEnd = tailTip + V{3.51f, 0, -4.76f};
        }
        // The tail passes behind the far glove, then curves clear of the heel.
        if (run || throwIt) {
            float swing = throwIt ? whip : flight;
            tailStart.y = 8.81f;
            tailEnd.y = 9.53f;
            tailTip.y = 6.5f;
            tailStart.z = hip.z + 4.2f + swing * 1.17f;
            tailEnd.z = hip.z + 5.64f + wave * 1.28f;
            tailTip.z = hip.z + 1.09f + wave * 2.18f;
        }
        sweep(joint + 56, 16, tailRoot, tailStart, tailEnd, tailTip);
        if (motion.direction < 0)
            for (int i = 0; i < bones; ++i)
                joint[i] = S(-1, 1, 1) * joint[i];
    }
};
} // namespace mq
