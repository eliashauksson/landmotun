#include "sim/slope_exponent.hpp"

#include <cmath>

#include "sim/erosion.hpp"

namespace lm {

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

}  // namespace lm
