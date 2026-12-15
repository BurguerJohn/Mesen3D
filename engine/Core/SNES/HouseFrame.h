#pragma once
#include <cstdint>
// Snapshot taken at the same VBlank as the native SNES image. No pointers
// into mutable emulated memory cross the video thread boundary.
struct HouseFrame {
    uint32_t version, number, room, closed, view;
    // The upper three bytes of the old OAM mode word were always zero.
    // A zero motion byte still means an OBJ-only capture (old recordings).
    uint8_t mode, heroX, heroY, heroMotion;
    static constexpr uint8_t HeroValid = 0x80;
    int heroDirection() const { return heroMotion & 3; } // up, down, left, right
    int heroAction() const { return (heroMotion >> 2) & 31; }
    uint8_t lines[224]; // low four bits brightness, bit 4 native scanline
    uint8_t oam[544];
    uint8_t tiles[16384];
};
static_assert(sizeof(HouseFrame)==17176);
using HouseRender = uint32_t* (*)(const HouseFrame*, const uint32_t*, uint32_t, uint32_t, uint32_t*, uint32_t*);
void InstallHouseRenderer(HouseRender render);
void ChangeHouseView(uint32_t view);
uint32_t ReadHouseView();
