#include "encounters.h"
#include "serpent.h"
namespace mq {
enum class PickupTile : uint16_t {
    Berry = 0x7f10,
    Crate = 0x7f00,
    Slate = 0x7f18,
    Rose = 0x7f20,
    Chest = 0x7f28
};
void SceneAssembler::set(const Game& game) {
    const auto& player = game.actors[0];
    if (game.stage == 1)
        indoor = smooth((player.x() - 704) * .035f) * smooth((1130 - player.x()) * .027f) *
                 smooth((player.y() - 461) * .019f);
    for (const Place& obj : bank.places) {
        M local = obj.local;
        float radius = obj.radius;
        if (int(obj.layer >> 4) != game.stage - 1)
            continue;
        int layer = obj.layer & 15;
        float speed = layer == 1 ? .5f : layer == 2 ? .24f : layer == 3 ? 1.12f : layer == 6 ? .12f : 1;
        local.p.x += (1 - speed) * (centerX - 128);
        local.p.z += (1 - speed) * (centerZ - (game.stage == 1 ? 64 : 576));
        if (fabsf(local.p.x - centerX) > 160 + radius ||
            fabsf(local.p.z - centerZ + local.p.y * dip) > 153 + radius)
            continue;
        Kind kind = layer == 3                               ? NearLeaves
                    : layer == 1 || layer == 2 || layer == 6 ? Mist
                    : layer == 4                             ? Inside
                                                             : Scenery;
        add(obj.mesh, local, kind, obj.tint);
    }
    for (int j = 0; j < Game::rows; ++j)
        for (int i = 0; i < Game::cols; ++i) {
            int px = (game.left + i) * 16 + 8, py = (game.top + j) * 16 + 8;
            if (abs(px - int(centerX)) > 151 || abs(py - game.cameraY - 112) > 135)
                continue;
            const int tile = game.map[j][i];
            M local = T(float(px), 0, 688.f - py);
            switch (static_cast<PickupTile>(tile)) {
            case PickupTile::Berry:
                add("Berry",
                    local * rz(sinf(frameNumber * .077f + px) * 9) * ry(sinf(frameNumber * .043f + py) * 5),
                    Treasure);
                break;
            case PickupTile::Crate:
                add("Crate", local, Treasure);
                break;
            case PickupTile::Slate:
                add("Slate", local, Treasure);
                break;
            case PickupTile::Rose:
                add("Rose", local, Treasure);
                break;
            case PickupTile::Chest:
                add("Chest", local * T(8, 0, -8), Treasure);
                break;
            }
        }
}

void SceneAssembler::cast(const Game& game, const PackFrame& frame) {
    auto& player = game.actors[0];
    for (int i = 1; i < Game::actorCount; ++i)
        resident(*this, game.actors[i], i);
    if (game.stage == 4)
        serpent(*this, game);
    if (game.stage == 1 && fabsf(centerX - 923) < 161)
        add("Pendulum", T(923, 26, 101) * ry(sinf(frameNumber * .066f) * 22), Inside);
    const auto poseIndex = player.pose();
    if (visibleHero(frame, game)) {
        M rig[bones];
        PoseSolver::solve(rig, {poseIndex, player.ticks(), player.look(), frameNumber});
        add("Mickey", T(float(player.x()), -2, 688.f - (player.y() + 17)), Player, white, rig, bones);
    }
}
} // namespace mq
