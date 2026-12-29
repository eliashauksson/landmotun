#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include "core/flight.hpp"
using namespace lm;
constexpr double d = radians_per_degree, F = 1.0 / 60.0;
auto none = [](WorldPoint) { return std::optional<double>{}; };
struct Turned { vec3 fwd, up; double look = 0, roll = 0; };
void see(Turned& t, const Flight& f, double ex) {  // fastest turn of the picture, deg/s
    const CameraBasis b = *chase_camera(f, ex).axes;
    if (length(t.fwd) > 0) { t.look = std::max(t.look, std::acos(std::clamp(dot(t.fwd, b.forward), -1.0, 1.0)) / F / d);
        t.roll = std::max(t.roll, std::acos(std::clamp(dot(t.up, b.up), -1.0, 1.0)) / F / d); }
    t.fwd = b.forward; t.up = b.up;
}
Flight at_speed(double v) { Flight f = start_flight({0, 0, 1000}, 0.0); f.speed_m_s = v; return f; }
int main() {
    for (bool tilt : {true, false}) for (bool stall : {true, false}) { trial_tilts = tilt; trial_stalls = stall;
        printf("\n-- horizon %s, stall %s\n", tilt ? "tilts" : "level", stall ? "on" : "off");
        { Flight f = at_speed(61); for (int i = 0; i < 3600; ++i) fly(f, {}, F, none); printf("no key 60 s: height %+.1f speed %.1f bank %.2f climb %.2f\n", f.at.z - 1000, f.speed_m_s, f.bank_rad / d, f.climb_rad / d); }
        for (int side : {1, -1}) { Flight f = at_speed(61); for (int i = 0; i < 30; ++i) fly(f, {.left = side < 0, .right = side > 0}, F, none); for (int i = 0; i < 90; ++i) fly(f, {}, F, none); double b = f.bank_rad, h = f.at.z; for (int i = 0; i < 2400; ++i) fly(f, {}, F, none); printf("%s 0.5 s: bank %.1f, 40 s later %.1f, height %+.1f, speed %.1f\n", side > 0 ? "D" : "A", b / d, f.bank_rad / d, f.at.z - h, f.speed_m_s); }
        { Flight f = at_speed(61); f.motor = 1; for (int i = 0; i < 60; ++i) fly(f, {.up = true}, F, none); double c = f.climb_rad; for (int i = 0; i < 60; ++i) fly(f, {}, F, none); double c1 = f.climb_rad; for (int i = 0; i < 300; ++i) fly(f, {}, F, none); printf("S 1 s: climb %.1f, 1 s later %.1f, 6 s later %.1f, speed %.1f\n", c / d, c1 / d, f.climb_rad / d, f.speed_m_s); }
        for (double v : {50., 61., 68., 85.}) { Flight f = at_speed(v); f.motor = 1; Turned t; double round = 0, slow = v, top = 0, load = 0, time = 0; vec3 was = f.way; while (round < 360 && time < 30) { fly(f, {.up = true}, F, none); see(t, f, 2.0); time += F; round += std::atan2(dot(cross(was, f.way), f.right), dot(was, f.way)) / d; was = f.way; slow = std::min(slow, f.speed_m_s); top = std::max(top, f.at.z - 1000); load = std::max(load, f.load); }
            printf("loop from %.0f: %s %.1f s, top %.0f, slowest %.0f, load %.1f, picture turns up to %.0f, its up %.0f deg/s\n", v, round >= 360 ? "round" : "NOT ROUND", time, top, slow, load, t.look, t.roll); }
        { Flight f = at_speed(61); Turned t; double round = 0, time = 0; while (round < 360 && time < 30) { fly(f, {.right = true}, F, none); see(t, f, 2.0); round += f.bank_rate_rad_s * F / d; time += F; } printf("roll: %.1f s, height %+.0f, climb %.0f, picture turns up to %.0f, its up %.0f deg/s", time, f.at.z - 1000, f.climb_rad / d, t.look, t.roll); for (int i = 0; i < 300; ++i) fly(f, {}, F, none); printf("; 5 s later bank %.0f climb %.0f speed %.0f\n", f.bank_rad / d, f.climb_rad / d, f.speed_m_s); }
        { Flight f = at_speed(61); f.motor = 0; double a = 0, slow = 99; for (int i = 0; i < 1500; ++i) { fly(f, {.up = true}, F, none); a = std::max(a, f.alpha_rad); slow = std::min(slow, f.speed_m_s); } double h = f.at.z; for (int i = 0; i < 600; ++i) fly(f, {}, F, none); printf("motor off, S 25 s: angle %.0f, slowest %.0f; 10 s without keys: height %+.0f speed %.0f climb %.0f\n", a / d, slow, f.at.z - h, f.speed_m_s, f.climb_rad / d); }
        { Flight f = at_speed(61); for (int i = 0; i < 120; ++i) fly(f, {.nose_right = true}, F, none); double s = f.slip_rad; for (int i = 0; i < 180; ++i) fly(f, {}, F, none); printf("rudder 2 s: nose %.0f beside the path; after 3 s %.1f, bank %.1f, heading %.0f\n", s / d, f.slip_rad / d, f.bank_rad / d, f.heading_rad / d); }
        { std::mt19937 r(1); double lo = 0, hi = 0, slow = 99, fast = 0; Turned most; bool ok = true; for (int n = 0; n < 60; ++n) { Flight f = at_speed(61); HeldKeys k; Turned t; for (int i = 0; i < 3600; ++i) { if (i % 30 == 0 && r() % 3 == 0) { int a = r() % 3, b = r() % 3, c = r() % 3, m = r() % 5; k = {.left = a == 1, .right = a == 2, .down = b == 1, .up = b == 2, .more = c == 1, .less = c == 2, .nose_left = m == 1, .nose_right = m == 2}; } fly(f, k, F, none); see(t, f, 2.0); lo = std::min(lo, f.load); hi = std::max(hi, f.load); slow = std::min(slow, f.speed_m_s); fast = std::max(fast, f.speed_m_s); ok &= std::isfinite(f.at.z); } most.look = std::max(most.look, t.look); most.roll = std::max(most.roll, t.roll); }
            printf("60 random pilots: load %.1f to %.1f, speed %.0f to %.0f, picture turns up to %.0f, its up %.0f deg/s, finite %d\n", lo, hi, slow, fast, most.look, most.roll, ok); }
    }
    trial_tilts = trial_stalls = true; vec3 at[3]; int n = 0;
    for (int fps : {30, 60, 144}) { Flight f = at_speed(61); f.motor = 1; for (int i = 0; i < 40 * fps; ++i) { double t = double(i) / fps + 1e-9; fly(f, {.right = t >= 14 && t < 19, .up = t >= 1 && t < 13}, 1.0 / fps, none); } at[n++] = f.at; }
    printf("\nloop and roll, 40 s: 30 and 144 frames a second end %.2f and %.2f m from 60\n", length(at[0] - at[1]), length(at[2] - at[1]));
}
