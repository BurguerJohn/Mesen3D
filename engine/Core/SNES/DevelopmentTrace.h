#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>

// Opt in with both M3D_TRACE and M3D_WRAM_TRACE. A record contains the
// frame number, BG1 scroll sampled mid-screen, the OAM, and only 256-byte
// WRAM pages changed since the preceding record (initial image is zero).
class DevelopmentTrace {
    static constexpr size_t pageSize = 256;
    static constexpr size_t pages = 128 * 1024 / pageSize;
    std::array<uint8_t, pages * pageSize> previous{};
    std::ofstream stream;
    uint16_t horizontal = 0, vertical = 0;

  public:
    explicit DevelopmentTrace(const char* path) : stream(path, std::ios::binary) {
        stream.write("M3DRAM01", 8);
    }
    void scroll(uint16_t x, uint16_t y) {
        horizontal = x;
        vertical = y;
    }
    void snapshot(uint32_t number, const uint8_t* ram, const uint8_t* objects, uint8_t mode) {
        if (!stream || !ram)
            return;
        std::array<uint8_t, pages / 8> changed{};
        for (size_t page = 0; page < pages; ++page) {
            const size_t offset = page * pageSize;
            if (std::memcmp(previous.data() + offset, ram + offset, pageSize))
                changed[page / 8] |= uint8_t(1 << (page % 8));
        }
        stream.write(reinterpret_cast<const char*>(&number), sizeof(number));
        stream.write(reinterpret_cast<const char*>(&horizontal), sizeof(horizontal));
        stream.write(reinterpret_cast<const char*>(&vertical), sizeof(vertical));
        stream.put(char(mode));
        stream.write(reinterpret_cast<const char*>(objects), 544);
        stream.write(reinterpret_cast<const char*>(changed.data()), changed.size());
        for (size_t page = 0; page < pages; ++page) {
            if (!(changed[page / 8] & (1 << (page % 8))))
                continue;
            const size_t offset = page * pageSize;
            stream.write(reinterpret_cast<const char*>(ram + offset), pageSize);
            std::memcpy(previous.data() + offset, ram + offset, pageSize);
        }
    }
};
