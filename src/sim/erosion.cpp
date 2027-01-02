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
#include "sim/cell_loops.hpp"
#include "sim/flux_walk.hpp"
#include "sim/gravel.hpp"
#include "sim/neighbours.hpp"
#include "sim/river_stack.hpp"
#include "sim/slope_exponent.hpp"

namespace lm {

namespace {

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
    // One value per active cell (sim/river_stack.hpp): THE HELD COEFFICIENT. Empty without
    // deposition or with cover. Negative: the cell has not been solved.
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
    const auto split = [&] {
        return split_step(p, c, b, coefficient_of(p, c, step.receiver));
    };
    CellSolve solve{step.h_dep, 0.0};
    if (p.held.empty()) {
        solve = split();  // without deposition; its top is h_dep if nothing was crossed
    } else {
        double& held = p.held[step.at];
        if (held < 0.0) {
            held = equivalent_coefficient(split(), p.h_up[c], b, n, roots);
        }
        solve.f = held;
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

// A height z that a pass found over the base b, clamped to b and h_dep, in that order.
double clamp_height(double z, double b, double h_dep, Pass& pass) {
    const bool clamped = z < b || z > h_dep;
    pass.clamped_cells += clamped ? 1 : 0;
    return std::min(std::max(z, b), h_dep);
}

// Notes that a pass moved a height from `old` to z.
void note_change(double old, double z, Pass& pass) {
    const double change = std::abs(z - old);
    pass.finite = pass.finite && std::isfinite(change);
    pass.change_m = std::max(pass.change_m, change);
}

// g of cell c, by THE TWO MATERIALS.
double deposition_of(const Problem& p, std::uint32_t c) {
    const double g_more = p.law.g_sediment - p.law.g;
    const double cover = std::min(1.0, p.sediment[c] / full_cover_m);
    return p.law.g + cover * g_more;
}

// ONE PASS at cell c, the active cell at place `at`, with q_in as it is. Without cover.
void pass_cell(const Problem& p, std::size_t at, std::uint32_t c, Pass& pass) {
    if (p.stays(c)) {
        return;
    }
    const std::uint32_t r = p.routing.receiver.values()[c];
    const double b = p.fill.holds_level(r) ? p.fill.filled.values()[r] : p.h[r];
    const double g_cell = deposition_of(p, c);
    // With g = 0, a is 0 and h_dep is h_up, without looking up N or q_in.
    const bool deposits = g_cell > 0.0;
    const double a = deposits ? g_cell / static_cast<double>(p.upstream_cells[c]) : 0.0;
    const double h_dep =
        deposits ? p.h_up[c] + (a * (p.q_in[c] + p.handed(c))) / (1.0 + a) : p.h_up[c];
    double z = h_dep;
    if (h_dep > b) {
        z = clamp_height(solve_split(p, c, {at, r, b, a, h_dep}, pass), b, h_dep, pass);
    }
    note_change(p.h[c], z, pass);
    p.h[c] = z;
}

// tol of PASSES.
double pass_tolerance(std::span<const double> h_up, double rise_m, double first_change_m) {
    const double largest =
        detail::largest_of(h_up.size(), [&](std::size_t k) { return std::abs(h_up[k]); });
    const double spacing =
        std::nextafter(largest, std::numeric_limits<double>::infinity()) - largest;
    const double reference = std::max(rise_m, first_change_m);
    return std::max(deposition_tolerance * reference, deposition_floor_spacings * spacing);
}

// THE SWING: the q_in that each pass takes, by place among the active cells.
class SettledLoad {
public:
    explicit SettledLoad(std::size_t cells) : last_(cells) {}

    void next_pass() { ++pass_; }

    // For one cell, once a pass.
    double operator()(std::size_t at, double flux) {
        Last& last = last_[at];
        double load = flux;
        if (pass_ > 1) {
            const double change = flux - last.taken;
            const double before = last.change;
            if ((change > 0.0 && before < 0.0) || (change < 0.0 && before > 0.0)) {
                const double s = std::min(-(change / before), swing_limit);
                load = flux - change * (s / (1.0 + s));
            }
            last.change = change;
        }
        last.taken = load;
        return load;
    }

private:
    struct Last {
        double taken;   // p of the last pass
        double change;  // d of the pass before it, 0 after the first
    };
    int pass_ = 0;
    std::vector<Last> last_;
};

// PASSES, where one_pass() makes ONE PASS, with the FLUX before it.
template <class OnePass>
void run_passes(const Problem& p, ErosionReport& report, OnePass one_pass) {
    double tolerance_m = 0.0;
    for (int number = 1; number <= max_deposition_passes; ++number) {
        const Pass pass = one_pass();
        report.passes = number;
        report.clamped_cells = pass.clamped_cells;
        report.bisected_cells = pass.bisected_cells;
        report.unconverged_cells = pass.unconverged_cells;
        report.iterations += pass.iterations;
        if (!p.law.deposits()) {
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

Pass join_parts(std::span<const Pass> of_part) {
    Pass pass;
    for (const Pass& one : of_part) {
        pass.join(one);
    }
    return pass;
}

// Sets the cells that no pass solves. After all that a solver allocates, so that surface
// is as it was if there is no room.
void move_still_cells(const Problem& p) {
    detail::each_cell(p.h.size(), [&](std::size_t c) {
        if (p.stays(c)) {
            p.h[c] = p.h_up[c];
        }
    });
}

// The heights of a step without cover, from those in p.h.
void solve_columns(Problem& p, const detail::RiverStack& rivers, ErosionReport& report) {
    const bool deposits = p.law.deposits();
    std::vector<double> held(deposits ? rivers.cells().size() : 0, -1.0);
    p.held = held;
    if (deposits) {
        detail::start_flux(p.lakes, p.q_in);
    }
    SettledLoad settled(held.size());
    std::vector<Pass> of_part(rivers.parts());
    move_still_cells(p);
    run_passes(p, report, [&] {
        if (deposits) {
            std::ranges::fill(p.lakes.pending, 0.0);
            rivers.downstream([&p](std::size_t, std::size_t, std::uint32_t c) {
                pass_flux_on(p, c, [](double, double) {});
            });
        }
        std::ranges::fill(of_part, Pass{});
        settled.next_pass();
        rivers.upstream([&](std::size_t part, std::size_t at, std::uint32_t c) {
            if (deposits && !p.stays(c)) {
                p.q_in[c] = settled(at, p.q_in[c]);
            }
            pass_cell(p, at, c, of_part[part]);
            p.q_in[c] = 0.0;  // for the next FLUX, which starts from 0
        });
        return join_parts(of_part);
    });
    p.held = {};
}

// PASSES of A STEP WITH COVER. All that a pass reads of a cell is put side by side first,
// in the order of the active cells: a pass then goes through the memory in one direction
// instead of jumping over the map, and each task makes its cells' pass and their next flux
// while they are in the cache.
class CoveredPasses {
public:
    CoveredPasses(const Problem& p, const detail::RiverStack& rivers)
        : p_(p), rivers_(rivers), law_(p.law), cells_(rivers.cells().size()),
          h_(cells_.size()), q_(cells_.size(), 0.0), rock_cut_(cells_.size(), 0.0),
          settled_(cells_.size()), of_part_(rivers.parts()) {
        pack();
        start_flux();
        rivers_.downstream(
            [&](std::size_t, std::size_t at, std::uint32_t) { pass_on(at); });
    }

    // ONE PASS with the flux that is there, and the FLUX of the heights it finds.
    Pass one_pass() {
        std::ranges::fill(of_part_, Pass{});
        settled_.next_pass();
        start_flux();
        rivers_.up_and_down(
            [&](std::size_t part, std::size_t at) {
                const double q_in = std::exchange(q_[at], 0.0);
                if (!cells_[at].stays) {
                    solve(at, settled_(at, q_in), of_part_[part]);
                }
            },
            [&](std::size_t, std::size_t at) { pass_on(at); });
        return join_parts(of_part_);
    }

    // Writes the heights and the rock cut to the map.
    void unpack() const {
        detail::each_cell(cells_.size(), [&](std::size_t at) {
            if (!cells_[at].stays) {
                const std::uint32_t c = rivers_.cells()[at];
                p_.h[c] = h_[at];
                law_.rock_cut[c] = rock_cut_[at];
            }
        });
    }

private:
    struct Cell {
        double h_up;
        double handed;
        double level;       // b where that is fixed
        double a;
        double f;           // THE GRAVEL COVER's F
        double sediment;
        double depth;       // from the top of the rock to its layer's foot
        CoveredBed bed;
        std::int64_t layer;
        std::uint32_t receiver;  // its place among the active cells
        bool stays;
        bool on_level;      // the receiver's water surface is b
        bool root;
        bool exit;          // of a lake
        bool leaves_lake;   // a lake cell whose receiver is its exit
    };

    void start_flux() { std::ranges::fill(p_.lakes.pending, 0.0); }

    void pack() {
        const auto cells = rivers_.cells();
        const auto receiver = p_.routing.receiver.values();
        RawVector<std::uint32_t> place;
        fill_values(place, p_.h.size(), std::uint32_t{0});
        detail::each_cell(cells.size(), [&](std::size_t at) {
            place[cells[at]] = static_cast<std::uint32_t>(at);
        });
        const LakeGroups& lakes = p_.lakes;
        detail::each_cell(cells.size(), [&](std::size_t at) {
            const std::uint32_t c = cells[at];
            const std::uint32_t r = receiver[c];
            Cell cell{};
            cell.h_up = p_.h_up[c];
            cell.handed = p_.handed(c);
            cell.receiver = place[r];
            cell.stays = p_.stays(c);
            cell.root = r == c;
            cell.exit = !lakes.empty() && lakes.is_exit(c);
            cell.leaves_lake = !lakes.empty() && lakes.is_lake(c) && !lakes.is_lake(r);
            if (!cell.stays) {
                cell.on_level = p_.fill.holds_level(r);
                cell.level = cell.on_level ? p_.fill.filled.values()[r] : 0.0;
                const double g_cell = deposition_of(p_, c);
                cell.a = g_cell > 0.0 ? g_cell / static_cast<double>(p_.upstream_cells[c]) : 0.0;
                cell.f = coefficient_of(p_, c, r)(law_.k_dt_sediment);
                cell.sediment = p_.sediment[c];
                const RockTop top = top_of_rock(p_, c);
                cell.layer = top.layer;
                cell.depth = top.depth_m;
                cell.bed = bed_of(covered_cell(cell, 0.0, 0.0, 0.0));
            }
            cells_[at] = cell;
            h_[at] = cell.stays ? cell.h_up : p_.h[c];
        });
    }

    CoveredCell covered_cell(const Cell& cell, double load_m, double b, double h_dep) const {
        return {.f = cell.f,
                .n = law_.n,
                .a = cell.a,
                .load_m = load_m,
                .risen_m = cell.h_up - b,
                .top_m = h_dep - b,
                .sediment_m = cell.sediment,
                .scale_m = law_.gravel_scale_m,
                .rock_ratio = law_.k_dt / law_.k_dt_sediment,
                .layers = p_.layers,
                .surface_layer = cell.layer,
                .depth_m = cell.depth};
    }

    // ONE PASS at a river cell.
    void solve(std::size_t at, double q_in, Pass& pass) {
        const Cell& cell = cells_[at];
        const double b = cell.on_level ? cell.level : h_[cell.receiver];
        const double load_m = q_in + cell.handed;
        const double h_dep =
            cell.a > 0.0 ? cell.h_up + (cell.a * load_m) / (1.0 + cell.a) : cell.h_up;
        double z = h_dep;
        rock_cut_[at] = 0.0;
        if (h_dep > b) {
            const CoveredHeight solved =
                solve_covered(covered_cell(cell, load_m, b, h_dep), cell.bed, h_[at] - b);
            rock_cut_[at] = solved.rock_cut_m;
            pass.iterations += static_cast<std::size_t>(solved.iterations);
            pass.unconverged_cells += solved.converged ? 0 : 1;
            z = clamp_height(b + solved.height_m, b, h_dep, pass);
        }
        note_change(h_[at], z, pass);
        h_[at] = z;
    }

    // FLUX at one cell: detail::pass_flux_on with the values by place, and without what
    // only the account needs.
    void pass_on(std::size_t at) {
        const Cell& cell = cells_[at];
        LakeGroups& lakes = p_.lakes;
        if (cell.exit) {
            const std::size_t g = lakes.group_of_exit(rivers_.cells()[at]);
            const double pending = lakes.pending[g];
            q_[at] += pending - std::min(std::max(pending, 0.0), lakes.capacity[g]);
        }
        if (cell.root) {
            return;
        }
        const double out = q_[at] + ((cell.h_up - h_[at]) + cell.handed);
        if (cell.leaves_lake) {
            lakes.pending[static_cast<std::size_t>(lakes.slot[rivers_.cells()[at]])] += out;
        } else {
            q_[cell.receiver] += out;
        }
    }

    const Problem& p_;
    const detail::RiverStack& rivers_;
    const ErosionLaw& law_;
    // By place among the active cells:
    std::vector<Cell> cells_;
    std::vector<double> h_;
    std::vector<double> q_;  // the flux that arrives
    std::vector<double> rock_cut_;
    SettledLoad settled_;
    std::vector<Pass> of_part_;
};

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
    const auto [delivered_m, eroded_m, deposited_m, more_rounding_m, eroded_cells,
                deposited_cells] =
        detail::sum_cells<6>(rivers.cells().size(), [&](std::size_t at, auto& sum) {
            const std::uint32_t c = rivers.cells()[at];
            if (receiver[c] == c) {
                sum[0].add(p.q_in[c]);
            }
            const double erosion_m = p.h_up[c] - p.h[c];
            if (erosion_m > 0.0) {
                sum[1].add(erosion_m);
                sum[4].add(1.0);
            } else if (erosion_m < 0.0) {
                sum[2].add(-erosion_m);
                sum[5].add(1.0);
            }
            if (erosion_m != 0.0) {
                sum[3].add(half_spacing(erosion_m));
            }
            if (p.handed(c) != 0.0) {
                sum[3].add(half_spacing(erosion_m + p.handed(c)));
            }
        });
    rounding_m += more_rounding_m;
    report.eroded_cells += static_cast<std::size_t>(eroded_cells);
    report.deposited_cells += static_cast<std::size_t>(deposited_cells);
    const double dx2 = p.dx * p.dx;
    report.delivered_m3 = delivered_m * dx2;
    report.eroded_m3 = eroded_m * dx2;
    report.deposited_m3 = deposited_m * dx2;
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

// The law's rock layers, or null for uniform rock.
const Geology* layers_of(const ErosionLaw& law) {
    return law.geology && !law.geology->uniform() ? law.geology : nullptr;
}

// Throws std::invalid_argument for a law out of range or a layer on another grid. The
// cover's own are check_gravel's.
void check_inputs(const Field2D<double>& surface, const Field2D<double>& after_uplift,
                  const Field2D<double>& sediment, const DepressionFill& fill,
                  const FlowRouting& routing, const Field2D<double>& area_m2,
                  const Field2D<std::uint32_t>& upstream_cells, const ErosionLaw& law,
                  const LakeGroups& lakes, std::span<const std::uint8_t> river_cells) {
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
    if (const Geology* layers = layers_of(law)) {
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
}

}  // namespace

ErosionReport erode_and_deposit(Field2D<double>& surface, const Field2D<double>& after_uplift,
                                const Field2D<double>& sediment, const DepressionFill& fill,
                                const FlowRouting& routing,
                                const Field2D<double>& area_m2,
                                const Field2D<std::uint32_t>& upstream_cells,
                                const ErosionLaw& law, RawVector<double>& q_in,
                                LakeGroups& lakes,
                                std::span<const std::uint8_t> river_cells) {
    check_inputs(surface, after_uplift, sediment, fill, routing, area_m2, upstream_cells, law,
                 lakes, river_cells);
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
                    layers_of(law),
                    river_cells,
                    {}};
    RawVector<std::uint8_t> named(surface.size());
    parallel_for(surface.size(), cells_per_task, [&](std::size_t begin, std::size_t end) {
        for (std::size_t c = begin; c < end; ++c) {
            const bool stays = problem.stays(c);
            named[c] = !stays || problem.handed(c) != 0.0 ? 1 : 0;
        }
    });
    const detail::RiverStack rivers(routing, std::move(named));
    std::ranges::fill(lakes.river, 0.0);  // an exit that is not active takes nothing
    ErosionReport report;
    if (covered) {
        CoveredPasses passes(problem, rivers);
        move_still_cells(problem);
        run_passes(problem, report, [&] { return passes.one_pass(); });
        passes.unpack();
    } else {
        solve_columns(problem, rivers, report);
    }
    // What only the passes read is gone by now: account needs room.
    account(problem, rivers, report);
    if (lakes.has_fans()) {
        find_lake_inflow(problem);
    }
    return report;
}

}  // namespace lm
