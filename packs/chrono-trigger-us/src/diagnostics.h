#pragma once
#include <m3d/debug.h>

// Same orthographic projection as SceneVS. Positions are reprojected from
// the observed SNES feet independently of the smoothed animation targets.
class Diagnostics {
    static constexpr unsigned hero = 0x39ffe9, companion = 0xffcd5c, enemy = 0xff607d, focus = 0xffffff;
    const SceneAssembler& scene;
    const Constants& c;
    const Room& room;
    int width, height;
    m3d::DebugCanvas canvas;

    Diagnostics(uint32_t* pixels, int w, int h, const SceneAssembler& scene)
        : scene(scene), c(scene.c), room(*c.descriptor), width(w), height(h), canvas(pixels, w, h) {}
    pair<int, int> project(V p) const {
        return {int(lroundf(width * .5f + (dot(c.side.xyz, p) - c.side.w) * width / c.span)),
                int(lroundf(height * .5f - (dot(c.up.xyz, p) - c.up.w) * width / c.span))};
    }
    void slot(V feet, unsigned id, unsigned color, float high = 36, float wide = 16) {
        auto [x, y] = project(feet);
        auto [headX, top] = project(feet + V{0, 0, high});
        int half = max(12, int(wide * .5f * width / c.span));
        canvas.box(x - half, top, 2 * half, max(4, y - top + 1), color);
        canvas.label(x - half, top - 22, id, color);
        canvas.cross(x, y, 8, color);
    }
    void partyMarkers(bool anchors) {
        for (const auto& member : scene.party.members) {
            if (!member.active())
                continue;
            const auto& field = scene.field;
            const bool battle = scene.combat == CombatSystem::State::GatoDuel;
            const int dx = room.outdoor() && !battle ? field.sx : 0;
            const int dy = room.outdoor() && !battle ? field.sy : 0;
            if (member.visible()) {
                V feet = Ground::world(room.id, float(member.x + dx), float(member.y + dy));
                if (anchors)
                    slot(feet, battle ? member.slot : member.fieldSlot, member.modeled() ? hero : companion);
                else if (!member.modeled()) {
                    auto [x, y] = project(feet);
                    canvas.label(x - 14, y - 32, member.id, companion);
                    canvas.cross(x, y, 5, companion);
                }
            } else if (!member.modeled())
                canvas.label(12 + member.slot * 32, 12, member.id, companion);
        }
    }
    void anchors() {
        if (!room.outdoor()) {
            for (unsigned i = 0; i < 3; ++i) {
                const auto& pose = scene.actors.source.at[i];
                if (pose.present)
                    slot(mapPos(pose.x, pose.y), i, i ? companion : hero, i == 2 ? 14.f : 36.f);
            }
        } else if (room.arena()) {
            auto& sample = scene.field;
            bool fighting = scene.combat == CombatSystem::State::GatoDuel;
            const auto& robot = sample.fighter[3];
            const auto& field = sample.field[8];
            V p = fighting ? mapPos(robot.x, robot.y)
                           : mapPos(float(field.x + sample.sx), float(field.y + sample.sy));
            slot(p, fighting ? 3 : 8, enemy, 69, 48);
        } else {
            for (const auto& person : scene.crowd.people) {
                auto& a = scene.field.field[person.rest.slot];
                if (person.seen && a.x >= 0 && a.x < 256 && a.y >= 0 && a.y < 224)
                    slot(Ground::world(room.id, float(a.x + scene.field.sx), float(a.y + scene.field.sy)),
                         person.rest.slot, companion);
            }
        }
        canvas.cross(width / 2, height / 2, 17, focus);
        canvas.box(width / 2 - 19, height / 2 - 19, 39, 39, focus);
    }
    void pivot(V point, unsigned color) {
        if (point.z < -400)
            return;
        auto [x, y] = project(point);
        canvas.cross(x, y, 4, color);
    }
    void joints() {
        const auto& actor = scene.actors;
        for (unsigned i = 1; i < 64; i++) {
            if (room.outdoor() ? (i > 18 && (i < 59 || i > 61)) : (i > 46 && i < 59))
                continue;
            const auto& pin = room.outdoor() && (i == 17 || i == 18) ? scene.show.pins[i] : actor.pivot[i];
            pivot(actor.world[i].pt(pin.pos), i <= 18 || i >= 59 ? hero : companion);
        }
        if (room.arena())
            for (unsigned j = 20; j <= 37; j++)
                pivot(scene.show.mech[j].pt(scene.show.pins[j].pos), enemy);
        if (room.visitors) {
            const auto base = c.instances.front().joints.base;
            for (const auto& visitor : scene.crowd.people) {
                const auto& rest = visitor.rest;
                if (!visitor.seen)
                    continue;
                auto mark = [&](unsigned joint, V local) {
                    const auto& basis = c.joints.data()[base + joint];
                    pivot(basis.point(rest.home + local * rest.scale), companion);
                };
                mark(rest.bone, {});
                const unsigned head = 64 + 6 * ((rest.bone - 20) / 3);
                if (room.bell() && rest.slot == 13) {
                    mark(head, {0, -1.9f, 6.15f});
                    mark(head + 1, {0, 5, 5});
                    continue;
                }
                mark(head, {0, 0, 24.8f});
                mark(head + 1, {0, 0, 29.45f});
                for (int i = 0; i < 2; i++) {
                    float side = i ? 1.f : -1.f;
                    mark(head + 2 + i, {side * 5.42f, 0, 21.28f});
                    mark(head + 4 + i, {side * 7.22f, -.26f, 16.4f});
                    mark(rest.bone + 1 + i, {3.f * side, 0, 13.f});
                }
            }
            for (const auto& prop : scene.crowd.festival.props)
                pivot(c.joints.data()[base + prop.p.id].point(prop.p.home), focus);
        }
    }

  public:
    static void draw(uint32_t* pixels, int w, int h, const SceneAssembler& scene, m3d::DebugView view) {
        Diagnostics overlay(pixels, w, h, scene);
        const bool anchors = view == m3d::DebugView::Anchors;
        if (anchors)
            overlay.anchors();
        if (view == m3d::DebugView::Joints)
            overlay.joints();
        if (scene.party.incomplete || (anchors && overlay.room.outdoor()))
            overlay.partyMarkers(anchors);
    }
};
