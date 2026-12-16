#pragma once
#include <m3d/plugin.h>
#include "pose.h"
#include <cstring>
namespace mq {
// The US Rev 1 game writes its actor list, BG3 text and an expanded map
// into work RAM. Copy only what the renderer needs for one visible field.
// No mutable emulator pointers or animation history survive the callback.
inline int word(const uint8_t* bytes) {
    return bytes[0] + 256 * bytes[1];
}
enum class ActorType : uint8_t {
    Crate = 0x10,
    Wisp = 0x14,
    LooseScale = 0x17,
    Fruit = 0x22,
    Ducat = 0x27,
    Heart = 0x28,
    PickupSpark = 0x29,
    Tomato = 0x32,
    Burst = 0x33,
    Tumblebug = 0x35,
    Springer = 0x37,
    HighSplash = 0x38,
    Guard = 0x3e,
    Magician = 0x40,
    Spark = 0x41,
    Otter = 0x45,
    Bobbin = 0x46,
    Scale = 0x47,
    Serpent = 0x48,
    Splash = 0x4a,
    Nightwing = 0x4c,
    Pip = 0x4d,
    Door = 0x4e,
    StaticCrate = 0x51,
    Puff = 0x52,
    Dozer = 0x55,
    HudOccluder = 0x59,
    Stars = 0x5a,
    Bumble = 0x5b,
    Sycamore = 0x61,
    Bubbles = 0x9e,
    SparkCluster = 0xb0
};
struct Actor {
    enum Field : size_t {
        State = 0,
        Type = 6,
        Segment = 7,
        DisplayFlags = 8,
        PositionX = 12,
        PositionY = 15,
        Facing = 0x15,
        PoseTicks = 0x26,
        PoseId = 0x27,
        ActionId = 0x2d,
        PreviousLink = 0x38,
        NextLink = 0x3a,
        Layer = 0x45,
        Stride = 0x50
    };
    uint8_t raw[Stride];
    bool alive() const {
        return raw[State] == 1;
    }
    int type() const {
        return raw[Type];
    }
    ActorType kind() const {
        return static_cast<ActorType>(type());
    }
    bool visible() const {
        return alive() && (raw[DisplayFlags] & 8);
    }
    bool flashing() const {
        return raw[DisplayFlags] & 16;
    }
    int x() const {
        return int16_t(word(raw + PositionX));
    }
    int y() const {
        return int16_t(word(raw + PositionY));
    }
    // Facing is separate from the motion angle (especially in water).
    int look() const {
        return raw[Facing] & 1 ? -1 : 1;
    }
    int ticks() const {
        return raw[PoseTicks];
    }
    int pose() const {
        return raw[PoseId];
    }
    int action() const {
        return raw[ActionId];
    }
};
struct Game {
    uint32_t stamp;
    uint16_t cameraX, cameraY;
    uint8_t light, stage;
    uint16_t text[32][32];
    static constexpr int actorCount = 25;
    Actor actors[actorCount];
    static constexpr int cols = 24, rows = 20;
    int16_t left, top;
    uint16_t map[rows][cols];
    int letter(int x, int y) const {
        return text[y][x] & 1023;
    }
    int block(int x, int y) const {
        x = (x >> 4) - left;
        y = (y >> 4) - top;
        return x >= 0 && x < cols && y >= 0 && y < rows ? map[y][x] : 0;
    }
};
static_assert(sizeof(Game) <= 8192);
// IdentifyScene runs at scanline 0, SampleScene normally at VBlank. During
// the intervening game update the player slot can read 0x08 or 0x8c and
// scroll can overshoot the map. Neither value identifies a scene. Match
// the loaded map's dimensions and first three page offsets at both points.
constexpr uint32_t signature = 0x4d515403;
class MemoryReader {
  public:
    static constexpr size_t actorTable = 0x490, cameraX = 0x1af1, cameraY = 0x1af5;
    static constexpr size_t chapter = 0x1ae5, lastColumn = 0x1d83, lastRow = 0x1d85;
    static constexpr size_t pages = 0x1fc22, blocks = 0x10000, brightness = 0x305, hud = 0xd800;
    static constexpr size_t snapshotOffset = 8192;
    static bool accepts(const m3d::VideoFrame& input) {
        uint32_t tag = 0;
        std::memcpy(&tag, input.snapshot.tiles + snapshotOffset, sizeof(tag));
        return input.snapshot.room == 1 && tag == signature;
    }
    static SceneSelection identify(const uint16_t*, const uint8_t* ram, bool world) {
        if (world && treetops(ram))
            return {1, false, true};
        return {};
    }
    static void scroll(PackFrame&, int, int) {}
    static int treetops(const uint8_t* ram) {
        if (!ram || ram[chapter] != 0x48)
            return 0;
        auto map = [ram](int width, int height, int first, int second, int third) {
            return ram[lastColumn] == width - 1 && ram[lastRow] == height - 1 &&
                   word(ram + pages) == 512 * first && word(ram + pages + 2) == 512 * second &&
                   word(ram + pages + 4) == 512 * third;
        };
        if (map(15, 3, 0, 32, 33))
            return 1;
        if (map(14, 9, 37, 38, 35))
            return 2;
        if (map(15, 1, 21, 1, 2))
            return 3;
        if (map(3, 1, 16, 17, 17))
            return 4;
        return 0;
    }
    static void sample(PackFrame& frame, const uint8_t* ram) {
        Game game{};
        game.stage = uint8_t(treetops(ram));
        if (game.stage) {
            game.stamp = signature;
            // A state load or a return from native mode can seed a snapshot
            // at scanline 0. Limit the viewport, never switch renderers for it.
            game.cameraX = uint16_t(std::clamp(int(int16_t(word(ram + cameraX))), 0, ram[lastColumn] * 256));
            game.cameraY =
                uint16_t(std::clamp(int(int16_t(word(ram + cameraY))), 0, ram[lastRow] * 256 + 32));
            game.light = (ram[brightness] & 128) ? 0 : ram[brightness] & 15;
            memcpy(game.actors, ram + actorTable, sizeof(game.actors));
            memcpy(game.text, ram + hud, sizeof(game.text));
            game.left = (game.cameraX >> 4) - 4;
            game.top = (game.cameraY >> 4) - 3;
            // The cartridge shares pages across empty parts of the sky. The page
            // directory stores byte offsets, each for 16 x 16 mutable metatiles.
            for (int j = 0; j < Game::rows; ++j)
                for (int i = 0; i < Game::cols; ++i) {
                    int x = game.left + i, y = game.top + j;
                    if (x < 0 || y < 0 || x / 16 > ram[lastColumn] || y / 16 > ram[lastRow])
                        continue;
                    int page = word(ram + pages + 2 * (x / 16) + 32 * (y / 16));
                    if (page < 0x6000 && !(page & 511))
                        game.map[j][i] = uint16_t(word(ram + blocks + page + 2 * ((y & 15) * 16 + (x & 15))));
                }
            frame.heroX = uint8_t(game.actors[0].x() - game.cameraX);
            frame.heroY = uint8_t(game.actors[0].y() - game.cameraY);
            frame.heroMotion = PackFrame::HeroValid | (game.actors[0].look() > 0 ? 3 : 2);
        }
        memcpy(frame.tiles + snapshotOffset, &game, sizeof(game));
    }
};
inline int treetops(const uint8_t* ram) {
    return MemoryReader::treetops(ram);
}
inline void snapshot(PackFrame& frame, const uint8_t* ram) {
    MemoryReader::sample(frame, ram);
}
inline bool visibleHero(const PackFrame& frame, const Game& game) {
    auto& hero = game.actors[0];
    int px = hero.x() - game.cameraX, py = hero.y() - game.cameraY;
    for (int i = 0; i < 128; ++i) {
        const uint8_t* sprite = frame.oam + 4 * i;
        if (sprite[2] >= 32 || (sprite[3] & 1) || sprite[1] == 225)
            continue;
        int x = sprite[0] - ((frame.oam[512 + (i >> 2)] >> ((i & 3) * 2)) & 1) * 256;
        int y = sprite[1] >= 240 ? sprite[1] - 256 : sprite[1];
        if (abs(x - px) < 37 && abs(y - py) < 40)
            return true;
    }
    return false;
}
} // namespace mq
