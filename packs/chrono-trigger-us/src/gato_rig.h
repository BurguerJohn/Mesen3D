#pragma once
// The original two-link solver rounded the sole's XY contribution and
// the translated Z contribution separately. Preserve this grouping when
// the optimizer inlines the rig, especially on the running approach.
#pragma float_control(precise, on, push)
inline V solePosition(const Mat& m, V p) {
    return {(m.x.x * p.x + m.y.x * p.y) + (m.z.x * p.z + m.p.x),
            (m.x.y * p.x + m.y.y * p.y) + (m.z.y * p.z + m.p.y),
            (m.x.z * p.x + m.y.z * p.y) + (m.z.z * p.z + m.p.z)};
}
#pragma float_control(pop)

inline Mat& GatoDuel::bone(int index, V rot, V delta, V scale) {
    const auto& p = pins[index];
    return mech[index] = mech[p.parent] * joint(p.pos, rot, delta, scale);
}
inline void GatoDuel::arm(int i) {
    float s = i ? 1.f : -1.f;
    V a = pins[22 + i].pos, b = pins[24 + i].pos, h = pins[26 + i].pos;
    float sing = i ? voice : 0.f;
    float rhythm = sinf(n * .123f);
    V wrist = {s * (24.f + abs(pace) * .81f), -4.9f + dash * s * 6 * sinf(step), 21.72f + .64f * breath};
    wrist = lerp(wrist, {s * 22.f, -14.6f, 32 + 1.66f * pace}, stance * .77f);
    wrist = lerp(wrist, {s * 26, -9.65f, 43.11f + 3 * rhythm}, hurt);
    wrist = lerp(wrist, {s * 20.48f, -5.28f, 56.4f + 2.31f * pace}, raise);
    wrist = lerp(wrist, {s * 30.73f, -9.94f, 38.11f + 8.04f * rhythm}, voice);
    wrist = lerp(wrist, {13.4f, -14.f, 46.11f + 2 * pace}, sing);
    wrist = lerp(wrist, {s * 26, -2, 20}, slump);
    // Two-link elbow, with the bend kept outboard of the chest.
    float l = lengthV(b - a), m = lengthV(h - b);
    V line = unit(wrist - a);
    float len = clamp(lengthV(wrist - a), abs(l - m) + .01f, l + m - .1f);
    wrist = a + line * len;
    V pole = {s * 1.4f, .91f, -1.24f};
    V ortho = unit(pole - line * dot(pole, line));
    float q = (l * l + len * len - m * m) / (2 * len);
    V elbow = a + line * q + ortho * sqrtf(max(0.f, l * l - q * q));
    Mat body = mech[20];
    mech[22 + i] = body * pointPart(a, b - a, a, elbow - a);
    mech[24 + i] = body * pointPart(b, h - b, elbow, wrist - elbow);
    V grip = unit(wrist - elbow);
    grip = unit(lerp(grip, unit(V{-s * .65f, .12f, 1}), raise * .66f));
    grip = unit(lerp(grip, unit(V{6.94f, -12.81f, 53.52f} - wrist), sing));
    // Keep the thumb and the microphone rigidly attached to the hand.
    mech[26 + i] = body * pointPart(h, {0, -1.14f, -3.93f}, wrist, grip);
    if (i) {
        V local = mech[27].pt(pins[35].pos);
        V desired = body.pt({6.78f, -13.3f, 52.42f});
        mech[35] = pointPart(pins[35].pos, {0, -3, -10.12f}, local, desired - local) *
                   joint(pins[35].pos, {}, {}, {sing, sing, sing});
        if (voice < .02f)
            mech[35] = hide();
    }
}

inline void GatoDuel::gato(Constants& c) {
    if (!duel) {
        c.contact(1, hide().p, 57);
        return;
    }
    float sway = pace * voice;
    float gait = sinf(step);
    float bob = .62f * breath + .96f * sway + dash * 1.54f * abs(gait) + 1.82f * raise;
    // Absorb the contact through the upper chassis before the feet
    // move. The higher first cut sends more weight into the hinges.
    float recoil = pulse(hitTime, 0, 1.32f, 2.5f, 14) * mix(4.27f, 6.27f, highCut);
    float reaction = -13.42f * hurt + 4.03f * punch + 16.82f * slump;
    mech[0] = transform(robot, {0, 0, front}, {.957f, .957f, .957f});
    bone(20,
         {1.45f * breath + reaction - 2.1f * sway, 1.4f * pace + 6 * sway + 3 * dash * gait + 6.11f * hurt,
          3 * dash * gait + 3.6f * sway},
         {.32f * pace + 2 * sway, 2.78f * hurt + recoil - 1.7f * punch, bob - 4.91f * slump});
    bone(21, {mix(2.7f, -15.9f, voice) - 5.1f * sway - 9.67f * hurt + 18 * slump,
              3.83f * sway + 1.02f * pace + 4 * hurt, look * .78f + 7.2f * sway});
    float eye = 1 - .85f * max(slump, hurt) - .14f * shout;
    bone(36, {}, {}, {1, 1, eye});
    bone(37, {8.8f * shout - 1.1f * breath}, {0, .25f * shout, -.83f * shout});
    chin = mech[21].pt({0, -9, 52});
    for (int i = 0; i < 2; ++i) {
        arm(i);
        float side = i ? 1.f : -1.f;
        V foot = pins[30 + i].pos;
        V d = {0, -5.68f * side * gait * dash, max(0.f, side * cosf(step)) * 4.9f * dash};
        Mat base = mech[0] * joint(foot, {3.83f * dash * side * gait, 0, side * 7}, d);
        mech[30 + i] = base;
        V origin = pins[28 + i].pos;
        V a = mech[20].pt(origin), b = solePosition(base, foot);
        Mat knee = pointPart(origin, foot - origin, a, b - a, {0, -1, 0}, base.y * (-1.f));
        float len = lengthV(b - a) / lengthV(foot - origin);
        mech[28 + i] = knee * joint(origin, {}, {}, {.957f, .957f, len});
    }
    bone(32, {-125.3f * lid, 0, 0});
    mech[33] = mech[34] = hide();
    V mouth = mech[20].pt(pins[33].pos);
    V reach = hero + V{0, 0, 20.86f + 1.12f * pace};
    V axis = unit(reach - mouth);
    blow = reach - axis * 2.94f;
    V glove = mouth;
    if (lid > .05f || punch > .05f) {
        // The pivot is at the cuff. Reserve the full glove and the
        // padding of the tunic so the fist stops at its surface.
        float d = max(4.1f, lengthV(reach - mouth) - 13.64f);
        float extend = mix(-3.8f, d, punch);
        float s = smooth(.07f, .41f, lid + punch);
        glove = mouth + axis * extend;
        V pivot = pins[33].pos;
        Mat spring = pointPart(pivot, {0, -1, 0}, mouth, axis, {0, 0, 1}, {0, 0, 1});
        mech[33] = spring * joint(pivot, {}, {}, {s, max(.02f, extend / 15.7f), s});
        pivot = pins[34].pos;
        mech[34] = pointPart(pivot, {0, -1, 0}, glove, axis, {0, 0, 1}, {0, 0, 1}) *
                   joint(pivot, {0, piston.time * 4, 0}, {}, {s, s, s});
    }
    // Positions on the outer shell of the hinged enamel cover.
    hit = mech[32].pt(lerp({1.3f, -24.63f, 31.f}, {-1.25f, -21.84f, 35.87f}, highCut));
    for (int i = 20; i <= 37; ++i)
        c.put(i, mech[i]);
    c.contact(1, robot, 57);
    for (int i = 0; i < 2; i++) {
        V at = mech[30 + i].pt({i ? 10.31f : -10.31f, -2.5f, 0});
        soles[i + 2] = at;
        c.contact(5 + i, at, 52 + i);
    }
}
