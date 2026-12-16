// Optional CT 2x compositor. Included after the PPU color/window helpers.
void SnesPpu::DrawLegacyPixel2x() {
    const int line = _overscanFrame ? _scanline - 1 : _scanline + 6;
    auto* output = _currentBuffer + line * 1024;
    const auto windows = [&](int layer) {
        return (uint8_t)(_state.Window[0].ActiveLayers[layer] + _state.Window[1].ActiveLayers[layer]);
    };
    const uint8_t mainMask = _state.WindowMaskMain[SpriteLayerIndex] ? windows(SpriteLayerIndex) : 0;
    const uint8_t subMask = _state.WindowMaskSub[SpriteLayerIndex] ? windows(SpriteLayerIndex) : 0;
    const bool mainObj = (_state.MainScreenLayers & _configVisibleLayers & 16) != 0;
    const bool subObj = (_state.SubScreenLayers & _configVisibleLayers & 16) != 0;
    uint8_t flags[256], subPriority[256];
    for (int x = _drawStartX; x <= _drawEndX; x++) {
        bool showMain = mainObj && !ProcessMaskWindow<SpriteLayerIndex>(mainMask, x);
        bool showSub = subObj && !ProcessMaskWindow<SpriteLayerIndex>(subMask, x);
        bool inside = ProcessMaskWindow<ColorWindowIndex>(windows(ColorWindowIndex), x);
        for (int q = 0; q < 4; q++) {
            const auto sample = _hd.legacy.row.pixels[x][q];
            uint16_t main = _voxelMainScreenBuffer[x], sub = _voxelSubScreenBuffer[x];
            flags[x] = _voxelMainScreenFlags[x];
            // Only decorate the winning opaque BG pixel. The text layer,
            // windows, transparent edges and native sub-screen remain intact.
            int layer = _voxelMainBgLayer[x];
            if (layer < 2 && !_hd.legacy.decor.empty()) {
                const auto& cfg = _state.Layers[layer];
                if (cfg.TilemapAddress == LegacyPixel2x::mapBase + layer * LegacyPixel2x::layerSize &&
                    cfg.ChrAddress == 4096 && !cfg.LargeTiles && !cfg.HScroll && !cfg.VScroll &&
                    !(_state.MosaicEnabled & (1 << layer))) {
                    int slot = layer * 1024 + (_scanline / 8) * 32 + x / 8;
                    const auto* tile = _hd.legacy.visible[slot];
                    if (tile) {
                        int uv = ((_scanline & 7) * 2 + (q >> 1)) * 16 + (x & 7) * 2 + (q & 1);
                        uint8_t ink = tile->ink[uv];
                        if (ink)
                            main = _cgram[((tile->attr >> 10) & 7) * 16 + ink];
                    }
                }
            }
            subPriority[x] = _voxelSubScreenPriority[x];
            if (sample.color) {
                const uint8_t rank = _hd.legacy.ranks[sample.priority];
                if (showMain && (flags[x] & 15) < rank) {
                    main = _cgram[sample.color];
                    flags[x] = rank | (((_state.ColorMathEnabled & 16) && sample.color >= 192)
                                           ? PixelFlags::AllowColorMath
                                           : 0);
                }
                if (showSub && subPriority[x] < rank) {
                    sub = _cgram[sample.color];
                    subPriority[x] = rank;
                }
            }
            ApplyColorMathToPixel(main, sub, x, inside, flags, subPriority);
            const int b = _state.ScreenBrightness;
            if (b != 15)
                main = (uint16_t)(((main & 31) * b / 15) | ((((main >> 5) & 31) * b / 15) << 5) |
                                  ((((main >> 10) & 31) * b / 15) << 10));
            output[(q >> 1) * 512 + x * 2 + (q & 1)] = main;
        }
    }
}
