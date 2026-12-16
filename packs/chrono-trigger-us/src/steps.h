#pragma once
// The downstairs landing combines three smooth ramps. Keep the original
// product order near the two boundaries to avoid rounding the pelvis tilt
// differently when a second room is added to the registry.
#pragma float_control(precise, on, push)
inline float downstairsInfluence(float x, float y) {
    const float enter = sat((x - 201.f) * (-1.f / 6.f));
    const float farEdge = sat((x - 140.f) * .1f);
    const float rise = sat((y - 116.f) * (-1.f / 12.f));
    const float corner = ((3 - 2 * rise) * enter) * ((3 - 2 * enter) * enter);
    const float width = (3 - 2 * farEdge) * (farEdge * farEdge);
    return corner * (width * (rise * rise));
}
#pragma float_control(pop)

// Two-link sagittal leg solver. All positions refer to the original model in
// rest space before the character scale. Ground motion is in SNES pixels.
struct Steps {
    static constexpr float halfTurn = 3.1415926536f;
    struct Foot {
        float shift = 0, lift = 0, pitch = 0;
    } foot[2];
    float weight = 0, drop = 0, stair = 0;
    static float stride(bool mother, float run) {
        return mother ? 9.85f : mix(10.86f, 16.64f, run);
    }
    // One footfall in ground units. Vertical map movement spans more ground
    // than horizontal movement, so increase flight time on that axis.
    static float lengthFor(const Motion& m, bool mom) {
        if (mom)
            return stride(true, 0);
        float depth = abs(cosf(m.heading * deg));
        return mix(12.42f + 2.51f * depth, 22.63f + 7.84f * depth, m.run);
    }
    static float soleRise(float angle) {
        // Extremes of the bevel under the heel, ball and toe of the boot.
        float c = cosf(angle * deg), s = sinf(angle * deg);
        return max(4.098f * c - 2.07f * s, max(3.826f * c + 4.89f * s, 3.73f * c + 5.08f * s)) - 4.0619f;
    }
    void cycle(const Motion& m, float scale, int i, float step) {
        auto& f = foot[i];
        float run = m.run, w = m.walk;
        float half = mix(.5f, .5f * 10.93f / step, run);
        float q = fmodf(m.gait / halfTurn + 6.f + (i ? 0.f : 1.f) + half, 2.f) - half;
        float r = sat((q - half) / (2 - 2 * half));
        float lift = sinf(halfTurn * r);
        // Stance exactly cancels the motion of the map. The free foot
        // folds under the hip first and rolls forward only after the knee.
        float shift = step * (q - 2 * smooth(0, 1, r));
        float toe = smooth(half * .25f, half + mix(.115f, .31f, run), q) * (1 - smooth(.23f, .65f, r));
        float heel = smooth(.65f, .91f, r) + (1 - smooth(-half, -half * .25f, q));
        float pitch = mix(17.f, 55.f, run) * toe - mix(9.f, 6.f, run) * heel;
        float air = lift * lift * (1 + .21f * cosf(halfTurn * r));
        // Keep the pivot of the rolling sole still. Fade the correction
        // while airborne so the heel can recover behind the knee.
        float roll = pitch * deg;
        float lever = pitch > 0 ? -4.89f : 2.07f;
        float offset = lever * (1 - cosf(roll)) - 3.91f * sinf(roll);
        float release = (1 - smooth(0, .23f, r)) + smooth(.79f, 1, r);
        // Shape the free ankle path separately from the stance time.
        // The rear heel folds quickly, but the foot only reaches forward
        // once the knee has passed directly underneath the pelvis.
        float swing = shift;
        if (r > 0) {
            auto ease = [](float t, float a, float b, float va, float vb) {
                return mix(a, b, t * t * (3 - 2 * t)) + t * (1 - t) * ((1 - t) * va - t * vb);
            };
            float reach = step * half, rate = (2 - 2 * half) * step;
            if (r < .19f)
                swing = ease(r / .19f, reach, 8.45f, rate * .19f, 0);
            else if (r < .813f)
                swing = ease((r - .19f) / .623f, 8.45f, -7.31f, 0, 0);
            else
                swing = ease((r - .813f) / .187f, -7.31f, -reach, 0, rate * .187f);
        }
        f.shift = w * (mix(shift, swing, run) / scale + release * offset);
        f.pitch = pitch * w;
        f.lift = soleRise(f.pitch) + w * mix(1.91f, 5.74f, run) * air;
    }
    static float safeAngle(float c) {
        return acosf(clamp(c, -1.f, 1.f)) / deg;
    }
    // Track direction is horizontal. Use the actual position of the character
    // to choose its support, so retracing the stairs works in either direction.
    void plan(const Motion& m, const Pin* pin, bool mom, bool top, float scale, float facing, unsigned room) {
        float x = m.point.x + 128.f;
        float y = 112.f - m.point.y * .65f;
        float side = sinf(facing * deg);
        float along = side < 0 ? -1.f : 1.f;
        float towards = smooth(.6f, .94f, abs(side));
        float stairZone = top ? smooth(87, 97, x) * smooth(162, 175, y) : downstairsInfluence(x, y);
        Ground ground = Ground::at(room, x);
        stair = RoomRegistry::get(room).outdoor() ? ground.strength(y) : stairZone;
        float walk = m.walk;
        weight = max(smooth(.025f, .62f, walk), stair);
        if (weight < .0001f) {
            weight = 0;
            return;
        }
        float run = m.run;
        const float step = stride(mom, run);
        float widest = -10.f, support = -10.f;
        for (int i = 0; i < 2; i++) {
            const auto& a = pin[8 + i].pos;
            const auto& b = pin[10 + i].pos;
            const auto& c = pin[12 + i].pos;
            const auto l1 = sqrtf(dot(a - b, a - b)), l2 = sqrtf(dot(b - c, b - c));
            const float len = l1 + l2;
            // The supporting ankle cancels the actual forward displacement.
            // On the return path, lead with the knee, then reach with the heel.
            float u = fmodf(m.gait / halfTurn + 6.5f + (i ? 0.f : 1.f), 2.f);
            float r = max(0.f, u - 1);
            float arc = sinf(halfTurn * r);
            float offset = u - .5f - 2 * smooth(0, 1, r);
            auto& f = foot[i];
            f.shift = offset * step * walk / scale;
            f.lift = (mom ? 1.95f : 2.25f + 2.36f * run) * arc * arc * walk;
            f.pitch = arc * (13.f + 8 * run - 21 * r) * walk;
            if (!mom) {
                // Roll over the toe before lifting the knee. Compensate
                // the pivot height so the toe never sweeps through the floor.
                float roll = smooth(.8f, 1.19f, u) * (1 - smooth(.29f, .76f, r));
                float heel = smooth(.56f, .83f, r) * (1 - smooth(.83f, 1.f, r));
                f.pitch = walk * ((9.f + 26.f * run) * roll - (5.f + 6.f * run) * heel);
                float theta = f.pitch * deg;
                float rise = (theta > 0 ? 5.05f : -2.16f) * sinf(theta) - 3.9f * (1 - cosf(theta));
                f.lift += max(0.f, rise) * (1 - .78f * arc * arc);
            }
            if (!mom && stair < 1) {
                Foot steps = f;
                cycle(m, scale, i, lengthFor(m, false));
                f.shift = mix(f.shift, steps.shift, stair);
                f.pitch = mix(f.pitch, steps.pitch, stair);
                f.lift = mix(f.lift, steps.lift, stair);
            }
            if (stair > 0 && RoomRegistry::get(room).outdoor()) {
                float direction = cosf(facing * deg);
                float contactY = y - .65f * ((f.shift - 1.01f) * direction + side * c.x) * scale;
                float dz = (ground.tread(contactY) - m.point.z) / scale;
                // Shorten uphill strides and bring the leading toe up
                // before the riser. Keep planted heels on real treads.
                f.shift *= 1 - .21f * stair;
                f.lift += stair * (dz + 1.68f * arc * arc);
                f.pitch *= 1 - .36f * stair;
                support = max(support, -dz * .43f);
            } else if (stair > 0) {
                // Measured from interiores.stairs: centres of treads and heights.
                const float origin = top ? 95 : 192.55f, tread = top ? 6.f : 5.1f;
                auto stepZ = [&](int k) { return top ? -6.f * clamp(k, 0, 5) : 6.324f * clamp(-k, 0, 9); };
                float fore = mom ? 1.04f : 1.28f;
                float phase = (x + fore * scale * side - origin) / tread;
                int treadId = int(floorf(phase + .5f));
                float t = phase + .5f - float(treadId);
                bool planted = (treadId & 1) == i;
                float q = planted ? float(treadId) : float(treadId) - 1 + 2 * smooth(0, 1, t);
                float lift = sinf(t * halfTurn);
                float z = planted ? stepZ(treadId)
                                  : mix(stepZ(treadId - 1), stepZ(treadId + 1), smooth(.19f, .89f, t)) +
                                        lift * lift * 1.67f;
                float move = smooth(.08f, .82f, walk) * towards;
                float flip = (i ? 1 : -1) * cosf(facing * deg) * 3.36f * scale / tread;
                int under = int(floorf(phase + flip + .5f));
                z = mix(stepZ(under), z, move);
                f.shift = mix(
                    f.shift, (phase - mix(float(treadId), q, move)) * tread * along / scale * towards, stair);
                f.lift = mix(f.lift, (z - m.point.z) / scale, stair);
                f.pitch = mix(f.pitch, planted ? 0.f : lift * along * 3.f * move, stair);
                // Transfer weight after the swinging foot clears the riser.
                float hipZ = mix(stepZ(treadId), stepZ(treadId + 1), smooth(.38f, 1.f, t));
                hipZ = mix(stepZ(under), hipZ, move);
                support = max(support, (m.point.z - hipZ) / scale + .52f);
            }
            // Bound hip height by the reach of each leg, including the next
            // contact on a lower tread. This allows weight transfer in both directions.
            float extended = sqrtf(max(1.f, len * len - .47f - f.shift * f.shift));
            float required = (a.z - c.z) - extended - f.lift;
            if (!mom) {
                // Yaw of the pelvis contributes to forward reach. During
                // flight the ankle must not pull the whole body down.
                required = mix((required - .18f) * (1 - smooth(.03f, .58f, f.lift - soleRise(f.pitch))) *
                                   (1 - .79f * run),
                               required, stair);
            }
            widest = max(widest, required);
        }
        drop = mix(max(0.f, widest), max((1 - walk) * 1.18f, max(support, widest)), stair) +
               .30f * max(walk, stair);
        if (!mom && stair < 1) {
            float walkLow = 1.39f - .78f * cosf(2 * m.gait - .13f);
            float runLow = 2.03f + .97f * cosf(2 * m.gait + .21f);
            float transfer = mix(walkLow, runLow, run) * walk;
            drop = mix(max(transfer, widest + .08f * walk), drop, stair);
        }
    }
    void solve(int i, const Pin* pin, const Mat& pelvis, const Mat& root, float scale, float& thigh,
               float& spread, float& knee, float& pitch) const {
        if (!weight)
            return;
        float sign = i ? 1.f : -1.f;
        const V a = pin[8 + i].pos, b = pin[10 + i].pos, c = pin[12 + i].pos;
        const V v1 = b - a, v2 = c - b;
        const auto& f = foot[i];
        V target = root.pt(c + V{sign * .59f, f.shift, f.lift});
        V diff = target - pelvis.pt(a);
        V d = V{dot(diff, pelvis.x), dot(diff, pelvis.y), dot(diff, pelvis.z)} * (1.f / (scale * scale));
        d.x -= v1.x + v2.x;
        // On steep treads an elevated ankle can pass above the hip,
        // flipping the lateral axis of the two-link solve. Keep the
        // swing target below the hip, even during a mid-step turn.
        if (stair > 0)
            d.z = min(d.z, -2.76f);
        else if (f.lift > 4.25f)
            d.z = min(d.z, -4.94f);
        float q = hypotf(d.x, d.z);
        float l1 = hypotf(v1.y, v1.z), l2 = hypotf(v2.y, v2.z);
        float len = clamp(hypotf(q, d.y), abs(l1 - l2) + .1f, l1 + l2 - .001f);
        float upper = atan2f(d.y, q) / deg - safeAngle((l1 * l1 + len * len - l2 * l2) / (2 * l1 * len));
        float lower = safeAngle((len * len - l1 * l1 - l2 * l2) / (2 * l1 * l2));
        float u = atan2f(v1.y, -v1.z) / deg;
        float v = atan2f(v2.y, -v2.z) / deg;
        thigh = mix(thigh, upper - u, weight);
        spread = mix(spread, atan2f(-d.x, -d.z) / deg, weight);
        knee = mix(knee, lower - v + u, weight);
        pitch = mix(pitch, -thigh - knee + f.pitch, weight);
    }
};
