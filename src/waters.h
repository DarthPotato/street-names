// The named water at a spot, from the outlines the game's own map uses (waters.inc, made by tools/make_waters.py). They're
// rough and reach onto land: ask only for a player who is in or on the water.
#pragma once
#include <cstdint>

namespace waters {
struct Shape { uint32_t code; int points; };
#include "waters.inc"

inline uint32_t at(float x, float y) {
    const int16_t (*p)[2] = kPoints;
    for (const Shape& s : kShapes) {
        bool in = false;
        for (int i = 0, j = s.points - 1; i < s.points; j = i++) {
            const float ax = p[i][0], ay = p[i][1], bx = p[j][0], by = p[j][1];
            if ((ay > y) != (by > y) && x < (bx - ax) * (y - ay) / (by - ay) + ax) in = !in;
        }
        if (in) return s.code;
        p += s.points;
    }
    return 0;
}
}  // namespace waters
