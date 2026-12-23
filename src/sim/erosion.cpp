#include "sim/erosion.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/config.hpp"
#include "core/ledger.hpp"
#include "sim/flux_walk.hpp"
#include "sim/neighbours.hpp"
#include "sim/walk_terms.hpp"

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

// What the passes work on. All spans have one value per cell.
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
    std::span<double> held;  // THE HELD COEFFICIENT; empty without deposition
    std::span<const std::uint8_t> river_cells;  // empty: the law acts on every dry cell

    // Whether c stays at h_up: base level, lake or hillside.
    bool stays(std::size_t c) const {
        return fill.holds_level(c) || (!river_cells.empty() && river_cells[c] == 0);
    }
    // ONE EROSION's, 0 in a step that does not carry THE LOAD.
    double handed(std::size_t c) const { return law.handed.empty() ? 0.0 : law.handed[c]; }
    // What cell c adds to the flux.
    double source(std::size_t c) const { return (h_up[c] - h[c]) + handed(c); }
};

// FLUX of the heights h into q_in, with the capture of the lakes, for one piece of the
// stack. After detail::start_flux; each is that of detail::walk_flux.
template <class Each>
void accumulate_flux(const Problem& p, std::span<const std::uint32_t> piece, Each each) {
    LakeGroups& lakes = p.lakes;
    detail::walk_flux(
        p.routing, piece, lakes, p.q_in,
        [&p](std::uint32_t c) { return p.source(c); },
        [&lakes](std::size_t g) { return lakes.capacity[g]; },
        [&lakes](std::size_t g, double taken) { lakes.river[g] = taken; }, each);
}

// What ONE PASS did.
struct Pass {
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

// THE SPLIT of cell c through THE COLUMN: top is h_up[c] if it crossed nothing.
// coefficient(k_dt) is the cell's F or G without deposition.
template <class Coefficient>
CellSolve split_step(const Problem& p, std::uint32_t c, double b, Coefficient coefficient) {
    const ErosionLaw& law = p.law;
    std::int64_t surface_layer = 0;
    double depth_m = 0.0;  // from the top of the rock to the foot of its first layer
    double thickness_m = 0.0;
    if (p.layers) {
        thickness_m = p.layers->layer_thickness_m;
        const double zr = law.bedrock[c] + p.layers->offset_m.values()[c];
        surface_layer = rock_layer(*p.layers, zr);
        depth_m = zr - static_cast<double>(surface_layer) * thickness_m;
    }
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

// ONE PASS over one piece of the stack, with q_in as it is.
Pass run_pass(const Problem& p, std::span<const std::uint32_t> piece) {
    const ErosionLaw& law = p.law;
    const bool direct = law.n == 1.0;
    // THE TWO MATERIALS: sediment's value minus bedrock's.
    const double g_more = law.g_sediment - law.g;
    const double diagonal_m = std::sqrt(2.0) * p.dx;
    const auto filled = p.fill.filled.values();
    const auto receiver = p.routing.receiver.values();
    const std::uint32_t width = p.width;

    Pass pass;
    for (const std::uint32_t c : piece) {
        if (p.stays(c)) {
            continue;
        }
        const std::uint32_t r = receiver[c];
        const double b = p.fill.holds_level(r) ? filled[r] : p.h[r];
        const double cover = std::min(1.0, p.sediment[c] / full_cover_m);
        const double g_cell = law.g + cover * g_more;
        // With g = 0, a is 0 and h_dep is h_up, without looking up N or q_in.
        const bool deposits = g_cell > 0.0;
        const double a = deposits ? g_cell / static_cast<double>(p.upstream_cells[c]) : 0.0;
        const double h_dep =
            deposits ? p.h_up[c] + (a * (p.q_in[c] + p.handed(c))) / (1.0 + a) : p.h_up[c];
        double z = h_dep;
        if (h_dep > b) {
            CellRoots roots;
            // Without deposition the split of this pass, else the held coefficient.
            CellSolve solve{h_dep, p.held.empty() ? -1.0 : p.held[c]};
            if (solve.f < 0.0) {
                const bool diagonal = c % width != r % width && c / width != r / width;
                const double d = diagonal ? diagonal_m : p.dx;
                const double area_term = std::pow(p.area[c], law.m);
                const double length_term = direct ? d : std::pow(d, law.n);
                const auto coefficient = [&](double k_dt) {
                    return (k_dt * area_term) / length_term;  // without deposition
                };
                const CellSolve split = split_step(p, c, b, coefficient);
                if (p.held.empty()) {
                    solve = split;  // its top is h_dep if nothing was crossed
                } else {
                    solve.f = equivalent_coefficient(split, p.h_up[c], b, law.n, roots);
                    p.held[c] = solve.f;
                }
            }
            const double f = solve.f / (1.0 + a);  // F, or G if n != 1
            if (direct) {
                z = (solve.top + f * b) / (1.0 + f);
            } else {
                z = b + roots.solve(f, law.n, solve.top - b);
                pass.iterations += roots.iterations;
                pass.bisected_cells += roots.bisected ? 1 : 0;
                pass.unconverged_cells += roots.converged ? 0 : 1;
            }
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
        }
        const double change = std::abs(z - p.h[c]);
        pass.finite = pass.finite && std::isfinite(change);
        pass.change_m = std::max(pass.change_m, change);
        p.h[c] = z;
    }
    return pass;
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
void run_passes(const Problem& p, ErosionReport& report) {
    const bool deposits = p.law.g > 0.0 || p.law.g_sediment > 0.0;
    double tolerance_m = 0.0;
    std::vector<Pass> of_piece(p.routing.pieces());
    for (int number = 1; number <= max_deposition_passes; ++number) {
        if (deposits) {
            detail::start_flux(p.lakes, p.q_in);
        }
        for_stack_pieces(p.routing, [&](std::size_t i, std::span<const std::uint32_t> piece) {
            if (deposits) {
                accumulate_flux(p, piece, [](double, double) {});
            }
            of_piece[i] = run_pass(p, piece);
        });
        Pass pass;
        for (const Pass& one : of_piece) {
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

// What the final heights say: the flux that leaves, the volumes and ROUNDING.
void account(const Problem& p, ErosionReport& report) {
    detail::WalkTerms terms(p.routing, p.lakes, 1, 1);  // one a call of each
    std::vector<double> lowest(p.routing.pieces());
    detail::start_flux(p.lakes, p.q_in);
    for_stack_pieces(p.routing, [&](std::size_t i, std::span<const std::uint32_t> piece) {
        detail::WalkTerms::Writer rounding(terms, i);
        double lowest_flux_m = 0.0;
        accumulate_flux(p, piece, [&](double out, double sum) {
            rounding.add(half_spacing(out) + half_spacing(sum));
            lowest_flux_m = std::min(lowest_flux_m, out);
        });
        lowest[i] = lowest_flux_m;
    });
    double rounding_m = 0.0;  // a bound, so a plain sum is enough
    terms.add_in_walk_order([&rounding_m](double term) { rounding_m += term; });
    report.lowest_flux_m = std::ranges::min(lowest);
    CompensatedSum delivered_m;
    CompensatedSum eroded_m;
    CompensatedSum deposited_m;
    const auto receiver = p.routing.receiver.values();
    for (std::size_t c = 0; c < p.h.size(); ++c) {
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
    q_in.resize(surface.size());
    // Allocated before surface changes. Negative: the cell has not been solved.
    std::vector<double> held(law.g > 0.0 || law.g_sediment > 0.0 ? surface.size() : 0, -1.0);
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
                    held,
                    river_cells};
    for (std::size_t c = 0; c < problem.h.size(); ++c) {
        if (problem.stays(c)) {
            problem.h[c] = problem.h_up[c];
        }
    }
    ErosionReport report;
    run_passes(problem, report);
    problem.held = {};
    held = std::vector<double>();  // only the passes read it, and account needs room
    account(problem, report);
    if (lakes.has_fans()) {
        find_lake_inflow(problem);
    }
    return report;
}

}  // namespace lm
