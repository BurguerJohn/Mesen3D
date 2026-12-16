#pragma once
// Each stair has two coordinate systems: screen pixels in CT's collision
// map, and shorter, horizontal treads in the orthographic set. Compensating
// for the rise keeps both landings registered with the native paths.
struct Ground {
    float top, end, steps;
    static Ground at(unsigned room, float x) {
        if (RoomRegistry::get(room).plaza() && x >= 96 && x <= 173)
            return {-237, -188, 9};
        if (RoomRegistry::get(room).bell() && x >= -13 && x < 303) {
            if (x > 82 && x < 188)
                return {110, 190, 12};
            return {110, 158, 8};
        }
        return {};
    }
    float level(float screenY) const {
        return steps == 0 ? 0 : 28.f * sat((end - screenY) / (end - top));
    }
    static V world(unsigned room, float x, float y) {
        float h = at(room, x).level(y);
        return mapPos(x, y + .76f * h, h);
    }
    float strength(float y) const {
        // Fixed 9 px and 7 px ramps keep the same rounding for every set of
        // stairs, including descriptors selected at runtime.
        return steps == 0 ? 0 : smooth(0, 9, y - (top + 14)) * (1 - smooth(0, 7, y - (end - 1)));
    }
    float tread(float y) const {
        float t = top + 28 * .76f;
        float j = (y - t) * steps / (end - t);
        return 28.f * (1 - sat(floorf(j) / steps));
    }
};
