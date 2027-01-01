// Marshes (S63a): MARSHES of sim/marshes.hpp, its place in a step and in the rock ledger.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "core/rng.hpp"
#include "same_world.hpp"
#include "sim/commands.hpp"
#include "sim/depressions.hpp"
#include "sim/evolution.hpp"
#include "sim/marshes.hpp"
#include "sim/uplift.hpp"
#include "sim/world.hpp"
#include "test_worlds.hpp"

using lm::Field2D;
using lm::World;

namespace {

// Ground as the deltas of a step left it, and the uplift map.
struct Ground {
    Field2D<double> bedrock;
    Field2D<double> sediment;
    Field2D<double> factor;

    Ground(int nx, int ny, double dx)
        : bedrock(nx, ny, dx), sediment(nx, ny, dx), factor(nx, ny, dx) {}

    Field2D<double> surface() const {
        Field2D<double> sum = bedrock;
        for (std::size_t c = 0; c < sum.size(); ++c) {
            sum.values()[c] += sediment.values()[c];
        }
        return sum;
    }
};

struct Raised {
    Field2D<double> sediment;
    lm::MarshFill marshes;
};

// MARSHES with every edge an outlet, in a step of rise_m 1, so that RISE is the factor.
Raised raise(const Ground& ground, double level_m, double mud_m) {
    const lm::DepressionFill fill =
        lm::fill_depressions(ground.surface(), all_outlet, level_m);
    const lm::CellRise rise(1.0, ground.factor, fill);
    Raised raised{ground.sediment, {}};
    std::vector<std::uint32_t> low;
    raised.marshes = lm::fill_marshes(rise, fill, mud_m, ground.bedrock, raised.sediment, low);
    return raised;
}

struct Cell {
    double over_m;  // the ground over the level of the sea
    double sediment_m;
    double factor;
    double need_m;  // min(-factor, 0.5 - over_m), at least 0, by hand
};

// The inner row of single_cells, columns 1 to 10. Only the last is sea.
constexpr std::array<Cell, 10> inner_row{{
    {0.25, 4.0, -0.5, 0.25},   // up to the top: less than it sank
    {-0.25, 4.0, -0.5, 0.5},   // what it sank, 0.75 m under the top
    {0.5, 4.0, -0.5, 0.0},     // at the top
    {1.0, 4.0, -0.5, 0.0},     // above it
    {-0.25, 0.5, -0.5, 0.0},   // too little sediment
    {-0.25, 1.0, -0.5, 0.5},   // just enough
    {-0.25, 4.0, 1.0, 0.0},    // rises
    {-3.0, 4.0, -0.25, 0.25},  // deep, and stays so
    {8.0, 4.0, -0.5, 0.0},     // keeps the sea from the cells before it
    {-9.0, 4.0, -0.5, 0.0},    // sea
}};

// 12 x 3 cells of 100 m: the row above, and around it dry outlet cells that sink, 0.25 m
// above the level, but for the one east of the sea cell, which is sea too.
Ground single_cells(double level_m) {
    constexpr Cell around{0.25, 4.0, -0.5, 0.0};
    Ground ground(12, 3, 100.0);
    for (int j = 0; j < 3; ++j) {
        for (int i = 0; i < 12; ++i) {
            const bool inner = j == 1 && i >= 1;
            // Column 11 repeats the sea cell of column 10.
            const Cell& cell =
                inner ? inner_row[static_cast<std::size_t>(std::min(i, 10) - 1)] : around;
            ground.sediment(i, j) = cell.sediment_m;
            ground.bedrock(i, j) = level_m + cell.over_m - cell.sediment_m;
            ground.factor(i, j) = cell.factor;
        }
    }
    return ground;
}

// The same values on cells of 200 m.
Field2D<double> on_coarser_cells(const Field2D<double>& field) {
    Field2D<double> out(field.nx(), field.ny(), 200.0);
    std::ranges::copy(field.values(), out.values().begin());
    return out;
}

lm::Processes sharing(lm::Processes processes, double kept_share) {
    processes.delta.kept_share = kept_share;
    return processes;
}

struct StepCounts {
    int with_marshes = 0;
    int out_of_mud = 0;  // of them, the steps whose marshes took all the mud
};

// Runs the world step by step. After each the ledger must close, and the marshes must not
// have more than what the sea let go.
StepCounts run_by_steps(World& world, const lm::Config& config, const lm::Processes& processes,
                        double dt_yr, int steps) {
    StepCounts counts;
    lm::CommandQueue none;
    for (int step = 1; step <= steps; ++step) {
        const lm::RunResult result =
            lm::run(world, none, config.boundary, processes, dt_yr * year, 1);
        const double marsh_m3 = result.marsh_m3.value();
        const double mud_m3 = result.delta_bypass_m3.value();
        CAPTURE(step, result.rock.residual(), result.rock_limit_m3, marsh_m3, mud_m3);
        CHECK(result.rock_balances());
        CHECK(marsh_m3 >= 0.0);
        CHECK(marsh_m3 <= mud_m3 + 1e-12 * mud_m3);
        counts.with_marshes += marsh_m3 > 0.0 ? 1 : 0;
        counts.out_of_mud +=
            marsh_m3 > 0.0 && std::abs(marsh_m3 - mud_m3) <= 1e-12 * mud_m3 ? 1 : 0;
    }
    return counts;
}

}  // namespace

TEST_CASE("a marsh makes up for what low ground sank, to at most half a metre above the sea",
          "[sim][marsh]") {
    // The needs add up to 1.5 m, which 8 and 1.5 m of mud cover and 0.75 m half covers. All
    // numbers are sums of powers of 2, so equality is exact.
    struct Mud {
        double mud_m;
        double part;
    };
    for (const double level_m : {0.0, -64.0}) {
        const Ground start = single_cells(level_m);
        const lm::DepressionFill fill =
            lm::fill_depressions(start.surface(), all_outlet, level_m);
        for (int i = 1; i <= 10; ++i) {
            CAPTURE(level_m, i);
            REQUIRE(fill.base_level(i, 1) == (i == 10 ? 1 : 0));
        }
        REQUIRE(fill.sea(10, 1) == 1);
        REQUIRE(fill.sea(11, 1) == 1);
        REQUIRE(fill.sea(1, 0) == 0);  // a dry outlet cell
        for (const auto& [mud_m, part] : {Mud{8.0, 1.0}, Mud{1.5, 1.0}, Mud{0.75, 0.5}}) {
            const Raised raised = raise(start, level_m, mud_m);
            for (int j = 0; j < 3; ++j) {
                for (int i = 0; i < 12; ++i) {
                    const bool inner = j == 1 && i >= 1 && i <= 10;
                    const double need_m =
                        inner ? inner_row[static_cast<std::size_t>(i - 1)].need_m : 0.0;
                    CAPTURE(level_m, mud_m, i, j);
                    CHECK(raised.sediment(i, j) == start.sediment(i, j) + part * need_m);
                }
            }
            CAPTURE(level_m, mud_m);
            CHECK(raised.marshes.placed_m3 == part * 1.5 * 1e4);
            // Half the spacing of doubles is 2^-51 from 4 to 8, where three of the four cells
            // end, and 2^-53 from 1 to 2, where the fourth does.
            CHECK(raised.marshes.rounding_m3 == (3.0 * 0x1p-51 + 0x1p-53) * 1e4);
        }
    }
}

TEST_CASE("the rounding of a marsh is that of its new sediment", "[sim][marsh]") {
    // One cell 0.5 m under the sea, behind dry edges, goes from 1.75 to 2.25 m of sediment.
    // Half the spacing of doubles is 2^-53 from 1 to 2 and 2^-52 from 2 to 4.
    Ground start(3, 3, 100.0);
    start.bedrock.fill(0.25);
    start.bedrock(1, 1) = -2.25;
    start.sediment(1, 1) = 1.75;
    start.factor(1, 1) = -0.5;
    const Raised raised = raise(start, 0.0, 8.0);
    CHECK(raised.sediment(1, 1) == 2.25);
    CHECK(raised.marshes.placed_m3 == 0.5 * 1e4);
    CHECK(raised.marshes.rounding_m3 == 0x1p-52 * 1e4);
}

TEST_CASE("a plain that sinks stays above the sea while there is mud",
          "[sim][marsh][evolution]") {
    // From the west: 4 columns of sea floor, 12 of plain at 0.25, 0.5, ... 3 m that sink at
    // 0.5 mm a year, 8 of bare rock at 50, 100, ... 400 m that rise at 1 mm. Rivers cut only
    // the rock, by more than it rises in every step, since it starts far steeper than its
    // steady slope. So of the 5 m that the plain sinks, by at most 12 * 0.5 mm a year in a
    // row, the mud (at least 8 * 1 mm) can make up all, and a column at h ends at min(h, 0.5).
    // It loses max(h - 0.5, 0): 0.25 + 0.5 + ... + 2.5 = 13.75 m in a row. The marshes lay down
    // the rest of the 12 * 5 m, over 16 rows: 16 * (60 - 13.75) = 740 m.
    constexpr int nx = 24;
    constexpr int ny = 16;
    lm::DeltaConfig delta = test_delta;
    delta.kept_share = 0.0;
    lm::ErosionConfig erosion = one_material(1e-4, 0.5, 1.0);
    erosion.k_sediment = 0.0;
    for (const double dx : {100.0, 200.0}) {
        World start = flat_world(nx, ny, -20.0, dx);
        start.forcing = {0.001, 1.0};
        start.uplift_factor = Field2D<double>(nx, ny, dx);
        for (int j = 0; j < ny; ++j) {
            for (int i = 4; i < 16; ++i) {
                start.sediment(i, j) = 20.0;
                start.bedrock(i, j) = 0.25 * (i - 3) - 20.0;
                start.uplift_factor(i, j) = -0.5;
            }
            for (int i = 16; i < nx; ++i) {
                start.bedrock(i, j) = 50.0 * (i - 15);
                start.uplift_factor(i, j) = 1.0;
            }
        }
        for (const double dt_yr : {500.0, 1000.0, 5000.0}) {
            CAPTURE(dx, dt_yr);
            World world = start;
            lm::CommandQueue none;
            const lm::RunResult result =
                lm::run(world, none, west_outlet, {erosion, no_creep, delta, no_slides},
                        dt_yr * year, static_cast<std::int64_t>(10'000.0 / dt_yr));
            const Field2D<double> ground = world.elevation();
            for (int i = 4; i < 16; ++i) {
                int off = 0;
                for (int j = 0; j < ny; ++j) {
                    const double expected = std::min(0.25 * (i - 3), 0.5);
                    off += std::abs(ground(i, j) - expected) <= 1e-9 ? 0 : 1;  // or NaN
                }
                CAPTURE(i, ground(i, 0));
                CHECK(off == 0);
            }
            const double expected_m3 = 740.0 * dx * dx;
            CAPTURE(result.marsh_m3.value(), result.delta_bypass_m3.value());
            CHECK(std::abs(result.marsh_m3.value() - expected_m3) <= 1e-9 * expected_m3);
            CHECK(result.delta_m3.value() == 0.0);
            CAPTURE(result.rock.residual(), result.rock_limit_m3);
            CHECK(result.rock_balances());
        }
    }
}

TEST_CASE("the ledger allows for the outputs' rounding where marshes keep something",
          "[sim][marsh][ledger]") {
    // The plain of the test above in one step, in which it sinks by 0.5 m, twice: under 20 m
    // of sediment, where marshes grow, and under 0.84375 m, too little for one. Nothing cuts
    // sediment here, so the rest of the step is the same, and what ITS LIMIT
    // (sim/evolution.hpp) has more with marshes is
    //   - 4u of the outputs' sizes: what marshes keep, and what rivers deliver if deltas keep
    //     nothing (else the step without marshes has that term too)
    //   - ROUNDING of sim/marshes.hpp: 2^-49 m for each cell raised, of 16 to 32 m
    //   - for each cell that sinks, half the spacing at its bedrock, which lies deeper
    constexpr int nx = 24;
    constexpr int ny = 16;
    constexpr double dx = 100.0;
    lm::ErosionConfig erosion = one_material(1e-4, 0.5, 1.0);
    erosion.k_sediment = 0.0;
    lm::DeltaConfig delta = test_delta;
    delta.kept_share = GENERATE(0.0, 0.25);
    CAPTURE(delta.kept_share);
    struct Outcome {
        lm::StepReport report;
        double bedrock_m = 0.0;  // half the spacing at each cell of the plain, added up
    };
    const auto step_under = [&](double sediment_m) {
        World world = flat_world(nx, ny, -20.0, dx);
        world.forcing = {0.001, 1.0};
        world.uplift_factor = Field2D<double>(nx, ny, dx);
        Outcome outcome;
        for (int j = 0; j < ny; ++j) {
            for (int i = 4; i < nx; ++i) {
                const bool plain = i < 16;
                const double ground_m = plain ? 0.25 * (i - 3) : 50.0 * (i - 15);
                world.sediment(i, j) = plain ? sediment_m : 0.0;
                world.bedrock(i, j) = ground_m - world.sediment(i, j);
                world.uplift_factor(i, j) = plain ? -0.5 : 1.0;
                if (plain) {
                    // No cell ends at a power of 2, where the spacing changes.
                    const double sunk_m = world.bedrock(i, j) - 0.5;
                    outcome.bedrock_m += std::ldexp(1.0, std::ilogb(sunk_m) - 53);
                }
            }
        }
        std::vector<lm::Timing> timings;
        outcome.report = lm::advance(world, west_outlet, {erosion, no_creep, delta, no_slides},
                                     1000.0 * year, timings);
        return outcome;
    };
    const Outcome with = step_under(20.0);
    const Outcome without = step_under(0.84375);

    // Marshes raise the columns that sink below 0.5 m, from 0.25, 0.5 and 0.75 m, by the
    // 0.5, 0.5 and 0.25 m that this takes.
    const double kept_m3 = ny * 1.25 * dx * dx;
    REQUIRE(std::abs(with.report.marsh_m3 - kept_m3) <= 1e-9 * kept_m3);
    REQUIRE(without.report.marsh_m3 == 0.0);
    const double delivered_m3 = with.report.delivered_m3;
    REQUIRE(delivered_m3 > 100.0 * dx * dx);
    REQUIRE(std::abs(without.report.delivered_m3 - delivered_m3) <= 1e-9 * delivered_m3);
    for (const Outcome& one : {with, without}) {
        REQUIRE((one.report.delta_m3 > 0.0) == (delta.kept_share > 0.0));
        REQUIRE(one.report.diffusion_out_m3 == 0.0);
        REQUIRE(one.report.slide_out_m3 == 0.0);
        REQUIRE(one.report.handed_out_m3 == 0.0);
    }
    const double outputs_m3 =
        4.0 * 0x1p-53 * (kept_m3 + (delta.kept_share > 0.0 ? 0.0 : delivered_m3));
    const double cells_m3 =
        (3 * ny * 0x1p-49 + with.bedrock_m - without.bedrock_m) * dx * dx;
    const double more_m3 = with.report.rounding_m3 - without.report.rounding_m3;
    CAPTURE(outputs_m3, cells_m3, more_m3);
    CHECK(std::abs(more_m3 - (outputs_m3 + cells_m3)) <= 1e-6 * outputs_m3);
}

TEST_CASE("a turned or mirrored map gives the turned or mirrored marshes", "[sim][marsh]") {
    constexpr int cells = 40;
    lm::Xoshiro256ss rng(61);
    Ground start(cells, cells, 100.0);
    for (std::size_t c = 0; c < start.bedrock.size(); ++c) {
        const double ground_m = 4.0 * rng.uniform01() - 2.0;
        start.sediment.values()[c] = 3.0 * rng.uniform01();
        start.bedrock.values()[c] = ground_m - start.sediment.values()[c];
        start.factor.values()[c] = 1.2 * rng.uniform01() - 1.0;
    }
    constexpr double enough_m = 1e6;
    constexpr double too_little_m = 10.0;
    const Raised whole = raise(start, 0.0, enough_m);
    const Raised partial = raise(start, 0.0, too_little_m);
    // With enough mud the needs are met, so this is their sum: part is below 1 with 10 m.
    REQUIRE(whole.marshes.placed_m3 > too_little_m * 1e4);
    CHECK(std::abs(partial.marshes.placed_m3 - too_little_m * 1e4) <= 1e-12 * too_little_m * 1e4);
    for (int symmetry = 0; symmetry < 8; ++symmetry) {
        CAPTURE(symmetry);
        Ground turned_start = start;
        turned_start.bedrock = turned_field(start.bedrock, symmetry);
        turned_start.sediment = turned_field(start.sediment, symmetry);
        turned_start.factor = turned_field(start.factor, symmetry);
        const Raised turned_whole = raise(turned_start, 0.0, enough_m);
        CHECK(std::ranges::equal(turned_whole.sediment.values(),
                                 turned_field(whole.sediment, symmetry).values()));
        // The needs are added in the turned order, so part can differ in its last bits.
        const Raised turned_partial = raise(turned_start, 0.0, too_little_m);
        CHECK(largest_difference(turned_partial.sediment,
                                 turned_field(partial.sediment, symmetry)) <= 1e-12);
    }
}

TEST_CASE("without mud no marsh grows", "[sim][marsh]") {
    const Ground start = single_cells(0.0);
    const Raised raised = raise(start, 0.0, 0.0);
    CHECK(std::ranges::equal(raised.sediment.values(), start.sediment.values()));
    CHECK(raised.marshes.placed_m3 == 0.0);
}

TEST_CASE("no marsh grows where the sea keeps all or nothing sinks", "[sim][marsh][evolution]") {
    struct Case {
        double kept_share;
        double uplift_m_per_yr;
        bool marshes;
    };
    const lm::Config config = sinking_config();
    const World start = lm::generate_world(config);
    // The last is the same world with both mud and sinking ground.
    for (const auto& [kept_share, uplift_m_per_yr, marshes] :
         {Case{1.0, 0.001, false}, Case{0.5, 0.0, false}, Case{0.5, 0.001, true}}) {
        CAPTURE(kept_share, uplift_m_per_yr);
        World world = start;
        world.forcing.uplift_m_per_yr = uplift_m_per_yr;
        lm::CommandQueue none;
        const lm::RunResult result =
            lm::run(world, none, config.boundary, sharing(with_every_process(0.5), kept_share),
                    1000.0 * year, 10);
        REQUIRE(result.delta_m3.value() > 0.0);
        REQUIRE((result.delta_bypass_m3.value() > 0.0) == (kept_share < 1.0));
        REQUIRE((result.sinking_m3.value() > 0.0) == (uplift_m_per_yr > 0.0));
        if (marshes) {
            CHECK(result.marsh_m3.value() > 0.0);
        } else {
            CHECK(result.marsh_m3.value() == 0.0);
        }
    }
}

TEST_CASE("marshes refuse bad mud and fields on different grids", "[sim][marsh]") {
    const Ground start = single_cells(0.0);
    const lm::DepressionFill fill = lm::fill_depressions(start.surface(), all_outlet);
    const lm::CellRise rise(1.0, start.factor, fill);
    Field2D<double> sediment = start.sediment;
    std::vector<std::uint32_t> low;
    for (const double mud_m : {-1.0, std::numeric_limits<double>::quiet_NaN(),
                               std::numeric_limits<double>::infinity()}) {
        CAPTURE(mud_m);
        CHECK_THROWS_AS(lm::fill_marshes(rise, fill, mud_m, start.bedrock, sediment, low),
                        std::invalid_argument);
    }
    // As many cells as before, of another size: nothing but the check can stop these.
    const lm::DepressionFill coarser_fill =
        lm::fill_depressions(on_coarser_cells(start.surface()), all_outlet);
    CHECK_THROWS_AS(lm::fill_marshes(rise, coarser_fill, 8.0, start.bedrock, sediment, low),
                    std::invalid_argument);
    CHECK_THROWS_AS(
        lm::fill_marshes(rise, fill, 8.0, on_coarser_cells(start.bedrock), sediment, low),
        std::invalid_argument);
    CHECK(std::ranges::equal(sediment.values(), start.sediment.values()));
    Field2D<double> coarser = on_coarser_cells(start.sediment);
    CHECK_THROWS_AS(lm::fill_marshes(rise, fill, 8.0, start.bedrock, coarser, low),
                    std::invalid_argument);
    CHECK(std::ranges::equal(coarser.values(), start.sediment.values()));
    CHECK_NOTHROW(lm::fill_marshes(rise, fill, 8.0, start.bedrock, sediment, low));
}

TEST_CASE("the ledger closes in every step with marshes, which take no more than the mud",
          "[sim][marsh][evolution]") {
    lm::Config config = sinking_config();
    const World start = lm::generate_world(config);
    config.sea = {60.0, 16'000.0, 8'000.0, 4'000.0};
    const World moving_start = lm::generate_world(config);
    REQUIRE(moving_start.sea.moves());
    for (const double g : {0.0, 0.5}) {
        for (const double kept_share : {0.5, 0.99}) {
            for (const double dt_yr : {500.0, 5000.0}) {
                CAPTURE(g, kept_share, dt_yr);
                World world = start;
                const StepCounts counts = run_by_steps(
                    world, config, sharing(with_every_process(g), kept_share), dt_yr, 10);
                CHECK(counts.with_marshes > 0);
            }
        }
        CAPTURE(g);
        // Little mud for long: in some step the marshes take all of it.
        World hungry = start;
        const StepCounts little =
            run_by_steps(hungry, config, sharing(with_every_process(g), 0.99), 1000.0, 40);
        CHECK(little.out_of_mud > 0);
        // A sea that falls by 60 m, rises, stays high and falls again.
        World moving = moving_start;
        const StepCounts with_sea =
            run_by_steps(moving, config, sharing(with_every_process(g), 0.5), 1000.0, 30);
        CHECK(with_sea.with_marshes > 0);
    }
}

TEST_CASE("with marshes, a run saved and continued gives the same world as one run",
          "[sim][marsh][evolution]") {
    const lm::Config config = sinking_config();
    const World start = lm::generate_world(config);
    lm::CommandQueue none;
    {
        const lm::Processes processes = sharing(with_every_process(0.5), 0.5);
        World whole = start;
        World first = start;
        lm::run(whole, none, config.boundary, processes, 1000.0 * year, 10);
        lm::run(first, none, config.boundary, processes, 1000.0 * year, 4);
        World second = save_and_load(first, "marshes_split.lmsnap");
        const lm::RunResult rest =
            lm::run(second, none, config.boundary, processes, 1000.0 * year, 6);
        CHECK(rest.marsh_m3.value() > 0.0);
        check_same(second, whole);
    }
    // Mud that a step leaves over is gone. That shows only where a later step runs short, so
    // here is little of it, and the parts are single steps, each from a file.
    const lm::Processes processes = sharing(with_every_process(0.5), 0.99);
    World whole = start;
    World parts = start;
    lm::run(whole, none, config.boundary, processes, 1000.0 * year, 40);
    int out_of_mud = 0;
    for (int step = 0; step < 40; ++step) {
        out_of_mud += run_by_steps(parts, config, processes, 1000.0, 1).out_of_mud;
        parts = save_and_load(parts, "marshes_single_steps.lmsnap");
    }
    CHECK(out_of_mud > 0);
    check_same(parts, whole);
}
