#pragma once
#include "combat.h"
#include "crowd.h"
#include "battle_hud.h"
// Local animation clocks advance by emulated frames. All state changes are
// observations of CT's two actor lists, action scripts and displayed sprites.
inline float lengthV(V d) {
    return sqrtf(dot(d, d));
}
inline Mat basis(V axis, V guide) {
    V z = unit(axis), x = unit(cross(guide, z));
    if (dot(x, x) < .1f)
        x = unit(cross(V{1, 0, 0}, z));
    return {x, cross(z, x), z, {}};
}
inline Mat invR(const Mat& m) {
    return {{m.x.x, m.y.x, m.z.x}, {m.x.y, m.y.y, m.z.y}, {m.x.z, m.y.z, m.z.z}, {}};
}
inline Mat pointPart(V pivot, V oldAxis, V to, V axis, V guide = {0, -1, 0}, V normal = {0, -1, 0}) {
    Mat r = basis(axis, normal) * invR(basis(oldAxis, guide));
    r.p = to - r.dir(pivot);
    return r;
}
inline float pulse(float t, float a, float b, float c, float d) {
    return smooth(a, b, t) * (1 - smooth(c, d, t));
}
inline float approach(float v, float t, float speed, int elapsed) {
    return mix(v, t, 1 - powf(1.f - speed, float(elapsed)));
}
inline V ground(V p, float h) {
    p.y -= h * (.76f / .65f);
    p.z += h;
    return p;
}
inline float heading(V d) {
    return atan2f(d.x, -d.y) / deg;
}
inline V upAxis(float yaw, float pitch) {
    return {-sinf(yaw * deg) * sinf(pitch * deg), cosf(yaw * deg) * sinf(pitch * deg), cosf(pitch * deg)};
}
// Keep the two divisions of the original non-inlined timing pulse.
// Replacing either by a reciprocal multiply accumulates error in lagHit.
#pragma float_control(precise, on, push)
inline float recoilEnvelope(float time) {
    const float attack = smooth(-.69f, 2.45f, time);
    const float release = 1.f - smooth(3.9f, 14.f, time);
    return attack * release;
}
#pragma float_control(pop)
struct Cue {
    float time = 1000;
    bool on = false;
    bool tick(bool active, int dt) {
        bool start = active && !on;
        time = start ? 0.f : min(2000.f, time + dt);
        on = active;
        return start;
    }
};
#include "support.h"
struct GatoDuel : BattleHud {
    Footwork footwork;
    float lagWind = 0, lagDrive = 0, lagHit = 0, lagArc = 0;
    FairFrame f{};
    Pin pins[64]{};
    Mat mech[64]{};
    V hero{}, robot{}, hit{}, blow{}, tip{}, hilt{}, leftHand{}, chin{};
    V before{}, robotBefore{}, soles[4]{};
    float flourish = 0, drive = 0, landing = 0;
    float front = 0, stance = 0, breath = 0, pace = 0, step = 0, raise = 0, voice = 0, look = 0, shout = 0;
    float predicted = 54, retreat = 0, hop = 0, contactBlend = 0, headroom = 0;
    float hurt = 0, incoming = 0, hitTime = 1000, cutTime = 1000, wince = 1000, highCut = 0, sweepTime = 1000;
    float wind = 0, arc = 0, back = 0, lunge = 0, jump = 0, punch = 0, lid = 0, glow = 0;
    float fall = 0, slump = 0, cheer = 0, arena = 0, lights = 0, spin = 0, dash = 0, crescendo = 0;
    int dt = 1, n = 0, slashes = 0;
    bool battle = false, duel = false, first = true, critical = false, counter = false;
    bool loaded = false;
    Cue attack, flurry, piston, recital, voiceStart, prize, fallen, impact, effect;
    void rig() {
        if (loaded)
            return;
        auto data = readAsset("stage.bin");
        require(data.size() == sizeof(pins), "Stage pivots");
        memcpy(pins, data.data(), sizeof(pins));
        for (int i = 0; i < 64; i++)
            require(pins[i].parent < 64, "Stage joint");
        loaded = true;
    }
    void take(const PackFrame& frame, const Room& room, const FairFrame& sample, CombatSystem::State state,
              bool reset, int delta) {
        first = reset;
        dt = delta;
        n = frame.number;
        if (reset) {
            auto keep = loaded;
            GatoDuel start{};
            if (keep) {
                memcpy(start.pins, pins, sizeof(pins));
                start.loaded = true;
            }
            *this = start;
            dt = delta;
            n = frame.number;
        }
        rig();
        f = sample;
        duel = room.arena();
        battle = state == CombatSystem::State::GatoDuel;
        observe(frame, f);
        float time = n / 60.f;
        breath = sinf(time * 2.66f);
        pace = sinf(time * 5.31f);
        auto follow = [&](float& value, float dest, float coeff) {
            value = first ? dest : approach(value, dest, coeff, dt);
        };
        auto& c = f.fighter[0];
        auto& g = f.fighter[3];
        auto& a = f.field[room.heroSlot];
        auto& b = f.field[8];
        before = hero;
        robotBefore = robot;
        hero = mapPos(float(a.x + f.sx), float(a.y + f.sy));
        robot = mapPos(float(b.x + f.sx), float(b.y + f.sy));
        if (battle) {
            hero = mapPos(c.x, c.y);
            robot = mapPos(g.x, g.y);
        }
        if (!duel)
            robot = {0, 0, -900};
        if (first) {
            before = hero;
            robotBefore = robot;
        }
        if (!duel)
            return;
        // Direct page contains the current battle animation script. Sprite
        // palette changes identify the exact contact, including each critical.
        // A command can stay latched through a second ATB turn. $94 and
        // $45 indicate that the turn has actually started (or resumed).
        bool normal = battle && f.command == 0x93ee && (f.effect == 64 || f.phase == 255);
        if (attack.tick(normal, dt)) {
            critical = false;
            flourish = 0;
            slashes = 0;
            cutTime = 1000;
            float range = lengthV(hero - robot);
            predicted = 43.f + 10.f * smooth(42, 60, range);
        }
        if (normal && f.script == 0xce04)
            critical = true;
        // The critical flag arrives partway through the backswing.
        // Blend in the alternate wrist and leg pose instead of snapping.
        follow(flourish, critical ? 1.f : 0.f, .285f);
        if (impact.tick(battle && robotHit, dt)) {
            ++slashes;
            hitTime = 0;
            cutTime = 0;
        } else {
            hitTime += dt;
            cutTime += dt;
        }
        if (effect.tick(battle && playerHit, dt))
            wince = 0;
        else
            wince += dt;
        // The counter's script starts before the glove animation, and its
        // seventh connection outlasts that animation. Watch each flash.
        bool combo = battle && f.script == 0xcd7b;
        bool begin = flurry.tick(combo, dt);
        if (begin) {
            counter = true;
            if (first && !playerHit && f.animation != 7)
                flurry.time = 200;
        }
        if (piston.tick(battle && f.animation == 7, dt)) {
            counter = combo;
            if (combo && flurry.time >= 120)
                flurry.time = 4;
        }
        recital.tick(battle && f.animation == 6, dt);
        bool song = duel && !battle && b.action == 6;
        voiceStart.tick(song, dt);
        prize.tick(battle && g.hp == 0, dt);
        // The game already restores 1 HP while Crono's knockdown is
        // still on screen. Look for that actual drawing across the handoff.
        bool down = false;
        if (duel && !battle && f.fieldHp <= 1) {
            uint32_t hash = 2166136261u;
            for (int i = 256; i < 512; ++i)
                hash = (hash ^ frame.tiles[i]) * 16777619u;
            down = hash == 0xb1e69d96u;
        }
        fallen.tick((battle && c.hp == 0) || down, dt);
        follow(slump, prize.on ? 1.f : 0.f, .105f);
        follow(fall, fallen.on ? 1.f : 0.f, .086f);
        follow(cheer, prize.on ? smooth(5, 32, prize.time) : 0.f, .144f);
        follow(stance, battle || down ? 1.f : 0.f, .13f);
        follow(arena, battle || down || song ? 1.f : 0.f, .065f);
        follow(lights, recital.on ? 1.f : 0.f, .085f);
        follow(voice, song || recital.on ? 1.f : 0.f, .129f);
        float t = attack.time;
        bool second = critical && slashes == 1 && normal;
        float p = slashes ? cutTime : min(-1.4f, t - predicted);
        if (!normal && cutTime > 47)
            p = 1000;
        wind = pulse(p, -45, -15, -8, 1);
        arc = pulse(p, -8, 1, 5, second ? 19.f : 27.f);
        back = pulse(p, -10, 4, 11, second ? 23.f : 34.f);
        contactBlend = pulse(p, -7, -.38f, .58f, 7);
        sweepTime = p;
        if (second) {
            // Recover from the first cut before raising the arm for the
            // return stroke. The second contact is observed independently.
            float ret = min(-1.4f, cutTime - 43);
            if (cutTime > 24)
                sweepTime = ret;
            wind += pulse(ret, -34, -18, -8, 1);
            arc += pulse(ret, -8, 1, 6, 27);
            back += pulse(ret, -10, 4, 12, 34);
            contactBlend += pulse(ret, -7, -.38f, .58f, 7);
        }
        float until = predicted + (critical ? 43.f : 0.f);
        lunge = normal ? pulse(t, 9, 33, until + 14, until + 35) : 0.f;
        jump = normal ? mix(3.3f, 7.4f, flourish) * pulse(t, 18, predicted - 9, predicted - 5, predicted + 11)
                      : 0.f;
        hop = normal ? pulse(t, until + 15, until + 30, until + 34, until + 46) : 0.f;
        jump += hop * (critical ? 2.67f : 1.23f);
        drive = normal ? pulse(t, 11, 24, predicted - 12, predicted + 1) : 0;
        landing = normal ? pulse(t, predicted + 5, predicted + 12, predicted + 14, predicted + 22) : 0;
        hurt = pulse(hitTime, -.74f, 3.26f, 5, 23) * (.83f + .17f * cosf((hitTime - 3) * .46f));
        glow = 1 - smooth(1, 7.4f, hitTime);
        incoming = recoilEnvelope(wince) * (.74f + .26f * cosf((wince - 2) * .43f));
        follow(lagWind, wind, .19f);
        follow(lagDrive, drive - hop, .19f);
        follow(lagHit, incoming, .18f);
        follow(lagArc, arc, .21f);
        float d = counter ? flurry.time : piston.time;
        if (counter) {
            float delay = clamp(wince, 0.f, 16.f);
            // A short overshoot, full recoil and a second wind-up. The
            // flash edge resets the phase even if the renderer lost frames.
            float beat = 1.f - .74f * pulse(delay, 1, 8, 9, 15);
            if (wince < 1.5f)
                d = max(d, 2.f);
            punch = pulse(d, 0, 2, 101, 111) * beat;
            lid = pulse(d, -.5f, 2, 109, 118);
            if (!flurry.on)
                punch = lid = 0;
        } else {
            punch = pulse(d, 14, 26, 30, 44);
            lid = pulse(d, 0, 9, 42, 51);
            if (!battle)
                punch = lid = 0;
        }
        float emote = duel && (!battle && b.action == 3) ? 1.f : 0.f;
        float expose = (lid > .03f || fallen.on) ? 1.f : emote;
        follow(raise, expose, .208f);
        float stride = lengthV(robot - robotBefore);
        step += min(stride, .67f * dt) * .29f;
        float want = duel && stride > .3f && stride < 9.f ? 1.f : 0.f;
        follow(retreat, duel && !battle && b.facing == 0 && b.action == 1 ? 1.f : 0.f, .163f);
        dash = first ? 0.f : clamp(dash + dt * (want ? .25f : -.049f), 0.f, 1.f);
        float targetAngle = 0;
        float guard = mix(35.4f, 59.7f, smooth(.09f, .92f, stance));
        if (battle) {
            V gap = hero - robot;
            float dist = lengthV(gap);
            V dir = dist < 1 ? V{0, -1, 0} : unit(gap);
            // The original sprites can overlap. Reserve the actual depth of
            // the rounded cover and room for the guard. During the first
            // critical stroke the right arm reaches higher and further out.
            highCut = flourish * (slashes == 0 ? 1.f : slashes == 1 ? 1 - smooth(5, 32, hitTime) : 0.f);
            float clear = mix(mix(guard, mix(52.52f, 58.48f, highCut), lunge), 57.3f, cheer);
            if (dist < clear)
                hero = robot + dir * clear;
            targetAngle = heading(dir) * .7f - 16.f;
        }
        if (duel && !battle) {
            V gap = hero - robot;
            // Keep his landing position while the game hands a knockout
            // back to the field script. Release it as he gets up.
            float clear = mix(guard, 57.3f, cheer);
            if (lengthV(gap) < clear && lengthV(gap) > 2)
                hero = robot + unit(gap) * clear;
            if (lengthV(gap) < 86)
                targetAngle = clamp(heading(gap), -32.f, 32.f) * .47f;
            targetAngle = mix(targetAngle, -171.f, retreat);
        }
        // Reserve room for native result windows during the recovery
        // from an out-of-range attack, and across both reward screens.
        bool report = attack.on && slashes && hitTime > 7 && lengthV(robot - hero) > 64;
        follow(headroom, battle && (top >= 15 || prize.on || report) ? 1.f : 0.f,
               top >= 15            ? .17f
               : report || prize.on ? .097f
                                    : .032f);
        if (voice > .1f)
            targetAngle = mix(targetAngle, -24.f + 8 * pace, voice);
        if (punch > .04f)
            targetAngle = mix(targetAngle, heading(hero - robot), punch);
        follow(front, targetAngle, .148f);
        follow(look, duel ? clamp(heading(hero - robot) - front, -28.f, 28.f) * (1 - retreat) : 0.f, .23f);
        shout = voice * sat(.55f + .41f * sinf(time * 19) + .24f * sinf(time * 30.7f));
    }

    static Mat reach(Mat m, V anchor, V from, V to, V offset = {});
    V settleWrist(PoseSolver& actor, V hand, V target);
    void crono(PoseSolver& actor, const PackFrame& frame, Constants& c);
    Mat& bone(int index, V rot = {}, V delta = {}, V scale = {1, 1, 1});
    void arm(int i);
    void gato(Constants& c);
};
#include "crono_combat.h"
#include "gato_rig.h"
