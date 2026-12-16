#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace m3d::msh4 {
// Borrowed views into the file. Upload all data before releasing the byte buffer.
struct Run {
    uint32_t count, role, texture;
};
struct Atlas {
    uint32_t width, height, address;
    const uint8_t *albedo, *mask;
    bool cutout;
};

inline void ensure(bool ok, const char* reason) {
    if (!ok)
        throw std::runtime_error(reason);
}
inline uint32_t checksum(const uint8_t* data, size_t size) {
    static const auto table = [] {
        std::array<uint32_t, 256> crc{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t value = i;
            for (int bit = 0; bit < 8; ++bit)
                value = (value >> 1) ^ ((value & 1) ? 0xedb88320u : 0);
            crc[i] = value;
        }
        return crc;
    }();
    uint32_t value = 0xffffffffu;
    for (size_t i = 0; i < size; ++i)
        value = (value >> 8) ^ table[(value ^ data[i]) & 255];
    return ~value;
}

class Extension {
    const uint8_t* cursor;
    size_t remaining;
    const uint8_t* take(size_t count) {
        ensure(count <= remaining, "MSH4 · extensão incompleta");
        const uint8_t* result = cursor;
        remaining -= count;
        cursor += count;
        return result;
    }
    uint32_t word() {
        uint32_t result;
        std::memcpy(&result, take(4), 4);
        return result;
    }

  public:
    const uint8_t* uv;
    std::vector<Run> runs;
    std::vector<Atlas> textures;

    Extension(const uint8_t* data, size_t size, uint32_t vertices, uint32_t indices)
        : cursor(data), remaining(size) {
        ensure(12ull + 44ull * vertices + 4ull * indices + size <= 300000000,
               "MSH4 · arquivo excede 300 MB");
        ensure(std::memcmp(take(4), "UV04", 4) == 0, "MSH4 · extensão UV inválida");
        const auto count = word();
        const auto maps = word();
        const auto crc = word();
        ensure(count && count <= 65536 && maps && maps <= 128, "MSH4 · contagens inválidas");
        ensure(checksum(cursor, remaining) == crc, "MSH4 · checksum de textura inválido");
        uv = take(8ull * vertices);
        for (size_t i = 0; i < size_t(vertices) * 2; ++i) {
            uint32_t bits;
            std::memcpy(&bits, uv + i * 4, 4);
            ensure((bits & 0x7f800000u) != 0x7f800000u, "MSH4 · UV não finita");
        }
        std::array<bool, 129> used{};
        uint32_t pending = indices;
        for (uint32_t i = 0; i < count; ++i) {
            Run run{word(), word(), word()};
            ensure(run.count && run.count % 3 == 0 && run.count <= pending &&
                       (run.role == 0 || run.role == 1 || run.role == 3) && run.texture <= maps,
                   "MSH4 · lote inválido");
            pending -= run.count;
            used[run.texture] = true;
            runs.push_back(run);
        }
        ensure(!pending, "MSH4 · índices sem material");
        for (uint32_t i = 1; i <= maps; ++i) {
            const auto width = word();
            const auto height = word();
            const auto mask = word();
            const auto address = word();
            ensure(used[i] && width && height && width <= 4096 && height <= 4096 &&
                       mask <= 1 && address <= 2, "MSH4 · formato do atlas inválido");
            const size_t bytes = width * height * 4;
            Atlas atlas{width, height, address, take(bytes), mask ? take(bytes) : nullptr, false};
            for (size_t offset = 0; offset < bytes; offset += 4) {
                ensure(!atlas.mask || atlas.mask[offset] <= 31, "MSH4 · material da máscara inválido");
                atlas.cutout |= atlas.albedo[offset + 3] < 128;
            }
            textures.push_back(atlas);
        }
        ensure(!remaining, "MSH4 · dados excedentes");
    }
};
} // namespace m3d::msh4
