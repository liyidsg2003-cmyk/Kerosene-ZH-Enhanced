// Kerosene - native vehicle rating model (build 1.0.2.1).
// Pure math only, no game calls: tests/vehstats_test.cpp covers it.
// The native 0xC2CD1FDE5F355294(model, 0|1) returns 6 float cells:
//   [0] overall rating, [1] speed, [2] handling, [3] acceleration, [4] unused, [5] strength.
// Surface 0 = asphalt, 1 = off-road.  The five bars are the game's 0..10 display values;
// the two bottom scores are the game's 0..1000 road / off-road ratings.
#pragma once
#include <algorithm>
#include <cmath>

namespace vehratings {

struct Bars {
    float speed = 0, acceleration = 0, asphalt = 0, offroad = 0, strength = 0;
};

struct VehicleRating {
    Bars bars;
    int road = 0, offroad = 0;      // native ratings, 0..1000
    int overall = 0;                // best road/off-road, capped 1000
    bool valid = false;
    bool live = false;              // true: captured from the game's stats panel (the car as it is now, parts fitted)
};

inline float bar10(float v) {
    if (!std::isfinite(v)) return 0.f;
    return std::max(0.f, std::min(10.f, v));
}
inline int rating1000(float v) {
    if (!std::isfinite(v)) return 0;
    const int n = int(std::lround(v));
    return std::max(0, std::min(1000, n));
}

// roadCells / offCells are raw 6-float returns for surface 0 / 1.
inline VehicleRating fromNative(const float roadCells[6], const float offCells[6], bool haveRoad, bool haveOff) {
    VehicleRating r;
    if (!haveRoad && !haveOff) return r;
    const float* road = haveRoad ? roadCells : offCells;
    const float* off = haveOff ? offCells : roadCells;
    r.bars.speed = bar10(road[1] / 100.f);
    r.bars.acceleration = bar10(road[3] / 100.f);
    r.bars.asphalt = bar10(road[2] / 100.f);
    r.bars.offroad = bar10(off[2] / 100.f);
    r.bars.strength = bar10(off[5] > 0.f ? off[5] * 10.f : road[5] * 10.f);
    r.road = haveRoad ? rating1000(road[0]) : 0;
    r.offroad = haveOff ? rating1000(off[0]) : 0;
    r.overall = std::max(r.road, r.offroad);
    r.valid = haveRoad || haveOff;
    return r;
}

inline bool readable(const float cells[6]) {
    return std::isfinite(cells[0]) && cells[0] >= 0.f && cells[0] <= 1000.f;
}

} // namespace vehratings