#include <algorithm>
#include <cstdio>
#include "core/flight.hpp"
using namespace lm;
int main() {
    constexpr double d = radians_per_degree, F = 1.0 / 60.0;
    const auto none = [](WorldPoint) { return std::optional<double>{}; };
    for (bool stall : {true, false}) { trial_stalls = stall; printf("-- stall %s\n", stall ? "on" : "off");
        for (double motor : {0.0, 0.4, 1.0}) for (double v0 : {32.0, 40.0}) {
            Flight f = start_flight({0, 0, 1000}, 0.0); f.speed_m_s = v0; f.motor = motor;
            double top = 1000; for (int i = 1; i <= 600; ++i) { fly(f, {.up = true}, F, none); top = std::max(top, f.at.z); if (i % 150 == 0) printf("  motor %.0f%% from %.0f: S %.1f s: height %+4.0f speed %2.0f climb %4.0f angle %2.0f load %.1f\n", 100 * motor, v0, i * F, f.at.z - 1000, f.speed_m_s, f.climb_rad / d, f.alpha_rad / d, f.load); }
            const double h = f.at.z; double low = h; int level = -1; for (int i = 1; i <= 900; ++i) { fly(f, {}, F, none); low = std::min(low, f.at.z); if (level < 0 && f.speed_m_s > 35) level = i; if (i == 300) printf("    let go 5 s: height %+4.0f speed %2.0f climb %4.0f\n", f.at.z - h, f.speed_m_s, f.climb_rad / d); }
            printf("    35 m/s again after %.1f s\n", level * F); } }
}
