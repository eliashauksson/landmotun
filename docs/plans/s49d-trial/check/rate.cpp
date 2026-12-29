// How far apart a flight ends at other frame rates: a loop, a roll, a banked turn, a push, 40 s. Against 1/3840 s steps.
#include <cstdio>
#include <vector>
#include "core/flight.hpp"
using namespace lm;
int main() {
    trial_tilts = true; trial_stalls = true;
    const auto none = [](WorldPoint) { return std::optional<double>{}; };
    const auto keys = [](double t) { t += 1e-9; return HeldKeys{.left = t > 26 && t < 26.5, .right = t > 16 && t < 21, .down = t > 34 && t < 35, .up = (t > 1 && t < 14) || (t > 28 && t < 30), .more = t < 1}; };
    const auto run = [&](int fps) { Flight f = start_flight({0, 0, 2000}, 0.0); std::vector<Flight> at; for (int k = 0; k < 40 * fps; ++k) { fly(f, keys(double(k) / fps), 1.0 / fps, none); if ((k + 1) % (10 * fps) == 0) at.push_back(f); } return at; };
    const auto exact = run(3840);
    for (const Flight& f : exact) printf("exact: %.3f %.3f %.3f speed %.4f bank %.3f climb %.3f\n", f.at.x, f.at.y, f.at.z, f.speed_m_s, f.bank_rad / radians_per_degree, f.climb_rad / radians_per_degree);
    for (int fps : {30, 60, 144, 240}) { const auto a = run(fps); printf("%3d a second: off by", fps); for (int k = 0; k < 4; ++k) printf(" %.3f", length(a[k].at - exact[k].at)); printf(" m after 10, 20, 30, 40 s\n"); }
}
