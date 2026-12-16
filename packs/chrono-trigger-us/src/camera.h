#pragma once
// Keep the two projected ordinates rounded separately, as in the
// original /fp:fast camera. Reassociating them shifts subpixel samples.
#pragma float_control(precise, on, push)
inline V cameraOrigin(const CameraPreset& preset) {
    const float top = 112.f / .65f, ordinate = preset.y / .65f;
    return {preset.x - 128.f, top - ordinate, 0};
}
#pragma float_control(pop)
struct CameraDirector {
    float yaw = -7, pitch = 40.54f, size = 232, moving = 0, quiet = 0;
    V target{};
    // Use current poses to frame the scene. No assumptions about the frame
    // at which a player dismisses a message, loads a state or starts walking.
    void follow(const Room& room, const PoseSolver& actors, float day, bool first, int elapsed, V& center,
                float& azimuth, float& elevation, float& width) {
        const auto& heroPose = actors.person[0];
        const auto& motherPose = actors.person[1];
        if (!heroPose.live)
            return;
        if (first) {
            moving = heroPose.walk;
            quiet = 100;
        }
        quiet = heroPose.walk > .42f ? 0.f : quiet + elapsed;
        float amount = (quiet < 17 ? 1 : 1 - smooth(17, 88, quiet));
        moving = mix(moving, amount, 1 - powf(.937f, float(elapsed)));
        V hero = actors.world[3].pt({0, 0, 26});
        center = lerp(hero, heroPose.point, .19f * moving);
        if (room.bedroom()) {
            if (heroPose.bed > .04f) {
                V pillow = actors.world[3].pt({0, 0, 33});
                V mother = motherPose.live ? actors.world[19].pt({0, 0, 24}) : pillow;
                V delta = mother - pillow;
                float gap = sqrtf(dot(delta, delta));
                float distanceToBed = smooth(48, 122, gap);
                float curtain = motherPose.live ? 1 - smooth(90, 113, motherPose.y) : 0;
                center = lerp(pillow, mother, motherPose.live ? mix(.52f, .45f, distanceToBed) : 0);
                center.z += 8 * curtain;
                azimuth = motherPose.live ? mix(-19, 3, day) : -12;
                elevation = motherPose.live ? 31 + 6 * distanceToBed : 29;
                width = motherPose.live ? max(119 + 27 * curtain + 12 * (1 - day), 72 + 1.24f * gap) : 85;
                // Stay with both until Gina starts to leave. Transfer attention
                // back to the pillow as she goes down, not when a timer expires.
                float leave = motherPose.live ? smooth(137, 173, motherPose.y) : 1;
                float sit = smooth(167, 154, heroPose.x);
                V bedside = lerp(pillow, hero, .24f + .72f * sit);
                bedside.x -= 7.f - 3.f * sit;
                bedside.z -= 2.f * sit;
                center = lerp(center, bedside, leave);
                azimuth = mix(azimuth, -34.f + 9.f * sit, leave);
                elevation = mix(elevation, 33.f - 9.5f * sit, leave);
                width = mix(width, 89.f + 10.f * sit, leave);
            } else {
                float stairs = smooth(126, 174, heroPose.y);
                float detail = 1 - smooth(0, 1, moving);
                azimuth = mix(-9, -23, detail) + 18 * stairs;
                elevation = mix(18, 33, moving) + 6 * stairs;
                width = 69 + 56 * moving + 17 * stairs;
                if (actors.person[2].live && heroPose.y < 140 && heroPose.x > 128) {
                    center = lerp(center, actors.person[2].point, .17f);
                    width += 14;
                }
            }
        } else {
            float kitchen = smooth(155, 95, heroPose.x);
            azimuth = 13 - 41 * kitchen;
            elevation = 31 + 6 * moving;
            width = 102 + 43 * moving;
            if (motherPose.live) {
                V mother = actors.world[19].pt({0, 0, 25});
                V gap = mother - hero;
                float dist = sqrtf(dot(gap, gap));
                float pair = 1 - smooth(43, 107, dist) * moving;
                center = lerp(center, mother, .48f * pair);
                // Keep both speakers in view, widening as Gina crosses the room.
                width = max(width, (77.f + dist * 1.16f) * pair);
                float wide = smooth(51, 123, dist) * pair;
                azimuth = mix(azimuth, 5, wide);
                // In the conversation near the landing, frame the two faces
                // across the screen instead of hiding one behind the other.
                float landing =
                    smooth(152, 187, heroPose.x) * smooth(138, 118, heroPose.y) * smooth(55, 30, dist);
                azimuth = mix(azimuth, 31.f, landing);
                elevation = mix(elevation, 38.f, wide);
            }
        }
    }
    void home(const PackFrame& frame, const PoseSolver& actors, Constants& c, float day, bool first,
              int elapsed, V focus) {
        const auto& room = *c.descriptor;
        const auto& preset = room.camera;
        bool close = frame.view == 4;
        if (frame.view >= 6 && frame.view <= 8 && actors.person[frame.view - 6].live) {
            close = true;
            focus = actors.world[3 + 16 * (frame.view - 6)].pt({0, 0, frame.view == 8 ? 8.f : 26.f});
        }
        V center = close ? focus : cameraOrigin(preset);
        float azimuth = frame.view == 1   ? -27.f
                        : frame.view == 3 ? 28.f
                        : frame.view == 2 ? 0.f
                        : frame.view == 5 ? 0.f
                                          : preset.yaw;
        float elevation = close ? 34.f : frame.view == 5 ? 58.f : preset.pitch;
        float width = close                                ? 117.f
                      : frame.view == 5                    ? 316.f
                      : frame.view == 1 || frame.view == 3 ? preset.oblique
                                                           : preset.span;
        if (frame.view == 6) {
            elevation = 18;
            azimuth = 10;
            width = 65;
        }
        if (frame.view == 7 && close) {
            elevation = 22;
            azimuth = 6;
            width = 64;
        }
        if (frame.view == 8 && close) {
            elevation = 24;
            azimuth = 43;
            width = 57;
        }
        if (frame.view == 9)
            follow(room, actors, day, first, elapsed, center, azimuth, elevation, width);
        bool orbit = (frame.view & 0x80000000u) != 0;
        if (orbit) {
            int subject = (frame.view >> 29) & 3u;
            if (subject > 2 || !actors.person[subject].live)
                subject = 0;
            azimuth = clamp(float(frame.view & 1023) * .25f - 90.f, -76.f, 76.f);
            elevation = clamp(float((frame.view >> 10) & 511) * .25f, 15.f, 78.f);
            width = clamp(float((frame.view >> 19) & 1023), subject == 2 ? 34.f : 58.f, 375.f);
            V portrait = focus;
            if (subject)
                portrait = actors.world[3 + 16 * subject].pt({0, 0, subject == 2 ? 8.f : 26.f});
            else if (actors.person[0].live)
                portrait = lerp(focus, actors.world[3].pt({0, 0, 26}), smooth(118, 62, width));
            center = lerp(center, portrait, smooth(268, 112, width));
        }
        // Frame the actors in the space remaining above or below the text.
        int textRows = 0, balance = 0;
        for (int i = 0; i < 224; i++)
            if (frame.lines[i] == 16) {
                textRows++;
                balance += i < 112 ? 1 : -1;
            }
        if (textRows > 0 && textRows < 118) {
            V top = {-sinf(azimuth * deg) * sinf(elevation * deg),
                     cosf(azimuth * deg) * sinf(elevation * deg), cosf(elevation * deg)};
            center = center + top * (balance * width / 256.f * mix(.19f, .51f, smooth(239, 118, width)));
        }
        float blend = first ? 1.f : 1 - powf(orbit ? .74f : frame.view == 9 ? .91f : .84f, float(elapsed));
        float lens = frame.view == 9 && !first ? 1 - powf(.959f, float(elapsed)) : blend;
        target = lerp(target, center, blend);
        yaw = mix(yaw, azimuth, lens);
        pitch = mix(pitch, elevation, lens);
        size = mix(size, width, lens);
        c.camera(yaw, pitch, target, size);
    }
    void exterior(const PackFrame& frame, const Room& room, const GatoDuel& shot) {
        const auto& preset = room.camera;
        V h = shot.hero + V{0, 0, 20}, g = shot.robot + V{0, 0, 30};
        float a = -3.46f, p = 39.f, span = 248;
        V center = h;
        if (shot.duel) {
            float intro = (1 - smooth(36, 118, lengthV(shot.robot - shot.hero))) * (1 - shot.stance);
            float staging = smooth(.01f, .97f, shot.arena);
            float lean = shot.voice * .68f + .14f * shot.pace;
            a = mix(preset.yaw - 21.6f * intro, -55.4f - 7.f * shot.lunge + 5.f * lean, staging);
            p = mix(preset.pitch - intro * 9.66f, 16.8f + 3.4f * shot.voice - 3.2f * shot.lunge, staging);
            center = lerp(h, g, .39f + .18f * intro + .07f * staging + .12f * shot.voice);
            span = mix(preset.span - 72.f * intro,
                       162.f + .43f * (lengthV(g - h) - 50.f) - 8.41f * shot.lunge, staging);
            if (shot.battle) {
                center = lerp(center, h + V{0, 0, 7}, shot.cheer * .36f);
                span += 14.f * shot.cheer;
                p += 4.3f * shot.cheer;
            }
        } else {
            V fixed = mapPos(preset.x + shot.f.sx, preset.y + shot.f.sy, 11);
            float stairs = smooth(0, 28, shot.hero.z);
            float street = smooth(90, 24, shot.hero.x + 128);
            a = room.plaza() ? preset.yaw + 8 * stairs : mix(preset.yaw, 7.4f, street);
            p = room.plaza() ? preset.pitch : preset.pitch + stairs * 2.9f;
            span = preset.span + 8.f * stairs;
            center = lerp(h, fixed, .26f);
            center.z += 1.2f;
            center.y += 12.7f;
        }
        if (frame.view == 1 || frame.view == 3) {
            a = frame.view == 1 ? -35.f : 37.f;
            p = 33;
            span = preset.oblique;
        }
        if (frame.view == 2) {
            a = 0;
            p = 40.54f;
            span = 256;
            center = mapPos(preset.x + shot.f.sx, preset.y + shot.f.sy);
        }
        if (frame.view == 5) {
            a = 0;
            p = 58;
            span = 306;
        }
        if (frame.view == 4) {
            center = shot.duel ? lerp(h, g, .52f) : h;
            span = shot.duel ? 143.f : 141.f;
            p = 24;
            a = -49;
        }
        if (frame.view == 6) {
            center = h + V{0, 0, 5};
            span = 82;
            p = 18;
            a = shot.duel ? -73.f : -9.f;
        }
        if ((frame.view == 7 || frame.view == 8) && shot.duel) {
            center = g + V{0, 0, 5};
            span = frame.view == 7 ? 96.f : 118.f;
            p = 16;
            a = frame.view == 7 ? -12.f : 32.f;
        }
        bool orbit = (frame.view & 0x80000000u) != 0;
        if (orbit) {
            a = clamp(float(frame.view & 1023) * .25f - 90.f, -76.f, 76.f);
            p = clamp(float((frame.view >> 10) & 511) * .25f, 15.f, 78.f);
            span = clamp(float((frame.view >> 19) & 1023), 58.f, 375.f);
            unsigned subject = (frame.view >> 29) & 3;
            center = shot.duel ? lerp(lerp(h, g, .5f), subject ? g : h, smooth(160, 86, span)) : h;
        }
        // Put the actors in the visible rectangle between the two native
        // battle windows. The top message is temporary; avoid a jump cut.
        if (shot.rows && shot.rows < 142) {
            if (shot.duel && shot.battle && !orbit)
                span += 15 * shot.headroom;
            if (shot.duel && !shot.battle && shot.bottom > 54 && !orbit)
                span += 14;
            float title = shot.battle ? 24.f * shot.headroom : float(shot.top);
            float shift = (title - shot.bottom) * span / 551.f;
            center = center + upAxis(a, p) * shift;
        }
        float k = shot.first ? 1.f : 1 - powf(orbit ? .76f : shot.duel ? .88f : .78f, float(shot.dt));
        float lens = shot.first ? 1.f : 1 - powf(orbit ? .76f : shot.duel ? .917f : .84f, float(shot.dt));
        yaw = mix(yaw, a, lens);
        pitch = mix(pitch, p, lens);
        size = mix(size, span, lens);
        target = lerp(target, center, k);
        if (shot.duel && (frame.view == 0 || frame.view == 9)) {
            V up = upAxis(yaw, pitch);
            float margin = shot.battle ? mix(7.5f, 36.f, shot.headroom) : (shot.top > 12 ? 36.f : 7.5f);
            float maxZ =
                max(dot(up, shot.robot + V{0, 0, 68.7f}), dot(up, shot.hero + V{0, 0, 46.1f + shot.jump}));
            if (shot.cheer > .1f)
                maxZ = max(maxZ, dot(up, shot.tip) + 2.23f);
            float overshoot = maxZ - dot(up, target) - (112.f - margin) * size / 256.f;
            if (overshoot > 0)
                target = target + up * overshoot;
        }
    }
};
