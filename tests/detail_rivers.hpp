#pragma once

// Maps with rivers, for the tests of CHANNELS (detail/ground.hpp).

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "core/rng.hpp"
#include "core/timer.hpp"
#include "core/view2d.hpp"
#include "detail/ground.hpp"
#include "detail_maps.hpp"
#include "io/config.hpp"
#include "sim/drainage.hpp"

struct RiverMap {
    std::string name;
    DetailMap map;
};

// The cells from one place to the next of a path, in steps to a neighbour.
inline std::vector<lm::CellIndex> river_path(std::vector<lm::CellIndex> places) {
    std::vector<lm::CellIndex> path{places.front()};
    for (const lm::CellIndex to : places) {
        while (path.back().i != to.i || path.back().j != to.j) {
            const lm::CellIndex at = path.back();
            path.push_back({at.i + std::clamp(to.i - at.i, -1, 1),
                            at.j + std::clamp(to.j - at.j, -1, 1)});
        }
    }
    return path;
}

// Gives a map the rivers on these paths and no others: every other cell keeps its water. A
// path's first cell drains first_area_m2 and each further one an eighth more; where a path
// runs into an earlier one, that one drains its water too from there on. Receivers set by hand
// also hold bends that routing never makes: a river that turns by 135 degrees has a steeper way.
inline void put_rivers(DetailMap& map, const std::vector<std::vector<lm::CellIndex>>& paths,
                       double first_area_m2) {
    const int nx = map.ground.nx();
    const int ny = map.ground.ny();
    lm::GroundWater water;
    water.rain_m_per_yr = 1.0;
    water.fill = map.fill;
    water.routing.receiver = lm::Field2D<std::uint32_t>(nx, ny, map.ground.dx());
    water.drainage.area_m2 = lm::Field2D<double>(nx, ny, map.ground.dx());
    const std::span<std::uint32_t> receiver = water.routing.receiver.values();
    const std::span<double> area_m2 = water.drainage.area_m2.values();
    for (std::size_t k = 0; k < receiver.size(); ++k) {
        receiver[k] = static_cast<std::uint32_t>(k);
    }
    for (const std::vector<lm::CellIndex>& path : paths) {
        double area = first_area_m2;
        for (std::size_t n = 0; n + 1 < path.size(); ++n, area *= 1.125) {
            const std::size_t k = map.ground.index(path[n].i, path[n].j);
            area_m2[k] = area;
            receiver[k] =
                static_cast<std::uint32_t>(map.ground.index(path[n + 1].i, path[n + 1].j));
        }
        // From its last cell on down the river that it joins, if any.
        std::size_t k = map.ground.index(path.back().i, path.back().j);
        area_m2[k] += area;
        while (receiver[k] != k) {
            k = receiver[k];
            area_m2[k] += area;
        }
    }
    map.rivers = std::move(water);
}

// A river in a V-shaped valley whose sides rise by side_m a cell, on a path that falls by 2 m a
// cell to its end. Other paths join it: their last cell is on it, and they fall to it.
inline DetailMap valley_map(const std::vector<std::vector<lm::CellIndex>>& paths, double dx = 100.0,
                            double side_m = 30.0, double first_area_m2 = 4e6) {
    constexpr int n = 24;
    lm::Field2D<double> bed(n, n, dx);
    bed.fill(std::numeric_limits<double>::infinity());
    for (const std::vector<lm::CellIndex>& path : paths) {
        const lm::CellIndex end = path.back();
        const double end_m = std::isfinite(bed(end.i, end.j)) ? bed(end.i, end.j) : 100.0;
        for (std::size_t k = 0; k < path.size(); ++k) {
            double& here = bed(path[k].i, path[k].j);
            here = std::min(here, end_m + 2.0 * static_cast<double>(path.size() - 1 - k));
        }
    }
    lm::Field2D<double> ground(n, n, dx);
    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n; ++i) {
            double lowest = std::numeric_limits<double>::infinity();
            for (int bj = 0; bj < n; ++bj) {
                for (int bi = 0; bi < n; ++bi) {
                    lowest = std::min(lowest, bed(bi, bj) + side_m * std::hypot(bi - i, bj - j));
                }
            }
            ground(i, j) = lowest;
        }
    }
    DetailMap map = dry_map(std::move(ground));
    put_rivers(map, paths, first_area_m2);
    return map;
}

// A deep valley along the diagonal: the river drops 8 m a cell between walls 60 m above it one
// cell away. Its river cells touch at corners only, so a base that did not follow the flow
// would have a pit at every one and a saddle between (docs/plans/s47-plan.md, "Part 2, second
// round").
inline DetailMap gorge_map() {
    constexpr int n = 24;
    lm::Field2D<double> ground(n, n, 100.0);
    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n; ++i) {
            const int off = std::abs(i - j);
            const double above_m = off == 0 ? 0.0 : off == 1 ? 60.0 : 85.0 + 10.0 * (off - 2);
            ground(i, j) = 400.0 - 4.0 * (i + j) + above_m;
        }
    }
    DetailMap map = dry_map(std::move(ground));
    put_rivers(map, {river_path({{2, 2}, {22, 22}})}, 2e6);
    return map;
}

// A lake with a river from it down a valley to the east edge. The lake's spill cell is
// the river's first dry one, level with the lake, as a fill leaves it.
inline DetailMap outlet_map() {
    const std::vector<lm::CellIndex> path = river_path({{4, 12}, {16, 12}, {23, 19}});
    DetailMap map = valley_map({path});
    const double level_m = map.ground(8, 12);
    for (int j = 9; j < 16; ++j) {
        for (int i = 2; i < 8; ++i) {
            put_lake(map, i, j, level_m, 3.0);
        }
    }
    put_rivers(map, {path}, 4e6);
    return map;
}

// A valley that runs out into a sea of 6 columns along the west edge, on low land.
inline DetailMap mouth_map() {
    const std::vector<lm::CellIndex> path = river_path({{21, 20}, {14, 13}, {4, 13}});
    DetailMap map = valley_map({path}, 100.0, 6.0);
    const double lowest = map.ground(6, 13);
    for (int j = 0; j < 24; ++j) {
        for (int i = 0; i < 24; ++i) {
            set_ground(map, i, j, i < 6 ? -6.0 - i % 3 : map.ground(i, j) - lowest + 0.4);
        }
    }
    put_sea(map, 6);
    put_rivers(map, {path}, 4e6);
    return map;
}

// A river at the sea's level that runs out between coast cells 60 m high, into a sea 30 m deep,
// and one that runs along the coast 20 m above it.
inline DetailMap steep_coast_map() {
    constexpr int n = 24;
    lm::Field2D<double> ground(n, n, 100.0);
    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n; ++i) {
            const double river_m = 0.5 + 0.5 * (i - 6);
            ground(i, j) = i < 6 ? -30.0 : j == 6 ? river_m : 60.0;
            if (i == 6 && j > 12) {
                ground(i, j) = 20.0 + 0.5 * (n - 1 - j);
            }
        }
    }
    DetailMap map = dry_map(std::move(ground));
    put_sea(map, 6);
    put_rivers(map, {river_path({{20, 6}, {5, 6}}), river_path({{6, 23}, {6, 13}})}, 4e6);
    return map;
}

// Cells of 4 m and a river whose law is 10 cells wide and more.
inline DetailMap wide_river_map() {
    return valley_map({river_path({{1, 12}, {22, 12}})}, 4.0, 1.0, 1e9);
}

// check_map with the rivers of its own routing.
inline DetailMap routed_map(double years) {
    DetailMap map = check_map(years);
    const lm::Config config =
        lm::load_config(std::filesystem::path(LM_SOURCE_DIR) / "configs" / "check-64.toml");
    std::vector<lm::Timing> timings;
    map.rivers = lm::ground_water(map.ground, config.boundary, 0.0,
                                  map.world.forcing.rain_m_per_yr, timings);
    return map;
}

inline std::vector<RiverMap> channel_maps() {
    std::vector<RiverMap> all;
    all.push_back({"along a row", valley_map({river_path({{1, 12}, {22, 12}})})});
    all.push_back({"diagonal", valley_map({river_path({{2, 2}, {22, 22}})})});
    all.push_back({"diagonal, the other way", valley_map({river_path({{2, 21}, {22, 1}})})});
    all.push_back({"gorge", gorge_map()});
    all.push_back({"bent by 45", valley_map({river_path({{1, 8}, {10, 8}, {22, 20}})})});
    all.push_back({"bent by 90", valley_map({river_path({{1, 8}, {14, 8}, {14, 22}})})});
    all.push_back({"bent by 135", valley_map({river_path({{1, 8}, {14, 8}, {3, 19}})})});
    all.push_back({"joined", valley_map({river_path({{1, 12}, {22, 12}}),
                                         river_path({{4, 21}, {13, 12}}),
                                         river_path({{13, 1}, {13, 12}})})});
    all.push_back({"outlet", outlet_map()});
    all.push_back({"mouth", mouth_map()});
    all.push_back({"wide", wide_river_map()});
    all.push_back({"routed", routed_map(10000.0)});
    return all;
}

// A map with valley floors 0.3 to 2.7 cells wide, and sediment for their gravel, both changing
// from cell to cell. The ground stays.
inline DetailMap with_floors(DetailMap map) {
    map.world.floor_width_m = map.ground;
    for (int j = 0; j < map.ground.ny(); ++j) {
        for (int i = 0; i < map.ground.nx(); ++i) {
            map.world.floor_width_m(i, j) = map.ground.dx() * (0.3 + 0.4 * ((i + 2 * j) % 7));
            map.world.sediment(i, j) = 0.1 * ((i + j) % 5);
            map.world.bedrock(i, j) = map.ground(i, j) - map.world.sediment(i, j);
        }
    }
    return map;
}

// Those maps as they are, and each again with floors.
inline std::vector<RiverMap> channel_and_floor_maps() {
    std::vector<RiverMap> all = channel_maps();
    const std::size_t count = all.size();
    for (std::size_t k = 0; k < count; ++k) {
        all.push_back({all[k].name, with_floors(all[k].map)});
    }
    return all;
}

inline lm::vec2 random_place(const DetailMap& map, lm::Xoshiro256ss& rng) {
    return {rng.uniform01() * (map.ground.nx() - 1), rng.uniform01() * (map.ground.ny() - 1)};
}

// Whether two points agree in all but the gravel.
inline bool same_ground(const lm::GroundPoint& a, const lm::GroundPoint& b) {
    return a.ground_m == b.ground_m && a.level_m == b.level_m &&
           a.water_depth_m == b.water_depth_m && a.sand == b.sand;
}

// Every part of a map's river lines.
inline std::vector<lm::ChannelPart> parts_of(const DetailMap& map) {
    return lm::channel_parts(map.source(), {0, 0}, {map.ground.nx() - 1, map.ground.ny() - 1});
}
