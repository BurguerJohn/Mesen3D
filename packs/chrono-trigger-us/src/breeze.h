#pragma once
struct Breeze : Ink {
    static float fract(float a) {
        return a - floorf(a);
    }
    static float seed(int i) {
        uint32_t x = uint32_t(i) * 0x9e3779b9u;
        x = (x ^ (x >> 16)) * 0x45d9f3bu;
        return ((x ^ (x >> 16)) & 65535) / 65536.f;
    }
    static bool visible(P2 p) {
        return p.x > -60 && p.y > -60 && p.x < 1084 && p.y < 956;
    }
    static V at(float x, float y, float h) {
        return mapPos(x, y + .76f * h, h);
    }
    void sparkle(P2 p, float radius, float intensity) {
        if (intensity < .02f)
            return;
        disc(p, radius * 1.44f, radius * 1.44f, 0xffeda3, .34f * intensity, 1);
        star(p, radius * intensity, .14f, 0xfffee9, intensity, .23f);
    }
    void spray(float t, float scale) {
        V base = mapPos(128, -16);
        if (!visible(project(base + V{0, 0, 20})) && !visible(project(base)))
            return;
        for (int i = 0; i < 22; ++i) {
            float a = i < 16 ? i * pi / 4 + (i >= 8 ? .39f : 0) : pi / 2 + i * pi / 3;
            V outward = {cosf(a), sinf(a), 0}, side = {-outward.y, outward.x, 0};
            float r = i < 8 ? 17.35f : i < 16 ? 12.36f : 4.48f;
            float level = i < 8 ? 4.38f : i < 16 ? 21.84f : 31.61f;
            V start = base + V{0, 0, level} + outward * r;
            for (int k = 0; k < 4; k++) {
                int id = i * 4 + k + 1;
                float u = fract(t * (1.41f + .83f * seed(id + 80)) + seed(id));
                float height = .77f + seed(id + 150) * 3.91f;
                V p = start + side * ((seed(id + 284) - .5f) * 6 * u) +
                      outward * ((seed(id + 61) - .5f) * 5 * u);
                p.z += height * 4 * u * (1 - u);
                P2 q = anchor(p);
                float size = scale * (.152f + .281f * seed(id + 75)) * (1 - u * u);
                disc(q, size, size * (1 + abs(2 * u - 1) * .72f), 0xd5ffff, .94f, 0, 8);
                if (k == 2)
                    sparkle(q, scale * 1.67f, smooth(.854f, .998f, cosf(u * 6.28f - 2.92f)));
            }
            if (i >= 16) {
                float u = fract(t * 1.04f + seed(i));
                V p = base + outward * (u * (4.5f + 2.9f * seed(i + 100))) +
                      V{0, 0, 39.5f + u * (42 + 6 * seed(i + 121) - 52 * u)};
                P2 q = anchor(p);
                dot2(q, .37f * scale, 0xefffff, 1 - u * u);
                sparkle(q, scale * 2.24f, smooth(.23f, .43f, u) * (1 - smooth(.43f, .59f, u)));
            }
        }
    }
    void butterfly(V p, int i, float t, float scale) {
        float a = t * (1.15f + seed(i)) + .75f * i;
        p = p + V{13 * cosf(a) + 4 * cosf(a * 2.4f), 9 * sinf(a * 1.6f),
                  13 + 5 * sinf(a * 2) + 1.3f * cosf(5 * a)};
        P2 q = anchor(p);
        if (!visible(q))
            return;
        float flap = .57f + .41f * sinf(26 * t + 3 * i);
        P2 fwd = ray(-pi * .5f + .76f * sinf(a)) * scale;
        unsigned color = (i % 2) ? 0xffae32 : 0x65edfe;
        line(q - fwd * .73f, q + fwd * .68f, scale * .39f, 0x613245, .99f);
        for (int s : {-1, 1}) {
            P2 wing = fwd.normal() * (flap * s);
            for (int k = 0; k < 2; ++k) {
                P2 h = q + fwd * (k ? -.13f : .08f);
                P2 edge = h + wing * (k ? 1.38f : 2.02f) + fwd * (k ? -.75f : .97f);
                P2 b = edge + fwd * (k ? .63f : -1.03f), c = edge - wing * .88f + fwd * (k ? -.23f : .28f);
                quad(h, b, edge, c, 0x623947);
                quad(h, linear(h, b, .72f), linear(h, edge, .84f), linear(h, c, .82f), color);
                if (!k)
                    dot2(linear(h, edge, .76f), .18f * scale, 0xfffdc9, .95f);
            }
        }
    }
    void flutter(int room, float t, float scale) {
        const auto& location = RoomRegistry::get(room);
        const unsigned paper[] = {0xff5067, 0xffcf37, 0x34dacb, 0xffecac, 0xff8150, 0x87c4ff};
        for (int i = 1; i <= (location.plaza() ? 215 : 347); ++i) {
            float x = (location.plaza() ? -29.f : -296.f) + seed(i) * (location.plaza() ? 320 : 578);
            float y = (location.plaza() ? -215.f : -66.f) + seed(i + 352) * (location.plaza() ? 412 : 282);
            float h = Ground::at(room, x).level(y);
            bool grove = location.bell() && x < -165;
            float a = i + (.97f + seed(i + 715)) * t;
            float u = fract(seed(i + 1471) + (.12f + .082f * seed(i + 1321)) * t);
            float gust = sinf(t * 1.86f + y * .039f);
            float drift = (u - .5f) * 71 + 6 * gust + 6 * sinf(a * 2);
            V p = at(x, y, h) + V{drift, 9 * cosf(a), 4 + (1 - u) * 72 + 3 * cosf(2 * a)};
            P2 q = anchor(p);
            if (!visible(q))
                continue;
            float fade = smooth(.0f, .15f, u) * (1 - smooth(.75f, 1, u));
            float alpha = fade * (.66f + .25f * gust);
            float len = scale * (.51f + .81f * seed(i + 927));
            P2 axis = ray(a + 1.2f * sinf(2 * a)) * len;
            P2 width = axis.normal() * (.126f + .36f * abs(cosf(a * 3)));
            if (grove) {
                if (i % 2) {
                    disc(q, 2 * len, 2 * len, cream, .39f * alpha, 1, 9);
                    dot2(q, .41f * len, cream, alpha);
                } else {
                    quad(q - axis, q - width, q + axis, q + width, i % 4 ? 0xe5ea67 : 0xb9d847, alpha);
                    tri(q - axis, q - width, q + axis, 0xffdf80, .71f * alpha);
                }
            } else {
                quad(q - axis - width, q - axis + width, q + axis + width, q + axis - width, paper[i % 6],
                     alpha);
                tri(q - axis - width, q - axis + width, q + width, 0xfff9d6, .52f * alpha);
            }
        }
    }
    void fair(int room) {
        const auto& location = RoomRegistry::get(room);
        float t = camera->age, scale = 1024 / camera->span;
        flutter(room, t, scale);
        if (location.plaza()) {
            spray(t, scale);
            butterfly(at(112, 135, 0), 5, t, scale);
            butterfly(at(157, -18, 0), 4, t, scale);
            butterfly(at(77, -149, 0), 3, t, scale);
        } else {
            butterfly(at(98, 44, 28), 1, t, scale);
            butterfly(at(185, 49, 28), 2, t, scale);
            butterfly(at(-173, 43, 0), 3, t, scale);
            butterfly(at(-212, 9, 0), 4, t, scale);
            butterfly(at(-242, -12, 0), 5, t, scale);
            for (int i = 0; i < 2; i++) {
                V p = at(i ? -128.f : -70.f, i ? 111.f : 125.f, 0);
                for (int n = 0; n < 9; n++) {
                    float u = fract(t * .65f + n * .224f + i * .7f);
                    V puff = p + V{(n % 2 ? 7.f : -7.f) + 1.68f * sinf(8 * u + i), -7 - 4 * u, 19 + 9.5f * u};
                    P2 q = anchor(puff);
                    if (visible(q)) {
                        float r = scale * (.64f + u * 1.88f);
                        disc(q, r, r * 1.35f, 0xfff8d8, .33f * sinf(u * pi), 1, 10);
                    }
                }
            }
        }
        layer = overlayDepth;
    }
};
