#pragma once
#include "flight.h"
struct Visitors {
    Festival festival;
    struct Description {
        uint32_t slot, bone;
        V home;
        float scale, angle;
    };
    static_assert(sizeof(Description) == 28);
    struct Person {
        Description rest{};
        V at{};
        bool seen = false;
        float yaw = 0, pace = 0, weight = 0, look = 0, greeting = 0;
    };
    vector<Person> people;
    void pose(Constants& c, const FairFrame& f, int room, int dt, bool reset, V hero) {
        const auto& location = RoomRegistry::get(room);
        festival.pose(c, hero, dt, room, reset);
        if (reset || people.empty()) {
            auto data = readAsset(location.visitors);
            require(data.size() % sizeof(Description) == 0, "Visitor list");
            people.assign(data.size() / sizeof(Description), Person{});
            for (size_t i = 0; i < people.size(); ++i) {
                auto& a = people[i];
                memcpy(&a.rest, data.data() + i * sizeof(Description), sizeof(Description));
                require(a.rest.bone >= 20 && a.rest.bone < 45 && a.rest.slot < 40, "Visitor");
                a.at = a.rest.home;
                a.yaw = a.rest.angle;
            }
        }
        for (auto& who : people) {
            auto& d = who.rest;
            auto m = f.field[d.slot];
            float speed = 0;
            bool visible = m.x > -15 && m.x < 271 && m.y > -1 && m.y < 237 && m.facing < 4;
            if (visible) {
                float x = float(m.x + f.sx), y = float(m.y + f.sy);
                V next = Ground::world(room, x, y);
                if (location.plaza() && d.slot == 17) {
                    next.x += 8.41f;
                    next.z += 4.62f;
                }
                // Some indices retain the previous map's values while
                // outside the sprite streaming window. Ignore those copies.
                if (location.bell() && d.slot == 3 && who.rest.home.x - next.x > 174)
                    visible = false;
                if (visible) {
                    float angle[] = {180.f, 0.f, -90.f, 90.f};
                    float target = angle[m.facing];
                    float dist = sqrtf(dot(next - who.at, next - who.at));
                    if (!who.seen || dist > dt * 4.1f) {
                        who.at = next;
                        who.yaw = target;
                    } else {
                        speed = dist;
                        who.at = lerp(who.at, next, 1 - powf(.22f, float(dt)));
                        who.yaw =
                            fmodf(who.yaw + angleDelta(who.yaw, target) * (1 - powf(.79f, float(dt))) + 360.f,
                                  360.f);
                    }
                    who.seen = true;
                }
            }
            if (location.bell() && d.slot == 3 && !visible && !who.seen)
                continue;
            who.pace = fmodf(who.pace + speed * .261f, 6.2831853f);
            who.weight = mix(who.weight, sat(speed / dt), 1 - powf(.76f, float(dt)));
            float t = c.age * 2.6f + float(d.bone);
            float gait = who.weight * sinf(who.pace);
            V offset = {.41f * gait, 0, .23f + .23f * sinf(t) + .89f * abs(gait)};
            Mat root = joint(
                d.home, {3.85f * who.weight, 1.71f * gait + .47f * sinf(t), who.yaw + 1.6f * cosf(t * .7f)},
                who.at - d.home + offset);
            c.put(d.bone, root);
            int j = 64 + 6 * ((d.bone - 20) / 3);
            V delta = hero - who.at;
            float nearHero = 1 - smooth(29, 93, sqrtf(dot(delta, delta)));
            float turn = angleDelta(who.yaw, atan2f(delta.x, -delta.y) / deg);
            float interest = nearHero * (1 - smooth(71, 122, abs(turn))) * (1 - .74f * who.weight);
            who.look = mix(who.look, clamp(turn, -39.f, 39.f) * interest, 1 - powf(.84f, float(dt)));
            auto pivot = [&](V p) { return d.home + p * d.scale; };
            if (location.bell() && d.slot == 13) {
                c.put(j, root * joint(pivot({0, -1.9f, 6.15f}),
                                      {8 * cosf(t), 7 * sinf(t), who.look + 17 * sinf(t * .53f)}));
                c.put(j + 1, root * joint(pivot({0, 5, 5}),
                                          {9 * sinf(t), 19 * cosf(t * 1.46f), 35 * sinf(t * 1.46f)}));
                continue;
            }
            bool waves = location.plaza() ? oneOf(d.slot, {15, 16, 22, 12}) : oneOf(d.slot, {11, 10});
            float hello = waves ? max(smooth(.08f, .52f, interest), smooth(.5f, .94f, cosf(t * .412f))) : 0;
            who.greeting = mix(who.greeting, hello * (1 - who.weight), 1 - powf(.86f, float(dt)));
            float wave = who.greeting;
            Mat head = root * m3d::math::rotateAt(pivot({0, 0, 24.8f}),
                                                  {3.7f * cosf(t * .83f) + 2 * wave * sinf(t * 3.52f),
                                                   4.1f * sinf(t * .61f),
                                                   who.look + (1 - interest) * 14 * sinf(t * .59f)});
            c.put(j, head);
            float blink = smooth(.985f, .999f, cosf(t * (.6f + .016f * (d.slot % 9))));
            // Eyelids only scale along Z. Keep X/Y exactly unchanged even under
            // /fp:fast, where a zero-angle trig path can perturb an idle pose.
            const float eyeHeight = pivot({0, 0, 29.45f}).z;
            Mat lids;
            lids.z.z = 1 - .94f * blink;
            lids.p.z = eyeHeight - eyeHeight * lids.z.z;
            c.put(j + 1, head * lids);
            for (int i = 0; i < 2; i++) {
                float s = i ? 1.f : -1.f, w = (d.slot % 2 == i) ? wave : 0;
                Mat upper =
                    root * joint(pivot({s * 5.42f, 0, 21.28f}), {-s * gait * 35 - 6 * w + 4.3f * sinf(t + s),
                                                                 -s * (6 + 2 * sinf(t) + 65 * w), 0});
                c.put(j + 2 + i, upper);
                c.put(j + 4 + i, upper * joint(pivot({s * 7.22f, -.26f, 16.4f}),
                                               {-9 - 13 * abs(gait) + 4 * sinf(t),
                                                -s * w * (70 + 29 * sinf(t * 4.51f)), 0}));
                V hip = d.home + V{(i ? 3.f : -3.f) * d.scale, 0, 13 * d.scale};
                c.put(d.bone + 1 + i, root * joint(hip, {(i ? 1 : -1) * gait * 32, 0, 0}));
            }
        }
    }
};
