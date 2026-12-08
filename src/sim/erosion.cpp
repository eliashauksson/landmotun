#include "sim/erosion.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>

#include "core/config.hpp"
#include "core/ledger.hpp"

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
};

// FLUX of the heights h into q_in, with the capture of the lakes. each(out, sum)
// is called for every amount that is passed on, with that amount and the sum it
// was added to after rounding: a cell's out and its receiver's q_in, a lake's out
// and its pending, and the rest of a lake and q_in of its exit.
template <class Each>
void accumulate_flux(const Problem& p, Each each) {
    std::fill(p.q_in.begin(), p.q_in.end(), 0.0);
    LakeGroups& lakes = p.lakes;
    const bool lakey = !lakes.empty();
    if (lakey) {
        std::fill(lakes.pending.begin(), lakes.pending.end(), 0.0);
    }
    const auto receiver = p.routing.receiver.values();
    for (auto it = p.routing.stack.rbegin(); it != p.routing.stack.rend(); ++it) {
        const std::uint32_t c = *it;
        const std::uint32_t r = receiver[c];
        if (lakey && lakes.is_exit(c)) {
            // All donors of c are done: its lake donors' flux is captured.
            const std::size_t g = lakes.group_of_exit(c);
            const double pending = lakes.pending[g];
            const double taken = std::min(std::max(pending, 0.0), lakes.capacity[g]);
            lakes.river[g] = taken;
            const double rest = pending - taken;
            p.q_in[c] += rest;
            each(rest, p.q_in[c]);
        }
        if (r == c) {
            continue;
        }
        const double out = p.q_in[c] + (p.h_up[c] - p.h[c]);
        if (lakey && lakes.is_lake(c) && !lakes.is_lake(r)) {
            double& pending = lakes.pending[static_cast<std::size_t>(lakes.slot[c])];
            pending += out;
            each(out, pending);
        } else {
            p.q_in[r] += out;
            each(out, p.q_in[r]);
        }
    }
}

// What ONE PASS did.
struct Pass {
    double change_m = 0.0;  // the largest |change of h|
    bool finite = true;
    std::size_t clamped_cells = 0;
    std::size_t bisected_cells = 0;
    std::size_t unconverged_cells = 0;
    std::size_t iterations = 0;
};

// ONE PASS, with q_in as it is.
Pass run_pass(const Problem& p) {
    const ErosionLaw& law = p.law;
    const bool direct = law.n == 1.0;
    const bool layered = !law.k_factor.empty();
    // THE TWO MATERIALS: sediment's value minus bedrock's.
    const double g_more = law.g_sediment - law.g;
    const double diagonal_m = std::sqrt(2.0) * p.dx;
    const auto filled = p.fill.filled.values();
    const auto receiver = p.routing.receiver.values();
    const std::uint32_t width = p.width;

    Pass pass;
    for (const std::uint32_t c : p.routing.stack) {
        if (p.fill.holds_level(c)) {
            continue;
        }
        const std::uint32_t r = receiver[c];
        const double b = p.fill.holds_level(r) ? filled[r] : p.h[r];
        const double cover = std::min(1.0, p.sediment[c] / full_cover_m);
        const double rock_k_dt = layered ? law.k_dt * law.k_factor[c] : law.k_dt;
        const double k_dt = rock_k_dt + cover * (law.k_dt_sediment - rock_k_dt);
        const double g_cell = law.g + cover * g_more;
        // With g = 0, a is 0 and h_dep is h_up, without looking up N or q_in.
        const bool deposits = g_cell > 0.0;
        const double a = deposits ? g_cell / static_cast<double>(p.upstream_cells[c]) : 0.0;
        const double h_dep = deposits ? p.h_up[c] + (a * p.q_in[c]) / (1.0 + a) : p.h_up[c];
        double z = h_dep;
        if (h_dep > b) {
            const bool diagonal = c % width != r % width && c / width != r / width;
            const double d = diagonal ? diagonal_m : p.dx;
            if (direct) {
                const double f = ((k_dt * std::pow(p.area[c], law.m)) / d) / (1.0 + a);
                z = (h_dep + f * b) / (1.0 + f);
            } else {
                const double g =
                    ((k_dt * std::pow(p.area[c], law.m)) / std::pow(d, law.n)) / (1.0 + a);
                const Root root = solve_slope_exponent(g, law.n, h_dep - b);
                z = b + root.x;
                pass.iterations += static_cast<std::size_t>(root.iterations);
                pass.bisected_cells += root.bisected ? 1 : 0;
                pass.unconverged_cells += root.converged ? 0 : 1;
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
    for (int number = 1; number <= max_deposition_passes; ++number) {
        if (deposits) {
            accumulate_flux(p, [](double, double) {});
        }
        const Pass pass = run_pass(p);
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
    double rounding_m = 0.0;  // a bound, so a plain sum is enough
    accumulate_flux(p, [&](double out, double sum) {
        rounding_m += half_spacing(out) + half_spacing(sum);
        report.lowest_flux_m = std::min(report.lowest_flux_m, out);
    });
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
    }
    const double dx2 = p.dx * p.dx;
    report.delivered_m3 = delivered_m.value() * dx2;
    report.eroded_m3 = eroded_m.value() * dx2;
    report.deposited_m3 = deposited_m.value() * dx2;
    report.rounding_m3 = rounding_m * dx2;
}

}  // namespace

ErosionReport erode_and_deposit(Field2D<double>& surface, const Field2D<double>& after_uplift,
                                const Field2D<double>& sediment, const DepressionFill& fill,
                                const FlowRouting& routing,
                                const Field2D<double>& area_m2,
                                const Field2D<std::uint32_t>& upstream_cells,
                                const ErosionLaw& law, std::vector<double>& q_in,
                                LakeGroups& lakes) {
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
    if (!(law.k_factor.empty() || law.k_factor.size() == surface.size())) {
        throw std::invalid_argument("erosion: the k factors are on a different grid");
    }
    for (const double factor : law.k_factor) {
        if (!(factor > 0.0 && factor <= 1.0)) {  // also refuses NaN
            throw std::invalid_argument("erosion: a k factor must be above 0 and at most 1");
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
    q_in.resize(surface.size());
    const Problem problem{fill,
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
                          law};
    for (std::size_t c = 0; c < problem.h.size(); ++c) {
        if (fill.holds_level(c)) {
            problem.h[c] = problem.h_up[c];
        }
    }
    ErosionReport report;
    run_passes(problem, report);
    account(problem, report);
    return report;
}

}  // namespace lm
