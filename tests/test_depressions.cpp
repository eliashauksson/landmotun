#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "sim/depressions.hpp"
#include "sim/world.hpp"

namespace {

constexpr lm::EdgeKind outlet = lm::EdgeKind::outlet;
constexpr lm::EdgeKind closed = lm::EdgeKind::closed;
// west, east, south, north
constexpr lm::BoundaryConfig all_open{outlet, outlet, outlet, outlet};
constexpr lm::BoundaryConfig only_west{outlet, closed, closed, closed};
constexpr lm::BoundaryConfig only_east{closed, outlet, closed, closed};
constexpr lm::BoundaryConfig only_south{closed, closed, outlet, closed};
constexpr lm::BoundaryConfig only_north{closed, closed, closed, outlet};

using Rows = std::vector<std::vector<double>>;

// rows are written north first, as on a map: rows.front() is j = ny - 1.
lm::Field2D<double> grid(const Rows& rows) {
    const int nx = static_cast<int>(rows.front().size());
    const int ny = static_cast<int>(rows.size());
    lm::Field2D<double> z(nx, ny, 10.0);
    for (int j = 0; j < ny; ++j) {
        const auto& row = rows[static_cast<std::size_t>(ny - 1 - j)];
        REQUIRE(static_cast<int>(row.size()) == nx);
        for (int i = 0; i < nx; ++i) {
            z(i, j) = row[static_cast<std::size_t>(i)];
        }
    }
    return z;
}

// The field's rows, north first, for comparing with a Rows literal.
template <typename T>
Rows rows_of(const lm::Field2D<T>& field) {
    Rows rows;
    for (int j = field.ny() - 1; j >= 0; --j) {
        std::vector<double>& row = rows.emplace_back();
        for (int i = 0; i < field.nx(); ++i) {
            row.push_back(static_cast<double>(field(i, j)));
        }
    }
    return rows;
}

// The filled surface the slow, obvious way, as a reference: start every cell
// that is not base level at infinity, and lower cells to
// max(ground, lowest neighbour) until none changes. Coming from above matters:
// the rule alone also holds for a lake that is too high, whose cells hold each
// other up.
lm::Field2D<double> relaxed_surface(const lm::Field2D<double>& z, const lm::DepressionFill& fill) {
    lm::Field2D<double> water = z;
    for (int j = 0; j < z.ny(); ++j) {
        for (int i = 0; i < z.nx(); ++i) {
            water(i, j) = fill.sea(i, j) == 1          ? 0.0
                          : fill.base_level(i, j) == 1 ? z(i, j)
                                                       : std::numeric_limits<double>::infinity();
        }
    }
    bool changed = true;
    while (changed) {
        changed = false;
        for (int j = 0; j < z.ny(); ++j) {
            for (int i = 0; i < z.nx(); ++i) {
                if (fill.base_level(i, j) == 1) {
                    continue;
                }
                double lowest = std::numeric_limits<double>::infinity();
                for (int dj = -1; dj <= 1; ++dj) {
                    for (int di = -1; di <= 1; ++di) {
                        if ((di != 0 || dj != 0) && z.in_bounds(i + di, j + dj)) {
                            lowest = std::min(lowest, water(i + di, j + dj));
                        }
                    }
                }
                const double next = std::max(z(i, j), lowest);
                if (next < water(i, j)) {
                    water(i, j) = next;
                    changed = true;
                }
            }
        }
    }
    return water;
}

bool same_values(const lm::Field2D<double>& a, const lm::Field2D<double>& b) {
    return std::equal(a.values().begin(), a.values().end(), b.values().begin(), b.values().end());
}

}  // namespace

TEST_CASE("fill: a single pit rises to its spill height", "[depressions]") {
    // The rim's lowest point, 6, is the way out.
    const lm::Field2D<double> z = grid({{9, 9, 9, 9, 9},
                                        {9, 8, 8, 8, 9},
                                        {9, 8, 2, 8, 9},
                                        {9, 8, 8, 6, 9},
                                        {9, 9, 9, 9, 5}});
    const lm::DepressionFill fill = lm::fill_depressions(z, all_open);
    CHECK(rows_of(fill.filled) == Rows{{9, 9, 9, 9, 9},
                                       {9, 8, 8, 8, 9},
                                       {9, 8, 6, 8, 9},
                                       {9, 8, 8, 6, 9},
                                       {9, 9, 9, 9, 5}});
    CHECK(fill.lake_depth(2, 2) == 4.0);
    const lm::LakeSummary lakes = lm::summarise_lakes(fill);
    CHECK(lakes.cells == 1);
    CHECK(lakes.area_m2 == 100.0);
    CHECK(lakes.max_depth_m == 4.0);
}

TEST_CASE("fill: nested pits join into one lake", "[depressions]") {
    // Two pits (1 and 2) split by a ridge of 4, inside a rim whose lowest
    // outward step is 7.
    const lm::Field2D<double> z = grid({{9, 9, 9, 9, 9, 9, 9},
                                        {9, 8, 8, 8, 8, 8, 9},
                                        {9, 8, 1, 4, 2, 7, 3},
                                        {9, 8, 8, 8, 8, 8, 9},
                                        {9, 9, 9, 9, 9, 9, 9}});
    const lm::DepressionFill fill = lm::fill_depressions(z, all_open);
    CHECK(rows_of(fill.filled)[2] == std::vector<double>{9, 8, 7, 7, 7, 7, 3});
    CHECK(fill.lake_depth(2, 2) == 6.0);
    CHECK(fill.lake_depth(3, 2) == 3.0);
    CHECK(fill.lake_depth(4, 2) == 5.0);
    CHECK(lm::summarise_lakes(fill).cells == 3);

    // With the ridge higher than the way out, only the pit beside the way out
    // fills to it; the other fills to the ridge.
    lm::Field2D<double> split = z;
    split(3, 2) = 7.5;
    const lm::DepressionFill two = lm::fill_depressions(split, all_open);
    CHECK(two.filled(2, 2) == 7.5);
    CHECK(two.filled(4, 2) == 7.0);
}

TEST_CASE("fill: a pit beside an outlet cell", "[depressions]") {
    // The pit at (1, 1) touches the outlet cell of height 4, to its west.
    const lm::Field2D<double> z = grid({{9, 9, 9, 9},
                                        {4, 1, 9, 9},
                                        {9, 9, 9, 9}});
    const lm::DepressionFill fill = lm::fill_depressions(z, all_open);
    CHECK(fill.filled(1, 1) == 4.0);
    CHECK(fill.lake_depth(1, 1) == 3.0);
    // The outlet cell keeps its own height.
    CHECK(fill.filled(0, 1) == 4.0);
    CHECK(fill.base_level(0, 1) == 1);
    CHECK(fill.base_level(1, 1) == 0);
}

TEST_CASE("fill: a low outlet cell stays at its height", "[depressions]") {
    // A "pit" on an outlet edge is no lake: its water leaves the map.
    const lm::Field2D<double> z = grid({{9, 9, 9},
                                        {2, 9, 9},
                                        {9, 9, 9}});
    const lm::DepressionFill fill = lm::fill_depressions(z, all_open);
    CHECK(same_values(fill.filled, z));
    CHECK(lm::summarise_lakes(fill).cells == 0);
}

TEST_CASE("fill: a plateau is left as it is", "[depressions]") {
    const lm::Field2D<double> flat(6, 5, 10.0, 0.0, 0.0, 12.5);
    const lm::DepressionFill fill = lm::fill_depressions(flat, only_west);
    CHECK(same_values(fill.filled, flat));
    CHECK(lm::summarise_lakes(fill).cells == 0);
}

TEST_CASE("fill: a diagonal gap drains a pit", "[depressions]") {
    // The only way out of (1, 1) below 9 is diagonal, through (2, 2) to the
    // outlet corner (3, 3).
    const lm::Field2D<double> z = grid({{9, 9, 9, 1},
                                        {9, 9, 2, 9},
                                        {9, 3, 9, 9},
                                        {9, 9, 9, 9}});
    const lm::DepressionFill fill = lm::fill_depressions(z, all_open);
    CHECK(same_values(fill.filled, z));
}

TEST_CASE("fill: closed edges send water to the open edge", "[depressions]") {
    // Ground rises towards the east. With the west edge open it all drains.
    const lm::Field2D<double> ramp = grid({{1, 2, 3, 4},
                                           {1, 2, 3, 4},
                                           {1, 2, 3, 4}});
    CHECK(same_values(lm::fill_depressions(ramp, only_west).filled, ramp));
    // With only the east edge open, everything fills to its height, 4.
    const lm::DepressionFill east = lm::fill_depressions(ramp, only_east);
    CHECK(rows_of(east.filled) == Rows{{4, 4, 4, 4}, {4, 4, 4, 4}, {4, 4, 4, 4}});
    CHECK(rows_of(east.base_level) == Rows{{0, 0, 0, 1}, {0, 0, 0, 1}, {0, 0, 0, 1}});

    // A low cell on a closed edge does not drain through it.
    const lm::Field2D<double> notch = grid({{9, 9, 9, 9},
                                            {1, 7, 8, 5},
                                            {9, 9, 9, 9}});
    CHECK(lm::fill_depressions(notch, only_east).filled(0, 1) == 8.0);
    CHECK(lm::fill_depressions(notch, only_west).filled(0, 1) == 1.0);
    // South and north: here every way from (0, 1) to either edge crosses 9.
    CHECK(lm::fill_depressions(notch, only_south).filled(0, 1) == 9.0);
    CHECK(lm::fill_depressions(notch, only_north).filled(0, 1) == 9.0);
}

TEST_CASE("outlet cells: edges and corners", "[depressions]") {
    constexpr int nx = 4;
    constexpr int ny = 3;
    const auto map = [](const lm::BoundaryConfig& boundary) {
        std::string text;
        for (int j = ny - 1; j >= 0; --j) {
            for (int i = 0; i < nx; ++i) {
                text += lm::is_outlet_cell(nx, ny, i, j, boundary) ? 'o' : '.';
            }
            text += '\n';
        }
        return text;
    };
    // A corner is an outlet if either of its edges is.
    CHECK(map(only_west) == "o...\no...\no...\n");
    CHECK(map(only_east) == "...o\n...o\n...o\n");
    CHECK(map(only_south) == "....\n....\noooo\n");
    CHECK(map(only_north) == "oooo\n....\n....\n");
    CHECK(map(all_open) == "oooo\no..o\noooo\n");

    // The fill's base level is the same set of cells, on dry land.
    const lm::Field2D<double> z(nx, ny, 10.0, 0.0, 0.0, 5.0);
    for (const lm::BoundaryConfig& boundary :
         {only_west, only_east, only_south, only_north, all_open}) {
        const lm::DepressionFill fill = lm::fill_depressions(z, boundary);
        for (int j = 0; j < ny; ++j) {
            for (int i = 0; i < nx; ++i) {
                CHECK((fill.base_level(i, j) == 1) ==
                      lm::is_outlet_cell(nx, ny, i, j, boundary));
            }
        }
    }
}

TEST_CASE("sea: below sea level and connected to an outlet", "[depressions]") {
    const lm::Field2D<double> z = grid({{9, 9, 9, 9, 9},
                                        {9, 9, 9, 9, 9},
                                        {0, -3, -8, 9, 9},
                                        {9, 9, 9, 9, 9},
                                        {9, 9, 9, 9, 9}});
    const lm::DepressionFill fill = lm::fill_depressions(z, all_open);
    CHECK(rows_of(fill.sea)[2] == std::vector<double>{1, 1, 1, 0, 0});
    // Height exactly 0 counts as sea; its water surface is sea level.
    CHECK(rows_of(fill.filled)[2] == std::vector<double>{0, 0, 0, 9, 9});
    // Sea is not a lake.
    CHECK(lm::summarise_lakes(fill).cells == 0);
    // Sea cells are base level, also away from the edge.
    CHECK(fill.base_level(2, 2) == 1);

    // The same ground with the west edge closed: cut off, so a lake, filled
    // to the rim.
    const lm::DepressionFill cut_off = lm::fill_depressions(z, only_east);
    CHECK(rows_of(cut_off.sea)[2] == std::vector<double>{0, 0, 0, 0, 0});
    CHECK(rows_of(cut_off.filled)[2] == std::vector<double>{9, 9, 9, 9, 9});
    CHECK(cut_off.lake_depth(2, 2) == 17.0);
}

TEST_CASE("sea: connected only diagonally", "[depressions]") {
    const lm::Field2D<double> z = grid({{9, 9, 9, 9},
                                        {9, 9, -2, 9},
                                        {9, -1, 9, 9},
                                        {-4, 9, 9, 9}});
    const lm::DepressionFill fill = lm::fill_depressions(z, all_open);
    CHECK(rows_of(fill.sea) == Rows{{0, 0, 0, 0}, {0, 0, 1, 0}, {0, 1, 0, 0}, {1, 0, 0, 0}});
}

TEST_CASE("sea: a basin behind a rim above sea level is a lake", "[depressions]") {
    // The rim's lowest point is 0.5, towards the sea in the west.
    const lm::Field2D<double> z = grid({{-1, 9, 9, 9, 9},
                                        {-1, 0.5, -6, 9, 9},
                                        {-1, 9, 9, 9, 9}});
    const lm::DepressionFill fill = lm::fill_depressions(z, only_west);
    CHECK(fill.sea(0, 1) == 1);
    CHECK(fill.sea(2, 1) == 0);
    CHECK(fill.filled(2, 1) == 0.5);
    CHECK(fill.lake_depth(2, 1) == 6.5);
    CHECK(fill.filled(1, 1) == 0.5);
    CHECK(fill.base_level(2, 1) == 0);
}

TEST_CASE("sea: at a level of -60 m", "[depressions]") {
    // Two cells of sea, land at -50, a ridge at 20 and behind it a pit that is cut off.
    const lm::Field2D<double> z = grid({{-130, -110, -50, 20, -100, -40, 30}});
    const lm::DepressionFill fill = lm::fill_depressions(z, only_west, -60.0);
    CHECK(fill.sea_level_m == -60.0);
    CHECK(rows_of(fill.sea) == Rows{{1, 1, 0, 0, 0, 0, 0}});
    CHECK(rows_of(fill.base_level) == Rows{{1, 1, 0, 0, 0, 0, 0}});
    CHECK(rows_of(fill.filled) == Rows{{-60, -60, -50, 20, 20, 20, 30}});
    // The pit is a lake up to the ridge, though its ground is below the sea.
    CHECK(rows_of(fill.lake_depth) == Rows{{0, 0, 0, 0, 120, 60, 0}});

    // With no level given the sea is at 0, and reaches one cell further.
    const lm::DepressionFill at_0 = lm::fill_depressions(z, only_west);
    CHECK(at_0.sea_level_m == 0.0);
    CHECK(rows_of(at_0.sea) == Rows{{1, 1, 1, 0, 0, 0, 0}});
    CHECK(rows_of(at_0.filled) == Rows{{0, 0, 0, 20, 20, 20, 30}});
}

TEST_CASE("fill: an all-sea map", "[depressions]") {
    const lm::Field2D<double> z(4, 4, 10.0, 0.0, 0.0, -5.0);
    const lm::DepressionFill fill = lm::fill_depressions(z, only_north);
    for (const std::uint8_t s : fill.sea.values()) {
        CHECK(s == 1);
    }
    for (const double v : fill.filled.values()) {
        CHECK(v == 0.0);
    }
    CHECK(lm::summarise_lakes(fill).cells == 0);
}

TEST_CASE("fill: properties on generated terrain", "[depressions]") {
    lm::Config config;
    config.map = {6400.0, 64, 64};
    config.terrain = {3, 1600.0, 400.0, 5, 2.0, 0.5};
    const lm::Field2D<double> z = lm::generate_world(config).elevation();

    for (const lm::BoundaryConfig& boundary : {all_open, only_west, only_north}) {
        const lm::DepressionFill fill = lm::fill_depressions(z, boundary);
        std::size_t sea_cells = 0;
        for (int j = 0; j < z.ny(); ++j) {
            for (int i = 0; i < z.nx(); ++i) {
                CAPTURE(i, j);
                const double ground = z(i, j);
                const double water = fill.filled(i, j);
                const bool sea = fill.sea(i, j) == 1;
                const bool edge = lm::is_outlet_cell(z.nx(), z.ny(), i, j, boundary);
                CHECK((fill.base_level(i, j) == 1) == (sea || edge));
                CHECK(fill.lake_depth(i, j) >= 0.0);
                if (sea) {
                    ++sea_cells;
                    CHECK(ground <= 0.0);
                    CHECK(water == 0.0);
                    CHECK(fill.lake_depth(i, j) == 0.0);
                    continue;
                }
                CHECK(water >= ground);
                CHECK(water > 0.0);
                CHECK(fill.lake_depth(i, j) == water - ground);
                if (edge) {
                    CHECK(water == ground);
                }
            }
        }
        // Exactly the surface that the definition gives.
        CHECK(same_values(fill.filled, relaxed_surface(z, fill)));
        // The terrain must exercise both sea and lakes.
        CHECK(sea_cells > 0);
        CHECK(lm::summarise_lakes(fill).cells > 0);

        // Filling the filled surface changes nothing.
        const lm::DepressionFill again = lm::fill_depressions(fill.filled, boundary);
        CHECK(same_values(again.filled, fill.filled));
        CHECK(lm::summarise_lakes(again).cells == 0);
    }
}

TEST_CASE("fill: the result is on the terrain's grid", "[depressions]") {
    const lm::Field2D<double> z(3, 5, 25.0, -100.0, 40.0, 1.0);
    const lm::DepressionFill fill = lm::fill_depressions(z, all_open);
    CHECK(fill.filled.nx() == 3);
    CHECK(fill.lake_depth.ny() == 5);
    CHECK(fill.sea.dx() == 25.0);
    CHECK(fill.base_level.origin_x() == -100.0);
    CHECK(fill.filled.origin_y() == 40.0);
}

TEST_CASE("fill: single rows and columns", "[depressions]") {
    const lm::Field2D<double> row = grid({{3, 1, 2}});
    CHECK(rows_of(lm::fill_depressions(row, only_east).filled) == Rows{{3, 2, 2}});
    const lm::Field2D<double> column = grid({{3}, {1}, {2}});
    CHECK(rows_of(lm::fill_depressions(column, only_south).filled) == Rows{{3}, {2}, {2}});
    CHECK(rows_of(lm::fill_depressions(column, only_east).filled) == Rows{{3}, {1}, {2}});
}

TEST_CASE("fill: bad input is rejected", "[depressions]") {
    CHECK_THROWS_AS(lm::fill_depressions(lm::Field2D<double>{}, all_open), std::invalid_argument);
    const lm::Field2D<double> good(3, 3, 10.0);
    CHECK_THROWS_AS(lm::fill_depressions(good, lm::BoundaryConfig{}), std::invalid_argument);
    for (const double bad : {std::numeric_limits<double>::quiet_NaN(),
                             std::numeric_limits<double>::infinity(),
                             -std::numeric_limits<double>::infinity()}) {
        lm::Field2D<double> z = good;
        z(2, 1) = bad;
        CHECK_THROWS_AS(lm::fill_depressions(z, all_open), std::invalid_argument);
    }
}

TEST_CASE("fill: the lake depth record needs the snapshot's grid", "[depressions]") {
    const lm::Field2D<double> z(4, 3, 10.0, 0.0, 0.0, 5.0);
    const lm::DepressionFill fill = lm::fill_depressions(z, all_open);
    lm::Snapshot snapshot;
    snapshot.nx = 4;
    snapshot.ny = 2;
    snapshot.dx_m = 10.0;
    CHECK_THROWS_AS(lm::add_lake_depth_field(snapshot, fill), std::invalid_argument);
    CHECK(snapshot.fields.empty());
    snapshot.ny = 3;
    lm::add_lake_depth_field(snapshot, fill);
    REQUIRE(snapshot.fields.size() == 1);
    CHECK(snapshot.fields[0].name == "lake_depth_m");
}
