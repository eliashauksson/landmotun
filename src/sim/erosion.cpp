#include "sim/erosion.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "core/config.hpp"
#include "core/ledger.hpp"
#include "core/parallel.hpp"
#include "sim/flux_walk.hpp"
#include "sim/gravel.hpp"
#include "sim/neighbours.hpp"
#include "sim/river_stack.hpp"

namespace lm {

namespace {

// The root of x + g * x^n = x_up in (0, x_up], by SLOPE EXPONENT of erosion.hpp.
struct Root {
    double x = 0.0;
    int iterations = 0;
    bool bisected = false;
    bool converged = false;
};

Root solve_slope_exponent(double g, double n, double x_up) {
    Root root;
    double lo = 0.0;
    double hi = x_up;
    double x = x_up;
    for (int iteration = 1; iteration <= newton_max_iterations; ++iteration) {
        root.iterations = iteration;
        const double f = (x + g * std::pow(x, n)) - x_up;
        if (f == 0.0) {
            root.converged = true;
            break;
        }
        if (f > 0.0) {
            hi = x;
        } else {
            lo = x;
        }
        const double slope = 1.0 + (g * n) * std::pow(x, n - 1.0);
        double next = x - f / slope;
        const bool done = std::isfinite(slope) && std::abs(next - x) <= newton_tolerance * next;
        if (!done && (!std::isfinite(slope) || !(next > lo && next < hi))) {
            next = 0.5 * (lo + hi);
            root.bisected = true;
        }
        x = next;
        if (done) {
            root.converged = true;
            break;
        }
    }
    root.x = x;
    return root;
}

// What the passes work on. All spans have one value per cell, but for held.
struct Problem {
    const DepressionFill& fill;
    const FlowRouting& routing;
    std::span<const double> area;
    std::span<const std::uint32_t> upstream_cells;
    std::span<const double> h_up;
    std::span<const double> sediment;  // at the start of the step
    std::span<double> h;
    std::span<double> q_in;
    LakeGroups& lakes;
    std::uint32_t width;
    double dx;
    const ErosionLaw& law;
    const Geology* layers;  // law.geology, or null for uniform rock
    std::span<const std::uint8_t> river_cells;  // empty: the law acts on every dry cell
    bool covered;  // A STEP WITH COVER
    // One value per active cell (sim/river_stack.hpp): THE HELD COEFFICIENT, or with cover
    // THE GRAVEL COVER's F; empty without deposition. Negative: the cell has not been solved.
    std::span<double> held;

    // Whether c stays at h_up: base level, lake or hillside.
    bool stays(std::size_t c) const {
        return fill.holds_level(c) || (!river_cells.empty() && river_cells[c] == 0);
    }
    // ONE EROSION's, 0 in a step that does not carry THE LOAD.
    double handed(std::size_t c) const { return law.handed.empty() ? 0.0 : law.handed[c]; }
    // What cell c adds to the flux.
    double source(std::size_t c) const { return (h_up[c] - h[c]) + handed(c); }
};

// FLUX of the heights h at cell c, with the capture of the lakes. After detail::start_flux,
// and after the donors of c; each is that of detail::pass_flux_on.
template <class Each>
void pass_flux_on(const Problem& p, std::uint32_t c, Each each) {
    LakeGroups& lakes = p.lakes;
    detail::pass_flux_on(
        p.routing.receiver.values(), c, lakes, p.q_in,
        [&p](std::uint32_t cell) { return p.source(cell); },
        [&lakes](std::size_t g) { return lakes.capacity[g]; },
        [&lakes](std::size_t g, double taken) { lakes.river[g] = taken; }, each);
}

// What ONE PASS did. Of each part of a walk, on a cache line of its own.
struct alignas(64) Pass {
    double change_m = 0.0;  // the largest |change of h|
    bool finite = true;
    std::size_t clamped_cells = 0;
    std::size_t bisected_cells = 0;
    std::size_t unconverged_cells = 0;
    std::size_t iterations = 0;

    // The pass over the cells of both. No value depends on the order.
    void join(const Pass& other) {
        change_m = std::max(change_m, other.change_m);
        finite = finite && other.finite;
        clamped_cells += other.clamped_cells;
        bisected_cells += other.bisected_cells;
        unconverged_cells += other.unconverged_cells;
        iterations += other.iterations;
    }
};

// SLOPE EXPONENT's solves for one cell, one or two of them.
struct CellRoots {
    std::size_t iterations = 0;
    bool bisected = false;
    bool converged = true;

    double solve(double g, double n, double x_up) {
        const Root root = solve_slope_exponent(g, n, x_up);
        iterations += static_cast<std::size_t>(root.iterations);
        bisected = bisected || root.bisected;
        converged = converged && root.converged;
        return root.x;
    }
};

// What is left to solve of a cell: from height top, with f, which is F or G
// without deposition.
struct CellSolve {
    double top;
    double f;
};

// The coefficient of a k_dt in ONE PASS, without deposition: F, or G if n != 1.
struct Coefficient {
    double area_term;
    double length_term;
    double operator()(double k_dt) const { return (k_dt * area_term) / length_term; }
};

Coefficient coefficient_of(const Problem& p, std::uint32_t c, std::uint32_t r) {
    const bool diagonal = c % p.width != r % p.width && c / p.width != r / p.width;
    const double d = diagonal ? std::sqrt(2.0) * p.dx : p.dx;
    return {std::pow(p.area[c], p.law.m), p.law.n == 1.0 ? d : std::pow(d, p.law.n)};
}

// Where the rock of cell c begins in its layers.
struct RockTop {
    std::int64_t layer = 0;  // the layer at the top of the rock
    double depth_m = 0.0;    // from there to that layer's foot
};

RockTop top_of_rock(const Problem& p, std::uint32_t c) {
    if (!p.layers) {
        return {};
    }
    const double zr = p.law.bedrock[c] + p.layers->offset_m.values()[c];
    const std::int64_t layer = rock_layer(*p.layers, zr);
    return {layer, zr - static_cast<double>(layer) * p.layers->layer_thickness_m};
}

// THE SPLIT of cell c through THE COLUMN: top is h_up[c] if it crossed nothing.
CellSolve split_step(const Problem& p, std::uint32_t c, double b,
                     const Coefficient& coefficient) {
    const ErosionLaw& law = p.law;
    const auto [surface_layer, depth_m] = top_of_rock(p, c);
    const double thickness_m = p.layers ? p.layers->layer_thickness_m : 0.0;
    const auto rock_k_dt = [&](std::int64_t layer) {
        return p.layers ? law.k_dt * layer_k_factor(*p.layers, layer) : law.k_dt;
    };

    const double h_up = p.h_up[c];
    const double cover_m = p.sediment[c];
    const bool covered = cover_m > 0.0;
    const double rock_top = h_up - cover_m;
    double top = h_up;
    double time = 1.0;
    double k_dt = covered ? law.k_dt_sediment : rock_k_dt(surface_layer);
    // Boundary -1 is the foot of the cover, boundary j >= 0 the foot of the j-th
    // rock layer below the surface's.
    const int first = covered ? -1 : 0;
    for (int j = first; j - first <= max_layer_bins; ++j) {
        const double z =
            j < 0 ? rock_top : rock_top - (depth_m + static_cast<double>(j) * thickness_m);
        if (!(z > b) || (!p.layers && j >= 0)) {
            break;  // out of reach, or uniform rock all the way down
        }
        const double k_dt_below = rock_k_dt(surface_layer - j - 1);
        if (k_dt_below == k_dt) {
            continue;
        }
        if (z < top) {
            const double x = z - b;
            const double rate = coefficient(k_dt) * (law.n == 1.0 ? x : std::pow(x, law.n));
            const double need = (top - z) / rate;
            if (!(need < time)) {
                break;
            }
            time -= need;
            top = z;
        }
        k_dt = k_dt_below;
    }

    return {top, time * coefficient(k_dt)};
}

// THE EQUIVALENT COEFFICIENT of a split from h_up down towards b.
double equivalent_coefficient(const CellSolve& split, double h_up, double b, double n,
                              CellRoots& roots) {
    if (!(split.top < h_up)) {
        return split.f;  // nothing crossed
    }
    const double x =
        n == 1.0 ? (split.top - b) / (1.0 + split.f) : roots.solve(split.f, n, split.top - b);
    return ((h_up - b) - x) / (n == 1.0 ? x : std::pow(x, n));
}

// What ONE PASS has found of a cell before it solves it: its receiver r, b, a and h_dep.
struct CellStep {
    std::size_t at;  // the cell's place among the active cells
    std::uint32_t receiver;
    double b;
    double a;
    double h_dep;
};

// The new height of cell c by THE COLUMN and THE SPLIT, before the clamps.
double solve_split(const Problem& p, std::uint32_t c, const CellStep& step, Pass& pass) {
    const double n = p.law.n;
    const double b = step.b;
    CellRoots roots;
    // Without deposition the split of this pass, else the held coefficient.
    CellSolve solve{step.h_dep, p.held.empty() ? -1.0 : p.held[step.at]};
    if (solve.f < 0.0) {
        const CellSolve split = split_step(p, c, b, coefficient_of(p, c, step.receiver));
        if (p.held.empty()) {
            solve = split;  // its top is h_dep if nothing was crossed
        } else {
            solve.f = equivalent_coefficient(split, p.h_up[c], b, n, roots);
            p.held[step.at] = solve.f;
        }
    }
    const double f = solve.f / (1.0 + step.a);  // F, or G if n != 1
    if (n == 1.0) {
        return (solve.top + f * b) / (1.0 + f);
    }
    const double z = b + roots.solve(f, n, solve.top - b);
    pass.iterations += roots.iterations;
    pass.bisected_cells += roots.bisected ? 1 : 0;
    pass.unconverged_cells += roots.converged ? 0 : 1;
    return z;
}

// The new height of river cell c by THE GRAVEL COVER, before the clamps, and its rock_cut.
double solve_gravel(const Problem& p, std::uint32_t c, const CellStep& step, Pass& pass) {
    const ErosionLaw& law = p.law;
    if (p.held[step.at] < 0.0) {
        p.held[step.at] = coefficient_of(p, c, step.receiver)(law.k_dt_sediment);
    }
    const RockTop top = top_of_rock(p, c);
    const CoveredCell cell{.f = p.held[step.at],
                           .n = law.n,
                           .a = step.a,
                           .load_m = p.q_in[c] + p.handed(c),
                           .risen_m = p.h_up[c] - step.b,
                           .top_m = step.h_dep - step.b,
                           .sediment_m = p.sediment[c],
                           .scale_m = law.gravel_scale_m,
                           .rock_ratio = law.k_dt / law.k_dt_sediment,
                           .layers = p.layers,
                           .surface_layer = top.layer,
                           .depth_m = top.depth_m};
    const CoveredHeight solved = solve_covered(cell, p.h[c] - step.b);
    law.rock_cut[c] = solved.rock_cut_m;
    pass.iterations += static_cast<std::size_t>(solved.iterations);
    pass.unconverged_cells += solved.converged ? 0 : 1;
    return step.b + solved.height_m;
}

// ONE PASS at cell c, the active cell at place `at`, with q_in as it is.
void pass_cell(const Problem& p, std::size_t at, std::uint32_t c, Pass& pass) {
    if (p.stays(c)) {
        return;
    }
    const ErosionLaw& law = p.law;
    // THE TWO MATERIALS: sediment's value minus bedrock's.
    const double g_more = law.g_sediment - law.g;
    const std::uint32_t r = p.routing.receiver.values()[c];
    const double b = p.fill.holds_level(r) ? p.fill.filled.values()[r] : p.h[r];
    const double cover = std::min(1.0, p.sediment[c] / full_cover_m);
    const double g_cell = law.g + cover * g_more;
    // With g = 0, a is 0 and h_dep is h_up, without looking up N or q_in.
    const bool deposits = g_cell > 0.0;
    const double a = deposits ? g_cell / static_cast<double>(p.upstream_cells[c]) : 0.0;
    const double h_dep =
        deposits ? p.h_up[c] + (a * (p.q_in[c] + p.handed(c))) / (1.0 + a) : p.h_up[c];
    double z = h_dep;
    if (h_dep > b) {
        const CellStep step{at, r, b, a, h_dep};
        z = p.covered ? solve_gravel(p, c, step, pass) : solve_split(p, c, step, pass);
        bool clamped = false;
        if (z < b) {
            z = b;
            clamped = true;
        }
        if (z > h_dep) {
            z = h_dep;
            clamped = true;
        }
        pass.clamped_cells += clamped ? 1 : 0;
    } else if (p.covered) {
        law.rock_cut[c] = 0.0;
    }
    const double change = std::abs(z - p.h[c]);
    pass.finite = pass.finite && std::isfinite(change);
    pass.change_m = std::max(pass.change_m, change);
    p.h[c] = z;
}

// tol of PASSES.
double pass_tolerance(std::span<const double> h_up, double rise_m, double first_change_m) {
    double largest = 0.0;
    for (const double z : h_up) {
        largest = std::max(largest, std::abs(z));
    }
    const double spacing =
        std::nextafter(largest, std::numeric_limits<double>::infinity()) - largest;
    const double reference = std::max(rise_m, first_change_m);
    return std::max(deposition_tolerance * reference, deposition_floor_spacings * spacing);
}

// PASSES, from the heights as they are.
void run_passes(const Problem& p, const detail::RiverStack& rivers, ErosionReport& report) {
    const bool deposits = p.law.deposits();
    double tolerance_m = 0.0;
    std::vector<Pass> of_part(rivers.parts());
    if (deposits) {
        detail::start_flux(p.lakes, p.q_in);
    }
    for (int number = 1; number <= max_deposition_passes; ++number) {
        if (deposits) {
            std::ranges::fill(p.lakes.pending, 0.0);
            rivers.downstream([&p](std::size_t, std::size_t, std::uint32_t c) {
                pass_flux_on(p, c, [](double, double) {});
            });
        }
        std::ranges::fill(of_part, Pass{});
        rivers.upstream([&](std::size_t part, std::size_t at, std::uint32_t c) {
            pass_cell(p, at, c, of_part[part]);
            p.q_in[c] = 0.0;  // for the next FLUX, which starts from 0
        });
        Pass pass;
        for (const Pass& one : of_part) {
            pass.join(one);
        }
        report.passes = number;
        report.clamped_cells = pass.clamped_cells;
        report.bisected_cells = pass.bisected_cells;
        report.unconverged_cells = pass.unconverged_cells;
        report.iterations += pass.iterations;
        if (!deposits) {
            return;
        }
        if (!pass.finite) {
            throw std::runtime_error("erosion with deposition gave a height that is not finite");
        }
        if (number == 1) {
            tolerance_m = pass_tolerance(p.h_up, p.law.rise_m, pass.change_m);
        }
        if (pass.change_m <= tolerance_m) {
            return;
        }
    }
    throw std::runtime_error("erosion with deposition did not converge in " +
                             std::to_string(max_deposition_passes) +
                             " passes (g or the time step is too large)");
}

// What the final heights say: the flux that leaves, the volumes and ROUNDING. The cells
// that are not active add 0 to each.
void account(const Problem& p, const detail::RiverStack& rivers, ErosionReport& report) {
    // ROUNDING's terms of the walk: one an active cell, and one an exit before it.
    std::vector<double> of_cell(rivers.cells().size(), 0.0);
    std::vector<double> of_exit(p.lakes.exit.size(), 0.0);
    struct alignas(64) Lowest {
        double flux_m = 0.0;
    };
    std::vector<Lowest> lowest(rivers.parts());
    detail::start_flux(p.lakes, p.q_in);
    const auto receiver = p.routing.receiver.values();
    const bool lakey = !p.lakes.empty();
    rivers.downstream([&](std::size_t part, std::size_t at, std::uint32_t c) {
        bool exit = lakey && p.lakes.is_exit(c);
        pass_flux_on(p, c, [&](double out, double sum) {
            // Nothing is rounded where 0 is passed on.
            const double term = out == 0.0 ? 0.0 : half_spacing(out) + half_spacing(sum);
            (exit ? of_exit[p.lakes.group_of_exit(c)] : of_cell[at]) = term;
            exit = false;  // an exit passes on what its lake left first
            lowest[part].flux_m = std::min(lowest[part].flux_m, out);
        });
    });
    double rounding_m = 0.0;  // a bound, so a plain sum is enough, in the order of one walk
    for (std::size_t at = of_cell.size(); at-- > 0;) {
        const std::uint32_t c = rivers.cells()[at];
        if (lakey && p.lakes.is_exit(c)) {
            rounding_m += of_exit[p.lakes.group_of_exit(c)];
        }
        rounding_m += of_cell[at];
    }
    for (const Lowest& one : lowest) {
        report.lowest_flux_m = std::min(report.lowest_flux_m, one.flux_m);
    }
    CompensatedSum delivered_m;
    CompensatedSum eroded_m;
    CompensatedSum deposited_m;
    for (std::size_t c = 0; c < p.h.size(); ++c) {
        if (!rivers.is_active(c)) {
            continue;
        }
        if (receiver[c] == c) {
            delivered_m.add(p.q_in[c]);
        }
        const double erosion_m = p.h_up[c] - p.h[c];
        if (erosion_m > 0.0) {
            eroded_m.add(erosion_m);
            ++report.eroded_cells;
        } else if (erosion_m < 0.0) {
            deposited_m.add(-erosion_m);
            ++report.deposited_cells;
        }
        if (erosion_m != 0.0) {
            rounding_m += half_spacing(erosion_m);
        }
        if (p.handed(c) != 0.0) {
            rounding_m += half_spacing(erosion_m + p.handed(c));
        }
    }
    const double dx2 = p.dx * p.dx;
    report.delivered_m3 = delivered_m.value() * dx2;
    report.eroded_m3 = eroded_m.value() * dx2;
    report.deposited_m3 = deposited_m.value() * dx2;
    report.rounding_m3 = rounding_m * dx2;
}

// INFLOW of lakes.hpp, from the flux of the final heights, which account left in q_in. Not
// by the routing's donors: the water the app hands to a step has none (map_data.hpp).
void find_lake_inflow(const Problem& p) {
    LakeGroups& lakes = p.lakes;
    const auto receiver = p.routing.receiver.values();
    const int nx = static_cast<int>(p.width);
    const int ny = static_cast<int>(p.h.size() / p.width);
    for (std::size_t k = 0; k < lakes.inflow.size(); ++k) {
        const std::uint32_t c = lakes.cells[k];
        double v = 0.0;
        detail::for_neighbours(c, nx, ny, [&](std::uint32_t d) {
            if (receiver[d] == c && !lakes.is_lake(d)) {
                v += p.q_in[d] + p.source(d);
            }
        });
        lakes.inflow[k] = v;
    }
}

// Whether the law is that of A STEP WITH COVER. Throws std::invalid_argument for a scale
// out of range, or a cover without what it needs.
bool check_gravel(const ErosionLaw& law, std::size_t cells) {
    if (!(law.gravel_scale_m >= 0.0 && law.gravel_scale_m <= max_gravel_scale_m)) {
        static_assert(max_gravel_scale_m == 100.0, "the message states it");
        throw std::invalid_argument("erosion: the gravel scale must be between 0 and 100");
    }
    if (law.gravel_scale_m < min_gravel_scale_m) {
        return false;
    }
    if (law.handed.empty() || !law.deposits()) {
        throw std::invalid_argument("erosion: a gravel cover needs handed rock and g above 0");
    }
    if (!(law.k_dt_sediment > 0.0) || law.rock_cut.size() != cells) {
        throw std::invalid_argument(
            "erosion: a gravel cover needs sediment's k_dt above 0 and one rock cut per cell");
    }
    return true;
}

}  // namespace

ErosionReport erode_and_deposit(Field2D<double>& surface, const Field2D<double>& after_uplift,
                                const Field2D<double>& sediment, const DepressionFill& fill,
                                const FlowRouting& routing,
                                const Field2D<double>& area_m2,
                                const Field2D<std::uint32_t>& upstream_cells,
                                const ErosionLaw& law, std::vector<double>& q_in,
                                LakeGroups& lakes,
                                std::span<const std::uint8_t> river_cells) {
    const auto same_grid = [&surface](const auto& field) {
        return field.nx() == surface.nx() && field.ny() == surface.ny();
    };
    if (!(same_grid(after_uplift) && same_grid(sediment) && same_grid(fill.filled) &&
          same_grid(fill.lake_depth) && same_grid(fill.base_level) &&
          same_grid(routing.receiver) && same_grid(area_m2) && same_grid(upstream_cells) &&
          routing.stack.size() == surface.size())) {
        throw std::invalid_argument("erosion: the layers are on different grids");
    }
    for (const double k_dt : {law.k_dt, law.k_dt_sediment}) {
        if (!(std::isfinite(k_dt) && k_dt >= 0.0)) {
            throw std::invalid_argument("erosion: k_dt must be finite and at least 0");
        }
    }
    const Geology* layers =
        law.geology && !law.geology->uniform() ? law.geology : nullptr;
    if (layers) {
        check_geology(*layers, surface);
        if (law.bedrock.size() != surface.size()) {
            throw std::invalid_argument("erosion: the bedrock is on a different grid");
        }
    }
    if (!(law.m >= 0.0 && law.m <= 2.0)) {
        throw std::invalid_argument("erosion: m must be between 0 and 2");
    }
    if (!(law.n >= 0.5 && law.n <= 4.0)) {
        throw std::invalid_argument("erosion: n must be between 0.5 and 4");
    }
    for (const double g : {law.g, law.g_sediment}) {
        if (!(g >= 0.0 && g <= max_deposition_g)) {
            static_assert(max_deposition_g == 10.0, "the message states it");
            throw std::invalid_argument("erosion: g must be between 0 and 10");
        }
    }
    if (!(std::isfinite(law.rise_m) && law.rise_m >= 0.0)) {
        throw std::invalid_argument("erosion: the rise must be finite and at least 0");
    }

    if (!(lakes.empty() || lakes.slot.size() == surface.size())) {
        throw std::invalid_argument("erosion: the lakes are on a different grid");
    }
    if (lakes.has_fans() && lakes.inflow.size() != lakes.cells.size()) {
        throw std::invalid_argument("erosion: the inflow needs one value per lake cell");
    }
    if (!(river_cells.empty() || river_cells.size() == surface.size())) {
        throw std::invalid_argument("erosion: the river cells are on a different grid");
    }
    if (!law.handed.empty() &&
        (law.handed.size() != surface.size() || river_cells.empty())) {
        throw std::invalid_argument(
            "erosion: handed rock needs river cells and one value per cell");
    }
    const bool covered = check_gravel(law, surface.size());
    q_in.resize(surface.size());
    Problem problem{fill,
                    routing,
                    area_m2.values(),
                    upstream_cells.values(),
                    after_uplift.values(),
                    sediment.values(),
                    surface.values(),
                    q_in,
                    lakes,
                    static_cast<std::uint32_t>(surface.nx()),
                    surface.dx(),
                    law,
                    layers,
                    river_cells,
                    covered,
                    {}};
    std::vector<std::uint8_t> named(surface.size());
    parallel_for(surface.size(), cells_per_task, [&](std::size_t begin, std::size_t end) {
        for (std::size_t c = begin; c < end; ++c) {
            const bool stays = problem.stays(c);
            named[c] = !stays || problem.handed(c) != 0.0 ? 1 : 0;
        }
    });
    const detail::RiverStack rivers(routing, std::move(named));
    // Allocated before surface changes.
    std::vector<double> held(law.deposits() ? rivers.cells().size() : 0, -1.0);
    problem.held = held;
    parallel_for(surface.size(), cells_per_task, [&](std::size_t begin, std::size_t end) {
        for (std::size_t c = begin; c < end; ++c) {
            if (problem.stays(c)) {
                problem.h[c] = problem.h_up[c];
            }
        }
    });
    std::ranges::fill(lakes.river, 0.0);  // an exit that is not active takes nothing
    ErosionReport report;
    run_passes(problem, rivers, report);
    problem.held = {};
    held = std::vector<double>();  // only the passes read it, and account needs room
    account(problem, rivers, report);
    if (lakes.has_fans()) {
        find_lake_inflow(problem);
    }
    return report;
}

}  // namespace lm
