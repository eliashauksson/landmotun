#pragma once

// Flying a small plane over the land (apps/landmotun/flight_view.hpp): how it moves, how it is
// steered, and where the eye stands behind it. Plain math in TRUE metres, m/s and radians, with
// x east, y north and z up; only drawn_attitude and chase_camera turn heights into drawn ones.
// Headings are compass bearings, clockwise from north.
//
// THE FLIGHT. The plane is a point with a direction of flight, way, and wings about it. Its nose
// stands off that direction by the angle of attack a (up) and the slip s (to the right). With v
// its speed, but at least 1 m/s, right the unit vector to the right wing, up = cross(right, way),
// m its mass and g the gravity:
//   qS     = 0.5 * air density * wing area * v^2
//   CL     = lift_at(a)
//   CD     = flight_shape_drag + flight_lift_drag * CL^2 + flight_slip_drag * |s|
//            + flight_stall_drag * max(|a| - stall_angle_rad, 0)
//   thrust = motor * min(flight_full_power_w / v, flight_most_thrust_n), motor from 0 to 1
//   nose   = cos(a) way + sin(a) up
//   acc    = (qS CL up + qS flight_side_force s right - qS CD way + thrust nose) / m - g z
//
// THE KEYS ask for a load (lift by weight) and a roll rate, and the plane finds the angle that
// gives them. With pitch, roll and yaw 1, 0 or -1 for the keys held, two opposite ones being none:
//   climb = asin(way.z),  flat = max(cos(climb), 1e-6)
//   wanted load   pull_load with S, push_load with W, and with neither
//                 flat * (flat + v (kept_climb - climb) / g) / u, held within least_held_load and
//                 most_held_load, with u = up.z, but at least 0.03 from 0 on its own side
//   needed CL     (wanted load * m g - thrust sin(a)) / qS
//   wanted angle  the one below the stall that gives needed CL, held within least_wanted_lift and
//                 most_wanted_lift; but see THE STALL
//   da/dt     = (wanted angle - a) / angle_time_s
//   ds/dt     = (yaw * rudder_rad - s) / slip_time_s
//   wanted roll rate = roll * key_roll_rad_s * clamp(v / cruise_speed_m_s, 0.25, 1.3)
//   droll/dt  = (wanted roll rate - roll rate) / roll_time_s
//   dmotor/dt = motor_per_s, up or down, from 0 to 1
// The wings turn with the rate cross(way, acc) / v + (roll rate + k) way: the first part carries
// them round with the path. Without a roll key and with flat > 0.2, k = h sin(climb), where
// h = (way.x acc.y - way.y acc.x) / (v flat^2) is the turn of the heading, anticlockwise from
// above. The bank of a turning, climbing plane changes by the roll rate and by the clockwise turn
// times sin(climb), which k cancels, so the bank stays. Else k = 0.
// So without a key bank, climb and motor stay as they are, and the rudder goes back to the middle.
// kept_climb is the climb when the pitch key was let go. It stays the same within a step, and
// after every step it is set to the new climb
//   - if a pitch key is held;
//   - on its side, |up.z| < 0.2, and near the vertical, cos(climb) < 0.2;
//   - if, at the half step, the wing could not hold it: the wanted load without a pitch key was
//     held at one of its limits (too steep a bank), or |needed CL| > most_wanted_lift (too slow).
// There the nose drops, and the climb the plane then has is the one it keeps.
//
// THE STALL. With S and needed CL > stall_lift the wanted angle is stalled_angle_rad, past the
// highest lift: there is less lift and much more drag, and the plane drops. Let go of S and the
// angle goes back below the stall, and it flies again. There is no spin. It is a feeling of flight
// and not a simulator.
//
// A STEP is the midpoint rule: the rates at its start give the state half a step on, and the rates
// there move the plane by the whole step. The place moves with the mean of the old and the new
// velocity. right is turned about the rate's axis by its angle, then made square to way. The speed
// is at least 0.5 m/s.
//
// THE EYE IN FLIGHT has a direction and an up of its own. eye_way turns towards way by the
// shortest way, at most eye_turn_rad_s fast. eye_up is carried along by that turn, then rolls
// towards the wings' up seen along eye_way, by 1 - exp(-dt / eye_roll_time_s) of what is missing
// and at most eye_roll_rad_s fast; where up lies within 0.05 of eye_way, it stays. The eye is
// eye_behind_m behind the plane and eye_over_line_m over its line of flight, along these axes as
// drawn.
//
// AS DRAWN. With heights times e, a direction d is drawn as normalize(d.x, d.y, e d.z). The axes
// that belong to it are carried by the shortest turn from d to its drawn direction. That keeps the
// angles between them, is continuous through the vertical, and leaves a level turn's bank as it is.
// The plane's nose then stands a and s off the drawn direction.

#include <functional>
#include <optional>

#include "core/math.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"

namespace lm {

// ---- how it is steered: judged by the user in the air, without a source ---------------------

inline constexpr double pull_load = 3.5;   // S
inline constexpr double push_load = -1.5;  // W
// Without a pitch key. 2 carries a bank of 60 degrees.
inline constexpr double least_held_load = -1.0;
inline constexpr double most_held_load = 2.0;
inline constexpr double least_wanted_lift = -0.9;
inline constexpr double most_wanted_lift = 1.40;
inline constexpr double stall_lift = 1.47;        // the most that lift_at gives below the stall
inline constexpr double stalled_angle_rad = 0.40;
inline constexpr double angle_time_s = 0.25;
inline constexpr double key_roll_rad_s = 75.0 * radians_per_degree;  // A and D, at cruising speed
inline constexpr double roll_time_s = 0.15;
inline constexpr double rudder_rad = 14.0 * radians_per_degree;  // Q and E
inline constexpr double slip_time_s = 0.35;
inline constexpr double motor_at_start = 0.75;
inline constexpr double motor_per_s = 0.25;  // the up and down arrows
inline constexpr double start_over_ground_m = 300.0;
// The eye, in the drawn scene: this far behind the plane, and this far above its line of flight.
inline constexpr double eye_behind_m = 52.0;
inline constexpr double eye_over_line_m = 7.3;
inline constexpr double eye_turn_rad_s = 90.0 * radians_per_degree;
inline constexpr double eye_roll_time_s = 0.2;
inline constexpr double eye_roll_rad_s = 4.0;

// ---- the plane --------------------------------------------------------------------------

// Mass, wing and power are rounded from a Cessna 172R (Wikipedia, "Cessna 172", after Cessna's
// 2010 specification: wing 16.2 m2, 1,111 kg, cruise 226 km/h, 134 kW); the propeller gives 0.8 of
// the motor's power, a usual value without a source of its own. The shape's and the lift's drag
// are a Cessna 172's (FlightGear/UIUC, cessna172/linear.html, CDo and CDK).
inline constexpr double flight_gravity_m_s2 = 9.81;
inline constexpr double flight_mass_kg = 1100.0;
inline constexpr double flight_full_power_w = 107000.0;
inline constexpr double flight_air_kg_m3 = 1.225;
inline constexpr double flight_wing_m2 = 16.2;
inline constexpr double flight_shape_drag = 0.031;
inline constexpr double flight_lift_drag = 0.054;
// Without a source, set so that it flies well.
inline constexpr double flight_slip_drag = 0.17;
inline constexpr double flight_side_force = 0.31;
inline constexpr double flight_stall_drag = 1.0;
inline constexpr double flight_most_thrust_n = 3200.0;
// The angle of the highest lift in lift_at.
inline constexpr double stall_angle_rad = 0.28;
// What it flies level at with motor_at_start.
inline constexpr double cruise_speed_m_s = 61.0;

inline constexpr double flight_step_s = 1.0 / 120.0;  // the longest step
inline constexpr double crash_height_m = 2.0;
// How far ahead of the eye's place and view the ground's tiles are made (camera_ahead).
inline constexpr double reserve_ahead_s = 1.5;

struct Flight {
    vec3 at;
    double speed_m_s = cruise_speed_m_s;
    vec3 way{0.0, 1.0, 0.0};    // unit: the direction of flight
    vec3 right{1.0, 0.0, 0.0};  // unit, square to way: to the right wing
    double alpha_rad = 0.0;     // the angle of attack: the nose above way
    double slip_rad = 0.0;      // the nose to the right of way
    double roll_rad_s = 0.0;    // by the keys, to the right above 0
    double kept_climb_rad = 0.0;
    double motor = motor_at_start;  // 0 to 1
    // THE EYE IN FLIGHT: unit and square to each other.
    vec3 eye_way{0.0, 1.0, 0.0};
    vec3 eye_up{0.0, 0.0, 1.0};
};

struct HeldKeys {
    bool left = false;
    bool right = false;
    bool down = false;
    bool up = false;
    bool more = false;  // motor
    bool less = false;
    bool nose_left = false;  // rudder
    bool nose_right = false;
};

double climb_rad(const Flight& flight);    // of way, -pi/2 .. pi/2
double heading_rad(const Flight& flight);  // of way, -pi .. pi
double bank_rad(const Flight& flight);     // of the wings, to the right above 0, -pi .. pi
double load_g(const Flight& flight);       // the lift by the weight
bool stalled(const Flight& flight);        // the angle of attack is past the highest lift

// The lift (CL) at an angle of attack: from -0.09 to 0.36 rad a Cessna 172's (JSBSim, c172x.xml,
// table CLwbh without its hysteresis), linear between its points. Both ends are without a source:
// above it goes over to a flat plate's, and below it is the upper side's mirrored about no lift,
// to at most 1.1.
double lift_at(double alpha_rad);

// The height of the ground at a place, or nothing where there is none.
using TrueGround = std::function<std::optional<double>(WorldPoint)>;

// Level, at cruising speed, with motor_at_start and the angle of attack that carries it.
Flight start_flight(vec3 at, double heading_rad);

// Moves the plane on by seconds with these keys held, in equal steps of at most flight_step_s.
// Stops and returns true at the first step that ends less than crash_height_m above the ground.
bool fly(Flight& flight, HeldKeys keys, double seconds, const TrueGround& ground);

// The plane's own axes AS DRAWN: forward is the nose.
CameraBasis drawn_attitude(const Flight& flight, double exaggeration);

// The eye behind the plane (THE EYE IN FLIGHT, AS DRAWN).
FreeCamera chase_camera(const Flight& flight, double exaggeration);

// The chase_camera of this plane flown on by reserve_ahead_s with these keys held, as if there
// were no ground.
FreeCamera camera_ahead(const Flight& flight, HeldKeys keys, double exaggeration);

// Where the normal view looks after a flight: ahead_m ahead of the plane, each axis held between
// the first and the last cell centre of land, which is shown_extent of the map.
inline constexpr double ahead_m = 1500.0;
WorldPoint place_ahead(const Flight& flight, const MapExtent& land);

}  // namespace lm
