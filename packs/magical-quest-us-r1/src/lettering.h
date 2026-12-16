#pragma once
#include "scene.h"

namespace mq {
struct Quad {
    float x, y, w, h, u, v, du, dv;
    V tint;
    float alpha;
};
struct Storybook {
    struct Glyph {
        uint16_t x, y, w, h;
    };
    Glyph glyph[256]{};
    uint32_t width{}, height{};
    static constexpr size_t capacity = 1024;
    std::vector<Quad> layer;
    void load(std::filesystem::path path, std::vector<uint32_t>& rgba) {
        std::ifstream in(path, std::ios::binary);
        char tag[8] = {};
        in.read(tag, 8);
        in.read((char*)&width, 4);
        in.read((char*)&height, 4);
        if (!in || memcmp(tag, "MQTYPE01", 8) || width < 1 || height < 1 || width > 4096 || height > 4096)
            throw std::runtime_error("Invalid storybook atlas");
        rgba.resize(width * height);
        in.read((char*)glyph, sizeof(glyph));
        in.read((char*)rgba.data(), rgba.size() * 4);
        if (!in)
            throw std::runtime_error("Incomplete lettering");
        if (m3d::Environment::development()) {
            if (in.peek() != std::char_traits<char>::eof())
                throw std::runtime_error("Dados excedentes no atlas");
            for (const auto& item : glyph)
                if (uint32_t(item.x) + item.w > width || uint32_t(item.y) + item.h > height)
                    throw std::runtime_error("Letra fora dos limites do atlas");
        }
        layer.reserve(capacity);
    }
    void put(int glyphId, float x, float y, float w, float h, V tint = white, float alpha = 1) {
        if (glyphId < 0 || glyphId >= 256 || !glyph[glyphId].w || layer.size() >= capacity)
            return;
        auto& source = glyph[glyphId];
        layer.push_back({x - .5f * w, y - .5f * h, w, h, float(source.x) / width, float(source.y) / height,
                         float(source.w) / width, float(source.h) / height, tint, alpha});
    }
    void draw(const Game& game, const PackFrame& frame) {
        layer.clear();
        if (game.letter(1, 1) == 0x50) {
            // Top line and magic mirror. Preserve blank digits and lost hearts.
            put(160, 32, 10.2f, 55, 13.5f);
            put(161, 224, 10.2f, 55, 13.5f);
            for (int j = 0; j < 7; ++j) {
                put(game.letter(j + 1, 2), 12 + j * 7.f, 19.3f, 10, 10.9f);
                put(game.letter(j + 24, 2), 204 + j * 7.f, 19.3f, 10, 10.9f);
            }
            put(163, 80.5f, 14.61f, 16, 16);
            float numX = 91.3f;
            for (int j = 0; j < 3; ++j) {
                int c = game.letter(10 + j, 3);
                if (c != 32) {
                    put(c, numX, 15.17f, 9, 10.1f);
                    numX += 6;
                }
            }
            put(162, 126, 16, 39.74f, 27.5f);
            bool low = game.letter(14, 3) == 0;
            float pulse = .72f + .26f * sinf(frame.number * .23f);
            for (int j = 0; j < 3; ++j)
                put(game.letter(14 + j, 3), 118.5f + 7.42f * j, 18.61f, 11.3f, 12.69f,
                    low ? V{1, pulse, .51f} : white);
            put(164, 154.74f, 10.25f, 15.6f, 14.79f);
            put(0x96, 166, 11.6f, 8.51f, 8.71f);
            put(game.letter(21, 2), 173, 10.83f, 10, 10.88f);
            for (int j = 0; j < 5; ++j) {
                int h = game.letter(18 + j, 3);
                if (h == 0x8e || h == 0x8f)
                    put(h == 0x8e ? 165 : 166, 151.5f + j * 10.2f, 22.41f, 10.6f, 10.6f);
            }
        }
        if (game.letter(5, 24) == 0x64) {
            float alpha = game.actors[0].y() - game.cameraY > 181 ? .52f : .96f;
            put(167, 91, 206, 93, 30, white, alpha);
        }
        // Keep controls and combat visible at the top and bottom of the screen.
        // Only the cluster that intersects the actor dims, without any stateful fade.
        auto dim = [&](const Actor& actor, float radius) {
            if (!actor.visible())
                return;
            float px = float(actor.x() - game.cameraX);
            float py = float(actor.y() - game.cameraY);
            for (auto& quad : layer) {
                float x = quad.x + quad.w * .5f, y = quad.y + quad.h * .5f;
                float cx = x, cy = y, w = quad.w * .5f, h = quad.h * .5f;
                if (y <= 32) {
                    cy = 15;
                    h = 12;
                    if (x < 66) {
                        cx = 32;
                        w = 27;
                    } else if (x < 106) {
                        cx = 89;
                        w = 16;
                    } else if (x < 147) {
                        cx = 126;
                        w = 20;
                    } else if (x < 188) {
                        cx = 163;
                        w = 17;
                    } else {
                        cx = 224;
                        w = 27;
                    }
                }
                float dx = std::max(0.f, fabsf(cx - px) - w);
                float dy = std::max(0.f, fabsf(cy - py) - h);
                float cover = 1 - smooth((sqrtf(dx * dx + dy * dy) - radius + 7) / 15);
                quad.alpha = std::min(quad.alpha, 1 - .82f * cover);
            }
        };
        dim(game.actors[0], 18.f);
        for (int i = 1; i < Game::actorCount; i++) {
            const auto id = game.actors[i].kind();
            if (id == ActorType::Nightwing || id == ActorType::Pip || id == ActorType::Tomato ||
                id == ActorType::Serpent || id == ActorType::HudOccluder)
                dim(game.actors[i], id == ActorType::Pip ? 13.f : 24.f);
        }
        bool hasText = false;
        for (int y = 5; y <= 18; ++y)
            for (int x = 0; x < 32; ++x)
                if (game.letter(x, y) != 32)
                    hasText = true;
        if (!hasText)
            return;
        bool inCottage =
            game.stage == 1 && game.actors[0].x() > 900 && game.actors[0].x() < 930 && game.cameraX == 784;
        bool dialogue = inCottage && game.letter(16, 13) != 0x55;
        if (dialogue)
            put(168, 80.5f, 87.1f, 139, 101.6f);
        for (int y = 5; y <= 19; ++y) {
            int firstColumn = 32, lastColumn = -1;
            for (int x = 0; x < 32; ++x)
                if (game.letter(x, y) != 32) {
                    firstColumn = std::min(x, firstColumn);
                    lastColumn = x;
                }
            if (firstColumn > lastColumn)
                continue;
            bool banner = !dialogue && y == 15;
            float scale = banner ? 1.46f : dialogue ? .91f : 1.08f;
            float first = dialogue ? 4 + 8.f * firstColumn : 128 - (lastColumn - firstColumn) * 3.91f * scale;
            for (int x = firstColumn; x <= lastColumn; ++x) {
                int ch = game.letter(x, y);
                float dx = first + (x - firstColumn) * (dialogue ? 8 : 7.82f * scale);
                float dy = y * 8 + 3.f;
                V tint = white;
                if (dialogue) {
                    if ((game.text[y][x] & 0x1c00) == 0x2800)
                        tint = {1.f, .86f, .63f};
                    if (ch == 0x21)
                        dy += 1.51f * sinf(frame.number * .17f);
                } else if (banner) {
                    dy += .6f * sinf(frame.number * .19f + x * .46f);
                    tint = {1.05f, .71f, .26f};
                } else if (y == 13)
                    tint = {.71f, 1.08f, 1.f};
                put(ch, dx, dy, 11 * scale, 12 * scale, tint);
            }
        }
    }
};
} // namespace mq
