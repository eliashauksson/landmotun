#include <algorithm>
#include <cmath>
#include <cstdio>
#include "core/flight.hpp"
using namespace lm;
int main() { const double d = radians_per_degree; const auto none = [](WorldPoint) { return std::optional<double>{}; };
    Flight f = start_flight({0, 0, 3000}, 0); f.motor = 0; const double c = 80 * d; f.way = {0, std::cos(c), std::sin(c)}; f.up = cross(f.right, f.way); f.eye_way = f.way; f.eye_up = f.up; f.climb_rad = f.kept_climb_rad = c;
    double eye = 0, way = 0; const auto turn = [&](vec3 a, vec3 b) { return 60 * std::acos(std::clamp(dot(a, b), -1.0, 1.0)) / d; };
    for (int i = 0; i < 720; ++i) { const Flight was = f; fly(f, {}, 1 / 60.0, none); eye = std::max(eye, turn(was.eye_way, f.eye_way)); way = std::max(way, turn(was.way, f.way)); }
    printf("eye at most %.2f, path at most %.1f degrees a second\n", eye, way);
    Flight o = start_flight({}, 0); for (int i = 0; i < 60; ++i) fly(o, {.left = true, .right = true, .down = true, .up = true, .more = true, .less = true, .nose_left = true, .nose_right = true}, 1 / 60.0, none); printf("opposite keys 1 s: climb %.6f bank %.6f degrees slip %.6f motor %.3f\n", o.climb_rad / d, o.bank_rad / d, o.slip_rad, o.motor); }
