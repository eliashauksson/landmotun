// The line that a held shore runs on, and where water ends (SHORES and THE MOVED LINE,
// detail/ground.hpp). The rest of SHORES is checked in test_detail.cpp.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/math.hpp"
#include "core/rng.hpp"
#include "detail/ground.hpp"
#include "detail_maps.hpp"
#include "detail_rivers.hpp"
#include "detail_shores.hpp"

namespace {

// Two places a hair apart, with drawn water at the one and none at the other.
struct Edge {
    lm::vec2 water;
    lm::vec2 dry;
};

bool has_water(const lm::DetailGround& surface, lm::vec2 at) {
    return surface.at(at.x, at.y).water_depth_m > 0.0;
}

// Halves an edge whose ends are `apart` cells from each other down to 1e-9 cells.
Edge narrowed(const lm::DetailGround& surface, Edge edge, double apart) {
    for (; apart > 1e-9; apart /= 2.0) {
        const lm::vec2 middle = (edge.water + edge.dry) / 2.0;
        (has_water(surface, middle) ? edge.water : edge.dry) = middle;
    }
    return edge;
}

// The distance to the first water from a point along a normal of length 1, within one cell:
// the last dry place before it, so exactly 0 where water stands right beside the point.
std::optional<double> distance_to_water(const lm::DetailGround& surface, lm::vec2 from,
                                        lm::vec2 normal) {
    constexpr int steps = 64;
    const auto place = [&](int k) {
        const double t = static_cast<double>(k) / steps;
        return from + t * normal;
    };
    for (int k = 1; k <= steps; ++k) {
        if (has_water(surface, place(k))) {
            const Edge edge = narrowed(surface, {place(k), place(k - 1)}, 1.0 / steps);
            return dot(edge.dry - from, normal);
        }
    }
    return std::nullopt;
}

// Whether the square of centres north-east of cell c has both a wet and a dry corner: water
// ends in no other.
bool water_ends_in(const DetailMap& map, lm::CellIndex c) {
    const Corners corners(map, c.i + 0.5, c.j + 0.5);
    const auto wet = std::ranges::count_if(
        corners.all, [&](lm::CellIndex corner) { return is_wet(map, corner); });
    return wet != 0 && wet != 4;
}

// Calls visit(surface, c) for one in `every` of the squares where water ends, with the level's
// surface on that square and its south-west cell. All of them take long on the large maps and
// the finer levels, and so does a surface over the whole map.
template <typename Visit>
void for_some_shore_squares(const DetailMap& map, int level, int every, Visit visit) {
    int squares = 0;
    for (int j = 0; j < map.ground.ny() - 1; ++j) {
        for (int i = 0; i < map.ground.nx() - 1; ++i) {
            if (water_ends_in(map, {i, j}) && squares++ % every == 0) {
                const lm::DetailGround surface(map.source(), level, lm::vec2{i + 0.0, j + 0.0},
                                               lm::vec2{i + 1.0, j + 1.0});
                visit(surface, lm::CellIndex{i, j});
            }
        }
    }
}

// What the shoreline does beside lines between two neighbouring shore cells' centres.
struct HeldLines {
    int lines = 0;         // where the free ground is below the water along most of it
    int followed = 0;      // of them, those with water on the normal of half the points
    int away = 0;          // points with none on their normal: the shore has turned off
    int on_the_line = 0;   // points with water right beside the line
    double least_change = std::numeric_limits<double>::infinity();  // along a followed line
};

// Adds the line from a cell's centre to the next one along x or y, seen towards `normal`.
void add_line(const DetailMap& map, const lm::DetailGround& surface, lm::CellIndex cell,
              lm::CellIndex along, lm::CellIndex normal, HeldLines& found) {
    const lm::CellIndex next{cell.i + along.i, cell.j + along.j};
    const auto is_shore = [&](lm::CellIndex c) {
        return map.ground.in_bounds(c.i, c.j) && !is_wet(map, c) && map.wet_within(c.i, c.j, 1);
    };
    const auto wet_beside = [&](lm::CellIndex c) {
        return map.wet_within(c.i + normal.i, c.j + normal.j, 0);
    };
    if (!is_shore(cell) || !is_shore(next) || !(wet_beside(cell) || wet_beside(next))) {
        return;
    }
    constexpr int points = 16;
    const double level_m = held_level(map, cell).value();  // one lake on these maps
    const auto place = [&](int k) {
        const double t = (k + 0.5) / points;
        return lm::vec2{cell.i + t * along.i, cell.j + t * along.j};
    };
    int below = 0;
    for (int k = 0; k < points; ++k) {
        below += surface.free_ground(place(k).x, place(k).y) < level_m ? 1 : 0;
    }
    if (below < 12) {
        return;
    }
    ++found.lines;
    int with_water = 0;
    double least = std::numeric_limits<double>::infinity();
    double most = 0.0;
    for (int k = 0; k < points; ++k) {
        const std::optional<double> distance = distance_to_water(
            surface, place(k), {static_cast<double>(normal.i), static_cast<double>(normal.j)});
        if (!distance) {
            ++found.away;
            continue;
        }
        ++with_water;
        found.on_the_line += *distance > 0.0 ? 0 : 1;
        least = std::min(least, *distance);
        most = std::max(most, *distance);
    }
    if (with_water >= points / 2) {
        ++found.followed;
        found.least_change = std::min(found.least_change, most - least);
    }
}

// How far, in vertex spacings, the drawn water ends from where the surface's does, over some
// edges of a level's mesh.
struct DrawnEnds {
    int edges = 0;
    double sum = 0.0;

    void add(const DrawnEnds& other) {
        edges += other.edges;
        sum += other.sum;
    }
    double mean() const { return sum / edges; }
};

// One level's mesh where water ends on it.
struct DrawnShore {
    DrawnEnds held;            // the dry end's ground is below the water
    DrawnEnds free;            // the others, where the ground rises by at most 1 in 1
    DrawnEnds steep;           // and where it is steeper, which THE DRAWN SHORE does not fit
    int dry_without_fall = 0;  // edges whose dry end has no depth below 0

    void add(const DrawnShore& other) {
        held.add(other.held);
        free.add(other.free);
        steep.add(other.steep);
        dry_without_fall += other.dry_without_fall;
    }
};

// An edge between two vertices, the one with water and the other without.
void add_edge(const lm::DetailGround& surface, double dx_m, Edge edge, DrawnShore& shore) {
    const lm::GroundPoint water = surface.at(edge.water.x, edge.water.y);
    const lm::GroundPoint dry = surface.at(edge.dry.x, edge.dry.y);
    shore.dry_without_fall += dry.water_depth_m < 0.0 ? 0 : 1;
    const double drawn = water.water_depth_m / (water.water_depth_m - dry.water_depth_m);

    const auto water_at = [&](double t) {
        return has_water(surface, {lm::mix(edge.water.x, edge.dry.x, t),
                                   lm::mix(edge.water.y, edge.dry.y, t)});
    };
    constexpr int steps = 8;
    int first_dry = 1;
    while (first_dry < steps && water_at(static_cast<double>(first_dry) / steps)) {
        ++first_dry;
    }
    double from = static_cast<double>(first_dry - 1) / steps;
    double to = static_cast<double>(first_dry) / steps;
    for (int k = 0; k < 16; ++k) {
        const double middle = (from + to) / 2.0;
        (water_at(middle) ? from : to) = middle;
    }
    const double across_m =
        dx_m * std::hypot(edge.dry.x - edge.water.x, edge.dry.y - edge.water.y);
    const bool held = dry.ground_m < water.level_m;
    const bool steep = dry.ground_m - water.ground_m > across_m;
    DrawnEnds& ends = held ? shore.held : steep ? shore.steep : shore.free;
    ++ends.edges;
    ends.sum += std::abs(drawn - from);
}

// The edges of the level's mesh (PATCHES, core/terrain_lod.hpp) in the square of centres
// north-east of cell c, without those on its north and east sides.
void add_square(const lm::DetailGround& surface, double dx_m, int per_cell, lm::CellIndex c,
                DrawnShore& shore) {
    const auto place = [&](int a, int b) {
        return lm::vec2{c.i + static_cast<double>(a) / per_cell,
                        c.j + static_cast<double>(b) / per_cell};
    };
    const std::size_t side = static_cast<std::size_t>(per_cell) + 1;
    std::vector<bool> water;
    for (int b = 0; b <= per_cell; ++b) {
        for (int a = 0; a <= per_cell; ++a) {
            water.push_back(has_water(surface, place(a, b)));
        }
    }
    const auto add = [&](lm::CellIndex p, lm::CellIndex q) {
        const auto water_at = [&](lm::CellIndex at) {
            return water[static_cast<std::size_t>(at.j) * side + static_cast<std::size_t>(at.i)];
        };
        if (water_at(p) != water_at(q)) {
            const lm::vec2 a = place(p.i, p.j);
            const lm::vec2 b = place(q.i, q.j);
            add_edge(surface, dx_m, water_at(p) ? Edge{a, b} : Edge{b, a}, shore);
        }
    };
    for (int b = 0; b < per_cell; ++b) {
        for (int a = 0; a < per_cell; ++a) {
            add({a, b}, {a + 1, b});
            add({a, b}, {a, b + 1});
            add({a, b + 1}, {a + 1, b});
        }
    }
}

DrawnShore drawn_shore(const DetailMap& map, int level) {
    const int every = (map.ground.nx() > 24 ? 4 : 1) * (level == -5 ? 4 : level == -4 ? 2 : 1);
    DrawnShore shore;
    for_some_shore_squares(
        map, level, every, [&](const lm::DetailGround& surface, lm::CellIndex c) {
            add_square(surface, map.ground.dx(), 1 << -level, c, shore);
        });
    return shore;
}

}  // namespace

TEST_CASE("a held shore leaves the grid", "[detail][shores]") {
    for (const DetailMap& map : {low_bench_map(), shallow_margin_map()}) {
        CAPTURE(map.ground.nx());
        const lm::DetailGround surface = over_map(map, -5);
        HeldLines found;
        for (int j = 0; j < map.ground.ny(); ++j) {
            for (int i = 0; i < map.ground.nx(); ++i) {
                for (const int side : {-1, 1}) {
                    add_line(map, surface, {i, j}, {1, 0}, {0, side}, found);
                    add_line(map, surface, {i, j}, {0, 1}, {side, 0}, found);
                }
            }
        }
        CHECK(found.lines >= 20);
        CHECK(found.on_the_line == 0);
        // A metre on these cells, which still looks straight: this proves only that the shore
        // is off the line between the centres.
        CHECK(found.least_change >= 0.01);
        CHECK(found.followed >= 10);
        CHECK(found.away >= 4);
    }
}

TEST_CASE("water is held back at its edge", "[detail][shores]") {
    int held = 0;
    std::vector<DetailMap> maps = shore_maps();
    maps.push_back(outlet_map());  // where a river's channel meets the water
    maps.push_back(mouth_map());
    for (const DetailMap& map : maps) {
        CAPTURE(map.ground.nx(), map.ground.dx(), map.world.seed);
        for (const int level : {-3, -6}) {
            CAPTURE(level);
            const int every = (map.ground.nx() > 24 ? 4 : 1) * (level == -6 ? 8 : 1);
            const int per_cell = 1 << -level;
            const double spacing = 1.0 / per_cell;
            int edges = 0;
            const auto check = [&](const lm::DetailGround& surface, lm::vec2 a, lm::vec2 b,
                                   bool water_at_a) {
                const Edge edge =
                    narrowed(surface, water_at_a ? Edge{a, b} : Edge{b, a}, spacing);
                const double water_m = surface.at(edge.water.x, edge.water.y).level_m;
                const double ground_m = surface.at(edge.dry.x, edge.dry.y).ground_m;
                REQUIRE(ground_m >= water_m - 1e-6);
                ++edges;
                held += ground_m != surface.free_ground(edge.dry.x, edge.dry.y) ? 1 : 0;
            };
            for_some_shore_squares(map, level, every, [&](const lm::DetailGround& surface,
                                                          lm::CellIndex c) {
                const auto place = [&](int a, int b) {
                    return lm::vec2{c.i + a * spacing, c.j + b * spacing};
                };
                std::vector<bool> south(static_cast<std::size_t>(per_cell) + 1);
                for (int b = 0; b <= per_cell; ++b) {
                    bool west = false;
                    for (int a = 0; a <= per_cell; ++a) {
                        const std::size_t column = static_cast<std::size_t>(a);
                        const bool here = has_water(surface, place(a, b));
                        if (a > 0 && here != west) {
                            check(surface, place(a, b), place(a - 1, b), here);
                        }
                        if (b > 0 && here != south[column]) {
                            check(surface, place(a, b), place(a, b - 1), here);
                        }
                        west = here;
                        south[column] = here;
                    }
                }
            });
            CHECK(edges > 100);
        }
    }
    CHECK(held > 1000);  // edges; on the coasts of deep water the free ground makes them all
}

TEST_CASE("a held shore runs on the same line on every level", "[detail][shores]") {
    const DetailMap map = wet_map(24, 24, 100.0);
    const lm::DetailSource source = map.source();
    const lm::vec2 last{14.0, 14.0};
    std::vector<lm::DetailGround> surfaces;
    for (const int level : {-1, -4, -7}) {
        for (const double first : {0.0, 3.2, 3.6}) {
            surfaces.emplace_back(source, level, lm::vec2{first, first}, last);
        }
    }
    lm::Xoshiro256ss rng(25);
    int moved = 0;
    for (int k = 0; k < 200; ++k) {
        const double u = 9.5 + 4.5 * rng.uniform01();  // around the lake
        const double v = 8.5 + 4.5 * rng.uniform01();
        const double want = surfaces.front().moved_side(u, v);
        moved += want < surfaces.front().side(u, v) ? 1 : 0;
        for (const lm::DetailGround& surface : surfaces) {
            REQUIRE(surface.moved_side(u, v) == want);
        }
    }
    CHECK(moved > 100);
}

TEST_CASE("the drawn shore is the surface's on every level", "[detail][shores]") {
    const std::vector<DetailMap> maps = shore_maps();
    for (const int level : {-1, -2, -3, -4, -5}) {
        CAPTURE(level);
        DrawnShore shore;
        for (const DetailMap& map : maps) {
            shore.add(drawn_shore(map, level));
        }
        INFO("held " << shore.held.mean() << ", free " << shore.free.mean() << ", steep "
                     << shore.steep.mean() << " of " << shore.steep.edges);
        CHECK(shore.dry_without_fall == 0);
        CHECK(shore.held.mean() <= (level == -1 ? 0.15 : level >= -3 ? 0.08 : 0.05));
        CHECK(shore.free.mean() <= 0.10);
        CHECK(shore.free.edges >= 200);
        // On the two lakes that are held nearly all round.
        CHECK(drawn_shore(low_bench_map(), level).held.edges +
                  drawn_shore(shallow_margin_map(), level).held.edges >=
              50);
    }
}
