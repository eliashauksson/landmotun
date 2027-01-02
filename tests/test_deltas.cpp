// Deltas (S32): sim/deltas.hpp.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <tuple>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/ledger.hpp"
#include "core/parallel.hpp"
#include "core/rng.hpp"
#include "sim/commands.hpp"
#include "sim/deltas.hpp"
#include "sim/depressions.hpp"
#include "sim/evolution.hpp"
#include "sim/fan.hpp"
#include "same_world.hpp"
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
    // Of the cells that fans have raised.
    double highest_fill() const {
        double top = -std::numeric_limits<double>::infinity();
        const Field2D<double> z = ground();
        for (std::size_t k = 0; k < z.size(); ++k) {
            if (sediment.values()[k] > 0.0) {
                top = std::max(top, z.values()[k]);
            }
        }
        return top;
    }
};

const auto no_land = [](int, int) { return false; };

using Sources = std::vector<std::pair<std::uint32_t, double>>;

// Fills the fans of the given (cell, volume in m) sources, in the sea of fill.
// The room of each list of the fans grown side by side, which no fan may enlarge.
std::vector<std::size_t> lane_rooms(const lm::FanSpace& space) {
    std::vector<std::size_t> rooms;
    for (const lm::FanLists& lane : space.lanes) {
        rooms.insert(rooms.end(), {lane.queued.capacity(), lane.covered.capacity(),
                                   lane.floor.capacity(), lane.deposit.capacity(),
                                   lane.events.capacity()});
    }
    return rooms;
}

lm::DeltaFill pour(Sea& sea, const Sources& sources, const lm::DepressionFill& fill,
                   const lm::DeltaConfig& delta = test_delta,
                   const Field2D<double>* offsets = nullptr, bool sea_rises = false) {
    lm::RiverMouths mouths = lm::find_river_mouths(fill, all_outlet, sea_rises);
    mouths.cells.clear();
    mouths.volume_m.clear();
    for (const auto& [cell, volume] : sources) {  // in increasing cell index
        mouths.cells.push_back(cell);
        mouths.volume_m.push_back(volume);
    }
    const std::vector<std::size_t> rooms = lane_rooms(mouths.space);
    const lm::DeltaFill result =
        lm::fill_deltas(mouths, fill, all_outlet, delta, sea.bedrock, sea.sediment, offsets);
    CHECK(lane_rooms(mouths.space) == rooms);  // nothing is allocated during the stage
    return result;
}

// The same, in the sea of the ground as it is.
lm::DeltaFill pour(Sea& sea, const Sources& sources) {
    return pour(sea, sources, lm::fill_depressions(sea.ground(), all_outlet));
}

// Offsets as ROUGHNESS (sim/fan.hpp) makes them, uniform in [-a, a); with a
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

TEST_CASE("a fan in a sea at -60 m is the fan at 0 m, 60 m lower", "[sim][delta]") {
    constexpr double depth = 50.0;
    for (const double dx : {100.0, 50.0}) {
        for (const bool coast : {false, true}) {
            CAPTURE(dx, coast);
            const int cells = static_cast<int>(8000.0 / dx) + 1;
            const int mid = cells / 2;
            // All sea, or land west of the middle column.
            Sea at_0(cells, dx, depth, [coast, mid](int i, int) { return coast && i < mid; });
            Sea lower = at_0;
            for (double& z : lower.bedrock.values()) {
                z -= 60.0;
            }
            // Water over 2500 m around the mouth, or over half of that on the coast. The fan's
            // front takes a part of it, so its shoreline is nearer than that.
            const double volume =
                (coast ? 0.5 : 1.0) * depth * std::numbers::pi * std::pow(2500.0 / dx, 2);
            const Sources source = {{at_0.index(mid, mid), volume}};
            const lm::DepressionFill fill =
                lm::fill_depressions(lower.ground(), all_outlet, -60.0);
            REQUIRE(fill.sea(mid, mid) == 1);
            REQUIRE((fill.sea(0, mid) == 0) == coast);  // land at 40 m
            const lm::DeltaFill expected = pour(at_0, source);
            const lm::DeltaFill filled = pour(lower, source, fill);
            CHECK(filled.sources == 1);
            CHECK(filled.export_m3 == 0.0);
            CHECK(filled.shut_in == 0);
            CHECK(std::abs(filled.placed_m3 - expected.placed_m3) <= 1e-12 * expected.placed_m3);
            CHECK(largest_difference(lower.sediment, at_0.sediment) <= 1e-9);
            // Its land is above its own sea, by no more than the topset rises over 2500 m.
            CHECK(lower.highest_fill() > -60.0);
            CHECK(lower.highest_fill() <= -60.0 + test_delta.topset_slope * 2500.0);
        }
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
    // at sea level: the fan stops at its flat top, and the rest leaves the map.
    Sea sea(5, 100.0, 10.0, no_land);
    const double volume = 1000.0;
    const lm::DeltaFill filled = pour(sea, {{sea.index(2, 2), volume}});
    const double dx2 = 1e4;
    CHECK(std::abs(filled.placed_m3 + filled.export_m3 - volume * dx2) <= 1e-12 * volume * dx2);
    CHECK(filled.export_m3 > filled.placed_m3);
    CHECK(filled.shut_in == 1);
    CHECK(filled.largest_rest == 0.0);  // which leaves shut-in fans out
    // The shoreline is as far as the furthest cell, the corner of the edge.
    const double top = test_delta.topset_slope * 100.0 * std::sqrt(8.0);
    const Field2D<double> z = sea.ground();
    CHECK(std::abs(z(2, 2) - top) <= 1e-12);
    for (int j = 1; j < 4; ++j) {
        for (int i = 1; i < 4; ++i) {
            CHECK(z(i, j) > 0.0);
            CHECK(z(i, j) <= z(2, 2));
        }
    }
}

TEST_CASE("the sea keeps the share of a mouth's volume, and the rest leaves", "[sim][delta]") {
    for (const double dx : {100.0, 50.0}) {
        for (const double share : {0.5, 0.25}) {
            CAPTURE(dx, share);
            const int cells = static_cast<int>(6000.0 / dx) + 1;
            const double volume = 20.0 * std::numbers::pi * std::pow(1500.0 / dx, 2);
            const double dx2 = dx * dx;
            lm::DeltaConfig delta = test_delta;
            delta.roughness = 3.0;
            Sea whole(cells, dx, 20.0, no_land);
            Sea shared = whole;
            const std::uint32_t m = whole.index(cells / 2, cells / 2);
            const lm::DepressionFill fill = lm::fill_depressions(whole.ground(), all_outlet);
            const lm::DeltaFill of_less = pour(whole, {{m, share * volume}}, fill, delta);
            CHECK(of_less.bypass_m3 == 0.0);
            delta.kept_share = share;
            const lm::DeltaFill filled = pour(shared, {{m, volume}}, fill, delta);
            CHECK(filled.sources == 1);
            CHECK(filled.shut_in == 0);
            CHECK(filled.export_m3 == 0.0);
            CHECK(filled.placed_m3 == of_less.placed_m3);
            CHECK(std::abs(filled.placed_m3 - share * volume * dx2) <= 1e-12 * volume * dx2);
            CHECK(std::abs(filled.bypass_m3 - (1.0 - share) * volume * dx2) <=
                  1e-12 * volume * dx2);
            CHECK(std::ranges::equal(shared.sediment.values(), whole.sediment.values()));
        }
    }
}

TEST_CASE("a share of 0 keeps nothing", "[sim][delta]") {
    Sea sea(21, 100.0, 10.0, no_land);
    lm::DeltaConfig delta = test_delta;
    delta.kept_share = 0.0;
    const lm::DeltaFill filled = pour(sea, {{sea.index(10, 10), 500.0}},
                                      lm::fill_depressions(sea.ground(), all_outlet), delta);
    CHECK(filled.sources == 1);
    CHECK(filled.placed_m3 == 0.0);
    CHECK(filled.bypass_m3 == 500.0 * 1e4);
    CHECK(sea.sediment_m() == 0.0);
}

TEST_CASE("a fan shut in on one cell ends at its flat top", "[sim][delta]") {
    for (const double dx : {100.0, 50.0}) {
        for (const double roughness : {0.0, 3.0}) {
            CAPTURE(dx, roughness);
            // Land, but for the edge and one cell beside it.
            const auto land = [](int i, int j) { return i > 0 && !(i == 1 && j == 5); };
            Sea sea(11, dx, 10.0, land);
            lm::DeltaConfig delta = test_delta;
            delta.roughness = roughness;
            // The same river's load of a step at both sizes: 3 km over a cell of 100 m.
            const double volume = 3e7 / (dx * dx);
            const lm::DeltaFill filled = pour(sea, {{sea.index(1, 5), volume}},
                                              lm::fill_depressions(sea.ground(), all_outlet), delta);
            CHECK(filled.shut_in == 1);
            const double z = sea.ground()(1, 5);
            CHECK(z > -roughness * delta.topset_slope * dx);
            CHECK(z <= delta.topset_slope * (2.0 + roughness) * dx);
            CHECK(std::abs(filled.placed_m3 + filled.export_m3 - 3e7) <= 1e-12 * 3e7);
            CHECK(std::abs(filled.placed_m3 - sea.sediment_m() * dx * dx) <= 1e-12 * 3e7);
        }
    }
}

TEST_CASE("a fan shut in in a bay ends at the same flat top at two cell sizes", "[sim][delta]") {
    // A bay 1600 m deep and wide in the land, open to the map's west edge alone.
    struct Bay {
        Sea sea;
        int mouth_i;
        int mouth_j;
        double furthest_m;  // of the bay's cells, the edge's too, from the mouth

        explicit Bay(double dx)
            : sea(static_cast<int>(4000.0 / dx), dx, 10.0,
                  [dx](int i, int j) {
                      const double x = (i + 0.5) * dx;
                      const double y = (j + 0.5) * dx;
                      return !(x < 1600.0 && y > 1200.0 && y < 2800.0);
                  }),
              mouth_i(static_cast<int>(1600.0 / dx) - 1),
              mouth_j(static_cast<int>(2000.0 / dx)),
              furthest_m(std::hypot(mouth_i * dx, mouth_j * dx - 1200.0)) {}
    };
    for (const double roughness : {0.0, 3.0}) {
        CAPTURE(roughness);
        lm::DeltaConfig delta = test_delta;
        delta.roughness = roughness;
        std::vector<double> tops;
        for (const double dx : {100.0, 50.0}) {
            CAPTURE(dx);
            Bay bay(dx);
            Bay twice = bay;
            const lm::DepressionFill fill = lm::fill_depressions(bay.sea.ground(), all_outlet);
            const double offset_m = roughness * delta.topset_slope * dx;
            const double volume = 1e9 / (dx * dx);  // 390 m over the whole bay
            const std::uint32_t m = bay.sea.index(bay.mouth_i, bay.mouth_j);
            const lm::DeltaFill filled = pour(bay.sea, {{m, volume}}, fill, delta);
            CHECK(filled.shut_in == 1);
            CHECK(std::abs(filled.placed_m3 + filled.export_m3 - 1e9) <= 1e-12 * 1e9);
            const double top = delta.topset_slope * bay.furthest_m;
            CHECK(bay.sea.highest_fill() <= top + offset_m + 1e-12);
            tops.push_back(bay.sea.highest_fill());

            // Two such fans in one step: the second stands on the first.
            const std::uint32_t other = twice.sea.index(bay.mouth_i, bay.mouth_j - 1);
            const lm::DeltaFill both = pour(twice.sea, {{other, volume}, {m, volume}}, fill, delta);
            CHECK(both.shut_in == 2);
            CHECK(twice.sea.highest_fill() > bay.sea.highest_fill());
            CHECK(twice.sea.highest_fill() <= 2.0 * top + offset_m + 1e-12);
        }
        if (roughness == 0.0) {
            CHECK(std::abs(tops[1] - tops[0]) <= delta.topset_slope * 100.0);
        }
    }
}

TEST_CASE("a fan shut in among scattered sea cells builds no heaps", "[sim][delta]") {
    // A nearly full bay, as roughness leaves one: shallow sea cells among land cells.
    constexpr int cells = 31;
    constexpr double dx = 100.0;
    lm::DeltaConfig delta = test_delta;
    delta.roughness = 3.0;
    const double offset_m = 3.0 * delta.topset_slope * dx;
    Sea sea(cells, dx, 0.1, [](int i, int j) {
        const auto c = static_cast<std::uint64_t>(j * cells + i);
        const bool in_bay = i < 16 && j >= 8 && j < 23;
        return !in_bay || (i > 0 && i < 15 && lm::splitmix64_mix(c + 99) % 2 == 0);
    });
    const lm::DepressionFill fill = lm::fill_depressions(sea.ground(), all_outlet);
    const std::uint32_t m = sea.index(15, 15);
    REQUIRE(fill.sea.values()[m] == 1);
    const lm::DeltaFill filled = pour(sea, {{m, 5000.0}}, fill, delta);
    CHECK(filled.shut_in == 1);
    CHECK(std::ranges::count_if(sea.sediment.values(), [](double s) { return s > 0.0; }) > 50);
    // A cell whose offset puts it above the sea is entered up to one offset later,
    // so the top is up to one offset higher, and a cell's own offset is on top of it.
    const double furthest_m = dx * std::hypot(15, 8);
    CHECK(sea.highest_fill() <= delta.topset_slope * furthest_m + 2.0 * offset_m);
}

TEST_CASE("while the sea rises a fan goes on up the valley behind it", "[sim][delta]") {
    // Sea in the west, land of 100 m in the east with a valley along row 30, whose bed rises
    // 0.1 m a cell and its sides, rows 29 and 31, lie 0.05 and 0.25 m higher. Beside it a lake
    // cell, a shelf that stands too high, and low ground that the fan could cover but can't
    // reach. All the expected heights are SHAPE's for a shoreline at 1540 m.
    constexpr int cells = 61;
    constexpr int shore = 30;  // the first land column
    constexpr int row = 30;
    constexpr double dx = 100.0;
    constexpr double radius_m = 1540.0;
    Sea sea(cells, dx, 5.0, [](int i, int) { return i >= shore; });
    for (int i = shore; i < shore + 20; ++i) {
        const double bed = 0.1 * (i - shore + 1);
        sea.bedrock(i, row - 1) = bed + 0.05;
        sea.bedrock(i, row) = bed;
        sea.bedrock(i, row + 1) = bed + 0.25;
    }
    sea.bedrock(33, 33) = 0.2;                       // a lake cell too, with no way there
    sea.bedrock(shore + 1, row - 2) = -1.0;          // a lake cell, as the bed lies above it
    sea.bedrock(shore + 3, row + 2) = 1.3;           // higher than the fan there
    const Field2D<double> before = sea.ground();
    const lm::DepressionFill fill = lm::fill_depressions(before, all_outlet);
    REQUIRE(fill.lake_depth(shore + 1, row - 2) > 0.0);
    REQUIRE(fill.lake_depth(33, 33) > 0.0);

    const auto surface = [&](int i, int j) {
        const double d = dx * std::hypot(i - (shore - 1), j - row);
        return (radius_m >= d ? test_delta.topset_slope : test_delta.foreset_slope) *
               (radius_m - d);
    };
    // Every cell the fan could take, and those of them that it takes on land.
    const auto open = [&](int i, int j) {
        return i < shore || (i < shore + 20 && std::abs(j - row) <= 1) ||
               (i == shore + 3 && j == row + 2);
    };
    lm::CompensatedSum volume;
    std::size_t land = 0;
    for (int j = 0; j < cells; ++j) {
        for (int i = 0; i < cells; ++i) {
            if (open(i, j) && surface(i, j) > before(i, j)) {
                volume.add(surface(i, j) - before(i, j));
                land += i >= shore ? 1 : 0;
            }
        }
    }
    REQUIRE(land > 12);
    Sea still = sea;
    const Sources source{{sea.index(shore - 1, row), volume.value()}};
    const lm::DeltaFill filled = pour(sea, source, fill, test_delta, nullptr, true);
    CHECK(filled.shut_in == 0);
    CHECK(filled.export_m3 == 0.0);
    CHECK(std::abs(filled.placed_m3 - volume.value() * dx * dx) <= 1e-5);
    for (int j = 0; j < cells; ++j) {
        for (int i = 0; i < cells; ++i) {
            CAPTURE(i, j);
            const double expected =
                open(i, j) ? std::max(before(i, j), surface(i, j)) : before(i, j);
            CHECK(std::abs(sea.ground()(i, j) - expected) <= 1e-9);
        }
    }
    // While it doesn't rise, the same rock stays in the sea.
    pour(still, source, fill);
    CHECK(std::abs(still.sediment_m() - volume.value()) <= 1e-9);
    for (int j = 0; j < cells; ++j) {
        for (int i = shore; i < cells; ++i) {
            CHECK(still.sediment(i, j) == 0.0);
        }
    }
}

TEST_CASE("a fan that goes on over land leaves dry outlet cells alone", "[sim][delta]") {
    // The west edge is high but for one cell, which is dry, base level and lower than the fan
    // there. A fan that took it would carry its rock off the map.
    Sea sea(21, 100.0, 1.0, [](int i, int) { return i == 0; });
    sea.bedrock(0, 10) = 0.05;
    sea.bedrock(1, 10) = 0.05;  // land
    const lm::DepressionFill fill = lm::fill_depressions(sea.ground(), all_outlet);
    REQUIRE((fill.sea(0, 10) == 0 && fill.sea(1, 10) == 0 && fill.sea(2, 10) != 0));
    const lm::DeltaFill filled =
        pour(sea, {{sea.index(3, 10), 60.0}}, fill, test_delta, nullptr, true);
    // The height of the source is that of the shoreline, so the fan stands above 0.05 m at the
    // edge cell, 300 m from it.
    REQUIRE(sea.ground()(3, 10) - 0.001 * 300.0 > 0.05);
    CHECK(sea.sediment(1, 10) > 0.0);
    CHECK(filled.export_m3 == 0.0);
    CHECK(std::abs(sea.sediment_m() - 60.0) <= 1e-12);
}

TEST_CASE("a fan that crosses a spit takes no sea at the map's edge from it", "[sim][delta]") {
    // Deep sea along the west edge, a low spit beside it, and the source right behind that.
    // From the spit's cells the edge would count as dry land of their height.
    Sea sea(41, 100.0, 1.0, no_land);
    for (int j = 0; j < 41; ++j) {
        sea.bedrock(0, j) = -20.0;
        sea.bedrock(1, j) = 0.05;
    }
    const lm::DepressionFill fill = lm::fill_depressions(sea.ground(), all_outlet);
    REQUIRE((fill.sea(0, 20) != 0 && fill.sea(1, 20) == 0 && fill.lake_depth(1, 20) == 0.0));
    const lm::DeltaFill filled =
        pour(sea, {{sea.index(2, 20), 60.0}}, fill, test_delta, nullptr, true);
    CHECK(sea.sediment(1, 20) > 0.0);
    CHECK(filled.export_m3 == 0.0);
    CHECK(std::abs(sea.sediment_m() - 60.0) <= 1e-12);
}

TEST_CASE("a full bay ends at its flat top, low land beside it or not", "[sim][delta]") {
    // The sea is one row of cells from the map's west edge to the source, 400 m from it, so
    // the fan ends with its shoreline there: R = 400 m, and P = 0.4 m at the source.
    constexpr int j0 = 10;
    constexpr double dx = 100.0;
    for (const bool sea_rises : {false, true}) {
        CAPTURE(sea_rises);
        Sea sea(21, dx, 10.0, [](int i, int j) { return !(j == j0 && i <= 4); });
        // A crooked path inland. The third cell enters at R = 300 + 0.1 / 0.001 = 400 m, as the
        // last sea cell reaches the topset, and the fourth, only behind it, at once.
        sea.bedrock(5, 10) = 0.01;
        sea.bedrock(6, 11) = 0.02;
        sea.bedrock(7, 10) = 0.1;
        sea.bedrock(7, 9) = 0.03;
        for (int k = 1; k <= 9; ++k) {  // its way down to the map's edge, or it were a lake
            sea.bedrock(7 + k, 9 - k) = 0.03 - 0.001 * k;
        }
        sea.bedrock(5, 9) = 0.31;  // would enter at 451 m
        const Field2D<double> before = sea.ground();
        const lm::DepressionFill fill = lm::fill_depressions(before, all_outlet);
        for (const double z : fill.lake_depth.values()) {
            REQUIRE(z == 0.0);
        }
        const lm::DeltaFill filled =
            pour(sea, {{sea.index(4, j0), 1000.0}}, fill, test_delta, nullptr, sea_rises);
        CHECK(filled.shut_in == 1);
        CHECK(std::abs(filled.placed_m3 + filled.export_m3 - 1e7) <= 1e-5);
        CHECK(std::abs(filled.placed_m3 - sea.sediment_m() * dx * dx) <= 1e-5);
        const auto top = [&](int i, int j) {
            return 0.001 * (400.0 - dx * std::hypot(i - 4, j - j0));
        };
        const Field2D<double> after = sea.ground();
        for (int i = 1; i <= 4; ++i) {
            CHECK(std::abs(after(i, j0) - top(i, j0)) <= 1e-12);
        }
        for (const auto& [i, j] : {std::pair{5, 10}, {6, 11}, {7, 9}}) {
            CAPTURE(i, j);
            CHECK(std::abs(after(i, j) - (sea_rises ? top(i, j) : before(i, j))) <= 1e-12);
        }
        CHECK(std::abs(after(7, 10) - 0.1) <= 1e-12);
        CHECK(after(5, 9) == before(5, 9));
        CHECK(after(5, 11) == before(5, 11));
        CHECK(after(8, 8) == before(8, 8));  // 447 m away
    }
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

namespace {

// What pour does, but with each fan grown at its turn on the ground that the one before it
// left: what SIDE BY SIDE (sim/fan.hpp) must come to.
lm::FanTotals pour_in_turn(Sea& sea, Sources sources, const lm::DepressionFill& fill,
                           const lm::DeltaConfig& delta, bool sea_rises) {
    std::ranges::stable_sort(sources, std::greater<>(), &Sources::value_type::second);
    lm::FanSpace space;
    lm::fill_values(space.marks, sea.bedrock.size(), std::uint16_t{0});
    space.fit(sea.bedrock.size());
    lm::Fan fan(fill, all_outlet, delta, sea.bedrock, sea.sediment, nullptr, sea_rises, space);
    lm::FanTotals totals;
    for (const auto& [cell, volume] : sources) {
        REQUIRE(fan.place(cell, volume, totals));
    }
    return totals;
}

// Whether both ways give the same land and the same numbers, to the last bit, whatever the
// threads.
void check_side_by_side(const Sea& start, const Sources& sources, const lm::DeltaConfig& delta,
                        bool sea_rises) {
    const lm::DepressionFill fill = lm::fill_depressions(start.ground(), all_outlet);
    Sea expected = start;
    const lm::FanTotals totals = pour_in_turn(expected, sources, fill, delta, sea_rises);
    const double dx2 = start.bedrock.dx() * start.bedrock.dx();
    for (const unsigned threads : {1u, 4u}) {
        CAPTURE(threads, sea_rises);
        lm::set_thread_count(threads);
        Sea sea = start;
        const lm::DeltaFill result = pour(sea, sources, fill, delta, nullptr, sea_rises);
        lm::set_thread_count(0);
        CHECK(std::ranges::equal(sea.sediment.values(), expected.sediment.values()));
        CHECK(result.placed_m3 == totals.placed_m.value() * dx2);
        CHECK(result.export_m3 == totals.export_m.value() * dx2);
        CHECK(result.bypass_m == totals.bypass_m.value());
        CHECK(result.rounding_m3 == totals.rounding_m * dx2);
        CHECK(result.shut_in == totals.shut_in);
        CHECK(result.largest_rest == totals.largest_rest);
        CHECK(result.sources == sources.size());
    }
}

}  // namespace

TEST_CASE("fans grown side by side are the fans built one after another", "[sim][delta]") {
    // Low islands in a shallow sea of uneven depth, with a river mouth on nearly every shore:
    // some fans stand alone, many run into earlier ones, and there are several batches.
    constexpr int cells = 200;
    Sea sea(cells, 100.0, 5.0, no_land);
    const auto random = [](std::uint32_t c, std::uint64_t salt) {
        return lm::u64_to_unit_double(lm::splitmix64_mix(c + salt));
    };
    Sources sources;
    for (int j = 1; j + 1 < cells; ++j) {
        for (int i = 1; i + 1 < cells; ++i) {
            const std::uint32_t c = sea.index(i, j);
            const bool island = i % 7 == 3 && j % 7 == 3;
            sea.bedrock(i, j) = island ? 3.0 * random(c, 1) + 0.01 : -1.0 - 12.0 * random(c, 2);
            const bool shore = std::abs(i % 7 - 3) <= 1 && std::abs(j % 7 - 3) <= 1;
            if (shore && !island && random(c, 3) < 0.6) {
                sources.emplace_back(c, std::pow(10.0, 3.5 * random(c, 4) - 1.0));
            }
        }
    }
    REQUIRE(sources.size() > 3 * lm::FanSpace::batch);
    lm::DeltaConfig delta = test_delta;
    delta.roughness = 3.0;
    delta.kept_share = 0.7;
    for (const bool sea_rises : {false, true}) {
        check_side_by_side(sea, sources, delta, sea_rises);
    }
}

TEST_CASE("a fan that needs more room than the others share is grown in its turn",
          "[sim][delta]") {
    constexpr int cells = 320;
    // An island, as without any land there is no mouth and no room for one.
    const Sea sea(cells, 100.0, 5.0, [](int i, int j) { return i == 300 && j == 300; });
    // The largest covers over 8192 cells; of the two others one stands on it.
    const Sources sources{{sea.index(20, 20), 300.0},
                          {sea.index(160, 160), 1.2e6},
                          {sea.index(170, 160), 400.0}};
    Sea large = sea;
    pour(large, {sources[1]});
    REQUIRE(std::ranges::count_if(large.sediment.values(), [](double s) { return s > 0.0; }) >
            static_cast<std::ptrdiff_t>(lm::FanSpace::lane_cells));
    check_side_by_side(sea, sources, test_delta, false);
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
    const lm::RiverMouths mouths = lm::find_river_mouths(fill, all_outlet, false);
    std::vector<std::uint32_t> expected;
    for (int j = 1; j < 7; ++j) {
        expected.push_back(sea.index(3, j));
    }
    CHECK(mouths.cells == expected);
}

TEST_CASE("the rock ledger closes with deltas, at two cell sizes", "[sim][delta]") {
    for (const auto& [refine, roughness, share] :
         {std::tuple{1, 0.0, 1.0}, std::tuple{2, 0.0, 1.0}, std::tuple{1, 3.0, 1.0},
          std::tuple{2, 3.0, 1.0}, std::tuple{1, 3.0, 0.5}, std::tuple{2, 3.0, 0.5}}) {
        CAPTURE(refine, roughness, share);
        lm::DeltaConfig delta = test_delta;
        delta.roughness = roughness;
        delta.kept_share = share;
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
        CHECK((result.delta_bypass_m3.value() > 0.0) == (share < 1.0));
        CHECK(result.shut_in_fans > 0);
    }
}

TEST_CASE("a split run equals a run in one piece with a share below 1", "[sim][delta]") {
    const lm::Config config = terrain_config();
    lm::DeltaConfig delta = test_delta;
    delta.roughness = 3.0;
    delta.kept_share = 0.5;
    const lm::Processes processes{one_material(1e-4, 0.5, 1.0), {0.5}, delta, no_slides};
    lm::World whole = lm::generate_world(config);
    lm::World parts = whole;
    lm::CommandQueue none;
    lm::run(whole, none, config.boundary, processes, 1000.0 * year, 20);
    lm::run(parts, none, config.boundary, processes, 1000.0 * year, 7);
    lm::run(parts, none, config.boundary, processes, 1000.0 * year, 13);
    check_same(parts, whole);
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

TEST_CASE("advance refuses delta settings out of range before anything changes", "[sim][delta]") {
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    constexpr double infinity = std::numeric_limits<double>::infinity();
    const lm::Config config = terrain_config();
    const lm::World start = lm::generate_world(config);
    for (const lm::DeltaConfig delta : {lm::DeltaConfig{0.0, 0.05}, lm::DeltaConfig{2.0, 0.05},
                                        lm::DeltaConfig{0.001, 0.0},
                                        lm::DeltaConfig{0.001, 11.0},
                                        lm::DeltaConfig{0.001, 0.05, -1.0},
                                        lm::DeltaConfig{0.001, 0.05, 11.0},
                                        lm::DeltaConfig{0.001, 0.05, 0.0, -0.1},
                                        lm::DeltaConfig{0.001, 0.05, 0.0, 1.1},
                                        lm::DeltaConfig{0.001, 0.05, 0.0, nan},
                                        lm::DeltaConfig{0.001, 0.05, 0.0, 1.0, -0.001},
                                        lm::DeltaConfig{0.001, 0.05, 0.0, 1.0, 1.1},
                                        lm::DeltaConfig{0.001, 0.05, 0.0, 1.0, infinity},
                                        lm::DeltaConfig{0.001, 0.05, 0.0, 1.0, nan}}) {
        lm::World world = start;
        std::vector<lm::Timing> timings;
        CHECK_THROWS_AS(lm::advance(world, config.boundary,
                                    {one_material(1e-4, 0.5, 1.0), no_creep, delta, no_slides},
                                    year, timings),
                        std::invalid_argument);
        CHECK(!lm::world_difference(world, start).has_value());
    }
}

TEST_CASE("a map without sea keeps no room for fans, also while the sea rises", "[sim][delta]") {
    const Sea dry(21, 100.0, 1.0, [](int, int) { return true; });
    const lm::DepressionFill fill = lm::fill_depressions(dry.ground(), all_outlet);
    const lm::RiverMouths mouths = lm::find_river_mouths(fill, all_outlet, true);
    REQUIRE(mouths.cells.empty());
    CHECK(mouths.space.alone.queued.capacity() == 0);
    CHECK(mouths.space.alone.events.capacity() == 0);
}
