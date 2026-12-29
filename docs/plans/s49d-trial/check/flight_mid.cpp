#include "core/flight.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace lm {
namespace {

constexpr double g = flight_gravity_m_s2;
constexpr double weight_n = flight_mass_kg * g;
constexpr double q = 0.5 * flight_air_kg_m3 * flight_wing_m2;

// 1, 0 or -1 for two opposite keys.
int sense(bool more, bool less) { return (more ? 1 : 0) - (less ? 1 : 0); }

// Lift against the angle of attack: JSBSim's c172x (CLwbh without hysteresis); past 0.36 it goes
// over to a flat plate, and below -0.09 it is mirrored about zero lift (both without a source).
double lift_at(double alpha) {
    static constexpr double angle[] = {-0.09, 0.0,  0.09, 0.10, 0.12, 0.14, 0.16, 0.17, 0.19,
                                       0.21,  0.24, 0.26, 0.28, 0.30, 0.32, 0.34, 0.36};
    static constexpr double lift[] = {-0.22, 0.25, 0.73, 0.83, 0.92, 1.02, 1.08, 1.13, 1.19,
                                      1.25,  1.35, 1.44, 1.47, 1.43, 1.38, 1.30, 1.15};
    constexpr double no_lift = -0.048;
    if (alpha < -0.09) {
        return -std::min(lift_at(std::min(2.0 * no_lift - alpha, 0.36)), 1.1);
    }
    if (alpha > 0.36) {
        const double f = std::clamp((alpha - 0.36) / 0.2, 0.0, 1.0);
        return (1.0 - f) * 1.15 + f * 2.0 * std::sin(alpha) * std::cos(alpha);
    }
    int k = 1;
    while (angle[k] < alpha) {
        ++k;
    }
    return lift[k - 1] +
           (lift[k] - lift[k - 1]) * (alpha - angle[k - 1]) / (angle[k] - angle[k - 1]);
}

// The angle below the stall that gives this lift.
double angle_for(double lift) {
    double low = -0.25;
    double high = stall_angle_rad;
    for (int k = 0; k < 30; ++k) {
        const double middle = 0.5 * (low + high);
        (lift_at(middle) < lift ? low : high) = middle;
    }
    return low;
}

vec3 spun(vec3 v, vec3 axis, double angle) {
    return std::cos(angle) * v + std::sin(angle) * cross(axis, v) +
           ((1.0 - std::cos(angle)) * dot(axis, v)) * axis;
}

// Turns v as the shortest turn from one direction to another does.
vec3 carried(vec3 v, vec3 from, vec3 to) {
    const vec3 axis = cross(from, to);
    const double sine = length(axis);
    return sine < 1e-12 ? v : spun(v, axis / sine, std::atan2(sine, dot(from, to)));
}

vec3 square_to(vec3 v, vec3 axis) { return normalize(v - dot(v, axis) * axis); }

constexpr double pull_load = 3.5;
constexpr double push_load = -1.5;
constexpr double roll_rad_s = 75.0 * radians_per_degree;  // at cruising speed
constexpr double rudder_rad = 14.0 * radians_per_degree;

// What a moment changes, by the second. spin turns the wing's axes, about the axes of the world.
struct Rates { vec3 faster, spin; double alpha, slip, roll, motor, load; bool beyond; };

// The turn of the heading a second, counter-clockwise from above.
double turning_z(vec3 way, vec3 faster, double v, double flat) { return cross(way, faster).z / (v * flat * flat); }

Rates rates_of(const Flight& f, HeldKeys keys) {
    const double v = std::max(f.speed_m_s, 1.0);
    const double qs = q * v * v;
    const int pitch = sense(keys.up, keys.down);
    const int roll = sense(keys.right, keys.left);
    const double thrust = f.motor * std::min(flight_full_power_w / v, 3200.0);
    const double climb = std::asin(std::clamp(f.way.z, -1.0, 1.0));
    const double flat = std::max(std::cos(climb), 1e-6);
    double wanted = pitch > 0 ? pull_load : push_load;
    bool held = false;
    if (pitch == 0) {
        const double upright = std::copysign(std::max(std::abs(f.up.z), 0.03), f.up.z);
        const double back = v * (f.kept_climb_rad - climb) / g;
        const double hold = flat * (flat + back) / upright;
        wanted = std::clamp(hold, -1.0, 2.0);
        held = hold != wanted;
    }
    const double needed = (wanted * weight_n - thrust * std::sin(f.alpha_rad)) / qs;
    double alpha = angle_for(std::clamp(needed, -0.9, 1.40));
    if (trial_stalls && pitch > 0 && needed > 1.47) alpha = 0.40;
    const double lift = lift_at(f.alpha_rad);
    const double past = std::max(std::abs(f.alpha_rad) - stall_angle_rad, 0.0);
    const double drag = flight_shape_drag + flight_lift_drag * lift * lift + 0.17 * std::abs(f.slip_rad) + past;
    const vec3 nose = std::cos(f.alpha_rad) * f.way + std::sin(f.alpha_rad) * f.up;
    const vec3 force = (qs * lift) * f.up + (qs * 0.31 * f.slip_rad) * f.right - (qs * drag) * f.way + thrust * nose;
    const vec3 faster = force / flight_mass_kg - vec3{0.0, 0.0, g};
    const double wanted_roll = roll * roll_rad_s * std::clamp(v / cruise_speed_m_s, 0.25, 1.3);
    const vec3 turning = cross(f.way, faster) / v;  // how the path turns
    const double keeps_bank = roll == 0 && flat > 0.2 ? turning_z(f.way, faster, v, flat) * std::sin(climb) : 0.0;
    return {.faster = faster, .spin = turning + (f.bank_rate_rad_s + keeps_bank) * f.way,
            .alpha = (alpha - f.alpha_rad) / 0.25,
            .slip = (sense(keys.nose_right, keys.nose_left) * rudder_rad - f.slip_rad) / 0.35,
            .roll = (wanted_roll - f.bank_rate_rad_s) / rate_time_s,
            .motor = motor_per_s * sense(keys.more, keys.less),
            .load = qs * lift / weight_n, .beyond = held || std::abs(needed) > 1.40};
}

Flight moved(const Flight& f, const Rates& r, double dt) {
    Flight to = f;
    const vec3 before = f.speed_m_s * f.way;
    const vec3 after = before + dt * r.faster;
    to.at = f.at + (0.5 * dt) * (before + after);
    to.speed_m_s = std::max(length(after), 0.5);
    to.way = normalize(after);
    const double angle = dt * length(r.spin);
    if (angle > 1e-15) to.right = spun(f.right, normalize(r.spin), angle);
    to.right = square_to(to.right, to.way);
    to.up = cross(to.right, to.way);
    to.alpha_rad += dt * r.alpha; to.slip_rad += dt * r.slip; to.bank_rate_rad_s += dt * r.roll;
    to.motor = std::clamp(f.motor + dt * r.motor, 0.0, 1.0);
    return to;
}

void one_step(Flight& f, HeldKeys keys, double dt) {
    const Rates half = rates_of(moved(f, rates_of(f, keys), 0.5 * dt), keys);
    f = moved(f, half, dt);
    const double off = std::acos(std::clamp(dot(f.eye_way, f.way), -1.0, 1.0));
    const double share = off > 1e-9 ? std::min(1.0, dt * 0.5 * std::numbers::pi / off) : 1.0;
    const vec3 axis = cross(f.eye_way, f.way);
    const vec3 eye_way = length(axis) > 1e-12 ? spun(f.eye_way, normalize(axis), share * off) : f.eye_way;
    f.eye_up = square_to(carried(f.eye_up, f.eye_way, eye_way), eye_way);
    f.eye_way = eye_way;
    const vec3 aim = f.up - dot(f.up, eye_way) * eye_way;
    if (length(aim) > 0.05) {
        const vec3 to = normalize(aim);
        const double roll_off = std::atan2(dot(cross(f.eye_up, to), eye_way), dot(f.eye_up, to));
        f.eye_up = spun(f.eye_up, eye_way, std::clamp(roll_off * (1.0 - std::exp(-dt / 0.2)), -4.0 * dt, 4.0 * dt));
    }
    const double v = f.speed_m_s;
    f.load = q * v * v * lift_at(f.alpha_rad) / weight_n;
    f.climb_rad = std::asin(std::clamp(f.way.z, -1.0, 1.0));
    f.heading_rad = std::atan2(f.way.x, f.way.y);
    f.bank_rad = std::atan2(-f.right.z, f.up.z);
    if (sense(keys.up, keys.down) != 0 || std::abs(f.up.z) < 0.2 || half.beyond || std::cos(f.climb_rad) < 0.2) f.kept_climb_rad = f.climb_rad;
}

// The direction as drawn, with heights exaggerated.
vec3 drawn(vec3 way, double exaggeration) {
    return normalize(vec3{way.x, way.y, exaggeration * way.z});
}

}  // namespace

Flight start_flight(vec3 at, double heading_rad) {
    Flight f{.at = at, .heading_rad = heading_rad};
    f.way = {std::sin(heading_rad), std::cos(heading_rad), 0.0};
    f.right = {std::cos(heading_rad), -std::sin(heading_rad), 0.0};
    f.eye_way = f.way;
    f.alpha_rad = angle_for(weight_n / (q * f.speed_m_s * f.speed_m_s));
    return f;
}

bool fly(Flight& flight, HeldKeys keys, double seconds, const TrueGround& ground) {
    // Less a little, so that a whole number of steps is not rounded up to one more.
    const int steps = static_cast<int>(std::ceil(seconds / flight_step_s - 1e-9));
    for (int k = 0; k < steps; ++k) {
        one_step(flight, keys, seconds / steps);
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
            .pitch_deg = 0.0,
            .axes = drawn_attitude(flight, exaggeration)};
}

CameraBasis drawn_attitude(const Flight& f, double exaggeration) {
    const vec3 way = drawn(f.way, exaggeration);
    const vec3 right = carried(f.right, f.way, way);
    const vec3 up = carried(f.up, f.way, way);
    const vec3 nose = std::cos(f.alpha_rad) * way + std::sin(f.alpha_rad) * up;
    return {.forward = std::cos(f.slip_rad) * nose + std::sin(f.slip_rad) * right,
            .right = std::cos(f.slip_rad) * right - std::sin(f.slip_rad) * nose,
            .up = std::cos(f.alpha_rad) * up - std::sin(f.alpha_rad) * way};
}

FreeCamera chase_camera(const Flight& flight, double exaggeration) {
    FreeCamera camera{.eye = {flight.at.x, flight.at.y, exaggeration * flight.at.z}, .axes = {}};
    const vec3 forward = drawn(flight.eye_way, exaggeration);
    const vec3 up = carried(flight.eye_up, flight.eye_way, forward);
    camera.axes = CameraBasis{.forward = forward, .right = cross(forward, up), .up = up};
    camera.eye = camera.eye - eye_behind_m * forward + eye_over_line_m * up;
    return camera;
}

WorldPoint place_ahead(const Flight& flight, const MapExtent& land) {
    const vec3 low = anchor_position(land, {0, 0});
    const vec3 high = anchor_position(land, {land.nx - 1, land.ny - 1});
    return {std::clamp(flight.at.x + ahead_m * std::sin(flight.heading_rad), low.x, high.x),
            std::clamp(flight.at.y + ahead_m * std::cos(flight.heading_rad), low.y, high.y)};
}

}  // namespace lm
