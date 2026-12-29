// The solve of one river cell whose slope exponent is not 1, by SLOPE EXPONENT of
// sim/erosion.hpp, which has the definition and why it ends. Only the erosion uses it.
#pragma once

namespace lm {

// The root of x + g * x^n = x_up in (0, x_up], by SLOPE EXPONENT of erosion.hpp.
struct Root {
    double x = 0.0;
    int iterations = 0;
    bool bisected = false;
    bool converged = false;
};

Root solve_slope_exponent(double g, double n, double x_up);

}  // namespace lm
