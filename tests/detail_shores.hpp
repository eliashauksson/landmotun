#pragma once

// What the tests of SHORES (detail/ground.hpp) share.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>

#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "detail/ground.hpp"
#include "detail_maps.hpp"

// The maps with water that SHORES is checked on.
inline std::vector<DetailMap> shore_maps() {
    std::vector<DetailMap> all;
    all.push_back(wet_map(24, 24, 100.0));
    all.push_back(wet_map(65, 70, 12.5));
    all.push_back(check_map(0.0));
    all.push_back(check_map(10000.0));
    all.push_back(two_levels_map());
    all.push_back(shallow_margin_map());
    all.push_back(low_bench_map());
    all.push_back(steep_bank_map());
    all.push_back(delta_front_map(100.0, 55.0));
    all.push_back(delta_front_map(25.0, 55.0));
    all.push_back(moved(wet_map(24, 24, 100.0), -60.0));  // with a low sea
    all.push_back(moved(delta_front_map(25.0, 55.0), -60.0));
    return all;
}

inline lm::DetailGround over_map(const DetailMap& map, int level) {
    return {map.source(), level, {0, 0}, {map.ground.nx() - 1.0, map.ground.ny() - 1.0}};
}

// The surface of one level over the whole of cell (i, j) and its neighbours' borders.
inline lm::DetailGround over_cell(const DetailMap& map, int level, int i, int j) {
    return {map.source(), level, {i - 0.5, j - 0.5}, {i + 0.5, j + 0.5}};
}

// The cells whose centres are the corners of the square that a point is in. `touched` are
// those that count there: all four inside the square, two on an edge, one at a centre.
struct Corners {
    std::array<lm::CellIndex, 4> all;
    std::vector<lm::CellIndex> touched;

    Corners(const DetailMap& map, double u, double v) {
        const int i = static_cast<int>(std::floor(u));
        const int j = static_cast<int>(std::floor(v));
        const int east = std::min(i + 1, map.ground.nx() - 1);
        const int north = std::min(j + 1, map.ground.ny() - 1);
        touched.reserve(4);
        all = {{{i, j}, {east, j}, {i, north}, {east, north}}};
        for (std::size_t k = 0; k < 4; ++k) {
            if ((k % 2 == 0 || u != i) && (k < 2 || v != j)) {
                touched.push_back(all[k]);
            }
        }
    }
};

inline bool is_wet(const DetailMap& map, lm::CellIndex c) { return map.wet_within(c.i, c.j, 0); }

inline double drawn_level_of(const DetailMap& map, lm::CellIndex c) {
    return lm::drawn_level(map.ground(c.i, c.j), map.water_at(c.i, c.j), map.fill.sea_level_m);
}

// L.
inline std::optional<double> held_level(const DetailMap& map, lm::CellIndex c) {
    if (is_wet(map, c)) {
        return drawn_level_of(map, c);
    }
    std::optional<double> highest;
    for (int j = std::max(c.j - 1, 0); j <= std::min(c.j + 1, map.ground.ny() - 1); ++j) {
        for (int i = std::max(c.i - 1, 0); i <= std::min(c.i + 1, map.ground.nx() - 1); ++i) {
            if (is_wet(map, {i, j})) {
                const double level = drawn_level_of(map, {i, j});
                highest = std::max(highest.value_or(level), level);
            }
        }
    }
    return highest;
}
