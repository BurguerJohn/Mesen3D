#pragma once

// Decode native target selection, damage digits and the unobscured viewport.
struct BattleHud {
    int rows = 0, top = 0, bottom = 0;
    bool cursor = false, selected = false, playerHit = false, robotHit = false;
    int digits = -1, numberY = 0, numberX = 0, numberSide = 0;
    void observe(const PackFrame& frame, const FairFrame& f) {
        cursor = selected = playerHit = robotHit = false;
        digits = -1;
        int digit[4], pos[4], count = 0;
        for (int i = 0; i < 128; ++i) {
            auto* q = frame.oam + i * 4;
            int x = q[0] - ((frame.oam[512 + (i >> 2)] >> ((i & 3) * 2)) & 1) * 256;
            int y = q[1], id = q[2] + ((q[3] & 1) << 8), pal = (q[3] >> 1) & 7;
            if (x < 0 || y >= 224)
                continue;
            if (pal == 4 && id == 0x68)
                robotHit = true;
            if (pal == 4 && id == 8)
                playerHit = true;
            if (i == 0 && x > 0 && y > 0 && pal == 1 && (q[3] & 48) == 48 && id == 0)
                cursor = true;
            if (i == 0 && pal == 1 && id == 6)
                selected = true;
            if (id >= 0x190 && id <= 0x199 && pal == 0 && count < 4) {
                int j = count++;
                while (j > 0 && pos[j - 1] > x) {
                    pos[j] = pos[j - 1];
                    digit[j] = digit[j - 1];
                    --j;
                }
                digit[j] = id - 0x190;
                pos[j] = x;
                numberY = y;
            }
        }
        if (count > 0) {
            digits = 0;
            for (int i = 0; i < count; ++i)
                digits = 10 * digits + digit[i];
            numberX = (pos[0] + pos[count - 1] + 8) / 2;
            numberSide = (f.script >> 8) == 0xce ? 1 : 0;
        }
        int maxRow = 0;
        rows = top = bottom = 0;
        for (int i = 0; i < 224; ++i)
            if (frame.lines[i] == 16) {
                ++rows;
                maxRow = max(maxRow, i);
                if (i < 112)
                    ++top;
                else
                    ++bottom;
            }
        if (maxRow > 205 && bottom > 20)
            bottom += 13;
    }
};
