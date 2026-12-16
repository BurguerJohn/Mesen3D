#pragma once
#include "env.h"
#include <algorithm>
#include <cstdint>
#include <cmath>

namespace m3d {
enum class DebugView { Off, Anchors, Joints, Normals, Depth, Wireframe };

inline DebugView debugView() {
    const auto name = Environment::path(L"M3D_DEBUG_VIEW");
    if (name == L"anchors")
        return DebugView::Anchors;
    if (name == L"joints")
        return DebugView::Joints;
    if (name == L"normals")
        return DebugView::Normals;
    if (name == L"depth")
        return DebugView::Depth;
    if (name == L"wireframe")
        return DebugView::Wireframe;
    if (!name.empty())
        diagnostic("M3D_DEBUG_VIEW desconhecido.");
    return DebugView::Off;
}

// Tiny deterministic BGRA annotations. No dependence on GDI, system fonts or DPI.
class DebugCanvas {
    uint32_t* pixels;
    int width, height;

  public:
    DebugCanvas(uint32_t* data, int w, int h) : pixels(data), width(w), height(h) {}
    void rect(int x, int y, int w, int h, uint32_t color) {
        int left = std::max(0, x), right = std::min(width, x + w);
        if (left >= right)
            return;
        for (int row = std::max(0, y); row < std::min(height, y + h); row++)
            std::fill(pixels + row * width + left, pixels + row * width + right, color | 0xff000000u);
    }
    void cross(int x, int y, int radius, uint32_t color) {
        rect(x - radius - 1, y - 2, 2 * radius + 3, 5, 0x09101d);
        rect(x - 2, y - radius - 1, 5, 2 * radius + 3, 0x09101d);
        rect(x - radius, y - 1, 2 * radius + 1, 3, color);
        rect(x - 1, y - radius, 3, 2 * radius + 1, color);
    }
    void box(int x, int y, int w, int h, uint32_t color) {
        rect(x, y, w, 2, color);
        rect(x, y + h - 2, w, 2, color);
        rect(x, y, 2, h, color);
        rect(x + w - 2, y, 2, h, color);
    }
    void label(int x, int y, unsigned id, uint32_t color) {
        // 3 x 5 digits, two decimal places for the 40 field slots.
        static constexpr uint16_t digits[] = {0x7b6f, 0x2492, 0x73e7, 0x73cf, 0x5bc9,
                                              0x79cf, 0x79ef, 0x7249, 0x7bef, 0x7bcf};
        rect(x, y, 29, 21, 0x0b1421);
        for (int place = 0; place < 2; place++) {
            unsigned mask = digits[place ? id % 10 : (id / 10) % 10];
            for (int i = 0; i < 15; i++)
                if (mask & (1u << (14 - i)))
                    rect(x + 4 + 12 * place + 3 * (i % 3), y + 3 + 3 * (i / 3), 3, 3, color);
        }
    }
};
} // namespace m3d
