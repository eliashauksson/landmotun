#include "sim/gravel.hpp"

#include <algorithm>
#include <cmath>

#include "sim/erosion.hpp"

namespace lm {

namespace {

// What gets through the cover in the step, m, and its derivative by the height.
struct Leak {
    double value = 0.0;
    double slope = 0.0;
};

// `leak` for the stream power e > 0 and the deposit, with de the slope of e.
Leak leak_through(const CoveredCell& cell, double open, double e, double de, double deposit) {
    const double scale = cell.scale_m;
    const double y = (e - deposit) / scale;
    Leak leak;
    double part = 0.0;
    double p_slope = 0.0;
    if (y > full_exponent) {
        const double t = (std::log(e / scale) + (y - std::log(y))) - cell.sediment_m / scale;
        if (t > full_exponent) {
            leak.value = scale * t;
            part = 1.0;
        } else {
            const double through = std::exp(t);
            leak.value = scale * std::log1p(through);
            part = through / (1.0 + through);
        }
        p_slope = 1.0 - 1.0 / y;
    } else {
        const double m1 = std::expm1(y);
        const double p = y == 0.0 ? 1.0 : m1 / y;
        p_slope = std::abs(y) < 1e-4 ? 0.5 + y / 12.0 : (m1 + 1.0) / m1 - 1.0 / y;
        const double t = ((e / scale) * p) * open;
        leak.value = scale * std::log1p(t);
        part = t / (1.0 + t);
    }
    leak.slope = scale * part * (de / e + p_slope * (de + cell.a) / scale);
    return leak;
}

// `cut` of what gets through, and r of the last layer reached.
struct RockCut {
    double value = 0.0;
    double ratio = 1.0;
};

RockCut cut_rock(const CoveredCell& cell, const CoveredBed& bed, double leak) {
    RockCut cut{0.0, bed.ratio};
    double left = leak;
    if (cell.layers) {
        double thickness = cell.depth_m;
        for (int j = 0; j < max_layer_bins && cut.ratio * left > thickness; ++j) {
            cut.value += thickness;
            left -= thickness / cut.ratio;
            cut.ratio =
                cell.rock_ratio * layer_k_factor(*cell.layers, cell.surface_layer - j - 1);
            thickness = cell.layers->layer_thickness_m;
        }
    }
    cut.value += cut.ratio * left;
    return cut;
}

}  // namespace

CoveredBed bed_of(const CoveredCell& cell) {
    return {std::exp(-cell.sediment_m / cell.scale_m),
            cell.layers ? cell.rock_ratio * layer_k_factor(*cell.layers, cell.surface_layer)
                        : cell.rock_ratio};
}

CoveredHeight solve_covered(const CoveredCell& cell, const CoveredBed& bed, double start_m) {
    const bool direct = cell.n == 1.0;
    double lo = 0.0;
    double hi = cell.top_m;
    double x = start_m > lo && start_m < hi ? start_m : hi;
    CoveredHeight found;
    for (int iteration = 1; iteration <= newton_max_iterations && !found.converged; ++iteration) {
        found.iterations = iteration;
        const double e = cell.f * (direct ? x : std::pow(x, cell.n));
        const double de = direct ? cell.f : cell.f * cell.n * std::pow(x, cell.n - 1.0);
        const double deposit = cell.a * (cell.load_m + (cell.risen_m - x));
        const Leak leak = e > 0.0 ? leak_through(cell, bed.open, e, de, deposit) : Leak{};
        const RockCut cut = cut_rock(cell, bed, leak.value);
        found.rock_cut_m = cut.value;
        const double f = ((x - cell.risen_m) - deposit) + ((e - leak.value) + cut.value);
        if (f == 0.0) {
            found.converged = true;
            break;
        }
        (f > 0.0 ? hi : lo) = x;
        const double slope = 1.0 + cell.a + de - (1.0 - cut.ratio) * leak.slope;
        double next = x - f / slope;
        found.converged =
            std::isfinite(slope) && std::isfinite(next) &&
            std::abs(next - x) <= gravel_tolerance * next;
        if (found.converged) {
            found.rock_cut_m = std::max(cut.value + (cut.ratio * leak.slope) * (next - x), 0.0);
        } else if (iteration > gravel_newton_iterations || !std::isfinite(slope) ||
                   !(next > lo && next < hi)) {
            next = 0.5 * (lo + hi);
        }
        x = next;
    }
    found.height_m = x;
    return found;
}

}  // namespace lm
