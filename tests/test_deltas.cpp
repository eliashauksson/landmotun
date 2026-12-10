// Deltas (S32): sim/deltas.hpp.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <stdexcept>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/ledger.hpp"
#include "core/rng.hpp"
#include "sim/commands.hpp"
#include "sim/deltas.hpp"
#include "sim/depressions.hpp"
#include "sim/evolution.hpp"
#include "sim/terrain.hpp"
#include "test_worlds.hpp"

namespace {

using lm::Field2D;

// A map of sea floor at -depth, with land where is_land(i, j), all edges outlets.
struct Sea {
    Field2D<double> bedrock;
    Field2D<double> sediment;

    template <class IsLand>
    Sea(int cells, double dx, double depth, IsLand is_land)
        : bedrock(cells, cells, dx), sediment(cells, cells, dx) {
        for (int j = 0; j < cells; ++j) {
            for (int i = 0; i < cells; ++i) {
                bedrock(i, j) = is_land(i, j) ? 100.0 : -depth;
            }
        }
    }

    std::uint32_t index(int i, int j) const {
        return static_cast<std::uint32_t>(j * bedrock.nx() + i);
    }
    Field2D<double> ground() const {
        Field2D<double> z = bedrock;
        for (std::size_t k = 0; k < z.size(); ++k) {
            z.values()[k] += sediment.values()[k];
        }
        return z;
    }
    double sediment_m() const {
        lm::CompensatedSum sum;
        for (const double s : sediment.values()) {
            sum.add(s);
        }
        return sum.value();
    }
};

const auto no_land = [](int, int) { return false; };

using Sources = std::vector<std::pair<std::uint32_t, double>>;

// Fills the fans of the given (cell, volume in m) sources, in the sea of fill.
lm::DeltaFill pour(Sea& sea, const Sources& sources, const lm::DepressionFill& fill,
                   const lm::DeltaConfig& delta = test_delta,
                   const Field2D<double>* offsets = nullptr) {
    lm::RiverMouths mouths = lm::find_river_mouths(fill, all_outlet);
    mouths.cells.clear();
    mouths.volume_m.clear();
    for (const auto& [cell, volume] : sources) {  // in increasing cell index
        mouths.cells.push_back(cell);
        mouths.volume_m.push_back(volume);
    }
    return lm::fill_deltas(mouths, fill, all_outlet, delta, sea.bedrock, sea.sediment, offsets);
}

// The same, in the sea of the ground as it is.
lm::DeltaFill pour(Sea& sea, const Sources& sources) {
    return pour(sea, sources, lm::fill_depressions(sea.ground(), all_outlet));
}

// Offsets as ROUGHNESS (sim/deltas.hpp) makes them, uniform in [-a, a); with a
// salt, another pattern of the same kind.
Field2D<double> offsets_of(int cells, double dx, double a, std::uint64_t salt = 0) {
    Field2D<double> o(cells, cells, dx);
    for (std::size_t c = 0; c < o.size(); ++c) {
        const double u = lm::u64_to_unit_double(lm::splitmix64_mix(c + 1 + salt));
        o.values()[c] = a * (2.0 * u - 1.0);
    }
    return o;
}

// cell (i, j) of f after `turns` quarter turns of the map, then a mirror.
double turned(const Field2D<double>& f, int turns, bool mirror, int i, int j) {
    const int last = f.nx() - 1;
    if (mirror) {
        i = last - i;
    }
    for (int k = 0; k < turns; ++k) {
        const int was_i = i;
        i = j;
        j = last - was_i;
    }
    return f(i, j);
}

// The length of the contour at height 0 through the squares of four cell
// centres that were all sea floor, m, by linear interpolation along the edges.
double shoreline_m(const Sea& sea) {
    const Field2D<double> z = sea.ground();
    double length = 0.0;
    for (int j = 0; j + 1 < z.ny(); ++j) {
        for (int i = 0; i + 1 < z.nx(); ++i) {
            const int corner[4][2] = {{i, j}, {i + 1, j}, {i + 1, j + 1}, {i, j + 1}};
            std::vector<std::pair<double, double>> crossings;
            bool was_sea = true;
            for (int k = 0; k < 4; ++k) {
                const int* a = corner[k];
                const int* b = corner[(k + 1) % 4];
                was_sea = was_sea && sea.bedrock(a[0], a[1]) < 0.0;
                const double za = z(a[0], a[1]);
                const double zb = z(b[0], b[1]);
                if ((za > 0.0) != (zb > 0.0)) {
                    const double t = za / (za - zb);
                    crossings.emplace_back(a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1]));
                }
            }
            if (!was_sea) {
                continue;
            }
            for (std::size_t k = 0; k + 1 < crossings.size(); k += 2) {
                length += std::hypot(crossings[k + 1].first - crossings[k].first,
                                     crossings[k + 1].second - crossings[k].second);
            }
        }
    }
    return length * z.dx();
}

}  // namespace

TEST_CASE("a fan on a flat sea floor has an area close to volume over depth", "[sim][delta]") {
    constexpr double depth = 50.0;
    // The shoreline at 2000 m; the front falls 50 m in another 1000 m.
    const double half_depth_radius = 2000.0 + 0.5 * depth / test_delta.foreset_slope;
    for (const double dx : {100.0, 50.0}) {
        CAPTURE(dx);
        const int cells = static_cast<int>(8000.0 / dx) + 1;
        Sea sea(cells, dx, depth, no_land);
        const double volume = depth * std::numbers::pi * std::pow(half_depth_radius / dx, 2);
        const lm::DeltaFill filled =
            pour(sea, {{sea.index(cells / 2, cells / 2), volume}});
        CHECK(filled.sources == 1);
        CHECK(filled.export_m3 == 0.0);
        CHECK(std::abs(filled.placed_m3 - volume * dx * dx) <= 1e-12 * volume * dx * dx);
        CHECK(std::abs(sea.sediment_m() - volume) <= 1e-12 * volume);
        CHECK(filled.largest_rest < 1e-9);
        std::size_t half = 0;
        for (const double s : sea.sediment.values()) {
            half += s > 0.5 * depth ? 1 : 0;
        }
        const double area_cells = static_cast<double>(half);
        WARN("dx " << dx << ": cells more than half filled / (V / D) = "
                   << area_cells * depth / volume << ", largest rest / V " << filled.largest_rest);
        // Measured 0.976 and 0.978: the topset rises above sea level too.
        CHECK(std::abs(area_cells * depth / volume - 1.0) < 0.04);
    }
}

TEST_CASE("turning the coast 45 degrees changes a delta's area and shoreline little",
          "[sim][delta]") {
    constexpr double depth = 20.0;
    for (const double dx : {100.0, 50.0}) {
        CAPTURE(dx);
        const int cells = static_cast<int>(8000.0 / dx) + 1;
        const int mid = cells / 2;
        // Land west of the middle column, or below the diagonal. The mouth is the
        // sea cell next to the coast in the middle of the map.
        Sea straight(cells, dx, depth, [mid](int i, int) { return i < mid; });
        Sea turned(cells, dx, depth, [cells](int i, int j) { return i + j < cells - 1; });
        const double volume = depth * 0.5 * std::numbers::pi * std::pow(2500.0 / dx, 2);
        std::vector<double> area;
        std::vector<double> length;
        for (auto [sea, mouth] : {std::pair<Sea*, std::uint32_t>{&straight, straight.index(mid, mid)},
                                  std::pair<Sea*, std::uint32_t>{
                                      &turned, turned.index(mid, cells - 1 - mid)}}) {
            const lm::DeltaFill filled = pour(*sea, {{mouth, volume}});
            CHECK(filled.export_m3 == 0.0);
            std::size_t land = 0;
            const Field2D<double> z = sea->ground();
            for (std::size_t k = 0; k < z.size(); ++k) {
                land += sea->bedrock.values()[k] < 0.0 && z.values()[k] > 0.0 ? 1 : 0;
            }
            area.push_back(static_cast<double>(land) * dx * dx);
            length.push_back(shoreline_m(*sea));
        }
        WARN("dx " << dx << ": new land turned / straight " << area[1] / area[0]
                   << ", shoreline " << length[1] / length[0] << " (" << length[0] << " m)");
        CHECK(area[0] > 1e6);
        // Measured: area within 0.2 %, shoreline within 1.6 %.
        CHECK(std::abs(area[1] / area[0] - 1.0) < 0.01);
        CHECK(std::abs(length[1] / length[0] - 1.0) < 0.03);
    }
}

TEST_CASE("a fan at the map's edge loses only what lands on outlet cells", "[sim][delta]") {
    Sea sea(41, 100.0, 10.0, no_land);
    // Enough to fill a disc of about 11 cells' radius, from 5 cells off the edge.
    const double volume = 4000.0;
    const lm::DeltaFill filled = pour(sea, {{sea.index(5, 20), volume}});
    const double dx2 = 1e4;
    CHECK(filled.export_m3 > 0.0);
    CHECK(filled.export_m3 < 0.2 * volume * dx2);
    CHECK(std::abs(filled.placed_m3 + filled.export_m3 - volume * dx2) <= 1e-12 * volume * dx2);
    CHECK(std::abs(sea.sediment_m() * dx2 - filled.placed_m3) <= 1e-12 * volume * dx2);
    CHECK(filled.largest_rest < 1e-9);
    for (int j = 0; j < 41; ++j) {
        CHECK(sea.sediment(0, j) == 0.0);  // an outlet cell keeps nothing
    }
    // It carries on past where it first met the edge, 5 cells from the mouth.
    CHECK(sea.sediment(14, 20) > 0.0);
}

TEST_CASE("a deep edge cell counts as no deeper than the cell it is reached from", "[sim][delta]") {
    // The sea floor at -10 m, the west edge 100 times as deep.
    Sea flat(41, 100.0, 10.0, no_land);
    Sea trench = flat;
    for (int j = 0; j < 41; ++j) {
        trench.bedrock(0, j) = -1000.0;
    }
    for (const double volume : {100.0, 4000.0}) {
        CAPTURE(volume);
        Sea a = flat;
        Sea b = trench;
        const lm::DeltaFill on_flat = pour(a, {{a.index(1, 20), volume}});
        const lm::DeltaFill beside_trench = pour(b, {{b.index(1, 20), volume}});
        if (volume > 1000.0) {
            CHECK(on_flat.export_m3 > 0.0);  // the fan did reach the edge
        }
        CHECK(beside_trench.export_m3 == on_flat.export_m3);
        CHECK(beside_trench.placed_m3 > 0.0);
        std::size_t different = 0;
        for (std::size_t k = 0; k < a.sediment.size(); ++k) {
            different += a.sediment.values()[k] != b.sediment.values()[k] ? 1 : 0;
        }
        CHECK(different == 0);
    }
}

TEST_CASE("a fan does not spread along the map's edge", "[sim][delta]") {
    // A wall of land from side to side but for the two outlet cells at its ends:
    // the sea beyond it is reached only through them.
    Sea sea(7, 100.0, 5.0, [](int i, int j) { return j == 3 && i > 0 && i < 6; });
    const double volume = 400.0;
    const lm::DeltaFill filled = pour(sea, {{sea.index(1, 2), volume}});
    CHECK(filled.export_m3 > 0.0);
    for (int j = 4; j < 7; ++j) {
        for (int i = 0; i < 7; ++i) {
            CHECK(sea.sediment(i, j) == 0.0);
        }
    }
}

TEST_CASE("a sea with nowhere left but its edge sends the rest there", "[sim][delta]") {
    // 3 x 3 sea cells inside the edge, and far more than they and the edge hold
    // at sea level: the surface rises over all of them.
    Sea sea(5, 100.0, 10.0, no_land);
    const double volume = 1000.0;
    const lm::DeltaFill filled = pour(sea, {{sea.index(2, 2), volume}});
    const double dx2 = 1e4;
    CHECK(std::abs(filled.placed_m3 + filled.export_m3 - volume * dx2) <= 1e-12 * volume * dx2);
    CHECK(filled.export_m3 > filled.placed_m3);  // 16 edge cells against 9
    CHECK(filled.largest_rest < 1e-9);
    CHECK(sea.ground()(2, 2) > 0.0);
}

TEST_CASE("a small volume goes into the mouth cell, and none where V is not above 0",
          "[sim][delta]") {
    Sea sea(21, 100.0, 10.0, no_land);
    const lm::DeltaFill filled =
        pour(sea, {{sea.index(5, 10), -3.0}, {sea.index(10, 10), 0.25}, {sea.index(15, 10), 0.0}});
    CHECK(filled.sources == 1);
    CHECK(sea.sediment(10, 10) == 0.25);
    CHECK(sea.sediment_m() == 0.25);
}

TEST_CASE("the larger source is filled first, and the smaller builds on it", "[sim][delta]") {
    Sea together(61, 100.0, 10.0, no_land);
    Sea in_turn = together;
    Sea reversed = together;
    // One step has one sea, that of its start.
    const lm::DepressionFill start = lm::fill_depressions(together.ground(), all_outlet);
    const std::uint32_t small = together.index(28, 30);
    const std::uint32_t large = together.index(32, 30);
    pour(together, {{small, 500.0}, {large, 4000.0}}, start);
    pour(in_turn, {{large, 4000.0}}, start);
    pour(in_turn, {{small, 500.0}}, start);
    pour(reversed, {{small, 500.0}}, start);
    pour(reversed, {{large, 4000.0}}, start);
    std::size_t different = 0;
    std::size_t order_matters = 0;
    for (std::size_t k = 0; k < together.sediment.size(); ++k) {
        different += together.sediment.values()[k] != in_turn.sediment.values()[k] ? 1 : 0;
        order_matters += together.sediment.values()[k] != reversed.sediment.values()[k] ? 1 : 0;
    }
    CHECK(different == 0);
    CHECK(order_matters > 0);
    CHECK(std::abs(together.sediment_m() - 4500.0) <= 1e-9);
}

TEST_CASE("a fan goes around land, and sea it cuts off is a lake", "[sim][delta]") {
    // A wall of land with one gap of one cell, and a bay behind it that touches no
    // edge: the bay is sea only through the gap.
    const auto wall = [](int i, int j) {
        const bool inside = i >= 10 && i <= 20 && j >= 10 && j <= 20;
        const bool border = inside && (i == 10 || i == 20 || j == 10 || j == 20);
        return border && !(i == 15 && j == 20);
    };
    Sea sea(41, 100.0, 5.0, wall);
    const lm::DepressionFill before = lm::fill_depressions(sea.ground(), all_outlet);
    REQUIRE(before.sea(15, 15) == 1);
    // A mouth just outside the gap, with enough to close it above sea level.
    pour(sea, {{sea.index(15, 21), 2000.0}});
    for (std::size_t k = 0; k < sea.sediment.size(); ++k) {
        if (sea.bedrock.values()[k] > 0.0) {
            CHECK(sea.sediment.values()[k] == 0.0);
        }
    }
    const lm::DepressionFill after = lm::fill_depressions(sea.ground(), all_outlet);
    CHECK(sea.ground()(15, 21) > 0.0);
    CHECK(after.sea(15, 21) == 0);  // filled above sea level: land
    CHECK(after.sea(15, 11) == 0);  // the far side of the bay: cut off
    CHECK(after.lake_depth(15, 11) > 0.0);
}

TEST_CASE("the mouth cells are the sea cells beside land, without the outlet cells",
          "[sim][delta]") {
    Sea sea(8, 100.0, 5.0, [](int i, int) { return i >= 4; });
    const lm::DepressionFill fill = lm::fill_depressions(sea.ground(), all_outlet);
    const lm::RiverMouths mouths = lm::find_river_mouths(fill, all_outlet);
    std::vector<std::uint32_t> expected;
    for (int j = 1; j < 7; ++j) {
        expected.push_back(sea.index(3, j));
    }
    CHECK(mouths.cells == expected);
}

TEST_CASE("the rock ledger closes with deltas, at two cell sizes", "[sim][delta]") {
    for (const auto& [refine, roughness] :
         {std::pair{1, 0.0}, std::pair{2, 0.0}, std::pair{1, 3.0}, std::pair{2, 3.0}}) {
        CAPTURE(refine, roughness);
        lm::DeltaConfig delta = test_delta;
        delta.roughness = roughness;
        lm::Config config = terrain_config();
        config.map.nx *= refine;
        config.map.ny *= refine;
        lm::World world = lm::generate_world(config);
        lm::CommandQueue none;
        const lm::RunResult result = lm::run(
                world, none, config.boundary,
                {one_material(1e-4, 0.5, 1.0), {0.5}, delta, no_slides}, 1000.0 * year, 40);
        CAPTURE(result.rock.residual(), result.rock_limit_m3, result.delta_m3.value(),
                result.delta_export_m3.value());
        CHECK(result.rock_balances());
        CHECK(result.delta_m3.value() > 0.0);
        CHECK(result.delta_export_m3.value() > 0.0);
    }
}

TEST_CASE("creep alone into the sea stays there", "[sim][delta]") {
    // A block of land in a sea, no erosion.
    lm::World world = flat_world(41, 41, -10.0);
    for (int j = 15; j <= 25; ++j) {
        for (int i = 15; i <= 25; ++i) {
            world.bedrock(i, j) = 50.0;
        }
    }
    const lm::StepReport report =
        step_once(world, all_outlet, no_erosion, 1000.0 * year, {0.5});
    CHECK(report.diffusion_out_m3 > 0.0);
    CHECK(report.delta_export_m3 == 0.0);
    CHECK(std::abs(report.delta_m3 - report.diffusion_out_m3) <= 1e-12 * report.diffusion_out_m3);
}

TEST_CASE("rough fans come to rest at the cone plus each cell's offset", "[sim][delta]") {
    constexpr double depth = 20.0;
    for (const double dx : {100.0, 50.0}) {
        CAPTURE(dx);
        const int cells = static_cast<int>(6000.0 / dx) + 1;
        const double volume = depth * std::numbers::pi * std::pow(1500.0 / dx, 2);
        const lm::DeltaConfig delta{test_delta.topset_slope, test_delta.foreset_slope, 3.0};
        const double a = 3.0 * delta.topset_slope * dx;
        const Field2D<double> offsets = offsets_of(cells, dx, a, 1000);
        Sea sea(cells, dx, depth, no_land);
        const lm::DeltaFill filled =
            pour(sea, {{sea.index(cells / 2, cells / 2), volume}},
                 lm::fill_depressions(sea.ground(), all_outlet), delta, &offsets);
        CHECK(std::abs(sea.sediment_m() - volume) <= 1e-12 * volume);
        CHECK(filled.export_m3 == 0.0);
        // The R of P(R, d) = z - o is one and the same for every cell the fan
        // raised, but for the one that took the rest.
        std::vector<double> radius;
        std::size_t above = 0;
        for (int j = 0; j < cells; ++j) {
            for (int i = 0; i < cells; ++i) {
                if (sea.sediment(i, j) == 0.0) {
                    continue;
                }
                const double z = sea.bedrock(i, j) - offsets(i, j) + sea.sediment(i, j);
                const double d = dx * std::hypot(i - cells / 2, j - cells / 2);
                radius.push_back(d + z / (z > 0.0 ? delta.topset_slope : delta.foreset_slope));
                above += z > 0.0 ? 1 : 0;
            }
        }
        REQUIRE(above > 100);
        std::vector<double> sorted = radius;
        std::sort(sorted.begin(), sorted.end());
        const double r = sorted[sorted.size() / 2];
        std::size_t off = 0;
        for (const double each : radius) {
            off += std::abs(each - r) > 1e-6 ? 1 : 0;
        }
        CHECK(off <= 1);
    }
}

TEST_CASE("a fan's offsets are those of ROUGHNESS, from the cell index", "[sim][delta]") {
    constexpr int cells = 41;
    constexpr double dx = 100.0;
    const lm::DeltaConfig delta{test_delta.topset_slope, test_delta.foreset_slope, 3.0};
    Sea hashed(cells, dx, 10.0, no_land);
    Sea given = hashed;
    Sea smooth = hashed;
    const lm::DepressionFill fill = lm::fill_depressions(hashed.ground(), all_outlet);
    const Sources source = {{hashed.index(20, 20), 3000.0}};
    const Field2D<double> offsets = offsets_of(cells, dx, 3.0 * delta.topset_slope * dx);
    pour(hashed, source, fill, delta);
    pour(given, source, fill, delta, &offsets);
    pour(smooth, source, fill);
    bool as_given = true;
    bool as_smooth = true;
    for (std::size_t c = 0; c < hashed.sediment.size(); ++c) {
        as_given = as_given && hashed.sediment.values()[c] == given.sediment.values()[c];
        as_smooth = as_smooth && hashed.sediment.values()[c] == smooth.sediment.values()[c];
    }
    CHECK(as_given);
    CHECK(!as_smooth);
}

TEST_CASE("rough fans turn with the ground and its offsets", "[sim][delta]") {
    constexpr int cells = 41;
    constexpr double dx = 100.0;
    const lm::DeltaConfig delta{test_delta.topset_slope, test_delta.foreset_slope, 3.0};
    const Field2D<double> offsets = offsets_of(cells, dx, 0.3);
    const auto filled = [&](const Field2D<double>& o) {
        Sea sea(cells, dx, 10.0, no_land);
        pour(sea, {{sea.index(20, 20), 3000.0}},
             lm::fill_depressions(sea.ground(), all_outlet), delta, &o);
        return sea.sediment;
    };
    const Field2D<double> as_is = filled(offsets);
    for (int turns = 0; turns < 4; ++turns) {
        for (const bool mirror : {false, true}) {
            CAPTURE(turns, mirror);
            Field2D<double> o(cells, cells, dx);
            for (int j = 0; j < cells; ++j) {
                for (int i = 0; i < cells; ++i) {
                    o(i, j) = turned(offsets, turns, mirror, i, j);
                }
            }
            const Field2D<double> result = filled(o);
            std::size_t differing = 0;
            for (int j = 0; j < cells; ++j) {
                for (int i = 0; i < cells; ++i) {
                    differing += result(i, j) != turned(as_is, turns, mirror, i, j) ? 1 : 0;
                }
            }
            CHECK(differing == 0);
        }
    }
}

TEST_CASE("offsets do not add up from one fan to the next", "[sim][delta]") {
    constexpr int cells = 61;
    constexpr double dx = 100.0;
    const lm::DeltaConfig delta{test_delta.topset_slope, test_delta.foreset_slope, 10.0};
    Sea once(cells, dx, 10.0, no_land);
    Sea twice = once;
    const lm::DepressionFill fill = lm::fill_depressions(once.ground(), all_outlet);
    const std::uint32_t m = once.index(30, 30);
    pour(once, {{m, 8000.0}}, fill, delta);
    pour(twice, {{m, 4000.0}}, fill, delta);
    pour(twice, {{m, 4000.0}}, fill, delta);
    // The same surface, but for rounding and the cells that took a rest. The
    // offsets are up to 1 m, so adding them twice would show.
    std::size_t apart = 0;
    for (std::size_t c = 0; c < once.sediment.size(); ++c) {
        apart += std::abs(once.sediment.values()[c] - twice.sediment.values()[c]) > 1e-6 ? 1 : 0;
    }
    CHECK(apart <= 2);
}

TEST_CASE("advance refuses delta slopes out of range before anything changes", "[sim][delta]") {
    const lm::Config config = terrain_config();
    const lm::World start = lm::generate_world(config);
    for (const lm::DeltaConfig delta : {lm::DeltaConfig{0.0, 0.05}, lm::DeltaConfig{2.0, 0.05},
                                        lm::DeltaConfig{0.001, 0.0},
                                        lm::DeltaConfig{0.001, 11.0},
                                        lm::DeltaConfig{0.001, 0.05, -1.0},
                                        lm::DeltaConfig{0.001, 0.05, 11.0}}) {
        lm::World world = start;
        std::vector<lm::Timing> timings;
        CHECK_THROWS_AS(lm::advance(world, config.boundary,
                                    {one_material(1e-4, 0.5, 1.0), no_creep, delta, no_slides},
                                    year, timings),
                        std::invalid_argument);
        CHECK(!lm::world_difference(world, start).has_value());
    }
}
