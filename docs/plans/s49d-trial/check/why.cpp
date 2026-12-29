#include <cstdio>
#include <vector>
#include "core/flight.hpp"
using namespace lm;
int main() {
    const auto none = [](WorldPoint) { return std::optional<double>{}; };
    for (bool stall : {true, false}) { trial_stalls = stall;
        const auto keys = [](double t) { t += 1e-9; return HeldKeys{.left = t > 26 && t < 26.5, .right = t > 16 && t < 21, .down = t > 34 && t < 35, .up = (t > 1 && t < 14) || (t > 28 && t < 30), .more = t < 1}; };
        const auto run = [&](int fps, bool print) { Flight f = start_flight({0, 0, 2000}, 0.0); std::vector<Flight> at; for (int k = 0; k < 40 * fps; ++k) { fly(f, keys(double(k) / fps), 1.0 / fps, none); if ((k + 1) % (2 * fps) == 0) at.push_back(f); } (void)print; return at; };
        const auto exact = run(3840, false);
        printf("stall %d\n", stall);
        for (int fps : {120, 130, 144, 160, 200, 240, 288, 480, 960}) { const auto a = run(fps, false); printf("%4d:", fps); for (int k : {0, 1, 2, 3, 4, 5, 6, 7, 9, 12, 14, 16, 19}) printf(" %.3f", length(a[k].at - exact[k].at)); printf("\n"); }
    }
}
