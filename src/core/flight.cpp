#include "core/flight.hpp"

#include <algorithm>
#include <cmath>

namespace lm {
namespace {

constexpr double g = flight_gravity_m_s2;
constexpr double weight_n = flight_mass_kg * g;
constexpr double q = 0.5 * flight_air_kg_m3 * flight_wing_m2;
constexpr double shape_drag = q * flight_shape_drag;                     // D0
constexpr double lift_drag = flight_lift_drag * weight_n * weight_n / q;  // D1

// 1, 0 or -1 for two opposite keys.
int sense(bool more, bool less) { return (more ? 1 : 0) - (less ? 1 : 0); }

// The rate that THE KEYS want for a value between two limits, most being the fastest.
double wanted_rate(int side, double most, double value, double lowest, double highest) {
    const double held = std::min(std::max(side * most, (lowest - value) / limit_time_s),
                                 (highest - value) / limit_time_s);
    return std::clamp(held, -most, most);
}

// Moves a rate towards the wanted one, and the value by the mean of the old and the new rate.
void follow_rate(double& value, double& rate, double wanted, double seconds) {
    const double before = rate;
    rate += seconds * (wanted - rate) / rate_time_s;
    value += seconds * 0.5 * (before + rate);
}

// THE KEYS, for one step.
void steer(Flight& flight, HeldKeys keys, double seconds) {
    const double v = flight.speed_m_s;
    const double carried = carrying_speed_m_s / v;
    const double most_bank =
        std::min(most_bank_rad, std::acos(std::min(carried * carried, 1.0)));
    const double top_climb =
        std::min(highest_climb_rad, (v - least_climb_speed_m_s) * climb_by_speed);
    const double climb_speed = std::min(key_climb_rad_s, pull_g * g / v);
    follow_rate(flight.bank_rad, flight.bank_rate_rad_s,
                wanted_rate(sense(keys.right, keys.left), key_bank_rad_s, flight.bank_rad,
                            -most_bank, most_bank),
                seconds);
    follow_rate(flight.climb_rad, flight.climb_rate_rad_s,
                wanted_rate(sense(keys.up, keys.down), climb_speed, flight.climb_rad,
                            lowest_climb_rad, top_climb),
                seconds);
    flight.motor = std::clamp(
        flight.motor + seconds * motor_per_s * sense(keys.more, keys.less), 0.0, 1.0);
}

// THE FLIGHT, for one step with this bank and climb.
void move_on(Flight& flight, double bank_rad, double climb_rad, double seconds) {
    const double v = flight.speed_m_s;
    const double load = 1.0 / std::cos(bank_rad);
    const double drag_n = shape_drag * v * v + lift_drag * load * load / (v * v);
    const double faster = flight.motor * flight_full_power_w / (flight_mass_kg * v) -
                          drag_n / flight_mass_kg - g * std::sin(climb_rad);
    const double turned = seconds * g * std::tan(bank_rad) / v;
    const double way = seconds * (v + 0.5 * seconds * faster);
    const double heading = flight.heading_rad + 0.5 * turned;
    const double along_ground = way * std::cos(climb_rad);
    flight.at = flight.at + vec3{along_ground * std::sin(heading),
                                 along_ground * std::cos(heading),
                                 way * std::sin(climb_rad)};
    flight.speed_m_s = v + seconds * faster;
    flight.heading_rad += turned;
}

}  // namespace

Flight start_flight(vec3 at, double heading_rad) {
    return {.at = at, .heading_rad = heading_rad};
}

bool fly(Flight& flight, HeldKeys keys, double seconds, const TrueGround& ground) {
    // Less a little, so that a whole number of steps is not rounded up to one more.
    const int steps = static_cast<int>(std::ceil(seconds / flight_step_s - 1e-9));
    for (int k = 0; k < steps; ++k) {
        const Flight before = flight;
        steer(flight, keys, seconds / steps);
        move_on(flight, 0.5 * (before.bank_rad + flight.bank_rad),
                0.5 * (before.climb_rad + flight.climb_rad), seconds / steps);
        const std::optional<double> level = ground({flight.at.x, flight.at.y});
        if (level && flight.at.z < *level + crash_height_m) {
            return true;
        }
    }
    return false;
}

FreeCamera line_of_flight(const Flight& flight, double exaggeration) {
    return {.eye = {flight.at.x, flight.at.y, exaggeration * flight.at.z},
            .heading_deg = flight.heading_rad / radians_per_degree,
            .pitch_deg =
                std::atan(exaggeration * std::tan(flight.climb_rad)) / radians_per_degree};
}

FreeCamera chase_camera(const Flight& flight, double exaggeration) {
    FreeCamera camera = line_of_flight(flight, exaggeration);
    const CameraBasis axes = EyeView(camera).basis;
    camera.eye = camera.eye - eye_behind_m * axes.forward + eye_over_line_m * axes.up;
    return camera;
}

WorldPoint place_ahead(const Flight& flight, const MapExtent& land) {
    const auto held = [&land](double at, double origin, int n) {
        return std::clamp(at, origin + 0.5 * land.dx, origin + (n - 0.5) * land.dx);
    };
    return {held(flight.at.x + ahead_m * std::sin(flight.heading_rad), land.origin_x, land.nx),
            held(flight.at.y + ahead_m * std::cos(flight.heading_rad), land.origin_y, land.ny)};
}

}  // namespace lm
