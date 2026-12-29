// Bank and climb without a key, after S and D (or A), over 60 s: does anything change?
#include <cstdio>
#include "core/flight.hpp"
using namespace lm;
int main() { trial_stalls = true; const double d = radians_per_degree; const auto none = [](WorldPoint) { return std::optional<double>{}; };
    for (int climb : {-1, 0, 1}) for (int side : {-1, 1}) for (double roll_s : {0.5, 1.0, 2.0}) {
        Flight f = start_flight({0, 0, 3000}, 1.0); f.motor = 1.0; const auto go = [&](HeldKeys k, double s) { for (int i = 0; i < int(s * 60 + .5); ++i) fly(f, k, 1 / 60.0, none); };
        if (climb) go({.down = climb < 0, .up = climb > 0}, .5); go({.left = side < 0, .right = side > 0}, roll_s); go({}, 1); const double b1 = f.bank_rad / d, c1 = f.climb_rad / d;
        go({}, 5); const double b6 = f.bank_rad / d, c6 = f.climb_rad / d; go({}, 55); printf("pitch %2d roll %+.1f s: bank %7.2f %7.2f %7.2f  climb %6.2f %6.2f %6.2f\n", climb, side * roll_s, b1, b6, f.bank_rad / d, c1, c6, f.climb_rad / d); } }
