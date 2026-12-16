#pragma once
// OAM owns the numbers, target and timing. Draw them at the projected
// locations, even when the camera is being turned by hand.
#include "breeze.h"
struct Flourish : Breeze {
    uint32_t last = 0;
    float trail = 0;
    int valueTime = 1000, prev = -1;
    float phase(int n, float seed) const {
        float x = sinf(n * 71.137f + seed) * 629.312f;
        return x - floorf(x);
    }
    void life(const GatoDuel& s) {
        const auto& b = s.f.fighter[3];
        float actual = sat(float(b.hp) / max(1, int(b.limit)));
        if (s.first || !last || last > unsigned(s.n) || actual > trail)
            trail = actual;
        else
            trail = approach(trail, actual, .075f, s.dt);
        if (!s.battle || s.bottom < 43)
            return;
        // The native battle window ends at line 207. Reserve the remaining
        // 16 rows for a live, read-only gauge rather than duplicating its UI.
        rect(0, 832, 1024, 64, 0x191829);
        rect(0, 834, 1024, 58, 0x35273a);
        rect(0, 838, 1024, 49, 0x252437);
        rect(0, 834, 1024, 1, 0xeace8e);
        rect(0, 891, 1024, 1, 0x936243);
        for (int i = 0; i < 120; ++i)
            line({i * 9.f, 840}, {i * 9.f - 22, 887}, 2, 0x9a8894, .06f, false);
        P2 icon = {42, 863};
        disc(icon, 23, 23, 0x171121);
        ring(icon, 22, 22, 2.1f, 0xe9b367);
        disc(icon, 18, 18, 0xa82843);
        paw(icon, 1.02f, cream);
        label("GATO", {81, 853}, 20.43f, cream, 1, 0, .165f);
        rect(181, 850, 663, 28, dark);
        rect(182, 851, 661, 26, 0xb28851);
        rect(184, 853, 657, 22, 0x120f20);
        rect(187, 856, 651, 16, 0x462235);
        rect(187, 856, 651 * trail, 16, 0xffdd8c);
        rect(187, 856, 651 * actual, 16, 0xb32a46);
        rect(187, 856, 651 * actual, 10, 0xe64454);
        rect(187, 856, 651 * actual, 3, 0xff9371);
        for (int i = 1; i < 10; i++)
            rect(187 + i * 65.1f, 856, 2, 16, dark, .52f);
        string text = to_string(b.hp) + "/" + to_string(b.limit);
        label(text, {949.f - float(text.size()) * 7.7f, 854}, 18.76f, 0xfff2cf);
        for (float x : {11.f, 1013.f})
            disc({x, 863}, 3, 3, 0xd4ad77);
    }
    void points(const GatoDuel& s) {
        if (s.digits < 0) {
            prev = -1;
            return;
        }
        if (s.digits != prev || s.first || s.n <= int(last))
            valueTime = 0;
        else
            valueTime += s.dt;
        prev = s.digits;
        bool enemy = s.numberSide != 0;
        float t = float(valueTime), extra = enemy && s.critical ? 1.13f : 1;
        P2 p = enemy ? project(s.robot + V{0, 0, 53}) : project(s.hero + V{0, 0, 43});
        float up = clamp(1024.f / camera->span, 4.f, 8.f);
        float enemySide = project(s.robot).x < project(s.hero).x ? -1.f : 1.f;
        p.x += up * enemySide * (enemy ? 20.f : -12.f);
        p.y -= min(50.f, 2.69f * t) + 23.f * sinf(min(1.f, t / 16) * pi);
        p.y = clamp(p.y, s.top > 15 ? 148.f : 41.f, 565.f);
        p.x = clamp(p.x, 90.f, 921.f);
        float size = (39.f + 10.3f * pulse(t, 0, 3, 4, 11)) * extra;
        float alpha = 1 - smooth(47, 57, t);
        string text = to_string(s.digits);
        p.x -= (float(text.size()) * .48f - .11f) * size;
        for (int i = 0; i < 3; i++) {
            unsigned c = i == 0   ? dark
                         : i == 1 ? (enemy ? 0x984228 : 0xb72537)
                                  : (enemy ? 0xffef9d : 0xfff7dc);
            label(text, p + P2{0, float(i == 0 ? 3 : 0)}, size, c, alpha, .17f,
                  i == 0   ? .37f
                  : i == 1 ? .261f
                           : .171f);
        }
        if (extra > 1)
            star(p + P2{size * float(text.size()) + .43f * size, -3}, 13.f, .45f, 0xffc540, alpha);
    }
    void marker(const GatoDuel& s) {
        if (s.cursor) {
            P2 p = project(s.robot + V{0, 0, 64});
            float off = 6.1f * sinf(.23f * s.n);
            if (p.y < 100) {
                p = project(s.robot + V{0, 0, 49});
                p.x -= max(125.f, 21840.f / camera->span) - off;
                if (p.x < 44)
                    p.x = 44;
                for (int i = 0; i < 2; ++i) {
                    float k = i ? 1 : .77f;
                    unsigned c = i ? 0xffdf66 : dark;
                    if (!i)
                        k = 1.19f;
                    tri(p + P2{17, 0} * k, p + P2{-16, -19} * k, p + P2{-9, 0} * k, c);
                    tri(p + P2{17, 0} * k, p + P2{-9, 0} * k, p + P2{-16, 19} * k, c);
                }
            } else {
                p.y -= 32 + off;
                tri(p + P2{-21, -19}, p + P2{21, -19}, p + P2{0, 18}, dark);
                tri(p + P2{-16, -16}, p + P2{16, -16}, p + P2{0, 12}, 0xffdb4c);
                tri(p + P2{-13, -14}, p + P2{13, -14}, p + P2{0, -8}, cream);
            }
        }
        if (s.selected) {
            P2 q = project(s.hero + V{0, 0, .64f});
            float r = 1024 / camera->span * 11.35f + 2 * sinf(s.n * .137f);
            float t = sinf(max(.21f, asinf(camera->eye.xyz.z)));
            for (int j = 0; j < 4; ++j) {
                float angle = j * pi * .5f + s.n * .028f;
                ring(q, r, r * t, 3.41f, 0x955626, .79f, angle, angle + 1.09f, 12);
                ring(q, r + 1, r * t + 1, 2.08f, 0xffdb64, .96f, angle, angle + 1.09f, 12);
            }
            for (float side : {-1.f, 1.f}) {
                P2 p = q + P2{(r + 5) * side, 0};
                star(p, 9, .1f, cream, .96f);
            }
        }
    }
    void impact(P2 p, float frame, float scale, int seed, bool warm) {
        if (frame < 0 || frame > 19)
            return;
        float u = frame / 19.f, t = sat(frame / 6.f);
        float power = 1 - smooth(1, 16, frame);
        unsigned gold = warm ? 0xffbc35 : 0xff7643;
        if (frame < 9) {
            float r = (1 + t) * 68 * scale, a = 1 - smooth(0, 10, frame);
            disc(p, r, r, gold, .72f * a, 1);
            disc(p, r * .59f, r * .59f, 0xffefb8, .81f * a, 1);
            ring(p, 22 + t * r, 22 + t * r, 4.87f * (1 - t) + 1, 0xffe6a1, .64f * a);
            star(p, (77 - 43 * t) * scale, .37f, gold, a, .22f, 7);
            star(p, (67 - 42 * t) * scale, .37f, 0xffffdd, a, .16f, 7);
            star(p, (53 - 27 * t) * scale, .61f, 0xffffff, a, .27f, 5);
        }
        for (int i = 0; i < 16; ++i) {
            float a = .31f + i * 2.4f + phase(i, seed * .7f) * .26f;
            float k = phase(i, seed * .87f);
            P2 v = ray(a), tangent = v.normal();
            float r = (42 + 93 * k) * scale * (.23f + u * 1.27f);
            float d = scale * (11 + 42 * k) * power;
            P2 pos = p + v * r + P2{0, u * u * 46};
            float width = (3 + 3 * k) * power;
            tri(pos + v * d, pos + tangent * width, pos - tangent * width, gold, power);
            tri(pos + v * (d * .8f), pos + tangent * (width * .53f), pos - tangent * (width * .53f), 0xfffaca,
                power);
            if (k > .49f)
                star(pos + v * 12.f, 7 * power, a + u * 3.4f, cream, power);
        }
    }
    void slice(const GatoDuel& s) {
        float timer = s.hitTime;
        if (timer >= 16)
            return;
        float k = 1024 / camera->span;
        P2 p = project(s.hit);
        float side = project(s.robot).x < project(s.hero).x ? -1.f : 1.f;
        float radius = k * (s.critical ? 26.4f : 21.7f);
        float scale = clamp(k / 7.f, .63f, 1.44f);
        float flip = (s.slashes % 2 ? 1.f : -1.f);
        for (int j = 0; j < 4; ++j) {
            float start = mix(-1.37f, .71f, smooth(0, 14, timer));
            float end = mix(.28f, 1.34f, smooth(0, 5, timer));
            P2 prev{}, lastEdge{};
            float weight = 1 - smooth(5, 15, timer);
            for (int i = 0; i <= 24; ++i) {
                float t = i / 24.f;
                float a = mix(start, end, t);
                P2 d = {cosf(a) * side, sinf(a) * flip};
                float extra = (j == 3 ? -17 : 0) * scale;
                P2 q = p + P2{-side * radius * .83f, 0} + d * (radius + extra);
                P2 inner = q - d * (scale *
                                    (j == 0   ? 21.f
                                     : j == 1 ? 14.f
                                     : j == 2 ? 7.f
                                              : 2.8f) *
                                    sinf(t * pi) * weight);
                if (i)
                    quad(lastEdge, prev, q, inner,
                         j == 0   ? 0xd43438
                         : j == 1 ? 0xff9138
                                  : 0xffffb9,
                         (j == 0 ? .68f : .92f) * weight);
                prev = q;
                lastEdge = inner;
            }
        }
        impact(p, timer, scale * (s.critical ? 1.14f : .89f), s.slashes + 7, true);
    }

    void notes(const GatoDuel& s) {
        if (s.voice < .04f)
            return;
        float mag = clamp(135 / camera->span, .58f, 1.26f);
        for (int i = 0; i < 7; i++) {
            float t = fmodf((s.n % 94) / 94.f + i / 7.f, 1.f);
            float side = (i & 1) ? 1.f : -1.f;
            float a = pulse(t, 0, .16f, .72f, 1) * s.voice;
            P2 q = project(s.chin);
            float scale = mag * (.74f + .47f * phase(i, 33));
            q.x += side * (56 + 112 * t + 26 * sinf(t * pi * 2 + i)) * mag;
            q.y += mag * (58 - 142 * t + 16 * cosf(t * pi * 3 + i));
            if (q.y < 19)
                continue;
            unsigned col = i % 3 == 0 ? 0xffc345 : i % 3 == 1 ? jade : 0xff7486;
            P2 z = ray(-1.58f + side * .37f + .25f * sinf(.1f * s.n + i));
            P2 x = z.normal();
            disc(q, 25 * scale, 25 * scale, col, .42f * a, 1);
            for (int j = 0; j < 2; ++j) {
                unsigned c = j ? col : dark;
                float w = (j ? 4.6f : 8.2f) * scale;
                P2 p = q + x * (4.7f * scale), b = p + z * (19.3f * scale);
                line(p, b, w, c, a);
                line(b, b + x * (10.f * scale) - z * (4.6f * scale), w, c, a);
                disc(q, (j ? 7.f : 9.f) * scale, (j ? 5.17f : 7.1f) * scale, c, a);
            }
            star(q + x * 13.f + z * 13.f, 5.f * scale, .4f, cream, a);
        }
        if (s.recital.on) {
            for (int i = 0; i < 3; i++) {
                float u = fmodf(s.recital.time / 65 + i / 3.f, 1.f), r = u * 65 + 9;
                V center = s.robot + V{0, 0, .8f};
                P2 p = project(center);
                float k = 1024 / camera->span;
                ring(p, r * k, camera->eye.xyz.z * r * k, 2.36f, 0xffcf70, .49f * (1 - u));
            }
        }
    }
    void cheer(const GatoDuel& s) {
        if (!s.prize.on || s.prize.time >= 186)
            return;
        float t = s.prize.time;
        unsigned paint[] = {0xffb330, 0xf04551, 0x52c6c7, 0xffe29f};
        for (int j = 0; j < 79; j++) {
            float x = phase(j, 13), y = phase(j, 47), k = phase(j, 9);
            float u = (t - k * 53) * .011f;
            if (u < 0 || u > 1.24f)
                continue;
            P2 pos = project(
                s.hero + V{(x - .5f) * (33.f + u * 87.f), 4 + y * 4, 51.f + u * (56 + y * 64) - u * u * 135});
            P2 v = ray(.14f * t + j) * 8.4f;
            P2 right = v.normal() * (.39f * cosf(t * .17f + j));
            quad(pos + v, pos + v + right, pos + right, pos, paint[j & 3], 1 - smooth(.88f, 1.24f, u));
        }
    }
    // Keep a short history in world space. Reproject the whole trail with
    // today's lens so a moving camera alone cannot generate a sword stroke.
    struct Sweep {
        V root, end;
        int tick;
    };
    Sweep history[6]{};
    int samples = 0;
    void streak(const GatoDuel& s) {
        if (!s.battle || !s.attack.on || s.first || s.n <= int(last) || s.n > int(last) + 5)
            samples = 0;
        if (!s.attack.on)
            return;
        samples = min(6, samples + 1);
        for (int j = samples - 1; j > 0; --j)
            history[j] = history[j - 1];
        history[0] = {s.hilt, s.tip, s.n};
        for (int i = samples - 1; i > 0; --i) {
            const auto& a = history[i - 1];
            const auto& b = history[i];
            float elapsed = float(s.n - b.tick);
            float speed = lengthV(a.end - a.root - (b.end - b.root)) / max(1, a.tick - b.tick);
            float alpha = (1 - smooth(0, 5.9f, elapsed)) * smooth(2.75f, 8.5f, speed);
            alpha *= max(s.arc, s.contactBlend);
            if (alpha < .01f)
                continue;
            float trim = 1 - .024f * elapsed;
            // A narrow ivory stroke runs down the outer edge; the fill
            // fades towards the handle and the pose remains readable.
            P2 e = project(lerp(a.root, a.end, trim + .024f)), f = project(lerp(b.root, b.end, trim));
            P2 u = project(lerp(a.root, a.end, .31f + .09f * elapsed));
            P2 v = project(lerp(b.root, b.end, .39f + .09f * elapsed));
            quad(u, v, f, e, 0xffbb4c, alpha * .32f);
            quad(linear(u, e, .73f), linear(v, f, .73f), f, e, 0xffe39a, alpha * .41f);
            line(e, f, 2.44f, 0xfff4d8, alpha * .87f);
        }
    }
    struct Step {
        V point{};
        int time = 0;
        float size = 0;
    };
    Step dust[10]{};
    float clearance[4]{};
    unsigned writeStep = 0;
    void footfalls(const GatoDuel& s) {
        if (!s.duel || s.first || s.n <= int(last)) {
            for (auto& d : dust)
                d.size = 0;
            for (auto& h : clearance)
                h = 0;
        }
        if (!s.duel)
            return;
        for (int i = 0; i < 4; ++i) {
            float h = s.soles[i].z;
            bool active = i < 2 ? (s.lunge > .1f || s.hop > .06f || s.f.field[1].action == 6) : s.dash > .14f;
            if (h < .79f && clearance[i] >= .79f && active) {
                float weight = i > 1 ? .93f : s.battle ? 1.13f : .58f;
                dust[(writeStep++) % 10] = {s.soles[i], s.n, weight};
            }
            clearance[i] = h;
        }
        for (auto& burst : dust) {
            float t = (s.n - burst.time) / 19.f;
            if (burst.size <= 0 || t > 1 || t < 0)
                continue;
            for (int j = 0; j < 7; ++j) {
                float phase0 = phase(j, burst.point.y * .17f);
                V dir = {cosf(j * 2.4f), sinf(j * 2.4f), 0};
                V place = burst.point + dir * (burst.size * (2.1f + t * (3.4f + 4 * phase0)));
                place.z = .26f + (2.81f + 3.71f * phase0) * burst.size * t * (1 - t) * 3;
                float alpha = (1 - smooth(.16f, .94f, t)) * .59f;
                float k = burst.size * 1024.f / camera->span;
                P2 q = project(place);
                P2 a = ray(j * 1.7f + t * 5.f) * (.72f * k * (1 - t));
                P2 b = a.normal() * .38f;
                quad(q - a, q - b, q + a, q + b, j % 2 ? 0xdce676 : 0x68813b, alpha);
                if (!(j % 2)) {
                    float r = k * (1.f + t * 1.7f);
                    disc(q, r, r * .58f, 0xffdc80, alpha * .46f, 1, 11);
                }
            }
        }
    }
    void paint(GatoDuel& s, Constants& c) {
        batch.clear();
        camera = &c;
        footfalls(s);
        streak(s);
        if (!s.duel) {
            fair(int(c.descriptor->id));
            last = 0;
            return;
        }
        notes(s);
        if (s.battle) {
            slice(s);
            cheer(s);
            if (s.wince < 17) {
                float k = s.counter ? .62f : .85f;
                impact(project(s.blow), s.wince, k * 145 / c.span, 11, false);
            }
            marker(s);
            points(s);
            life(s);
        }
        last = s.n;
    }
};
