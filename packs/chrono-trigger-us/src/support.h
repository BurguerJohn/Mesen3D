#pragma once
// World-space contacts in the arena. A moving opponent can push the
// staging position across the floor while Crono is in his guard pose.
struct Footwork {
    struct Support {
        V point{}, from{}, to{};
        float progress = 1, lift = 0;
    } legs[2];
    V velocity{};
    bool ready = false;
    int next = 0;
    void update(V left, V right, V movement, float flight, bool reset, int dt) {
        V target[2] = {left, right};
        velocity = lerp(velocity, movement * (1.f / dt), 1 - powf(.73f, float(dt)));
        if (reset || !ready || flight >= 1.34f || lengthV(movement) > 3.f * dt) {
            if (!ready || reset)
                velocity = {};
            ready = true;
            for (int i = 0; i < 2; i++)
                legs[i] = {target[i], target[i], target[i], 1, 0};
            return;
        }
        // Release the planted foot progressively until both soles are
        // airborne. The current footprint is also the landing target.
        if (flight > 0) {
            float w = smooth(.04f, 1.34f, flight);
            for (int i = 0; i < 2; i++) {
                auto& a = legs[i];
                a.point = lerp(a.point, target[i], w);
                a.lift *= 1 - w;
                a.progress = 1;
            }
            return;
        }
        float speed = lengthV(velocity);
        float duration = mix(10.f, 5.f, smooth(.16f, 1.08f, speed));
        auto error = [&](int i) { return lengthV(target[i] - legs[i].point); };
        if (legs[0].progress == 1 && legs[1].progress == 1) {
            int i = error(next) > 1.04f ? next : 1 - next;
            if (error(i) > 1.24f) {
                auto& foot = legs[i];
                foot.progress = 0;
                foot.from = foot.point;
                foot.to = target[i] + unit(velocity) * min(2.85f, speed * duration * .9f);
                next = 1 - i;
            }
        }
        for (int i = 0; i < 2; i++) {
            auto& foot = legs[i];
            foot.progress = min(1.f, foot.progress + dt / duration);
            float u = foot.progress;
            foot.point = lerp(foot.from, foot.to, smooth(0, 1, u));
            float amount = smooth(.45f, 4.62f, lengthV(foot.to - foot.from));
            foot.lift = (.69f + 1.49f * amount) * sinf(3.14159265f * u);
            // Keep the supporting knee within its range during a fast dash.
            V d = foot.point - target[i];
            if (lengthV(d) > 3.3f)
                foot.point = target[i] + unit(d) * 3.3f;
        }
    }
    // Both segments keep their original length. The pole is expressed in
    // the guard's frame, independent of the twist in the upper body.
    static void place(PoseSolver& actor, int i, V ankle, float yaw, float pitch, float scale) {
        float side = i ? 1.f : -1.f;
        auto& pose = actor.world;
        V a = actor.pivot[9 + i].pos, b = actor.pivot[11 + i].pos, c = actor.pivot[13 + i].pos;
        V hip = pose[1].pt(a);
        float upper = lengthV(b - a) * scale, lower = lengthV(c - b) * scale;
        float span = upper + lower - .025f;
        V diff = ankle - hip;
        // Retain the sole height at maximum reach. On the very first frame
        // of a stance the pelvis is still at its upright rest height.
        diff.z = clamp(diff.z, -span, -1.5f);
        V flat = {diff.x, diff.y, 0};
        float reach = sqrtf(max(0.f, span * span - diff.z * diff.z));
        if (lengthV(flat) > reach)
            flat = unit(flat) * reach;
        diff = {flat.x, flat.y, diff.z};
        ankle = hip + diff;
        float length = lengthV(diff);
        V axis = unit(diff);
        Mat base = transform({}, {0, 0, yaw}, {scale, scale, scale});
        V f = base.dir({.34f * side, -1, 0});
        V pole = unit(f - axis * dot(f, axis));
        float along = (upper * upper - lower * lower + length * length) / (2 * length);
        V knee = hip + axis * along + pole * sqrtf(max(.0f, upper * upper - along * along));
        auto segment = [&](V p, V q, V x, V y) {
            V from = unit(base.dir(q - p)), to = unit(y - x), rot = cross(from, to);
            float k = 1.f / max(.001f, 1.f + dot(from, to));
            auto turn = [&](V v) { return v + cross(rot, v) + cross(rot, cross(rot, v)) * k; };
            Mat r = {turn(base.x), turn(base.y), turn(base.z), {}};
            r.p = x - r.dir(p);
            return r;
        };
        pose[9 + i] = segment(a, b, hip, knee);
        pose[11 + i] = segment(b, c, knee, ankle);
        Mat shoe = transform({}, {pitch, 0, yaw + side * 11.f}, {scale, scale, scale});
        shoe.p = ankle - shoe.dir(c);
        pose[13 + i] = shoe;
    }
};
