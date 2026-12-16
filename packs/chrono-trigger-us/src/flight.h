#pragma once
// Visual-only props. The clock, distance trigger and trajectories all use
// the emulated time and the same world coordinates as the shadow pass.
struct Festival {
    struct Placement {
        uint32_t id;
        V home, perch;
        float facing;
    };
    static_assert(sizeof(Placement) == 32);
    struct Item {
        Placement p{};
        float progress = 1, rest = 0;
        bool away = false;
    };
    vector<Item> props;

    void load(int room) {
        auto data = readAsset(RoomRegistry::get(room).motion);
        require(data.size() % sizeof(Placement) == 0, "Fair placements");
        props.assign(data.size() / sizeof(Placement), Item{});
        for (size_t i = 0; i < props.size(); i++) {
            auto& p = props[i].p;
            memcpy(&p, data.data() + i * sizeof(Placement), sizeof(p));
            require((p.id >= 112 && p.id < 148 && (p.id - 112) % 6 == 0) || p.id == 148 ||
                        (p.id >= 150 && p.id < Constants::meshJoints),
                    "Fair pivot");
        }
    }
    static void bird(Constants& c, Item& b, V hero, float dt) {
        auto& p = b.p;
        int j = p.id, index = (j - 112) / 6;
        V h = p.home, d = hero - h;
        float distance = sqrtf(dot(d, d));
        float time = c.age, phase = index * 2.49f;
        V span = p.perch - h;
        float duration = .88f + .0052f * sqrtf(dot(span, span)) + .06f * (index % 3);
        if (b.progress >= 1) {
            b.rest += dt;
            // Keep the bird up while the player stands in its feeding spot.
            if ((!b.away && distance < 64 - 3 * (index % 3)) ||
                (b.away && distance > 103 && b.rest > 1.4f + .26f * index)) {
                b.away = !b.away;
                b.progress = 0;
                b.rest = 0;
            }
        }
        b.progress = min(1.f, b.progress + dt / duration);
        float u = b.progress, sign = b.away ? 1.f : -1.f;
        V path = span * sign;
        float side = span.x > 0 ? 1.f : -1.f;
        V bend = unit({-path.y, path.x, 0}) * (-side * sign * (index % 3 == 1 ? 16.f : 10.f));
        float arc = 4 * u * (1 - u);
        float k = smooth(.01f, .973f, u);
        float flying = smooth(0, .135f, u) * (1 - smooth(.858f, 1, u));
        float flap = sinf(time * (31.2f + index * .78f) + phase);
        V pos = span * (b.away ? k : 1 - k) + bend * arc;
        pos.z += arc * (23 + index * 1.4f) + .54f * flap * flying;
        V tangent = path + bend * (3.4f * (1 - 2 * u));
        float course = atan2f(tangent.x, -tangent.y) / deg;
        float from = b.away ? p.facing : -28 * side;
        float to = b.away ? -28 * side : p.facing;
        float yaw = from + angleDelta(from, course) * smooth(0, .21f, u) +
                    angleDelta(course, to) * smooth(.806f, 1, u);
        float peck = smooth(.75f, .99f, cosf(time * 4.32f + phase)) *
                     smooth(-.61f, .06f, sinf(time * 1.7f + phase)) * (1 - flying);
        float tilt = peck * 19 + flying * (9 - 30 * smooth(.65f, .91f, u));
        Mat root = joint(h, {tilt, side * flying * (9 - 18 * u), yaw}, pos);
        c.put(j, root);
        c.put(j + 1, root * joint(h + V{0, -1.57f, 4.26f},
                                  {peck * 48 - tilt * .45f, 6 * sinf(time * 3 + phase),
                                   21 * sinf(2.19f * time + phase) * (1 - flying)},
                                  {0, 0, (1 - flying) * .24f * sinf(time * 5.8f + phase)}));
        for (int i = 0; i < 2; ++i) {
            float s = i ? 1.f : -1.f;
            Mat wing = root * joint(h + V{2 * s, -.71f, 4.54f},
                                    {-68 * (1 - flying), -s * mix(2.f, 9 + 54 * flap, flying),
                                     s * mix(81.f, 13 + 5 * flap, flying)});
            c.put(j + 2 + i, wing);
            c.put(
                j + 4 + i,
                wing *
                    joint(h + V{s * 5.97f, .31f, 4.55f},
                          {0, -s * mix(13.f, 25 * sinf(time * (31.2f + index * .78f) + phase - .96f), flying),
                           s * mix(22.f, 3.f, flying)},
                          {}, {mix(.5f, 1.f, flying), 1, 1}));
        }
    }
    void pose(Constants& c, V hero, int dt, int room, bool reset) {
        if (reset || props.empty())
            load(room);
        for (auto& b : props) {
            auto& p = b.p;
            float t = c.age;
            if (p.id < 148)
                bird(c, b, hero, dt / 60.f);
            else if (p.id == 148) {
                float swing = 2.91f * t;
                float amplitude = 1.6f + 6.1f * smooth(-.31f, .93f, cosf(.78f * t));
                c.put(148, joint(p.home, {0, amplitude * sinf(swing), 0}));
                c.put(149, joint(p.home - V{0, 0, 3}, {0, 1.49f * amplitude * sinf(swing - 1.17f), 0}));
            } else {
                float phase = p.home.x * .031f + .011f * p.home.y;
                float angle = t * (134 + (p.id % 4) * 13) + phase * 19 + 61 * sinf(t * 1.8f + phase) +
                              19 * sinf(2.57f * t - phase);
                c.put(p.id, joint(p.home, {0, angle, 0}));
            }
        }
    }
};
