#pragma once

// Flying a small plane over the land (apps/landmotun/flight_view.hpp): how it moves, how it is
// steered, and where the eye stands behind it. Plain math in TRUE metres, m/s and radians, with
// x east, y north and z up; only line_of_flight and chase_camera turn heights into drawn ones.
// Headings are compass bearings, clockwise from north, and are not wrapped.
//
// THE FLIGHT is a point with a motor, drag and weight. With v its speed, m its mass and g the
// gravity:
//   q    = 0.5 * air density * wing area
//   D0   = q * flight_shape_drag                    the drag of the shape
//   D1   = flight_lift_drag * (m g)^2 / q           the drag of the lift
//   load = 1 / cos(bank)
//   dv/dt       = motor * full power / (m v) - (D0 v^2 + D1 load^2 / v^2) / m - g sin(climb)
//   dheading/dt = g tan(bank) / v
// with motor from 0 to 1. A step first moves the bank, the climb and the motor by THE KEYS, then
// the speed and the heading with the mean of the old and the new bank and climb, and the place
// with the mean of the old and the new speed and heading, which keeps the energy exactly where
// there is no motor and no drag. It is a feeling of flight and not a simulator: no stall, no
// spin, no limit of speed.
//
// THE KEYS turn the plane at a rate while they are held. Without a key its bank, climb and motor
// stay as they are, so a banked plane goes on turning. With side and up 1, 0 or -1 for the keys
// held, two opposite ones being none:
//   most bank    most_bank_rad, but at most acos((carrying_speed_m_s / v)^2), what the wing
//                still carries at this speed
//   top climb    highest_climb_rad, but at most (v - least_climb_speed_m_s) * climb_by_speed:
//                below that speed the nose drops until there is speed again
//   climb speed  key_climb_rad_s, but at most pull_g * g / v
//   wanted bank rate   side * key_bank_rad_s, held within (limit - bank) / limit_time_s for the
//                      limits -most bank and most bank, then within +-key_bank_rad_s
//   wanted climb rate  up * climb speed, held in the same way for the limits lowest_climb_rad
//                      and top climb, then within +-climb speed
// The rates go to these with the time constant rate_time_s. So a key held for T seconds turns the
// plane by its rate times T, as long as it stays limit_time_s times the rate away from a limit.
// The motor changes by motor_per_s, from 0 to 1.

#include <functional>
#include <numbers>
#include <optional>

#include "core/math.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"

namespace lm {

inline constexpr double radians_per_degree = std::numbers::pi / 180.0;

// ---- how it is steered: judged by the user in the air -----------------------------------

inline constexpr double key_bank_rad_s = 45.0 * radians_per_degree;   // A and D
inline constexpr double key_climb_rad_s = 20.0 * radians_per_degree;  // W and S
inline constexpr double rate_time_s = 0.15;
inline constexpr double limit_time_s = 0.6;
inline constexpr double most_bank_rad = 60.0 * radians_per_degree;
inline constexpr double lowest_climb_rad = -40.0 * radians_per_degree;
inline constexpr double highest_climb_rad = 25.0 * radians_per_degree;
inline constexpr double pull_g = 2.5;
inline constexpr double carrying_speed_m_s = 24.0;
inline constexpr double least_climb_speed_m_s = 30.0;
inline constexpr double climb_by_speed = 1.6 * radians_per_degree;  // for each m/s above it
inline constexpr double motor_at_start = 0.75;
inline constexpr double motor_per_s = 0.25;  // E and Q
inline constexpr double start_over_ground_m = 300.0;
// The eye, in the drawn scene: this far behind the plane, and this far above its line of flight.
inline constexpr double eye_behind_m = 52.0;
inline constexpr double eye_over_line_m = 7.3;

// ---- the plane --------------------------------------------------------------------------

// Rounded from a Cessna 172R (Wikipedia, "Cessna 172", after Cessna's 2010 specification: wing
// 16.2 m2, 1,111 kg, aspect ratio 7.32, cruise 226 km/h, 134 kW). The lift's drag factor is
// 1 / (pi * 0.8 * 7.32), and the propeller gives 0.8 of the motor's power; the two 0.8 and the
// shape's drag are usual values without a source of their own.
inline constexpr double flight_gravity_m_s2 = 9.81;
inline constexpr double flight_mass_kg = 1100.0;
inline constexpr double flight_full_power_w = 107000.0;
inline constexpr double flight_air_kg_m3 = 1.225;
inline constexpr double flight_wing_m2 = 16.2;
inline constexpr double flight_shape_drag = 0.031;
inline constexpr double flight_lift_drag = 0.054;
// What it flies level at with motor_at_start.
inline constexpr double cruise_speed_m_s = 61.0;

inline constexpr double flight_step_s = 1.0 / 120.0;  // the longest step
inline constexpr double crash_height_m = 2.0;

struct Flight {
    vec3 at;
    double speed_m_s = cruise_speed_m_s;
    double climb_rad = 0.0;
    double heading_rad = 0.0;
    double bank_rad = 0.0;  // to the right above 0
    double climb_rate_rad_s = 0.0;
    double bank_rate_rad_s = 0.0;
    double motor = motor_at_start;  // 0 to 1
};

struct HeldKeys {
    bool left = false;
    bool right = false;
    bool down = false;
    bool up = false;
    bool more = false;  // motor
    bool less = false;
};

// The height of the ground at a place, or nothing where there is none.
using TrueGround = std::function<std::optional<double>(WorldPoint)>;

// Level, at cruising speed, with motor_at_start.
Flight start_flight(vec3 at, double heading_rad);

// Moves the plane on by seconds with these keys held, in equal steps of at most flight_step_s.
// Stops and returns true at the first step that ends less than crash_height_m above the ground.
bool fly(Flight& flight, HeldKeys keys, double seconds, const TrueGround& ground);

// From the plane as it is drawn along its drawn direction of flight, whose pitch is
// atan(exaggeration * tan(climb)).
FreeCamera line_of_flight(const Flight& flight, double exaggeration);

// The eye behind the plane, looking along its line of flight.
FreeCamera chase_camera(const Flight& flight, double exaggeration);

// Where the normal view looks after a flight: ahead_m ahead of the plane, each axis held between
// the first and the last cell centre of land, which is shown_extent of the map.
inline constexpr double ahead_m = 1500.0;
WorldPoint place_ahead(const Flight& flight, const MapExtent& land);

}  // namespace lm
