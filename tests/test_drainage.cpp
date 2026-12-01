#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <stdexcept>

#include <catch2/catch_test_macros.hpp>

#include "core/units.hpp"
#include "io/config.hpp"
#include "io/snapshot.hpp"
#include "sim/depressions.hpp"
#include "sim/drainage.hpp"
#include "sim/flow.hpp"
#include "sim/world.hpp"

namespace {

namespace fs = std::filesystem;

constexpr lm::EdgeKind outlet = lm::EdgeKind::outlet;
constexpr lm::EdgeKind closed = lm::EdgeKind::closed;
// west, east, south, north
constexpr lm::BoundaryConfig all_open{outlet, outlet, outlet, outlet};
constexpr lm::BoundaryConfig only_south{closed, closed, outlet, closed};

struct Routed {
    lm::DepressionFill fill;
    lm::FlowRouting routing;
    lm::Drainage drainage;
};

Routed drain(const lm::Field2D<double>& z, const lm::BoundaryConfig& boundary,
             double rain_m_per_yr = 1.0) {
    Routed r;
    r.fill = lm::fill_depressions(z, boundary);
    r.routing = lm::route_flow(z, r.fill);
    r.drainage = lm::accumulate_drainage(r.routing, r.fill, rain_m_per_yr);
    return r;
}

// Generated terrain whose cell size, 51200 / 384 m, and its square are not
// exact in binary.
lm::Config awkward_config() {
    lm::Config config =
        lm::load_config(fs::path(LM_SOURCE_DIR) / "configs" / "default.toml");
    config.map = {51200.0, 384, 320};
    config.terrain.seed = 7;
    config.boundary = {closed, outlet, outlet, outlet};
    config.climate.rain_m_per_yr = 1.3;
    return config;
}

// The number of cells that end at a root, added up over the roots.
std::uint64_t cells_reaching_roots(const Routed& r) {
    const auto receiver = r.routing.receiver.values();
    const auto count = r.drainage.upstream_cells.values();
    std::uint64_t total = 0;
    for (std::size_t k = 0; k < receiver.size(); ++k) {
        if (receiver[k] == k) {
            total += count[k];
        }
    }
    return total;
}

}  // namespace

TEST_CASE("drainage: on a ramp, area grows linearly downslope", "[drainage]") {
    constexpr int nx = 5;
    constexpr int ny = 12;
    constexpr double dx = 10.0;
    lm::Field2D<double> z(nx, ny, dx);
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            z(i, j) = 100.0 + j;
        }
    }
    const Routed r = drain(z, only_south, 2.0);
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            CAPTURE(i, j);
            // Each column drains only itself.
            CHECK(r.drainage.upstream_cells(i, j) == static_cast<std::uint32_t>(ny - j));
            CHECK(r.drainage.area_m2(i, j) == (ny - j) * dx * dx);
            CHECK(r.drainage.discharge_m3_s(i, j) ==
                  (ny - j) * dx * dx * (2.0 / lm::seconds_per_year));
        }
    }
    CHECK(r.drainage.to_sea_m3_s == 0.0);
    CHECK(r.drainage.off_edges_m3_s == r.drainage.water.outputs.value());
    CHECK(r.drainage.water.relative_residual() <= 1e-12);
}

TEST_CASE("drainage: a year is 365.25 days", "[drainage]") {
    CHECK(lm::seconds_per_year == 365.25 * 86400.0);
    // One metre of rain a year on a 1 km square: 1e6 m^3 a year, all of it
    // leaving the map.
    const lm::Field2D<double> z(10, 10, 100.0, 0.0, 0.0, 5.0);
    const Routed r = drain(z, all_open, 1.0);
    const double expected = 1e6 / 31'557'600.0;
    CHECK(std::abs(r.drainage.water.inputs.value() - expected) <= 1e-12 * expected);
    CHECK(std::abs(r.drainage.water.outputs.value() - expected) <= 1e-12 * expected);
}

TEST_CASE("drainage: a symmetric cone drains symmetrically", "[drainage]") {
    // An even number of cells, so the peak is the corner that four cells share
    // and no cell lies on a mirror line: with one there, the tie-break would
    // send it to one side.
    constexpr int n = 40;
    lm::Field2D<double> z(n, n, 25.0);
    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n; ++i) {
            // From integers, so mirrored cells have equal heights to the bit.
            const int a = 2 * i + 1 - n;
            const int b = 2 * j + 1 - n;
            z(i, j) = 1000.0 - std::sqrt(static_cast<double>(a * a + b * b));
            REQUIRE(z(i, j) > 0.0);  // no sea
        }
    }
    const Routed r = drain(z, all_open);
    const lm::Field2D<double>& area = r.drainage.area_m2;
    bool symmetric = true;
    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n; ++i) {
            symmetric = symmetric && area(i, j) == area(n - 1 - i, j) &&
                        area(i, j) == area(i, n - 1 - j) && area(i, j) == area(j, i);
        }
    }
    CHECK(symmetric);
    CHECK(cells_reaching_roots(r) == z.size());
    // Not every cell drains only itself.
    CHECK(r.drainage.upstream_cells(n / 2, 0) > 1);
}

TEST_CASE("drainage: the ledger closes on generated terrain", "[drainage]") {
    const lm::Config config = awkward_config();
    const lm::Field2D<double> z = lm::generate_world(config).bedrock;
    const Routed r = drain(z, config.boundary, config.climate.rain_m_per_yr);
    const lm::Drainage& d = r.drainage;

    CHECK(d.water.relative_residual() <= 1e-12);
    const double dx = z.dx();
    const double rain_m3_s = static_cast<double>(z.size()) * (dx * dx) *
                             (config.climate.rain_m_per_yr / lm::seconds_per_year);
    CHECK(std::abs(d.water.inputs.value() - rain_m3_s) <= 1e-12 * rain_m3_s);
    CHECK(std::abs(d.water.outputs.value() - rain_m3_s) <= 1e-12 * rain_m3_s);
    CHECK(d.water.storage_start.value() == 0.0);
    CHECK(d.water.storage_end.value() == 0.0);
    // This map has both kinds of outflow.
    CHECK(d.to_sea_m3_s > 0.0);
    CHECK(d.off_edges_m3_s > 0.0);
    CHECK(std::abs(d.to_sea_m3_s + d.off_edges_m3_s - d.water.outputs.value()) <=
          1e-12 * rain_m3_s);
    // Counts are exact: every cell ends at exactly one root.
    CHECK(cells_reaching_roots(r) == z.size());
}

TEST_CASE("drainage: every field follows its definition", "[drainage]") {
    const lm::Config config = awkward_config();
    const lm::Field2D<double> z = lm::generate_world(config).bedrock;
    const Routed r = drain(z, config.boundary, config.climate.rain_m_per_yr);

    const auto count = r.drainage.upstream_cells.values();
    const auto area = r.drainage.area_m2.values();
    const auto discharge = r.drainage.discharge_m3_s.values();
    const double dx = z.dx();
    const double rain_m_per_s = config.climate.rain_m_per_yr / lm::seconds_per_year;

    std::size_t wrong_counts = 0;
    std::size_t wrong_areas = 0;
    std::size_t wrong_discharges = 0;
    for (std::size_t k = 0; k < z.size(); ++k) {
        // Through the donor lists, which the accumulation does not use.
        std::uint64_t expected = 1;
        for (std::uint32_t d = r.routing.donor_start[k]; d < r.routing.donor_start[k + 1]; ++d) {
            expected += count[r.routing.donors[d]];
        }
        wrong_counts += count[k] != expected;
        wrong_areas += area[k] != static_cast<double>(count[k]) * (dx * dx);
        wrong_discharges += discharge[k] != area[k] * rain_m_per_s;
    }
    CHECK(wrong_counts == 0);
    CHECK(wrong_areas == 0);
    CHECK(wrong_discharges == 0);
    CHECK(r.drainage.upstream_cells.nx() == z.nx());
    CHECK(r.drainage.area_m2.dx() == z.dx());
    CHECK(r.drainage.discharge_m3_s.ny() == z.ny());
}

TEST_CASE("drainage: without rain there is no discharge", "[drainage]") {
    const lm::Config config = awkward_config();
    const lm::Field2D<double> z = lm::generate_world(config).bedrock;
    const Routed r = drain(z, config.boundary, 0.0);
    std::size_t wet = 0;
    for (const double q : r.drainage.discharge_m3_s.values()) {
        wet += q != 0.0;
    }
    CHECK(wet == 0);
    CHECK(r.drainage.water.residual() == 0.0);
    CHECK(r.drainage.water.relative_residual() == 0.0);
    // Area does not depend on the rain.
    CHECK(cells_reaching_roots(r) == z.size());
}

TEST_CASE("drainage: bad input is rejected", "[drainage]") {
    const lm::Field2D<double> z(4, 3, 10.0, 0.0, 0.0, 5.0);
    const Routed r = drain(z, all_open);
    constexpr double inf = std::numeric_limits<double>::infinity();
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    for (const double rain : {-1.0, inf, nan}) {
        CAPTURE(rain);
        CHECK_THROWS_AS(lm::accumulate_drainage(r.routing, r.fill, rain), std::invalid_argument);
    }
    const lm::Field2D<double> other(3, 4, 10.0, 0.0, 0.0, 5.0);
    const lm::DepressionFill other_fill = lm::fill_depressions(other, all_open);
    CHECK_THROWS_AS(lm::accumulate_drainage(r.routing, other_fill, 1.0), std::invalid_argument);
    CHECK_THROWS_AS(lm::accumulate_drainage(lm::FlowRouting{}, r.fill, 1.0),
                    std::invalid_argument);
    lm::FlowRouting short_stack = r.routing;
    short_stack.stack.pop_back();
    CHECK_THROWS_AS(lm::accumulate_drainage(short_stack, r.fill, 1.0), std::invalid_argument);
}

TEST_CASE("drainage: the fields go into a snapshot, which loading ignores", "[drainage]") {
    lm::Config config = awkward_config();
    config.map = {5000.0, 48, 32};
    const lm::World world = lm::generate_world(config);
    const Routed r = drain(world.bedrock, config.boundary, config.climate.rain_m_per_yr);

    lm::Snapshot snapshot = lm::to_snapshot(world, lm::format_config(config, ""));
    lm::add_drainage_fields(snapshot, r.drainage);
    const lm::DepressionFill fill = lm::fill_depressions(world.bedrock, config.boundary);
    lm::add_lake_depth_field(snapshot, fill);
    const fs::path path = fs::path(LM_TEST_TMP_DIR) / "drainage_fields.lmsnap";
    lm::write_snapshot(path, snapshot);
    const lm::Snapshot read = lm::read_snapshot(path);

    const lm::Field2D<double>* area = read.find("drainage_area_m2");
    const lm::Field2D<double>* discharge = read.find("discharge_m3_s");
    REQUIRE(area != nullptr);
    REQUIRE(discharge != nullptr);
    const lm::Field2D<double>* depth = read.find("lake_depth_m");
    REQUIRE(depth != nullptr);
    std::size_t different = 0;
    for (std::size_t k = 0; k < world.bedrock.size(); ++k) {
        different += depth->values()[k] != fill.lake_depth.values()[k];
    }
    for (std::size_t k = 0; k < world.bedrock.size(); ++k) {
        different += area->values()[k] != r.drainage.area_m2.values()[k];
        different += discharge->values()[k] != r.drainage.discharge_m3_s.values()[k];
    }
    CHECK(different == 0);
    const lm::World loaded = lm::world_from_snapshot(read, {}).world;
    CHECK(loaded.bedrock.size() == world.bedrock.size());

    lm::Snapshot wrong_grid = lm::to_snapshot(world, "");
    wrong_grid.nx += 1;
    CHECK_THROWS_AS(lm::add_drainage_fields(wrong_grid, r.drainage), std::invalid_argument);
}
