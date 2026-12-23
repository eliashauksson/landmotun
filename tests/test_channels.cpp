// Rivers and hillsides on separate cells (sim/channels.hpp, AF1). Its bits are
// checked against a second version by tools/python/check_step.py; here, what the rule
// must lead to.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "core/rng.hpp"
#include "same_world.hpp"
#include "sim/channels.hpp"
#include "sim/diffusion.hpp"
#include "sim/drainage.hpp"
#include "sim/landslides.hpp"
#include "test_worlds.hpp"

using Catch::Approx;
using lm::World;

namespace {

// `erosion` with river cells from this area up.
lm::ErosionConfig with_channels(lm::ErosionConfig erosion, double channel_area_m2) {
    erosion.channel_area_m2 = channel_area_m2;
    return erosion;
}

// The water a step starts from, and its river cells.
struct Start {
    lm::GroundWater water;
    std::vector<std::uint8_t> river;

    Start(const World& world, const lm::BoundaryConfig& boundary, double channel_area_m2) {
        std::vector<lm::Timing> timings;
        water = lm::ground_water(world.elevation(), boundary, world.forcing.rain_m_per_yr, timings);
        river = lm::find_river_cells(water.fill, water.drainage.area_m2, channel_area_m2).river;
    }
    bool hillside(std::size_t c) const { return river[c] == 0 && !water.fill.holds_level(c); }
};

// A hand-over into these cells, with nothing handed yet.
struct Hands {
    std::vector<std::uint8_t> river;
    std::vector<double> handed;
    lm::HandOver over;

    explicit Hands(std::vector<std::uint8_t> river_cells)
        : river(std::move(river_cells)), handed(river.size(), 0.0), over{river, handed} {}
    double total() const { return ::total(handed); }
};

// The processes of a step with creep and slides, on slopes that fail often.
lm::Processes everything(const lm::ErosionConfig& erosion) {
    return {erosion, {0.5}, test_delta, {0.05, 0.1, 0.2}};
}

// The same, and fans in lakes of this topset slope.
lm::Processes with_lake_fans(lm::Processes processes, double slope = 0.001) {
    processes.delta.lake_topset_slope = slope;
    return processes;
}

}  // namespace

TEST_CASE("river cells are the dry cells that drain enough, and lead to no hillside cell",
          "[sim][channels]") {
    const lm::Config config = terrain_config();  // cells of 200 m
    const World world = lm::generate_world(config);
    const double cell_m2 = world.bedrock.dx() * world.bedrock.dx();
    std::size_t last = std::numeric_limits<std::size_t>::max();
    for (const double area : {0.5 * cell_m2, 3.0 * cell_m2, 20.0 * cell_m2}) {
        CAPTURE(area);
        const Start start(world, config.boundary, area);
        const auto receiver = start.water.routing.receiver.values();
        std::size_t dry = 0;
        std::size_t rivers = 0;
        std::size_t wrong = 0;
        std::size_t uphill = 0;
        for (std::size_t c = 0; c < start.river.size(); ++c) {
            const bool is_dry = !start.water.fill.holds_level(c);
            const bool river = is_dry && start.water.drainage.area_m2.values()[c] >= area;
            dry += is_dry ? 1 : 0;
            rivers += river ? 1 : 0;
            wrong += river != (start.river[c] != 0) ? 1 : 0;
            uphill += river && start.hillside(receiver[c]) ? 1 : 0;
        }
        CHECK(wrong == 0);
        CHECK(uphill == 0);
        CHECK(rivers > 0);
        CHECK(rivers < last);
        last = rivers;
        if (area < cell_m2) {
            CHECK(rivers == dry);
        }
        // The same counts in a step's report.
        World stepped = world;
        const lm::StepReport report =
            step_once(stepped, config.boundary, with_channels(one_material(1e-5, 0.5, 1.0), area));
        CHECK(report.river_cells == rivers);
        CHECK(report.hillside_cells == dry - rivers);
    }
}

TEST_CASE("without creep and slides, river cells erode as before and hillside cells only rise",
          "[sim][channels]") {
    const lm::Config config = terrain_config();
    const World before = lm::generate_world(config);
    const double area = 5.0 * before.bedrock.dx() * before.bedrock.dx();
    const Start start(before, config.boundary, area);
    for (const double n : {1.0, 2.0}) {
        CAPTURE(n);
        const lm::ErosionConfig erosion = one_material(1e-4, 0.5, n);
        World off = before;
        World on = before;
        World risen = before;
        step_once(off, config.boundary, erosion, 1000.0 * year);
        step_once(on, config.boundary, with_channels(erosion, area), 1000.0 * year);
        step_once(risen, config.boundary, no_erosion, 1000.0 * year);
        std::size_t rivers = 0;
        std::size_t hillsides = 0;
        std::size_t different = 0;
        for (std::size_t c = 0; c < start.river.size(); ++c) {
            const bool hillside = start.hillside(c);
            if (!hillside && start.river[c] == 0) {
                continue;
            }
            (hillside ? hillsides : rivers) += 1;
            const World& expected = hillside ? risen : off;
            different += on.bedrock.values()[c] != expected.bedrock.values()[c] ||
                                 on.sediment.values()[c] != expected.sediment.values()[c]
                             ? 1
                             : 0;
        }
        CHECK(rivers > 100);
        CHECK(hillsides > 100);
        CHECK(different == 0);
    }
}

TEST_CASE("without erosion the channel area does nothing", "[sim][channels]") {
    const lm::Config config = terrain_config();
    World off = lm::generate_world(config);
    World on = off;
    std::vector<lm::Timing> timings;
    lm::advance(off, config.boundary, everything(no_erosion), 1000.0 * year, timings);
    const lm::StepReport report =
        lm::advance(on, config.boundary, everything(with_channels(no_erosion, 1e5)), 1000.0 * year,
                    timings);
    check_same(on, off);
    CHECK(report.river_cells + report.hillside_cells == 0);
    CHECK(report.handed_creep_m3 + report.handed_debris_m3 == 0.0);
}

namespace {

// A straight valley 1300 or 1400 m wide that falls to an outlet in the west, under
// uplift, run until it is steady: the largest |K A^m S^n / (U + g * Q / N) - 1| of its
// channel, Q being U and what creep hands over, added up from the channel's head.
struct Valley {
    double worst = 0.0;
    std::size_t cells = 0;
    std::size_t other_rivers = 0;  // river cells that are not in the valley floor
    bool steady = false;
};

Valley steady_valley(double dx, double n, double channel_area_m2, double g = 0.0) {
    constexpr double uplift = 0.001;  // m/yr
    constexpr double dt_yr = 10'000.0;
    const int half = static_cast<int>(600.0 / dx);
    const int nx = static_cast<int>(3200.0 / dx);
    World world = flat_world(nx, 2 * half + 1, 0.0, dx);
    for (int j = 0; j <= 2 * half; ++j) {
        for (int i = 0; i < nx; ++i) {
            world.bedrock(i, j) = 100.0 + dx * (0.02 * i + 0.1 * std::abs(j - half));
        }
    }
    world.forcing = {uplift, 1.0};
    lm::ErosionConfig erosion =
        with_channels(one_material(n == 1.0 ? 1e-4 : 3e-3, 0.5, n), channel_area_m2);
    erosion.g = g;
    erosion.g_sediment = g;
    Valley out;
    for (int step = 0; step < 500 && !out.steady; ++step) {
        const lm::Field2D<double> before = world.elevation();
        step_once(world, west_outlet, erosion, dt_yr * year, {1.0});
        out.steady = largest_difference(world.elevation(), before) <= 1e-8;
    }
    const double at_least = 1.25e5;
    const Start start(world, west_outlet, at_least);
    const lm::Field2D<double> z = world.elevation();
    // From ONE DIFFUSION of the steady ground, so not from the river law's own flux.
    lm::Field2D<double> crept = z;
    for (std::size_t c = 0; c < z.size(); ++c) {
        crept.values()[c] += start.water.fill.holds_level(c) ? 0.0 : uplift * dt_yr;
    }
    Hands hands(start.river);
    std::vector<double> space;
    lm::diffuse_hillslope(crept, start.water.fill, dt_yr, space, nullptr, nullptr, &hands.over);
    double q_m_per_yr = 0.0;
    for (int i = nx - 1; i > 0; --i) {
        const auto c = static_cast<std::size_t>(half * nx + i);
        if (start.river[c] == 0) {
            continue;
        }
        q_m_per_yr += uplift + hands.handed[c] / dt_yr;
        const double drained = start.water.drainage.upstream_cells.values()[c];
        const double s = (z.values()[c] - z.values()[c - 1]) / dx;
        const double cut = erosion.k * std::sqrt(start.water.drainage.area_m2.values()[c]) *
                           std::pow(s, n);
        const double expected = uplift + g * q_m_per_yr / drained;
        out.worst = std::max(out.worst, std::abs(cut / expected - 1.0));
        ++out.cells;
    }
    out.other_rivers =
        static_cast<std::size_t>(std::ranges::count(start.river, std::uint8_t{1})) - out.cells;
    return out;
}

}  // namespace

TEST_CASE("a channel between creeping hillsides only cuts its own uplift, at two cell sizes",
          "[sim][channels][analytic]") {
    for (const double dx : {200.0, 100.0}) {
        for (const double n : {1.0, 2.0}) {
            CAPTURE(dx, n);
            const Valley on = steady_valley(dx, n, 1.25e5);
            REQUIRE(on.steady);
            CHECK(on.cells == static_cast<std::size_t>(3200.0 / dx) - 1);
            CHECK(on.other_rivers == 0);
            // Heights to 1e-8 m, in a rise of 10 m a step.
            CHECK(on.worst < 1e-8);
        }
    }
    // With the law and creep on every cell, the channel must also cut what creeps in.
    // At steps this long it never settles: creep fills it, and the next step cuts it
    // free.
    CHECK(steady_valley(200.0, 1.0, 0.0).worst > 0.5);
    CHECK(steady_valley(200.0, 2.0, 0.0).worst > 0.5);
}

TEST_CASE("with deposition, a channel also cuts its share of what creeping hillsides hand over",
          "[sim][channels][analytic]") {
    for (const double dx : {200.0, 100.0}) {
        for (const double n : {1.0, 2.0}) {
            CAPTURE(dx, n);
            const Valley valley = steady_valley(dx, n, 1.25e5, 1.0);
            REQUIRE(valley.steady);
            CHECK(valley.cells == static_cast<std::size_t>(3200.0 / dx) - 1);
            CHECK(valley.other_rivers == 0);
            CHECK(valley.worst < 1e-6);
        }
    }
}

namespace {

// A line of river cells, 3200 m long, that falls west to an outlet and starts flat, with
// 1200 m of further cells beside each that count into its N and area. Run until it is
// steady, under this uplift and with what the hillsides hand to each cell, both in m/yr.
// Index 0 is the outlet, 1 the river cell above it.
struct Line {
    double dx;
    double n;
    double k = n == 1.0 ? 1e-4 : 3e-3;
    std::size_t cells = static_cast<std::size_t>(3200.0 / dx);
    std::uint32_t beside = static_cast<std::uint32_t>(1200.0 / dx);
    std::vector<double> height = {};  // over the outlet, m
    bool steady = false;

    double drained(std::size_t i) const {
        return static_cast<double>((cells + 1 - std::max<std::size_t>(i, 1)) * (1 + beside));
    }
    // K A^m S^n of river cell i.
    double cut(std::size_t i) const {
        return k * std::sqrt(drained(i) * dx * dx) *
               std::pow((height[i] - height[i - 1]) / dx, n);
    }
    void run(double g, double uplift, const std::vector<double>& handed_m_per_yr);
};

void Line::run(double g, double uplift, const std::vector<double>& handed_m_per_yr) {
    constexpr double dt_yr = 1000.0;
    constexpr double base = 100.0;  // so that nothing is sea
    lm::Field2D<double> z(static_cast<int>(cells) + 1, 1, dx);
    z.fill(base);
    const lm::DepressionFill fill = lm::fill_depressions(z, west_outlet);
    const lm::FlowRouting routing = lm::route_flow(z, fill);
    lm::Field2D<std::uint32_t> upstream(z.nx(), 1, dx);
    lm::Field2D<double> area(z.nx(), 1, dx);
    std::vector<std::uint8_t> river(z.size(), 1);
    river[0] = 0;
    std::vector<double> handed;
    for (std::size_t i = 0; i <= cells; ++i) {
        upstream.values()[i] = static_cast<std::uint32_t>(drained(i));
        area.values()[i] = drained(i) * dx * dx;
        handed.push_back(handed_m_per_yr[i] * dt_yr);
    }
    const lm::Field2D<double> no_sediment(z.nx(), 1, dx);
    std::vector<double> q_in;
    lm::LakeGroups no_lakes;
    for (int step = 0; step < 20'000 && !steady; ++step) {
        const lm::Field2D<double> before = z;
        lm::Field2D<double> after_uplift = z;
        for (std::size_t i = 1; i <= cells; ++i) {
            after_uplift.values()[i] += uplift * dt_yr;
        }
        lm::erode_and_deposit(z, after_uplift, no_sediment, fill, routing, area, upstream,
                              {.k_dt = k * dt_yr, .m = 0.5, .n = n, .g = g,
                               .rise_m = uplift * dt_yr, .k_dt_sediment = k * dt_yr,
                               .g_sediment = g, .handed = handed},
                              q_in, no_lakes, river);
        steady = largest_difference(z, before) < 1e-9;
    }
    for (const double value : z.values()) {
        height.push_back(value - base);
    }
}

}  // namespace

TEST_CASE("with deposition, a channel that is handed all its hillsides' uplift is (1 + g) as steep",
          "[sim][channels][analytic]") {
    // Yuan et al. 2019, Eq. 24.
    constexpr double uplift = 0.001;  // m/yr
    constexpr double g = 1.0;
    for (const double dx : {200.0, 100.0}) {
        for (const double n : {1.0, 2.0}) {
            CAPTURE(dx, n);
            Line line{dx, n};
            line.run(g, uplift, std::vector<double>(line.cells + 1, uplift * line.beside));
            REQUIRE(line.steady);
            double worst = 0.0;
            for (std::size_t i = 1; i <= line.cells; ++i) {
                worst = std::max(worst, std::abs(line.cut(i) / ((1.0 + g) * uplift) - 1.0));
            }
            CHECK(worst < 1e-3);
        }
    }
}

TEST_CASE("rock handed over at a mountain front builds a sloping plain below it",
          "[sim][channels][analytic]") {
    struct Expected {
        double dx, n, height, within;
    };
    for (const auto& [dx, n, height, within] :
         {Expected{100.0, 1.0, 5.72, 0.005}, Expected{200.0, 1.0, 4.85, 0.005},
          Expected{100.0, 2.0, 20.5, 0.05}, Expected{200.0, 2.0, 19.0, 0.05}}) {
        CAPTURE(dx, n);
        constexpr double g = 1.0;
        Line plain{dx, n};
        // The hillsides hand rock to the upper 800 m only.
        const std::size_t front = plain.cells - static_cast<std::size_t>(800.0 / dx);
        const double each = dx == 100.0 ? 0.01 : 0.005;
        std::vector<double> handed(plain.cells + 1, 0.0);
        std::fill(handed.begin() + static_cast<std::ptrdiff_t>(front) + 1, handed.end(), each);
        const double load = total(handed);
        Line flat = plain;
        plain.run(g, 0.0, handed);
        REQUIRE(plain.steady);
        double worst = 0.0;
        for (std::size_t i = 1; i <= front; ++i) {
            worst = std::max(worst, std::abs(plain.cut(i) / (g * load / plain.drained(i)) - 1.0));
        }
        CHECK(worst < 1e-3);
        CHECK(plain.height[front] == Approx(height).margin(within));
        // Without deposition nothing is laid down.
        flat.run(0.0, 0.0, handed);
        CHECK(flat.steady);
        CHECK(std::ranges::max(flat.height) == 0.0);
    }
}

TEST_CASE("a strip between two rivers becomes the steady parabola and hands over its uplift",
          "[sim][channels][analytic]") {
    constexpr double length = 2000.0;
    constexpr double base = 100.0;
    constexpr double uplift = 0.001;  // m/yr
    constexpr double d = 1.0;         // m^2/yr
    const lm::BoundaryConfig ends{lm::EdgeKind::outlet, lm::EdgeKind::outlet,
                                  lm::EdgeKind::closed, lm::EdgeKind::closed};
    for (const double dx : {200.0, 100.0}) {
        CAPTURE(dx);
        const double dt_yr = 0.2 * dx * dx / d;  // one substep
        const int cells = static_cast<int>(length / dx);
        // Outlet columns at both ends, then the two rivers, then the strip.
        lm::Field2D<double> z(cells + 3, 3, dx);
        z.fill(base);
        std::vector<std::uint8_t> river(z.size(), 0);
        for (std::size_t j = 0; j < 3; ++j) {
            river[j * static_cast<std::size_t>(cells + 3) + 1] = 1;
            river[j * static_cast<std::size_t>(cells + 3) + static_cast<std::size_t>(cells) + 1] = 1;
        }
        Hands hands(river);
        std::vector<double> space;
        const double rise = uplift * dt_yr;
        double moved = 1.0;
        double handed_m3 = 0.0;
        for (int step = 0; step < 20'000 && moved > 1e-12; ++step) {
            const lm::Field2D<double> before = z;
            for (int j = 0; j < 3; ++j) {
                for (int i = 2; i <= cells; ++i) {
                    z(i, j) += rise;
                }
            }
            const lm::DepressionFill fill = lm::fill_depressions(z, ends);
            std::ranges::fill(hands.handed, 0.0);
            const lm::DiffusionReport report =
                lm::diffuse_hillslope(z, fill, d * dt_yr, space, nullptr, nullptr, &hands.over);
            REQUIRE(report.substeps == 1);
            CHECK(report.out_m3 == 0.0);
            handed_m3 = report.handed_m3;
            moved = largest_difference(z, before);
        }
        REQUIRE(moved <= 1e-12);
        for (int i = 1; i <= cells + 1; ++i) {
            const double x = (i - 1) * dx;
            const double parabola = base + uplift * x * (length - x) / (2.0 * d);
            const bool strip = i > 1 && i <= cells;
            // As in the diffusion's own test, the stored heights lie one rise below.
            CHECK(std::abs(z(i, 1) + (strip ? rise : 0.0) - parabola) < 1e-9);
        }
        const double uplifted_m3 = rise * 3.0 * (cells - 1) * dx * dx;
        CHECK(handed_m3 == Approx(uplifted_m3).epsilon(1e-9));
        CHECK(hands.total() * dx * dx == Approx(uplifted_m3).epsilon(1e-9));
    }
}

TEST_CASE("no creep leaves a river cell", "[sim][channels]") {
    // Outlet, then a hillside cell at 10 m, a river cell at 30 m, a hillside cell at 14 m
    // and one at 12 m: the river cell stands above both its neighbours.
    lm::Field2D<double> z(5, 3, 100.0);
    std::vector<std::uint8_t> river(z.size(), 0);
    for (int j = 0; j < 3; ++j) {
        const double row[] = {10.0, 10.0, 30.0, 14.0, 12.0};
        for (int i = 0; i < 5; ++i) {
            z(i, j) = row[i];
        }
        river[static_cast<std::size_t>(j) * 5 + 2] = 1;
    }
    // The fill of flat ground, so that the pit behind the river cell is no lake.
    lm::Field2D<double> flat(5, 3, 100.0);
    flat.fill(10.0);
    const lm::DepressionFill fill = lm::fill_depressions(flat, west_outlet);
    const double volume = total(z);
    Hands hands(river);
    std::vector<double> space;
    const lm::DiffusionReport report =
        lm::diffuse_hillslope(z, fill, 1250.0, space, nullptr, nullptr, &hands.over);  // r = 1/8
    for (int j = 0; j < 3; ++j) {
        CHECK(z(1, j) == 10.0);
        CHECK(z(2, j) == 30.0);
        CHECK(z(3, j) == 13.75);
        CHECK(z(4, j) == 12.25);
    }
    CHECK(total(z) == volume);
    CHECK(hands.total() == 0.0);
    CHECK(report.handed_m3 == 0.0);
    CHECK(report.in_m3 == 0.0);
    CHECK(report.out_m3 == 0.0);
}

TEST_CASE("a river cell takes debris and never fails", "[sim][channels]") {
    // Dry ground at 100 m, with a block of sediment 400 m high beside a river, and
    // a spike 600 m high that is a river cell.
    constexpr int cells = 24;
    World ground = flat_world(cells, cells, 100.0);
    std::vector<std::uint8_t> river(ground.bedrock.size(), 0);
    for (int j = 0; j < cells; ++j) {
        river[static_cast<std::size_t>(j * cells + 8)] = 1;
        for (int i = 10; i < 13; ++i) {
            ground.sediment(i, j) = 400.0;
        }
    }
    river[static_cast<std::size_t>(12 * cells + 3)] = 1;
    ground.sediment(3, 12) = 600.0;
    const World before = ground;
    const lm::DepressionFill fill = lm::fill_depressions(ground.elevation(), all_outlet);
    lm::LandslideSpace space(ground.bedrock.size());
    Hands hands(river);
    const lm::LandslideReport report =
        lm::collapse_slopes(ground.bedrock, ground.sediment, fill, {0.3, 0.5, 1.0}, {}, space,
                            nullptr, nullptr, &hands.over);
    CHECK(report.cut_cells > 0);
    CHECK(report.sweeps > 0);
    CHECK(report.handed_m3 > 0.0);
    std::size_t changed = 0;
    std::size_t reached = 0;
    for (std::size_t c = 0; c < river.size(); ++c) {
        if (river[c] != 0) {
            changed += ground.sediment.values()[c] != before.sediment.values()[c] ||
                               ground.bedrock.values()[c] != before.bedrock.values()[c]
                           ? 1
                           : 0;
            reached += hands.handed[c] > 0.0 ? 1 : 0;
        } else {
            CHECK(hands.handed[c] == 0.0);
        }
    }
    CHECK(changed == 0);
    CHECK(reached >= cells);
    // All of it is in the ground, handed over or off the edge.
    const double dx2 = ground.bedrock.dx() * ground.bedrock.dx();
    CHECK(hands.total() * dx2 == Approx(report.handed_m3).epsilon(1e-12));
    CHECK((total(before.sediment) - total(ground.sediment)) * dx2 ==
          Approx(report.handed_m3 + report.out_m3).epsilon(1e-9));
}

TEST_CASE("slides beside rivers are the same under the 8 symmetries of the grid",
          "[sim][channels]") {
    constexpr int cells = 32;
    std::mt19937 random(5);  // the same numbers everywhere
    const auto unit = [&] { return static_cast<double>(random()) / 4294967296.0; };
    World ground = flat_world(cells, cells, 100.0);
    std::vector<std::uint8_t> river(ground.bedrock.size(), 0);
    for (std::size_t c = 0; c < river.size(); ++c) {
        ground.bedrock.values()[c] += 300.0 * unit();
        ground.sediment.values()[c] = unit() < 0.3 ? 50.0 * unit() : 0.0;
        river[c] = unit() < 0.15 ? 1 : 0;
    }
    const auto collapse = [&](World& world, const std::vector<std::uint8_t>& river_cells) {
        const lm::DepressionFill fill = lm::fill_depressions(world.elevation(), all_outlet);
        std::vector<std::uint8_t> dry_rivers = river_cells;
        for (std::size_t c = 0; c < dry_rivers.size(); ++c) {
            dry_rivers[c] = fill.holds_level(c) ? 0 : dry_rivers[c];
        }
        lm::LandslideSpace space(world.bedrock.size());
        Hands hands(dry_rivers);
        const lm::LandslideReport report =
            lm::collapse_slopes(world.bedrock, world.sediment, fill, {0.3, 0.5, 1.0}, {}, space,
                                nullptr, nullptr, &hands.over);
        CHECK(report.sweeps > 0);
        CHECK(report.handed_m3 > 0.0);
        return hands.handed;
    };
    World done = ground;
    const std::vector<double> handed = collapse(done, river);
    for (int symmetry = 1; symmetry < 8; ++symmetry) {
        CAPTURE(symmetry);
        World other = turned_world(ground, symmetry);
        std::vector<std::uint8_t> other_river = river;
        for (int j = 0; j < cells; ++j) {
            for (int i = 0; i < cells; ++i) {
                other_river[turned(i, j, cells, symmetry)] = river[turned(i, j, cells, 0)];
            }
        }
        const std::vector<double> other_handed = collapse(other, other_river);
        std::size_t different = 0;
        for (int j = 0; j < cells; ++j) {
            for (int i = 0; i < cells; ++i) {
                const std::size_t from = turned(i, j, cells, 0);
                const std::size_t to = turned(i, j, cells, symmetry);
                different += other.bedrock.values()[to] != done.bedrock.values()[from] ||
                                     other.sediment.values()[to] != done.sediment.values()[from] ||
                                     other_handed[to] != handed[from]
                                 ? 1
                                 : 0;
            }
        }
        CHECK(different == 0);
    }
}

namespace {

// Three equal rows that fall west: sea, the shore, the lip of a lake, the lake, then a
// river with two hillside cells behind it (cells of 100 m, rivers from 3 cells up).
const std::vector<double> lake_profile{-50, -40, 20, 60, 30, 30, 80, 120, 160, 260, 300};
constexpr double three_cells_m2 = 30'000.0;

}  // namespace

TEST_CASE("handed rock fills the lake on its way and the rest reaches the mouth",
          "[sim][channels]") {
    const World world = profile_world(lake_profile);
    const Start start(world, west_outlet, three_cells_m2);
    const lm::CellRise no_rise(0.0, world.uplift_factor, start.water.fill);
    const auto width = static_cast<std::size_t>(world.bedrock.nx());
    const std::size_t above = width + 7;  // a river cell upstream of the lake
    const std::size_t below = width + 2;  // and one below its exit
    REQUIRE(start.river[above] == 1);
    REQUIRE(start.river[below] == 1);
    REQUIRE(start.hillside(width + 9));
    const double dx2 = world.bedrock.dx() * world.bedrock.dx();
    std::vector<double> q(world.bedrock.size());

    // With what the rivers' flux left the lake, above v, below it and at 0.
    constexpr double v = 12.0;
    for (const double left : {20.0, 5.0, 0.0}) {
        CAPTURE(left);
        lm::LakeGroups lakes =
            lm::find_lake_groups(world.elevation(), start.water.fill, start.water.routing, no_rise);
        lm::RiverMouths mouths = lm::find_river_mouths(start.water.fill, west_outlet);
        const std::size_t g = static_cast<std::size_t>(lakes.slot[width + 4]);
        REQUIRE(lakes.capacity[g] == 60.0);
        lakes.river[g] = lakes.capacity[g] - left;
        Hands hands(start.river);
        hands.over.add(above, v);
        hands.over.add(below, 3.0);
        lm::PassingSpace space(start.water.routing, lakes);
        const lm::PassedDown passed =
            lm::pass_down(hands.over, start.water.routing, lakes, mouths, q, space, 100.0);
        const double taken = std::min(v, left);
        CHECK(passed.lake_m3 == taken * dx2);
        CHECK(passed.out_m3 == (v - taken + 3.0) * dx2);
        CHECK(lakes.river[g] == lakes.capacity[g] - left + taken);
        double at_mouths = 0.0;
        for (const double volume : mouths.volume_m) {
            at_mouths += volume;
        }
        CHECK(at_mouths == v - taken + 3.0);
        CHECK(passed.rounding_m3 > 0.0);
        CHECK(passed.rounding_m3 < 1e-10 * dx2);
    }
}

TEST_CASE("passing down is the walk of its rules, term for term", "[sim][channels]") {
    const lm::Config config = large_terrain_config();
    const World world = lm::generate_world(config);
    const double dx = world.bedrock.dx();
    const Start start(world, config.boundary, 5.0 * dx * dx);
    const lm::FlowRouting& routing = start.water.routing;
    const auto receiver = routing.receiver.values();
    REQUIRE(routing.pieces() >= 2);

    Hands hands(start.river);
    lm::Xoshiro256ss rng(3);
    // Of 17 magnitudes: a term is a power of two or two, so that a sum of terms of
    // like size is exact and the same in any order.
    for (std::size_t c = 0; c < start.river.size(); ++c) {
        if (start.river[c] != 0) {
            hands.over.add(c, std::pow(10.0, 17.0 * rng.uniform01() - 16.0));
        }
    }
    const lm::CellRise no_rise(0.0, world.uplift_factor, start.water.fill);
    lm::LakeGroups before =
        lm::find_lake_groups(world.elevation(), start.water.fill, routing, no_rise);
    for (std::size_t g = 0; g < before.exit.size(); ++g) {
        before.river[g] = 0.3 * before.capacity[g];  // what erosion's flux left there
    }

    // PASSING DOWN and its ROUNDING (sim/channels.hpp) along the whole stack.
    lm::LakeGroups lakes = before;
    std::vector<double> q(start.river.size(), 0.0);
    lm::CompensatedSum lake_m;
    double rounding_m = hands.over.rounding_m;
    std::size_t filled = 0;
    std::size_t took_part = 0;
    for (std::size_t s = routing.stack.size(); s > 0; --s) {
        const std::uint32_t c = routing.stack[s - 1];
        const std::uint32_t r = receiver[c];
        if (lakes.is_exit(c)) {
            const std::size_t g = lakes.group_of_exit(c);
            const double left = lakes.capacity[g] - lakes.river[g];
            rounding_m += lm::half_spacing(left);
            const double taken = std::min(std::max(lakes.pending[g], 0.0), left);
            const double river = lakes.river[g] + taken;
            rounding_m += lm::half_spacing(river);
            lakes.river[g] = std::min(lakes.capacity[g], river);
            lake_m.add(taken);
            const double rest = lakes.pending[g] - taken;
            q[c] = q[c] + rest;
            rounding_m += lm::half_spacing(rest) + lm::half_spacing(q[c]);
            if (taken > 0.0) {
                ++(rest > 0.0 ? filled : took_part);
            }
        }
        if (r != c) {
            const double out = q[c] + hands.handed[c];
            double& into = lakes.is_lake(c) && !lakes.is_lake(r)
                               ? lakes.pending[static_cast<std::size_t>(lakes.slot[c])]
                               : q[r];
            into = into + out;
            rounding_m += lm::half_spacing(out) + lm::half_spacing(into);
        }
    }
    CHECK(filled > 0);
    CHECK(took_part > 0);
    lm::CompensatedSum out_m;
    for (std::size_t c = 0; c < q.size(); ++c) {
        if (receiver[c] == c) {
            out_m.add(q[c]);
        }
    }

    for (const bool every_tree : {false, true}) {
        CAPTURE(every_tree);
        lm::LakeGroups passed_lakes = before;
        lm::RiverMouths mouths = lm::find_river_mouths(start.water.fill, config.boundary);
        std::vector<double> passed_q(q.size(), -1.0);
        const lm::FlowRouting cut = every_tree ? cut_at_every_root(routing) : routing;
        lm::PassingSpace space(cut, passed_lakes);
        const lm::PassedDown passed =
            lm::pass_down(hands.over, cut, passed_lakes, mouths, passed_q, space, dx);
        CHECK(passed_q == q);
        CHECK(passed_lakes.river == lakes.river);
        CHECK(passed.lake_m3 == lake_m.value() * (dx * dx));
        CHECK(passed.out_m3 == out_m.value() * (dx * dx));
        CHECK(passed.rounding_m3 == rounding_m * (dx * dx));
    }
}

TEST_CASE("a step hands creep and slides to the rivers, and its report adds up",
          "[sim][channels]") {
    World world = profile_world(lake_profile);
    const Start start(world, west_outlet, three_cells_m2);
    World without = world;
    const lm::ErosionConfig erosion = with_channels(one_material(1e-5, 0.5, 1.0), three_cells_m2);
    // The face of 100 m over 100 m above the river fails at 0.8.
    const lm::LandslideConfig slopes{0.6, 0.8, 0.8};
    std::vector<lm::Timing> timings;
    const lm::StepReport report = lm::advance(world, west_outlet, {erosion, {0.5}, test_delta, slopes},
                                              100.0 * year, timings);
    const lm::StepReport alone = step_once(without, west_outlet, erosion, 100.0 * year);
    CHECK(report.handed_creep_m3 > 0.0);
    CHECK(report.handed_debris_m3 > 0.0);
    CHECK(report.handed_lake_m3 > 0.0);
    CHECK(report.handed_creep_m3 + report.handed_debris_m3 ==
          Approx(report.handed_lake_m3 + report.handed_out_m3).epsilon(1e-12));
    // The rivers themselves did the same; the lake has that and what was handed over.
    CHECK(report.eroded_m3 == alone.eroded_m3);
    CHECK(report.delivered_m3 == alone.delivered_m3);
    CHECK(report.lake_river_m3 ==
          Approx(alone.lake_river_m3 + report.handed_lake_m3).epsilon(1e-12));
    // All that arrived stays in the fans, on a sea this wide.
    CHECK(report.delta_m3 + report.delta_export_m3 ==
          Approx(report.delivered_m3 + report.diffusion_out_m3 + report.slide_out_m3 +
                 report.handed_out_m3)
              .epsilon(1e-9));
}

TEST_CASE("with deposition a step carries handed rock in the rivers' flux, and its report adds up",
          "[sim][channels]") {
    World world = profile_world(lake_profile);
    const lm::ErosionConfig erosion =
        with_channels(one_material(1e-5, 0.5, 1.0, 1.0), three_cells_m2);
    std::vector<lm::Timing> timings;
    const lm::StepReport report =
        lm::advance(world, west_outlet, {erosion, {0.5}, test_delta, {0.6, 0.8, 0.8}},
                    100.0 * year, timings);
    CHECK(report.handed_creep_m3 > 0.0);
    CHECK(report.handed_debris_m3 > 0.0);
    CHECK(report.handed_lake_m3 == 0.0);
    CHECK(report.handed_out_m3 == 0.0);
    CHECK(report.lake_river_m3 > 0.0);
    CHECK(report.delivered_m3 > 0.0);
    // What rivers cut and were handed lies in the lake or reached the sea.
    CHECK(report.lake_river_m3 + report.delivered_m3 ==
          Approx(report.eroded_m3 - report.deposited_m3 + report.handed_creep_m3 +
                 report.handed_debris_m3)
              .epsilon(1e-9));
    CHECK(report.delta_m3 + report.delta_export_m3 ==
          Approx(report.delivered_m3 + report.diffusion_out_m3 + report.slide_out_m3)
              .epsilon(1e-9));
}

TEST_CASE("a step that carries the load and is refused changes nothing", "[sim][channels]") {
    lm::Config config = terrain_config();
    config.geology.hard_fraction = 0.5;
    config.geology.layer_thickness_m = 50.0;
    config.geology.hard_k_factor = 0.2;
    World world = lm::generate_world(config);
    REQUIRE_FALSE(world.geology.uniform());
    const World before = world;
    const double area = 5.0 * world.bedrock.dx() * world.bedrock.dx();
    std::vector<lm::Timing> timings;
    const auto step = [&](double g) {
        return lm::advance(
            world, config.boundary,
            with_lake_fans(everything(with_channels(one_material(1e-5, 0.5, 1.0, g), area))),
            100'000.0 * year, timings);
    };
    CHECK_THROWS_AS(step(10.0), std::runtime_error);
    check_same(world, before);
    // The hillsides had moved by then, as they do at a g whose passes settle.
    const lm::StepReport report = step(0.1);
    CHECK(report.handed_creep_m3 > 0.0);
    CHECK(report.handed_debris_m3 > 0.0);
    CHECK(report.lake_river_m3 > 0.0);  // there was a lake to build fans in
}

TEST_CASE("a step that carries the load is the same under the 8 symmetries of the grid",
          "[sim][channels]") {
    constexpr int cells = 32;
    std::mt19937 random(5);  // the same numbers everywhere
    const auto unit = [&] { return static_cast<double>(random()) / 4294967296.0; };
    // Rises inland from every edge by more than the noise, so that there is no lake.
    World ground = flat_world(cells, cells, 0.0);
    for (int j = 0; j < cells; ++j) {
        for (int i = 0; i < cells; ++i) {
            const int inland = std::min({i, j, cells - 1 - i, cells - 1 - j});
            ground.bedrock(i, j) = 100.0 + 30.0 * inland + 20.0 * unit();
            ground.sediment(i, j) = unit() < 0.3 ? 5.0 * unit() : 0.0;
        }
    }
    ground.forcing = {0.001, 1.0};
    constexpr double area = 30'000.0;
    const Start start(ground, all_outlet, area);
    REQUIRE(std::ranges::max(start.water.fill.lake_depth.values()) == 0.0);
    const auto step = [&](World& world) {
        std::vector<lm::Timing> timings;
        return lm::advance(world, all_outlet,
                           everything(with_channels(one_material(1e-4, 0.5, 1.0, 1.0), area)),
                           1000.0 * year, timings);
    };
    World done = ground;
    const lm::StepReport report = step(done);
    CHECK(report.river_cells > 100);
    CHECK(report.handed_creep_m3 > 0.0);
    CHECK(report.handed_debris_m3 > 0.0);
    CHECK(report.passes > 1);
    for (int symmetry = 1; symmetry < 8; ++symmetry) {
        CAPTURE(symmetry);
        World other = turned_world(ground, symmetry);
        step(other);
        const World expected = turned_world(done, symmetry);
        // Not bit for bit: FLUX adds a cell's donors by their index.
        CHECK(largest_difference(other.bedrock, expected.bedrock) < 1e-9);
        CHECK(largest_difference(other.sediment, expected.sediment) < 1e-9);
    }
}

TEST_CASE("the rock ledger closes with river cells, at two cell sizes, with and without deposition",
          "[sim][channels]") {
    for (const double width_m : {12800.0, 3200.0}) {
        for (const double g : {0.0, 1.0}) {
            CAPTURE(width_m, g);
            lm::Config config = terrain_config();
            config.map.width_m = width_m;
            World world = lm::generate_world(config);
            const double dx = world.bedrock.dx();
            lm::CommandQueue commands;
            commands.push({7'000.0 * year, lm::CommandKind::set_uplift_rate, 0.0033});
            commands.push({14'000.0 * year, lm::CommandKind::set_uplift_rate, 0.0});
            const lm::RunResult result = lm::run(
                world, commands, config.boundary,
                everything(with_channels(one_material(1e-4, 0.5, 1.0, g), 5.0 * dx * dx)),
                700.0 * year, 40);
            CAPTURE(result.rock.residual(), result.rock_limit_m3);
            CHECK(result.rock_balances());
            const double handed_m3 =
                result.handed_creep_m3.value() + result.handed_debris_m3.value();
            // The limit stays rounding only, far below what is handed over.
            CHECK(result.rock_limit_m3 < 1e-9 * (g > 0.0 ? handed_m3
                                                         : result.handed_out_m3.value()));
            CHECK(result.river_cells > 1000);
            CHECK(result.hillside_cells > 1000);
            CHECK(result.handed_creep_m3.value() > 0.0);
            CHECK(result.handed_debris_m3.value() > 0.0);
            if (g > 0.0) {  // in the rivers' own flux (THE LOAD)
                CHECK(result.handed_lake_m3.value() == 0.0);
                CHECK(result.handed_out_m3.value() == 0.0);
            } else {
                CHECK(result.handed_lake_m3.value() > 0.0);
                CHECK(handed_m3 ==
                      Approx(result.handed_lake_m3.value() + result.handed_out_m3.value())
                          .epsilon(1e-12));
            }
            for (const lm::Timing& timing : result.timings) {
                CAPTURE(timing.name);
                CHECK(timing.seconds > 0.0);
            }
        }
    }
}

TEST_CASE("with river cells, a run saved and continued gives the same world as one run",
          "[sim][channels]") {
    const lm::Config config = terrain_config();
    for (const double g : {0.0, 1.0}) {
        CAPTURE(g);
        const lm::Processes processes =
            everything(with_channels(one_material(1e-4, 0.5, 1.0, g), 2e5));
        World whole = lm::generate_world(config);
        World first = whole;
        lm::CommandQueue none;
        lm::run(whole, none, config.boundary, processes, 700.0 * year, 12);
        lm::run(first, none, config.boundary, processes, 700.0 * year, 5);
        World second = save_and_load(first, "channels_split.lmsnap");
        lm::run(second, none, config.boundary, processes, 700.0 * year, 7);
        check_same(second, whole);
    }
}

TEST_CASE("the rock ledger closes with fans in lakes, at two cell sizes", "[sim][channels]") {
    for (const double width_m : {12800.0, 3200.0}) {
        CAPTURE(width_m);
        lm::Config config = terrain_config();
        config.map.width_m = width_m;
        World world = lm::generate_world(config);
        World level = world;
        const double dx = world.bedrock.dx();
        const lm::Processes processes =
            everything(with_channels(one_material(1e-4, 0.5, 1.0, 1.0), 5.0 * dx * dx));
        lm::CommandQueue none;
        lm::run(level, none, config.boundary, processes, 700.0 * year, 40);
        const lm::RunResult result = lm::run(world, none, config.boundary,
                                             with_lake_fans(processes), 700.0 * year, 40);
        CAPTURE(result.rock.residual(), result.rock_limit_m3);
        CHECK(result.rock_balances());
        CHECK(result.lake_river_m3.value() > 0.0);
        CHECK(result.lake_creep_m3.value() > 0.0);
        CHECK(result.rock_limit_m3 < 1e-9 * result.lake_river_m3.value());
        CHECK(lm::world_difference(world, level).has_value());
    }
}

TEST_CASE("with fans in lakes, a run saved and continued gives the same world as one run",
          "[sim][channels]") {
    const lm::Config config = terrain_config();
    const lm::Processes processes =
        with_lake_fans(everything(with_channels(one_material(1e-4, 0.5, 1.0, 1.0), 2e5)));
    World whole = lm::generate_world(config);
    World first = whole;
    lm::CommandQueue none;
    lm::run(whole, none, config.boundary, processes, 700.0 * year, 12);
    lm::run(first, none, config.boundary, processes, 700.0 * year, 5);
    World second = save_and_load(first, "lake_fans_split.lmsnap");
    lm::run(second, none, config.boundary, processes, 700.0 * year, 7);
    check_same(second, whole);
}

TEST_CASE("lakes fill level at a slope below the least, and in steps without the load",
          "[sim][channels]") {
    const lm::Config config = terrain_config();
    const World start = lm::generate_world(config);
    const auto ran = [&](double g, double channel_area_m2, double slope) {
        World world = start;
        lm::CommandQueue none;
        const lm::Processes processes =
            everything(with_channels(one_material(1e-4, 0.5, 1.0, g), channel_area_m2));
        const lm::RunResult result = lm::run(world, none, config.boundary,
                                             with_lake_fans(processes, slope), 700.0 * year, 10);
        CHECK(result.lake_river_m3.value() > 0.0);
        return world;
    };
    const World level = ran(1.0, 2e5, 0.0);
    check_same(ran(1.0, 2e5, 9e-7), level);
    check_same(ran(0.0, 2e5, 0.001), ran(0.0, 2e5, 0.0));  // g = 0
    check_same(ran(1.0, 0.0, 0.001), ran(1.0, 0.0, 0.0));  // no river cells
    CHECK(lm::world_difference(ran(1.0, 2e5, 0.001), level).has_value());
}

TEST_CASE("handed rock that the erosion cannot use is refused before anything changes",
          "[sim][channels]") {
    const World world = profile_world(lake_profile);
    const Start start(world, west_outlet, three_cells_m2);
    const lm::Field2D<double> before = world.elevation();
    lm::Field2D<double> surface = before;
    // Apart from the surface, so that a start on the surface would show.
    lm::Field2D<double> after_uplift = before;
    after_uplift.values()[12] += 1.0;
    std::vector<double> q_in;
    lm::LakeGroups no_lakes;
    const auto erode = [&](std::size_t handed_cells, std::span<const std::uint8_t> river) {
        const std::vector<double> handed(handed_cells, 1.0);
        lm::erode_and_deposit(surface, after_uplift, world.sediment, start.water.fill,
                              start.water.routing, start.water.drainage.area_m2,
                              start.water.drainage.upstream_cells,
                              {.k_dt = 1e-3, .m = 0.5, .g = 1.0, .k_dt_sediment = 1e-3,
                               .g_sediment = 1.0, .handed = handed},
                              q_in, no_lakes, river);
    };
    CHECK_THROWS_AS(erode(4, start.river), std::invalid_argument);
    CHECK_THROWS_AS(erode(surface.size(), {}), std::invalid_argument);
    CHECK(std::ranges::equal(surface.values(), before.values()));
}

TEST_CASE("channel areas and grids that cannot be used are refused before anything changes",
          "[sim][channels]") {
    World world = profile_world(lake_profile);
    const World before = world;
    for (const double area : {-1.0, std::numeric_limits<double>::infinity(),
                              std::numeric_limits<double>::quiet_NaN()}) {
        CAPTURE(area);
        CHECK_THROWS_AS(
            step_once(world, west_outlet, with_channels(one_material(1e-5, 0.5, 1.0), area)),
            std::invalid_argument);
    }
    check_same(world, before);

    const Start start(world, west_outlet, three_cells_m2);
    const lm::Field2D<double> wrong(4, 3, 100.0);
    CHECK_THROWS_AS(lm::find_river_cells(start.water.fill, wrong, 1.0), std::invalid_argument);
    Hands small(std::vector<std::uint8_t>(4, 1));
    std::vector<double> space;
    CHECK_THROWS_AS(lm::diffuse_hillslope(world.bedrock, start.water.fill, 1.0, space, nullptr,
                                          nullptr, &small.over),
                    std::invalid_argument);
    lm::LandslideSpace slides(world.bedrock.size());
    CHECK_THROWS_AS(lm::collapse_slopes(world.bedrock, world.sediment, start.water.fill,
                                        {0.6, 0.8, 1.5}, {}, slides, nullptr, nullptr, &small.over),
                    std::invalid_argument);
    check_same(world, before);
}
