#pragma once
#include "poses.h"

using m3d::math::smooth;
inline float angleDelta(float from, float to) {
    return fmodf(to - from + 540.f, 360.f) - 180.f;
}
inline bool oneOf(int id, initializer_list<int> ids) {
    return find(ids.begin(), ids.end(), id) != ids.end();
}
struct Motion {
    bool live = false;
    V point{};
    float x = 0, y = 0, yaw = 0, gait = 0, walk = 0, run = 0, trail = 0, action = 0, duck = 0, reach = 0;
    float bed = 0, sleep = 0, blink = 0, sit = 0, rootZ = -999.f;
    float bank = 0, braking = 0;
    int heading = 0;
    int elapsed = 1;
    int pose = -1;
};
struct Pin {
    unsigned parent;
    V pos;
};
static_assert(sizeof(Pin) == 16);

#include "terrain.h"
#include "steps.h"
struct PoseSolver {
    Watch source;
    Motion person[3];
    Pin pivot[64]{};
    Mat world[64]{};
    PoseSolver() {
        if (m3d::Environment::integer("M3D_SHELL"))
            return;
        auto bytes = readAsset("joints.bin");
        require(bytes.size() == sizeof(pivot), "Invalid skeleton");
        memcpy(pivot, bytes.data(), sizeof(pivot));
        for (int i = 1; i < 64; i++)
            require(pivot[i].parent < 64, "Invalid joint index");
    }
    static V locate(int actor, int id, float x, float y, bool upper, bool waking) {
        float floor = 0, ground = y - (actor == 2 ? 2.f : 3.f);
        if (upper && y >= 172) {
            floor = -clamp(x - 94, 0.f, 30.f);
            ground = clamp(ground + floor * .76f, 165.f, 186.f);
        } else if (!upper && y < 111.f && x >= 143) {
            floor = clamp((192.f - x) * 1.24f, 0.f, 56.f);
            ground += floor * .76f;
        }
        if (upper && actor == 0 && waking) {
            // Bed to floor. The game walks sideways at a fixed Y here.
            float turn = smooth(168, 157, x);
            float release = smooth(155, 144, x);
            float bedZ = mix(-3.62f, 3.72f, turn) * (1 - release);
            bedZ += .77f * sinf(3.1415926f * release);
            V p = mapPos(x, ground, bedZ);
            p.y += .12f * (1 - turn);
            return p;
        }
        if (upper && actor == 1 && ground < 99 && x > 126 && x < 151)
            ground = max(ground, 88.8f);
        if (upper && actor == 2 && ground < 114 && ground > 104)
            ground = 110;
        if (!upper && actor == 1 && ground < 89 && x < 105)
            ground = max(ground, 84.2f);
        return mapPos(x, ground, floor);
    }
    void tick(int index, const PackFrame& f, bool reset, int dt) {
        Motion& a = person[index];
        auto k = source.at[index];
        if (!k.present) {
            a = Motion{};
            return;
        }
        const bool start = reset || !a.live;
        if (start)
            a = Motion{};
        a.elapsed = dt;
        int id = k.id;
        float dx = start ? 0 : k.x - a.x, dy = start ? 0 : k.y - a.y;
        float travel = sqrtf(dx * dx + dy * dy * 1.74f);
        const bool nativeMove = index == 0 && k.action >= 0;
        int dir = k.yaw;
        // Never infer Crono's facing from a single frame of changing hair,
        // clothes or feet. The original actor can even face into a wall.
        if (id < 0 && !nativeMove) {
            dir = index == 0 ? a.heading : (abs(dx) + abs(dy) > .8f ? int(atan2f(dx, dy) / deg) : int(a.yaw));
        }
        const bool upper = RoomRegistry::get(f.room).bedroom();
        bool waking = upper && index == 0 && source.duvet && k.x > 140 && k.y > 119;
        bool asleep = waking && oneOf(id, {0, 11, 12});
        // Some drawings, including the two upward passes, appear at both
        // speeds. Only old OBJ-only captures need the layout/history fallback.
        bool sprint = nativeMove ? k.action == 6
                                 : k.runLayout || oneOf(id, {59, 60, 61, 62, 63, 64, 66, 67, 68, 69, 80,
                                                             81, 83, 84, 85, 86, 87, 88, 89, 90, 91}) ||
                                       (oneOf(id, {56, 79}) && a.run > .5f);
        auto blend = [&](float r) { return start ? 1.f : 1.f - powf(1.f - r, float(dt)); };
        bool idle =
            oneOf(id, {0, 1, 8, 9, 10, 11, 12, 27, 28, 29, 30, 32, 38, 40, 45, 54, 65, 70, 92, 93, 94});
        bool moving = nativeMove ? (k.action == 1 || sprint) : (!idle || (travel > 1.4f && !asleep));
        if (asleep || waking)
            dir = -90;
        if (RoomRegistry::get(f.room).kitchen() && index < 2 && k.x >= 143 && k.x < 194 && k.y < 111) {
            if (dir == 0)
                dir = 90;
            else if (dir == 180)
                dir = -90;
        }
        float rotate = start ? 0 : clamp(angleDelta(a.yaw, float(dir)) / 85.f, -1.f, 1.f);
        a.bank = mix(a.bank, rotate, blend(.36f));
        a.braking = mix(a.braking, moving ? 0.f : a.run * a.walk, blend(.36f));
        a.heading = dir;
        if (start)
            a.yaw = float(dir);
        else
            a.yaw =
                fmodf(a.yaw +
                          angleDelta(a.yaw, float(dir)) * blend(RoomRegistry::get(f.room).kitchen() &&
                                                                        k.x >= 143 && k.x < 194 && k.y < 111
                                                                    ? .56f
                                                                    : .37f) +
                          360,
                      360.f);
        V oldPoint = a.point;
        // Distance is measured on the X/Y ground plane rather than on the screen.
        if (index == 2)
            a.gait += min(3.24f * dt, travel) * .381f;
        if (start && moving)
            a.gait = oneOf(id, {3, 5, 14, 17, 21, 24, 48, 51, 56, 74}) ? 1.23f : -1.21f;
        a.walk = mix(a.walk, moving ? 1.f : 0.f, blend(.35f));
        a.run = mix(a.run, sprint ? 1.f : 0.f, blend(.31f));
        a.trail = mix(a.trail, a.run * a.walk, blend(.19f));
        a.action = mix(a.action, id == 32 || id == 10 ? 1.f : 0.f, blend(.28f));
        a.duck = mix(a.duck, id == 38 ? 1.f : 0.f, blend(.35f));
        a.reach = mix(a.reach, id == 40 ? 1.f : 0.f, blend(.32f));
        a.sleep = mix(a.sleep, asleep || id == 1 || id == 30 ? 1.f : 0.f, blend(.21f));
        a.sit = mix(a.sit, id == 8 || id == 1 || id == 30 ? 1.f : 0.f, blend(.25f));
        a.bed = waking ? smooth(141, 167, k.x) : 0;
        float clock = float((f.number + index * 37u) % 171u);
        float close = sat(1.33f - abs(clock - 85.f) * .39f);
        if (asleep || id == 1 || id == 30 || id == 28 || id == 29 || id == 32)
            close = 1;
        a.blink = close;
        a.x = k.x;
        a.y = k.y;
        a.pose = id;
        a.live = true;
        V target = RoomRegistry::get(f.room).outdoor() ? Ground::world(f.room, k.x, k.y)
                                                       : locate(index, id, k.x, k.y, upper, waking);
        a.point = lerp(a.point, target, blend(travel > 1.6f ? .83f : .53f));
        if (index != 2 && !start) {
            V dist = a.point - oldPoint;
            float forward = dist.x * sinf(dir * deg) - dist.y * cosf(dir * deg);
            float delta = min(3.46f * dt, max(abs(forward), .72f * hypotf(dist.x, dist.y)));
            a.gait = fmodf(a.gait + delta * Steps::halfTurn / Steps::lengthFor(a, index == 1),
                           2.f * Steps::halfTurn);
        }
    }
    void bone(int i, V rotation = {}, V delta = {}, V scale = {1, 1, 1}) {
        world[i] = world[pivot[i].parent] * joint(pivot[i].pos, rotation, delta, scale);
    }
    void eyes(int idx, int closed, float blink) {
        if (blink > .52f) {
            world[idx] = hide();
            bone(closed);
        } else {
            bone(idx);
            world[closed] = hide();
        }
    }
    void human(int who, const PackFrame& f) {
        auto& a = person[who];
        const bool mom = who == 1;
        int base = mom ? 17 : 1;
        if (!a.live)
            return;
        float time = f.number * .016666667f;
        float breath = sinf(time * 2.57f + who * .76f);
        float gait = sinf(a.gait), pace = cosf(a.gait);
        float lying = a.bed > 0 ? 1 - smooth(168, 156, a.x) : 0;
        // Horizontal travel in the atlas describes sitting up, pivoting on
        // the mattress, lowering both legs and pushing up from the edge.
        float mattress = a.bed > 0 ? 1 - smooth(155, 144, a.x) : 0;
        float seated = mattress * (1 - lying);
        float slide = a.bed > 0 ? smooth(162, 154, a.x) : 0;
        float push = seated * smooth(160, 152, a.x);
        float land = a.bed > 0 ? smooth(154, 146, a.x) * (1 - smooth(146, 141, a.x)) : 0;
        float w = a.walk * (1 - mattress), run = a.run;
        float bend = a.duck, stretch = a.action;
        float sway = pace * w, steps = gait * w;
        float extend = mom ? 0.f : stretch;
        float lift = extend * 1.37f + 1.88f * a.reach;
        float turn = mom ? 0 : -3.f;
        if (lying > .7f)
            turn += a.pose == 11 ? 4.f : a.pose == 12 ? -4.f : 0;
        float up = (.46f + .57f * run) * w * abs(pace) + lift;
        float scale = mom ? .915f : .845f;
        float facing = a.bed > 0 ? -90 * smooth(166, 157, a.x) : a.yaw;
        world[0] = transform(a.point, {0, 0, facing}, {scale, scale, scale});
        Steps feet;
        if (mattress < .999f && bend < .05f && extend < .05f)
            feet.plan(a, pivot + base, mom, RoomRegistry::get(f.room).bedroom(), scale, facing, f.room);
        feet.weight *= 1 - mattress;
        up = mix(up, -feet.drop + lift, feet.weight);
        // Avoid a one-tread change of pelvis height while turning on the spot.
        // The planted boot stays resolved against its tread during the transfer.
        if (feet.stair > .05f && a.rootZ > -500.f) {
            float next = a.point.z + up * scale;
            float speed = (2.61f + 1.92f * run) * a.elapsed;
            float stable = clamp(next, a.rootZ - speed, a.rootZ + speed);
            up = (stable - a.point.z) / scale;
        }
        a.rootZ = a.point.z + up * scale;
        // When the right boot trails (+Y), drive the right hand forward
        // (-Y). Ease the shoulders into each reversal, and delay the cloth.
        float drive = mom ? 0.f : w * (1 - extend) * (1 - bend) * (1 - a.reach);
        float swing = drive * sinf(a.gait + .04f - .16f * run);
        float follow = drive * sinf(a.gait - .57f);
        float impact = drive * cosf(2 * a.gait - .32f);
        float effort = drive * run;
        float hip = 1 - feet.weight * .94f;
        float ground = drive * (1 - feet.stair);
        float load = ground * cosf(a.gait - .14f);
        float twist = ground * sinf(a.gait - .07f);
        float turnLean = mom ? 0.f : drive * a.bank;
        float brake = mom ? 0.f : a.braking * (1 - mattress);
        float pushOff = ground * cosf(2 * a.gait - .66f);
        float aligning = smooth(0, 8.f, abs(angleDelta(facing, float(a.heading))));
        float pelvis = (5.7f - 1.1f * run) * twist * (1 - .84f * aligning);
        bone(base, {1.54f * w * hip, 2.7f * sway * hip - 1.72f * load, -4 * steps * hip + pelvis},
             {.36f * sway + (.55f - .42f * run) * load + .64f * turnLean, .7f * brake,
              up - 3.61f * bend - .8f * brake});
        bone(base + 1,
             {1.88f * w + 9.f * run + 5.4f * effort - 1.15f * impact + 2.12f * pushOff - 10 * brake -
                  6 * extend + 17 * bend + .44f * breath - 55.4f * lying + 6.5f * push + 7.5f * land,
              1.54f * sway - 2.f * swing + 1.94f * load + 6.3f * turnLean,
              7.5f * steps + 3.8f * run * swing - 9 * a.reach - (19.f + 6.f * run) * twist + 5 * turnLean},
             {0, 0, .16f * breath + .31f * stretch + .17f * impact},
             {1, 1, 1 + .008f * breath + .077f * extend});
        float look = -14.8f + 4 * w - 8 * extend - 6 * a.reach + 2 * sway + breath;
        look += 1.05f * impact - 1.52f * pushOff + 5.7f * brake - 2.9f * effort - 3.1f * drive * feet.stair;
        look = mix(look + 13.5f * seated + 6 * land, -1.8f, lying);
        if (mom && RoomRegistry::get(f.room).kitchen() && a.y < 91)
            look = 5.f + breath;
        bone(base + 2, {look, turn + .93f * breath - 2.4f * sway - 3.5f * turnLean + .75f * load,
                        -4 * steps + 2 * sinf(time * 1.14f) + 9.5f * twist + 11 * turnLean});
        for (int i = 0; i < 2; i++) {
            float side = i ? 1.f : -1.f, stride = side * steps;
            float shoulder = 24 * stride + run * (stride * 26 - 8) - 3;
            float out = 5.f + 3.4f * abs(sway) + 4 * run;
            float elbow = -13.f - 17 * run + stride * 5;
            if (mom) {
                bool atWindow = RoomRegistry::get(f.room).bedroom();
                float pot = sinf(time * 7 + i * 1.57f);
                shoulder = mix(shoulder, atWindow ? -121.f : -49.f + pot * 12, stretch);
                out = mix(out, atWindow ? -16.f : 11.f, stretch);
                elbow = mix(elbow, atWindow ? -27.f : -45.f, stretch);
            } else {
                // Flex the elbow into the leading stroke and relax it
                // behind the hip. Leave the scripted gestures independent.
                float arm = side * swing;
                shoulder =
                    -3.f - (17.8f + 19.6f * run) * arm + 21.f * effort + 3.1f * side * follow + 7 * brake;
                elbow = -12.f - 6.f * drive - 49.f * effort - (4.f + 11.f * run) * arm +
                        side * (5 + 6 * run) * drive * cosf(a.gait - .32f);
                out += 2.1f * arm * arm;
                shoulder = mix(shoulder, -12.f, extend);
                out = mix(out, 113.f, extend);
                elbow = mix(elbow, -18.f, extend);
                if (!i) {
                    shoulder = mix(shoulder, -141.f, a.reach);
                    out = mix(out, -22.f, a.reach);
                    elbow = mix(elbow, -31.f, a.reach);
                }
                shoulder += bend * 19.f;
                shoulder = mix(shoulder, (i ? 7.f : 13.f) + 14 * push, seated);
                elbow = mix(elbow, -7.f + 8.f * push, seated);
                out += seated * (i ? 12.f : 8.f) + 14.f * land;
            }
            bone(base + 4 + i, {shoulder, -side * out, side * 3.4f});
            bone(base + 6 + i, {elbow, side * 3, 0});
            float rear = max(0.f, stride);
            float knee = (mom ? 22.f : 32.f) * max(0.f, -side * pace) * w + 28 * rear * run;
            float thigh = (mom ? 19.f : 31.f) * stride + run * 18 * stride - knee * .36f;
            float spread = -side * (2.91f + 3 * bend);
            float pitch = -thigh - knee * .58f - 47 * bend;
            feet.solve(i, pivot + base, world[base], world[0], scale, thigh, spread, knee, pitch);
            if (mattress > 0) {
                float seatHip = -82.f + 5 * slide + side * 6.4f * slide;
                float tuck = slide * (70.f - side * 8.f);
                thigh = mix(thigh, seatHip, mattress);
                knee = mix(knee, tuck, mattress);
                pitch = mix(pitch, 8.f + 14.f * slide, mattress);
                spread -= side * 4 * seated;
            }
            bone(base + 8 + i, {thigh - bend * 57, spread, 0});
            bone(base + 10 + i, {knee + 104 * bend, 0, 0});
            bone(base + 12 + i, {pitch, mix(side * 2.5f, -spread, feet.weight), 0});
            if (!mom && feet.weight > .999f && !mattress && feet.stair == 0) {
                // Align the sole to the floor independently of hip roll.
                Mat& boot = world[base + 12 + i];
                V ankle = pivot[base + 12 + i].pos, at = boot.pt(ankle);
                boot = world[0] * transform({}, {feet.foot[i].pitch, 0, side * 3.2f});
                boot.p = at - boot.dir(ankle);
            }
        }
        bone(base + 14, {1.74f * breath - (mom ? 26 * run : 11 * a.trail) + 2.56f * sway,
                         4.81f * steps + 3.f * follow, 3 * breath - 7 * sway + 3.f * follow});
        // Tuck the loose end of the scarf below the quilt while lying down.
        if (lying > .46f)
            world[base + 14] = hide();
        eyes(base + 3, base + 15, a.blink);
        if (mom) {
            // A limited drawn mouth cycle only during the game's text boxes.
            int rows = int(count(begin(f.lines), end(f.lines), 16));
            bool speech = rows > 12 && rows < 118 && sinf(24 * time) + .45f * sinf(13 * time) > .05f;
            bone(speech ? 63 : 62);
        } else {
            bone(extend > .54f || a.reach > .69f ? 60 : 59);
            bone(61, {3 * breath + 24 * a.trail + 4 * sway - 3 * impact + 3.5f * pushOff - 8 * brake,
                      3.4f * sinf(2.4f * time) - 10 * follow, -6 * follow + 2 * breath});
        }
    }
    void kitten(const PackFrame& f);
    V animate(Constants& c, const PackFrame& f, bool first, int dt) {
        source.sample(f);
        for (int i = 1; i < 47; i++)
            world[i] = hide();
        for (int i = 59; i < 64; i++)
            world[i] = hide();
        for (int i = 0; i < 3; i++)
            tick(i, f, first, dt);
        human(0, f);
        human(1, f);
        kitten(f);
        for (int i = 1; i < 47; i++)
            c.put(i, world[i]);
        for (int i = 59; i < 64; i++)
            c.put(i, world[i]);
        if (person[0].live)
            return world[3].pt({0, 0, 35}) * .64f + person[0].point * .36f;
        return mapPos(RoomRegistry::get(f.room).bedroom() ? 138.f : 198.f, 114, 16);
    }
};
inline void PoseSolver::kitten(const PackFrame& f) {
    const Motion& a = person[2];
    if (!a.live)
        return;
    float t = f.number / 60.f;
    float s = a.sleep, sit = a.sit * (1 - s);
    float gait = sinf(a.gait) * a.walk, breathe = sinf(t * 3.31f);
    float swish = sinf(t * 3.61f), lilt = sinf(t * 2.3f);
    float bob = .37f * abs(cosf(a.gait)) * a.walk + .11f * breathe;
    world[0] = transform(a.point, {0, 0, a.yaw}, {.929f, .929f, .929f});
    bone(33, {-29 * sit + 6 * s, 1.65f * gait, 2.7f * gait}, {0, -.48f * sit, bob - 2.16f * sit - 2.37f * s});
    bone(34, {3.3f * gait - 9 * sit, 0, 17 * s}, {0, 0, .111f * breathe}, {1, 1, 1 + .018f * breathe});
    bone(35, {-14.5f + 26 * sit + 42 * s + 2 * breathe, -6 * lilt - 18 * s, -3 * gait + 7 * lilt - 28 * s},
         {0, .47f * sit + 2.23f * s, -.64f * sit - 1.69f * s});
    eyes(36, 37, a.blink);
    for (int i = 0; i < 2; i++) {
        float sign = i ? 1.f : -1.f, step = sign * gait;
        bone(38 + i, {33 * step + 41 * sit - 81 * s, -sign * (4 + 15 * s), 0}, {0, 0, -.26f * sit - .6f * s});
        bone(40 + i, {-29 * step + 14 * sit - 53 * s, -sign * (8 * s + 4 * sit), 0},
             {0, -.07f * sit, 1.98f * sit + .94f * s});
        float twitch = smooth(0, 1, max(0.f, sinf(4.1f * t + i * .4f)) * max(0.f, sinf(2.42f * t)));
        bone(44 + i, {10 * twitch - 6 * s, sign * (5.8f * twitch + 12 * s), sign * 4});
    }
    bone(42, {6 * swish - 15 * sit + 23 * s, 17 * lilt + 76 * s + 52 * sit, 8 * swish + 33 * s + 22 * sit});
    bone(43, {11 * swish + 34 * s, 21 * lilt + 32 * s + 24 * sit, 15 * sin(t * 2.42f) + 66 * s + 19 * sit});
    bone(46, {12 * breathe, 13 * swish, 7 * lilt});
}
