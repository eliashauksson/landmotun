// After a steep bank of 8 s without a pitch key the wings are levelled with A alone: does the plane pull up by itself?
#include <algorithm>
#include <cstdio>
#include "core/flight.hpp"
using namespace lm;
int main() { const double d = radians_per_degree; const auto none = [](WorldPoint) { return std::optional<double>{}; };
    for (double roll_s : {0.5, 0.7, 0.8, 0.95, 1.05}) { Flight f = start_flight({0, 0, 3000}, 0); double most = 0; const auto go = [&](HeldKeys k, double s) { for (int i = 0; i < int(s * 60 + .5); ++i) { fly(f, k, 1 / 60.0, none); most = std::max(most, f.load); } };
        go({.right = true}, roll_s); go({}, 8); const double b = f.bank_rad / d, c = f.climb_rad / d; while (f.bank_rad > 11.5 * d) go({.left = true}, 1 / 60.0); most = 0; go({}, 1); const double c1 = f.climb_rad / d; go({}, 10); printf("bank %5.1f: climb %6.1f; levelled: 1 s later %6.1f, 11 s later %6.1f, bank %.1f, most load %.2f\n", b, c, c1, f.climb_rad / d, f.bank_rad / d, most); } }
