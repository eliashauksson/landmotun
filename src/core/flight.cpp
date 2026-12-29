#include "core/flight.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace lm {
namespace {

constexpr double g = flight_gravity_m_s2;

struct LiftPoint {
    double angle, lift;
};
constexpr std::array<LiftPoint, 17> lift_points = {
    {{-0.09, -0.22}, {0.0, 0.25},  {0.09, 0.73}, {0.10, 0.83}, {0.12, 0.92}, {0.14, 1.02},
     {0.16, 1.08},   {0.17, 1.13}, {0.19, 1.19}, {0.21, 1.25}, {0.24, 1.35}, {0.26, 1.44},
     {0.28, 1.47},   {0.30, 1.43}, {0.32, 1.38}, {0.34, 1.30}, {0.36, 1.15}}};
// Below the points the angles are mirrored about half of this, some 0.048 rad below 0.
constexpr double mirror_sum = -0.096;
constexpr double most_mirrored_lift = 1.1;
constexpr double to_plate_rad = 0.2;  // over which the lift goes over to a flat plate's

double weight_n(const PlaneKind& kind) { return kind.mass_kg * g; }

// Times v^2: qS.
double press(const PlaneKind& kind) { return 0.5 * flight_air_kg_m3 * kind.wing_m2; }

// 1, 0 or -1 for two opposite keys.
int sense(bool more, bool less) { return (more ? 1 : 0) - (less ? 1 : 0); }

double between(double x, double x0, double y0, double x1, double y1) {
    return y0 + (y1 - y0) * (x - x0) / (x1 - x0);
}

// The angle below the stall whose lift_at is this, from least_wanted_lift to most_wanted_lift.
double angle_for(double lift) {
    if (lift < lift_points.front().lift) {
        return mirror_sum - angle_for(-lift);
    }
    std::size_t k = 1;
    while (lift_points[k].lift < lift) {
        ++k;
    }
    return between(lift, lift_points[k - 1].lift, lift_points[k - 1].angle, lift_points[k].lift,
                   lift_points[k].angle);
}

// v turned about a unit axis, anticlockwise seen from its tip.
vec3 turned(vec3 v, vec3 axis, double angle) {
    return std::cos(angle) * v + std::sin(angle) * cross(axis, v) +
           ((1.0 - std::cos(angle)) * dot(axis, v)) * axis;
}

// v turned as the shortest turn from one unit vector to another does, which are not opposite.
vec3 carried(vec3 v, vec3 from, vec3 to) {
    const vec3 axis = cross(from, to);
    const double sine = length(axis);
    return sine < 1e-15 ? v : turned(v, axis / sine, std::atan2(sine, dot(from, to)));
}

vec3 square_to(vec3 v, vec3 axis) { return normalize(v - dot(v, axis) * axis); }

vec3 up_of(const Flight& flight) { return cross(flight.right, flight.way); }

double speed_of(const Flight& flight) { return std::max(flight.speed_m_s, 1.0); }

// THE EYE IN FLIGHT: the nose without the slip.
vec3 nose_of(const Flight& flight) {
    return std::cos(flight.alpha_rad) * flight.way + std::sin(flight.alpha_rad) * up_of(flight);
}

double thrust_n(const Flight& flight) {
    return flight.motor *
           std::min(flight.kind->full_power_w / speed_of(flight), flight.kind->most_thrust_n);
}

// THE STICK: one of its parts, moved on by these seconds with the key's sense.
double moved_stick(double stick, int key, double seconds) {
    if (key == 0 || key * stick < 0.0) {
        const double back = seconds / stick_back_s;
        if (std::abs(stick) > back) {
            return stick - std::copysign(back, stick);
        }
        if (key == 0) {
            return 0.0;
        }
        seconds -= std::abs(stick) * stick_back_s;
        stick = 0.0;
    }
    return std::clamp(stick + key * seconds / stick_out_s, -1.0, 1.0);
}

// THE FLIGHT.
vec3 acceleration(const Flight& flight) {
    const double qs = press(*flight.kind) * speed_of(flight) * speed_of(flight);
    const double lift = lift_at(flight.alpha_rad);
    const double drag =
        flight.kind->shape_drag + flight.kind->lift_drag * lift * lift +
        flight_slip_drag * std::abs(flight.slip_rad) +
        flight_stall_drag * std::max(std::abs(flight.alpha_rad) - stall_angle_rad, 0.0);
    const vec3 force_n = (qs * lift) * up_of(flight) +
                         (qs * flight_side_force * flight.slip_rad) * flight.right -
                         (qs * drag) * flight.way + thrust_n(flight) * nose_of(flight);
    return force_n / flight.kind->mass_kg - vec3{0.0, 0.0, g};
}

// THE KEYS: how the path turns.
struct Path {
    vec3 velocity;  // its change by the second
    vec3 turn;      // axis and speed
    double up;
    double heading;  // h
    double turning;
};
Path path_of(const Flight& flight) {
    const double v = speed_of(flight);
    const vec3 faster = acceleration(flight);
    const vec3 across = cross(flight.way, faster);
    const double flat = std::cos(climb_rad(flight));
    const double heading = flat > 0.2 ? across.z / (v * flat * flat) : 0.0;
    return {.velocity = faster,
            .turn = across / v,
            .up = dot(across, flight.right) / v,
            .heading = heading,
            .turning = heading * flight.right.z};
}

// THE KEYS: the angle of attack that keeps the climb as it is now.
struct LevelAngle {
    double angle;
    bool out_of_reach;
};
LevelAngle level_angle(const Flight& flight) {
    const double v = speed_of(flight);
    const double flat = std::cos(climb_rad(flight));
    const double keeping = flat * flat / up_of(flight).z;  // infinite exactly on its side
    const double load = std::clamp(keeping, least_held_load, flight.kind->most_held_load);
    const double needed =
        (load * weight_n(*flight.kind) - thrust_n(flight) * std::sin(flight.alpha_rad)) /
        (press(*flight.kind) * v * v);
    return {.angle = angle_for(std::clamp(needed, least_wanted_lift, most_wanted_lift)),
            .out_of_reach = load != keeping || std::abs(needed) > most_wanted_lift};
}

// up.z, but not too near 0: by how much a turn of the nose changes the climb.
double climb_by_nose(const Flight& flight) {
    const double up_z = up_of(flight).z;
    return std::copysign(std::max(std::abs(up_z), 0.2), up_z);
}

// THE KEYS: how fast the nose is to turn up.
double wanted_nose_rad_s(const Flight& flight, HeldKeys keys, const Path& path, double level) {
    const PlaneKind& kind = *flight.kind;
    const double v = speed_of(flight);
    const double stick = flight.stick_pitch;
    double wanted = path.turning;
    if (stick != 0.0) {
        const double load = stick > 0.0 ? kind.pull_load - 1.0 : 1.0 - kind.push_load;
        wanted += stick * std::min(nose_most_rad_s, load * g / v);
    } else {
        wanted += (level + (flight.kept_climb_rad - climb_rad(flight)) / climb_by_nose(flight) -
                   flight.alpha_rad) / hold_time_s;
    }
    const double lift_of_weight = weight_n(kind) / (press(kind) * v * v);
    const double pulled = kind.pull_load * lift_of_weight;
    const bool stall = stick > 0.0 && sense(keys.up, keys.down) > 0;
    const double highest = pulled <= most_wanted_lift ? angle_for(pulled)
                           : stall                    ? kind.most_pulled_rad
                                                      : held_angle_rad;
    const double lowest = angle_for(std::max(kind.push_load * lift_of_weight, least_wanted_lift));
    return std::clamp(wanted, path.up + (lowest - flight.alpha_rad) / limit_time_s,
                      path.up + (highest - flight.alpha_rad) / limit_time_s);
}

// What changes at a moment, by the second.
struct Rates {
    vec3 velocity;
    vec3 wings;  // the axis and speed of their turn
    double alpha, slip, roll, nose, motor;
    bool out_of_reach;  // LevelAngle
};
Rates rates_of(const Flight& flight, HeldKeys keys) {
    const Path path = path_of(flight);
    const LevelAngle level = level_angle(flight);
    const double keeps_bank =  // k
        flight.stick_roll == 0.0 ? path.heading * std::sin(climb_rad(flight)) : 0.0;
    const double of_cruise = speed_of(flight) / flight.kind->cruise_speed_m_s;
    const double wanted_roll =
        flight.stick_roll * flight.kind->key_roll_rad_s * std::clamp(of_cruise, 0.25, 1.3);
    return {.velocity = path.velocity,
            .wings = path.turn + (flight.roll_rad_s + keeps_bank) * flight.way,
            .alpha = flight.nose_rad_s - path.up,
            .slip = (flight.stick_yaw * rudder_rad - flight.slip_rad) / slip_time_s,
            .roll = (wanted_roll - flight.roll_rad_s) / roll_time_s,
            .nose = (wanted_nose_rad_s(flight, keys, path, level.angle) - flight.nose_rad_s) /
                    nose_time_s,
            .motor = motor_per_s * sense(keys.more, keys.less),
            .out_of_reach = level.out_of_reach};
}

// The climb that the path comes to when the nose has come to rest.
double resting_climb_rad(const Flight& flight) {
    const double swing = (flight.nose_rad_s - path_of(flight).turning) * nose_time_s;
    return climb_rad(flight) + (flight.alpha_rad + swing - level_angle(flight).angle) *
                                   climb_by_nose(flight);
}

// The plane and the stick after these seconds with these rates and keys; the eye and the kept climb
// stay.
Flight moved(const Flight& flight, const Rates& rates, HeldKeys keys, double seconds) {
    Flight to = flight;
    const vec3 before = flight.speed_m_s * flight.way;
    const vec3 after = before + seconds * rates.velocity;
    const double speed = length(after);
    to.at = flight.at + (0.5 * seconds) * (before + after);
    to.speed_m_s = std::max(speed, 0.5);
    if (speed > 0.0) {
        to.way = normalize(after);
    }
    if (const double fast = length(rates.wings); fast > 0.0) {
        to.right = turned(flight.right, rates.wings / fast, seconds * fast);
    }
    to.right = square_to(to.right, to.way);
    to.alpha_rad += seconds * rates.alpha;
    to.slip_rad += seconds * rates.slip;
    to.roll_rad_s += seconds * rates.roll;
    to.nose_rad_s += seconds * rates.nose;
    to.motor = std::clamp(flight.motor + seconds * rates.motor, 0.0, 1.0);
    to.stick_pitch = moved_stick(flight.stick_pitch, sense(keys.up, keys.down), seconds);
    to.stick_roll = moved_stick(flight.stick_roll, sense(keys.right, keys.left), seconds);
    to.stick_yaw = moved_stick(flight.stick_yaw, sense(keys.nose_right, keys.nose_left), seconds);
    return to;
}

// THE EYE IN FLIGHT, after the plane has moved.
void move_eye(Flight& flight, double seconds) {
    const vec3 before = flight.eye_way;
    const vec3 nose = nose_of(flight);
    const vec3 across = cross(before, nose);
    const double sine = length(across);
    const double off = std::atan2(sine, dot(before, nose));
    const double turn =
        std::min(off * (1.0 - std::exp(-seconds / eye_time_s)), eye_turn_rad_s * seconds);
    // Exactly behind itself every way is the shortest: over the top.
    const vec3 axis = sine > 1e-12 ? across / sine : cross(before, flight.eye_up);
    flight.eye_way = normalize(turned(before, axis, turn));
    flight.eye_up = square_to(carried(flight.eye_up, before, flight.eye_way), flight.eye_way);

    const vec3 up = up_of(flight);
    const vec3 seen = up - dot(up, flight.eye_way) * flight.eye_way;
    if (length(seen) > 0.05) {
        const double missing = std::atan2(dot(cross(flight.eye_up, seen), flight.eye_way),
                                          dot(flight.eye_up, seen));
        const double fastest = eye_roll_rad_s * seconds;
        const double rolled = missing * (1.0 - std::exp(-seconds / eye_roll_time_s));
        flight.eye_up =
            turned(flight.eye_up, flight.eye_way, std::clamp(rolled, -fastest, fastest));
    }
}

void step(Flight& flight, HeldKeys keys, double seconds) {
    const Flight halfway = moved(flight, rates_of(flight, keys), keys, 0.5 * seconds);
    const Rates rates = rates_of(halfway, keys);
    flight = moved(flight, rates, keys, seconds);
    if (rates.out_of_reach || std::abs(up_of(flight).z) < 0.2) {
        flight.kept_climb_rad = climb_rad(flight);
    } else if (flight.stick_pitch != 0.0) {
        flight.kept_climb_rad = resting_climb_rad(flight);
    }
    move_eye(flight, seconds);
}

vec3 as_drawn(vec3 direction, double exaggeration) {
    return normalize(vec3{direction.x, direction.y, exaggeration * direction.z});
}

}  // namespace

double climb_rad(const Flight& flight) { return std::asin(std::clamp(flight.way.z, -1.0, 1.0)); }

double heading_rad(const Flight& flight) { return std::atan2(flight.way.x, flight.way.y); }

double bank_rad(const Flight& flight) {
    return std::atan2(-flight.right.z, up_of(flight).z);
}

double load_g(const Flight& flight) {
    return press(*flight.kind) * speed_of(flight) * speed_of(flight) *
           lift_at(flight.alpha_rad) / weight_n(*flight.kind);
}

bool stalled(const Flight& flight) { return flight.alpha_rad > stall_angle_rad; }

bool pulled_into_stall(const Flight& flight, HeldKeys keys) {
    return stalled(flight) && keys.up && flight.kind->most_pulled_rad > stall_angle_rad;
}

double lift_at(double alpha_rad) {
    const LiftPoint& last = lift_points.back();
    if (alpha_rad < lift_points.front().angle) {
        return -std::min(lift_at(std::min(mirror_sum - alpha_rad, last.angle)),
                         most_mirrored_lift);
    }
    if (alpha_rad > last.angle) {
        const double plate = std::min((alpha_rad - last.angle) / to_plate_rad, 1.0);
        return (1.0 - plate) * last.lift + plate * std::sin(2.0 * alpha_rad);
    }
    std::size_t k = 1;
    while (lift_points[k].angle < alpha_rad) {
        ++k;
    }
    return between(alpha_rad, lift_points[k - 1].angle, lift_points[k - 1].lift,
                   lift_points[k].angle, lift_points[k].lift);
}

Flight start_flight(vec3 at, double heading_rad, const PlaneKind& kind) {
    const vec3 way{std::sin(heading_rad), std::cos(heading_rad), 0.0};
    const double v = kind.cruise_speed_m_s;
    Flight flight{.kind = &kind,
                  .at = at,
                  .speed_m_s = v,
                  .way = way,
                  .right = {way.y, -way.x, 0.0},
                  .alpha_rad = angle_for(weight_n(kind) / (press(kind) * v * v)),
                  .motor = kind.motor_at_start};
    flight.eye_way = nose_of(flight);
    flight.eye_up = cross(flight.right, flight.eye_way);
    return flight;
}

bool fly(Flight& flight, HeldKeys keys, double seconds, const TrueGround& ground) {
    // Less a little, so that a whole number of steps is not rounded up to one more.
    const int steps = static_cast<int>(std::ceil(seconds / flight_step_s - 1e-9));
    for (int k = 0; k < steps; ++k) {
        step(flight, keys, seconds / steps);
        const std::optional<double> level = ground({flight.at.x, flight.at.y});
        if (level && flight.at.z < *level + crash_height_m) {
            return true;
        }
    }
    return false;
}

CameraBasis drawn_attitude(const Flight& flight, double exaggeration) {
    const vec3 way = as_drawn(flight.way, exaggeration);
    const vec3 right = carried(flight.right, flight.way, way);
    const vec3 up = carried(up_of(flight), flight.way, way);
    const double a = flight.alpha_rad;
    const double s = flight.slip_rad;
    const vec3 raised = std::cos(a) * way + std::sin(a) * up;
    return {.forward = std::cos(s) * raised + std::sin(s) * right,
            .right = std::cos(s) * right - std::sin(s) * raised,
            .up = std::cos(a) * up - std::sin(a) * way};
}

ModelPlace plane_place(const Flight& flight, double exaggeration, double propeller_rad) {
    return {.at = {flight.at.x, flight.at.y, exaggeration * flight.at.z},
            .axes = drawn_attitude(flight, exaggeration),
            .turned_rad = propeller_rad};
}

double propeller_after(double propeller_rad, double motor, double seconds) {
    constexpr double turn = 2.0 * std::numbers::pi;
    // As the line in the app, which says 0 % below this.
    if (motor < 0.005) {
        return propeller_rad;
    }
    return std::fmod(propeller_rad + turn * propeller_turns_per_s * motor * seconds, turn);
}

FreeCamera chase_camera(const Flight& flight, double exaggeration) {
    const vec3 forward = as_drawn(flight.eye_way, exaggeration);
    const vec3 up = carried(flight.eye_up, flight.eye_way, forward);
    const vec3 plane{flight.at.x, flight.at.y, exaggeration * flight.at.z};
    return {.eye = plane - eye_behind_m * forward + eye_over_line_m * up,
            .axes = {.forward = forward, .right = cross(forward, up), .up = up}};
}

FreeCamera camera_ahead(const Flight& flight, HeldKeys keys, double exaggeration) {
    Flight later = flight;
    fly(later, keys, reserve_ahead_s, [](WorldPoint) { return std::nullopt; });
    return chase_camera(later, exaggeration);
}

WorldPoint place_ahead(const Flight& flight, const MapExtent& land) {
    const vec3 low = anchor_position(land, {0, 0});
    const vec3 high = anchor_position(land, {land.nx - 1, land.ny - 1});
    const double heading = heading_rad(flight);
    return {std::clamp(flight.at.x + ahead_m * std::sin(heading), low.x, high.x),
            std::clamp(flight.at.y + ahead_m * std::cos(heading), low.y, high.y)};
}

}  // namespace lm
