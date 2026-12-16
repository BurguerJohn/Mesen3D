#pragma once
// OAM notifies the scene about visibility and movement. The 16 individual
// tiles identify the action, even when a DMA upload reuses the same index.
struct Pose {
    uint8_t id, actor;
    int16_t yaw;
    uint8_t data[512];
};
static_assert(sizeof(Pose) == 516);
struct Landmark {
    int id = -1;
    float x = 0, y = 0;
    int yaw = 0;
    bool present = false;
    int action = -1; // Native locomotion state, if validated against OBJ.
    bool runLayout = false;
};
enum class MotionAction { Idle = 0, Walk = 1, Run = 6, Scripted = 23 };
struct Watch {
    vector<Pose> dictionary;
    struct Quad {
        int x, y, t, f;
    };
    Watch() {
        auto bytes = readAsset("poses.bin");
        uint32_t count = 0;
        require(bytes.size() >= 8 && !memcmp(bytes.data(), "POS3", 4), "Pose header");
        memcpy(&count, bytes.data() + 4, 4);
        require(count < 512 && bytes.size() == 8 + sizeof(Pose) * count, "Pose catalog");
        dictionary.resize(count);
        memcpy(dictionary.data(), bytes.data() + 8, bytes.size() - 8);
    }
    Landmark at[3];
    bool duvet = false;
    // An unknown drawing has no pose number. Match tools/catalog.py's obj-CRC32
    // across the 16 hero tiles so two discoveries can be located in the catalog.
    static uint32_t heroDrawing(const PackFrame& frame) {
        uint32_t crc = ~0u;
        for (int first : {8, 10, 12, 14})
            for (int tile : {first, first + 16})
                for (int i = 0; i < 64; ++i) {
                    crc ^= frame.tiles[32 * tile + i];
                    for (int bit = 0; bit < 8; ++bit)
                        crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
                }
        return ~crc;
    }
    static bool emptyObject(const PackFrame& frame, int t) {
        for (int offset : {0, 1, 16, 17}) {
            auto p = frame.tiles + 32 * (t + offset);
            for (int i = 0; i < 32; i++)
                if (p[i])
                    return false;
        }
        return true;
    }
    static void readMovement(Landmark& hero, const PackFrame& f) {
        if (!(f.heroMotion & PackFrame::HeroValid))
            return;
        const int action = f.heroAction();
        switch (static_cast<MotionAction>(action)) {
        case MotionAction::Idle:
        case MotionAction::Walk:
        case MotionAction::Run:
        case MotionAction::Scripted:
            break;
        default:
            return;
        }
        // The feet, unlike the centre of the ink, do not shift as Crono
        // leans or changes stride. Reject other object slots and map loads.
        if (abs(hero.x - f.heroX) > 10.f || abs(hero.y - f.heroY) > 10.f)
            return;
        static constexpr int orientation[] = {180, 0, -90, 90};
        hero.x = float(f.heroX);
        hero.y = float(f.heroY);
        hero.yaw = orientation[f.heroDirection()];
        hero.action = action;
    }
    void sample(const PackFrame& frame) {
        Quad list[3][4] = {};
        int mask[3] = {0, 0, 0};
        int hidden = 0;
        for (auto& a : at)
            a = Landmark{};
        duvet = false;
        if (frame.mode != 0)
            return;
        for (int i = 0; i < 128; i++) {
            auto ob = frame.oam + 4 * i;
            int flags = (frame.oam[512 + i / 4] >> ((i % 4) * 2)) & 3;
            if (!(flags & 2))
                continue;
            int x = ob[0] - 256 * (flags & 1), y = ob[1];
            if (y >= 224)
                y -= 256;
            int t = ob[2], f = ob[3], pal = (f >> 1) & 7;
            if (t & 1)
                continue;
            if (x <= -16 || y <= -16) {
                // A transparent quadrant of the running sprite may be
                // parked offscreen. Keep its key, never its coordinates.
                if (y == -32 && t >= 8 && t <= 14 && pal == 5 && !(f & 1))
                    hidden |= 1 << ((t - 8) / 2);
                continue;
            }
            int slot = 0, k = 0;
            if (t >= 8 && t <= 14 && pal == 5 && !(f & 1))
                k = (t - 8) / 2;
            else if (t >= 128 && t <= 142 && pal <= 1 && (f & 1)) {
                slot = 1 + (t - 128) / 8;
                k = (t % 8) / 2;
            } else {
                if (t >= 104 && t <= 110 && f == 5)
                    duvet = true;
                continue;
            }
            list[slot][k] = {x, y, t, f};
            mask[slot] |= 1 << k;
        }
        int missing = 15 ^ mask[0];
        if (missing && !(missing & (missing - 1)) && (hidden & missing)) {
            for (int k = 0; k < 4; k++)
                if (missing == (1 << k) && emptyObject(frame, 8 + 2 * k)) {
                    list[0][k] = {0, 0, 8 + 2 * k, 0};
                    mask[0] |= missing;
                }
        }
        for (int slot = 0; slot < 3; slot++) {
            if (mask[slot] != 15)
                continue;
            int xmin = 1024, xmax = -1024, ymin = 1024, ymax = -1024;
            uint8_t key[512];
            for (int b = 0; b < 4; b++) {
                auto q = list[slot][b];
                for (int i = 0; i < 4; i++) {
                    int tx = i % 2, ty = i / 2;
                    int tile = ((q.f & 1) << 8) | ((q.t + 16 * ty) & 240) | ((q.t + tx) & 15);
                    const uint8_t* p = frame.tiles + 32 * tile;
                    memcpy(key + 128 * b + 32 * i, p, 32);
                    for (int v = 0; v < 8; v++) {
                        int opaque = p[v * 2] | p[v * 2 + 1] | p[v * 2 + 16] | p[v * 2 + 17];
                        if (!opaque)
                            continue;
                        int y = q.y + ((q.f & 128) ? 15 - (8 * ty + v) : (8 * ty + v));
                        ymin = min(y, ymin);
                        ymax = max(y + 1, ymax);
                        for (int u = 0; u < 8; u++)
                            if (opaque & (128 >> u)) {
                                int x = q.x + ((q.f & 64) ? 15 - (8 * tx + u) : (8 * tx + u));
                                xmin = min(x, xmin);
                                xmax = max(x + 1, xmax);
                            }
                    }
                }
            }
            if (xmax <= xmin || ymax <= ymin || xmax - xmin > 64 || ymax - ymin > 64)
                continue;
            int actor = !slot ? 0 : ymax - ymin < 18 ? 2 : 1;
            Landmark tracked;
            for (auto& saved : dictionary)
                if (!memcmp(key, saved.data, 512)) {
                    actor = (int(saved.actor) - 1) / 16;
                    tracked.yaw = saved.yaw;
                    tracked.id = saved.id;
                    break;
                }
            if (actor < 0 || actor > 2)
                continue;
            tracked.present = true;
            tracked.x = .5f * (xmin + xmax);
            tracked.y = float(ymax);
            if (!actor) {
                // Left run and left walk reuse one drawing in different layouts.
                tracked.runLayout = tracked.id == 25 && list[0][2].x == list[0][1].x + 1;
                if (!duvet)
                    readMovement(tracked, frame);
            }
            at[actor] = tracked;
        }
    }
};
