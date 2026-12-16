#pragma once
#include "gpu.h"
#include "animation.h"
#include "duel.h"
#include "camera.h"
#include "effects.h"

// Keep the old constant-folded lamp amplitudes when presets are loaded
// dynamically. A final power multiplier would change the last color bit.
#pragma float_control(precise, on, push)
inline float flamePower(float power, float low, float mid, float high) {
    return (high * (.023f * power) + mid * (.045f * power)) + (low * (.059f * power) + power);
}
#pragma float_control(pop)
struct SceneAssembler {
    Constants c{};
    PoseSolver actors;
    CameraDirector camera;
    GatoDuel show;
    Visitors crowd;
    PartySystem party;
    FairFrame field{};
    CombatSystem::State combat{};
    uint32_t last = 0, level = 0;
    float day = 1;

    bool read(const PackFrame& frame) {
        const auto& room = RoomRegistry::get(frame.room);
        if (room.outdoor() && !field.read(frame))
            return false;
        combat = CombatSystem::detect(room, field);
        party.track(frame, room, room.outdoor() ? &field : nullptr, combat == CombatSystem::State::GatoDuel);
        return true;
    }
    void exterior(const PackFrame& frame, const Room& room, bool first, int elapsed) {
        show.take(frame, room, field, combat, first, elapsed);
        day = c.day = 1;
        c.age = show.n / 60.f;
        const auto stage = c.current;
        const auto leader = c.instance("crono", CT_HERO | CT_LIVING);
        if (room.arena()) {
            c.current = c.instance("gato", CT_LIVING);
            show.gato(c);
        } else
            c.contact(1, hide().p, 57);
        c.current = leader;
        show.crono(actors, frame, c);
        c.current = stage;
        if (room.visitors)
            crowd.pose(c, field, frame.room, elapsed, first, show.hero);
        camera.exterior(frame, room, show);
        c.camera(camera.yaw, camera.pitch, camera.target, camera.size);
        c.sun.w = max(300.f, camera.size * 1.61f);
        static const bool focus = m3d::Environment::integer("M3D_DOF", 1) != 0;
        c.lightU.w = focus ? 1.f : 0.f;
        c.lamps[0] = {show.robot, show.lights};
        c.lamps[1] = {show.hero, show.incoming};
        c.lamps[2] = {show.hit, show.glow};
        c.lamps[3] = {camera.target, show.stance};
    }
    void interior(const PackFrame& frame, const Room& room, bool first, int elapsed) {
        day = clamp(first ? (frame.closed ? 0.f : 1.f) : day + (frame.closed ? -.052f : .052f) * elapsed, 0.f,
                    1.f);
        c.age = frame.number / 60.f;
        c.day = day;
        const float flame =
            flamePower(room.lamps[1].power, sinf(c.age * 4.53f), sinf(c.age * 7.61f), sinf(c.age * 13.62f));
        for (unsigned i = 0; i < 4; i++) {
            const auto& lamp = room.lamps[i];
            const float power = i == 0 ? day * lamp.power : i == 1 ? flame : lamp.power;
            c.lamps[i] = {mapPos(lamp.x, lamp.y, lamp.z), power};
        }
        for (int i = 0; i < 2; i++) {
            V hinge = mapPos(i ? 158.47f : 113.53f, 76, 54);
            c.put(47 + i, day < .31f
                              ? hide()
                              : joint(hinge, {0, (i ? 1 : -1) * .44f * sinf(c.age * 1.87f + i * .6f), 0}));
            c.put(49 + i, day > .97f ? hide() : joint(hinge, {}, {}, {1 - .95f * day, 1, 1}));
        }
        auto stage = c.current;
        c.current = c.instance("actors");
        V focus = actors.animate(c, frame, first, elapsed);
        c.current = stage;
        c.quilt = actors.person[0].bed * (1 + .037f * sinf(c.age * 2.57f));
        c.put(51, transform({c.quilt, 0, 0}));
        V clock = mapPos(room.clock.x, room.clock.y, room.clock.z);
        c.put(52, joint(clock, {0, 16.8f * sinf(c.age * 4.31f), 0}));
        c.put(53, joint(clock, {0, fmodf(c.age / 10, 360.f), 0}));
        c.put(54, joint(clock, {0, fmodf(c.age / 120, 360.f), 0}));
        c.put(55, joint(clock, {0, 6.f * float((frame.number / 60) % 60), 0}));
        for (int i = 0; i < 3; i++) {
            auto& actor = actors.person[i];
            c.contact(i, actor.live ? actor.point : hide().p, 56 + i);
        }
        camera.home(frame, actors, c, day, first, elapsed, focus);
    }
    void step(const PackFrame& frame) {
        const auto& room = RoomRegistry::get(frame.room);
        bool first = !last || level != frame.room || frame.number < last || frame.number > last + 14;
        int elapsed = first ? 1 : clamp(int(frame.number - last), 1, 8);
        c.begin(room);
        if (room.outdoor())
            exterior(frame, room, first, elapsed);
        else
            interior(frame, room, first, elapsed);
        last = frame.number;
        level = frame.room;
    }
};

#include "diagnostics.h"
struct FrameComposer : SceneAssembler {
    static constexpr int width = 1024, height = 896;
    const int samples = clamp(m3d::Environment::integer("M3D_SS", 2), 1, 2);
    m3d::Telemetry* log = telemetry();
    using Clock = m3d::Performance::Clock;
    const m3d::DebugView debug = m3d::debugView();
    m3d::Reloadable<Graphics> resources{width, height, samples, debug, log != nullptr};
    Flourish overlay;

    uint32_t* draw(const PackFrame& frame, const uint32_t* native) {
        const auto& room = RoomRegistry::get(frame.room);
        m3d::Performance perf;
        auto start = log ? Clock::now() : m3d::Performance::Time{};
        if (!read(frame)) {
            if (log)
                log->state(PartySystem::snapshot(frame), "InvalidSample");
            last = 0;
            return nullptr;
        }
        if (log && party.incomplete)
            party.report(*log);
        if (!party.supportedLeader()) {
            if (log)
                log->state(party.context, "UnsupportedParty");
            last = 0;
            return nullptr;
        }
        if (combat == CombatSystem::State::UnknownFormation) {
            if (log) {
                log->discover(party.context, "formation", field.formation);
                log->state(party.context, "UnknownFormation");
            }
            last = 0;
            return nullptr;
        }
        int intensity = 0;
        for (auto x : frame.lines)
            if (x < 16)
                intensity = max(intensity, int(x));
        // For two frames at the curtain reveal, the game momentarily shows
        // only one BG. That is still the bedroom, not a full-screen menu.
        bool reveal = false;
        if (!intensity && room.bedroom() && !frame.closed &&
            count(begin(frame.lines), end(frame.lines), 16) >= 210) {
            actors.source.sample(frame);
            auto& seen = actors.source;
            reveal = seen.duvet && seen.at[0].present && seen.at[0].x > 155 && seen.at[1].id == 10;
            if (reveal)
                intensity = 15;
        }
        if (!intensity) {
            if (log)
                log->state(party.context, "ScreenDark");
            return nullptr;
        }
        step(frame);
        if (log) {
            perf.pose = m3d::Performance::elapsed(start);
            if (party.incomplete)
                log->state(party.context, "UnsupportedParty", "3d_slot_marker");
            else
                log->state(party.context);
            if (combat == CombatSystem::State::GatoDuel && !RoomRegistry::knownPose(field.pose))
                log->discover(party.context, "pose_id", field.pose);
            if (!room.outdoor() && actors.source.at[0].present && actors.source.at[0].id < 0)
                log->discover(party.context, "pose_id", Watch::heroDrawing(frame));
        }
        if (room.outdoor())
            overlay.paint(show, c);
        resources.refresh(
            [this] {
                auto candidate = make_unique<Graphics>(width, height, samples, debug, log != nullptr);
                candidate->prepareAll();
                return candidate;
            },
            log, [](Graphics& graphics, const m3d::AssetChanges& files) {
                return graphics.stageMeshes(files);
            });
        if (log)
            perf.scene = m3d::Performance::elapsed(start) - perf.pose;
        auto& gpu = resources.get();
        gpu.draw(c, room.outdoor() ? &overlay : nullptr, log ? &perf : nullptr);
        const bool shift = room.outdoor() && frame.lines[210] == 16 && frame.lines[209] == 16 &&
                           show.bottom > 16 && !show.battle && show.rows < 120;
        for (int y = 0; y < 224; y++) {
            int sourceY = shift && y > 105 ? y - 13 : y;
            int value = reveal ? 15 : frame.lines[sourceY];
            // The SNES leaves the last 13 lines blank for DMA. Continue the
            // diorama there while retaining the source brightness during fades.
            if (y >= 211 && !value)
                value = intensity;
            auto row = gpu.pixels() + 4 * y * width;
            if (value == 16) {
                for (int x = 0; x < 256; x++)
                    fill_n(row + x * 4, 4, 0xff000000 | native[sourceY * 256 + x]);
                for (int j = 1; j < 4; j++)
                    memcpy(row + j * width, row, width * 4);
            } else if (value == 0)
                fill_n(row, width * 4, 0xff000000);
            else if (value < 15) {
                uint32_t k = uint32_t(value * 256 / 15);
                for (int j = 0; j < width * 4; j++) {
                    uint32_t pix = row[j];
                    row[j] = 0xff000000 | ((((pix & 0xff00ff) * k) >> 8) & 0xff00ff) |
                             ((((pix & 0xff00) * k) >> 8) & 0xff00);
                }
            }
        }
        if (debug == m3d::DebugView::Anchors || debug == m3d::DebugView::Joints || party.incomplete)
            Diagnostics::draw(gpu.pixels(), width, height, *this, debug);
        if (log) {
            perf.render = m3d::Performance::elapsed(start);
            log->measure(frame.number, perf);
        }
        return gpu.pixels();
    }
};
