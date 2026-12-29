#pragma once

// Flying a plane over the land (apps/landmotun/flight_view.hpp): how it moves, how it is
// steered, and where the eye stands behind it. There are two planes, THE PLANES below: one flight,
// with other numbers. Plain math in TRUE metres, m/s and radians, with
// x east, y north and z up; only drawn_attitude and chase_camera turn heights into drawn ones.
// Headings are compass bearings, clockwise from north.
//
// THE FLIGHT. The plane is a point with a direction of flight, way, and wings about it. Its nose
// stands off that direction by the angle of attack a (up) and the slip s (to the right). With v
// its speed, but at least 1 m/s, right the unit vector to the right wing, up = cross(right, way),
// m its mass and g the gravity, and with the numbers of its PlaneKind:
//   qS     = 0.5 * air density * wing_m2 * v^2
//   CL     = lift_at(a)
//   CD     = shape_drag + lift_drag * CL^2 + flight_slip_drag * |s|
//            + flight_stall_drag * max(|a| - stall_angle_rad, 0)
//   thrust = motor * min(full_power_w / v, most_thrust_n), motor from 0 to 1
//   nose   = cos(a) way + sin(a) up
//   acc    = (qS CL up + qS flight_side_force s right - qS CD way + thrust nose) / m - g z
//
// THE STICK has three parts, pitch (S pulls, W pushes), roll (D, A) and yaw (E, Q), each from -1 to
// 1; two opposite keys are none. While a key is held its part goes to the key's end, the whole way
// from the middle in stick_out_s. Without a key it goes back to the middle, the whole way in
// stick_back_s. On the other side of the middle it first goes back, as fast as without a key, and
// uses what is left of the time for the way out. So a tap is a small correction.
//
// THE KEYS move the stick, the stick turns the nose, and the path follows the nose. Let go, the
// nose stays where it is and the path comes up to it. With
//   climb    = asin(way.z),  flat = cos(climb)
//   path_up  = (cross(way, acc) / v) . right, how fast the path turns up
//   h        = (way.x acc.y - way.y acc.x) / (v flat^2), the turn of the heading, anticlockwise
//              from above; 0 where flat <= 0.2
//   turning  = h * right.z, with which the nose stays as high while it turns
//   u        = up.z, but at least 0.2 from 0 on its own side
//   level angle: the one that keeps the climb as it is now. load = flat^2 / up.z, held within
//              least_held_load and most_held_load; needed CL = (load * m g - thrust sin(a)) / qS;
//              the angle below the stall that gives it, held within least_wanted_lift and
//              most_wanted_lift. It is OUT OF REACH if the load was held (too steep a bank) or
//              |needed CL| > most_wanted_lift (too slow)
// the nose turns up at the rate nose, in radians a second, which wants to be
//   stick off the middle   turning + stick * min(nose_most_rad_s, n g / v), with n = pull_load - 1
//                          when it pulls and 1 - push_load when it pushes
//   stick in the middle    turning + (level angle + (kept_climb - climb) / u - a) / hold_time_s
//   held within            path_up + (lowest - a) / limit_time_s and
//                          path_up + (highest - a) / limit_time_s
//   highest = the angle for CL = pull_load * m g / qS, if that is at most most_wanted_lift; else
//             held_angle_rad, but see THE STALL
//   lowest  = the angle for CL = max(push_load * m g / qS, least_wanted_lift)
// and
//   dnose/dt  = (wanted nose rate - nose) / nose_time_s
//   da/dt     = nose - path_up
//   droll/dt  = (stick roll * key_roll_rad_s * clamp(v / cruise_speed_m_s, 0.25, 1.3) - roll rate)
//               / roll_time_s
//   ds/dt     = (stick yaw * rudder_rad - s) / slip_time_s
//   dmotor/dt = motor_per_s, up or down, from 0 to 1
// The wings turn with the rate cross(way, acc) / v + (roll rate + k) way: the first part carries
// them round with the path. While the roll stick is in the middle, k = h sin(climb), else 0. The
// bank of a turning, climbing plane changes by the roll rate and by the clockwise turn times
// sin(climb), which k cancels, so the bank stays.
// So without a key bank, climb and motor stay as they are, and the rudder goes back to the middle.
// kept_climb stays the same within a step. After every step it is
//   - the new climb, if the level angle was OUT OF REACH at the half step, or on its side and near
//     the vertical, |up.z| < 0.2. There the nose drops, and the climb the plane then has is the
//     one it keeps;
//   - else, with the pitch stick off the middle at the end of the step, the climb that the path
//     comes to when the nose has come to rest, from the new state:
//     climb + (a + (nose - turning) * nose_time_s - level angle) * u. So the nose has nothing to
//     go back to when the stick is let go;
//   - else what it was.
//
// THE STALL. Where even most_wanted_lift is less than the pull asks for, highest is
// the plane's most_pulled_rad while S is held and the stick pulls. The small plane's is past the
// highest lift: there is less lift and much more drag, and the plane drops. Let go of S and the
// angle goes back below the stall, and it flies again. The jet's is below it, so S can't stall it.
// Falling over at the top of a steep climb takes either past the stall for a moment, with S or
// without. There is no spin. It is a feeling of flight and not a simulator.
//
// A STEP is the midpoint rule: the rates at its start give the state half a step on, with the stick
// of that moment, and the rates there move the plane by the whole step. The place moves with the
// mean of the old and the new velocity. right is turned about the rate's axis by its angle, then
// made square to way. The speed is at least 0.5 m/s.
//
// THE EYE IN FLIGHT has a direction and an up of its own. eye_way turns towards the nose without
// the slip, cos(a) way + sin(a) up, by the shortest way, by 1 - exp(-dt / eye_time_s) of what is
// missing and at most eye_turn_rad_s fast. So the picture answers a key at once, before the path
// does. eye_up is carried along by that turn, then rolls towards the wings' up seen along eye_way,
// by 1 - exp(-dt / eye_roll_time_s) of what is missing and at most eye_roll_rad_s fast; where up
// lies within 0.05 of eye_way, it stays. The eye is eye_behind_m behind the plane and
// eye_over_line_m over its line of sight, along these axes as drawn.
//
// AS DRAWN. With heights times e, a direction d is drawn as normalize(d.x, d.y, e d.z). The axes
// that belong to it are carried by the shortest turn from d to its drawn direction. That keeps the
// angles between them, is continuous through the vertical, and leaves a level turn's bank as it is.
// The plane's nose then stands a and s off the drawn direction. The eye's direction is drawn as a
// whole, the angle of attack in it too. So with e above 1 the picture points further up than the
// drawn nose in slow flight: level at 151 km/h and 2x by 7.7 and 3.9 degrees. The user flew it so
// and chose it.

#include <functional>
#include <limits>
#include <optional>

#include "core/math.hpp"
#include "core/model.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"

namespace lm {

// ---- how it is steered: judged by the user in the air, without a source ---------------------

inline constexpr double stick_out_s = 0.30;   // to its end while a key is held
inline constexpr double stick_back_s = 0.08;  // to the middle when let go
inline constexpr double nose_most_rad_s = 45.0 * radians_per_degree;
inline constexpr double nose_time_s = 0.07;
// What the plane does by itself to keep its climb; how much at most is its kind's.
inline constexpr double least_held_load = -1.0;
inline constexpr double least_wanted_lift = -1.05;
inline constexpr double most_wanted_lift = 1.40;
inline constexpr double hold_time_s = 0.25;
// The highest angle of attack when slow and without S, and how soon a limit is reached.
inline constexpr double held_angle_rad = 0.24;
inline constexpr double limit_time_s = 0.20;
inline constexpr double roll_time_s = 0.10;
inline constexpr double rudder_rad = 14.0 * radians_per_degree;  // Q and E
inline constexpr double slip_time_s = 0.35;
inline constexpr double motor_per_s = 0.25;  // the up and down arrows
// The eye, in the drawn scene: this far behind the plane, and this far above its line of sight.
inline constexpr double eye_behind_m = 30.0;
inline constexpr double eye_over_line_m = 4.2;
inline constexpr double eye_time_s = 0.10;
inline constexpr double eye_turn_rad_s = 90.0 * radians_per_degree;
inline constexpr double eye_roll_time_s = 0.2;
inline constexpr double eye_roll_rad_s = 4.0;

// The propeller at full motor, 0 turns without. A real one turns some 40 times a second, which
// in pictures 60 times a second would seem to stand or to run backwards. Its two blades look the
// same after half a turn, so it must stay under a quarter turn a picture, also at 30 a second.
inline constexpr double propeller_turns_per_s = 7.0;

// ---- THE PLANES ---------------------------------------------------------------------------

inline constexpr double flight_gravity_m_s2 = 9.81;
inline constexpr double flight_air_kg_m3 = 1.225;

// What is a plane's own. The rest is the same for both.
struct PlaneKind {
    double mass_kg;
    double wing_m2;
    double full_power_w;   // of a propeller: its thrust falls with the speed
    double most_thrust_n;  // and this much at most; a jet has it at every speed
    double shape_drag;
    double lift_drag;
    // How it is steered: judged by the user in the air, without a source.
    double pull_load;       // S
    double push_load;       // W
    double most_held_load;  // without a key: 2 carries a bank of 60 degrees, 6 one of 80
    // The highest angle of attack when slow and with S: past stall_angle_rad the plane can stall.
    double most_pulled_rad;
    double key_roll_rad_s;  // A and D, at cruising speed
    // How a flight starts. It flies level at cruise_speed_m_s with motor_at_start.
    double motor_at_start;
    double cruise_speed_m_s;
    double start_over_ground_m;  // enough for a loop downwards, with W held
};

// Mass, wing and power are rounded from a Cessna 172R (Wikipedia, "Cessna 172", after Cessna's
// 2010 specification: wing 16.2 m2, 1,111 kg, cruise 226 km/h, 134 kW); the propeller gives 0.8 of
// the motor's power, a usual value without a source of its own. The shape's and the lift's drag
// are a Cessna 172's (FlightGear/UIUC, cessna172/linear.html, CDo and CDK). The most thrust has
// no source.
inline constexpr PlaneKind small_plane{.mass_kg = 1100.0,
                                       .wing_m2 = 16.2,
                                       .full_power_w = 107000.0,
                                       .most_thrust_n = 3200.0,
                                       .shape_drag = 0.031,
                                       .lift_drag = 0.054,
                                       .pull_load = 3.8,
                                       .push_load = -3.8,
                                       .most_held_load = 2.0,
                                       .most_pulled_rad = 0.40,
                                       .key_roll_rad_s = 75.0 * radians_per_degree,
                                       .motor_at_start = 0.75,
                                       .cruise_speed_m_s = 61.0,
                                       .start_over_ground_m = 450.0};

// Mass, wing and thrust are rounded from an F-16C (aerospaceweb.org, "F-16 Fighting Falcon": wing
// 27.88 m2, normal take-off 12,295 kg, 79.2 kN without afterburner, 9 g at most). Without a source:
// the drag, set for 250 m/s at half the motor, which stands in for the drag near the speed of
// sound; the lift's drag is low, so that a hard turn costs little speed; and the 12 g up and down,
// more than a real one's, because at this speed 9 g still turn slowly.
// Below some 240 m/s its wing can't carry them. Then S pulls to just below the stall, so that a
// hard turn stays the tightest there is. The lift by angle is the small plane's.
inline constexpr PlaneKind jet_plane{.mass_kg = 12000.0,
                                     .wing_m2 = 27.87,
                                     .full_power_w = std::numeric_limits<double>::infinity(),
                                     .most_thrust_n = 76300.0,
                                     .shape_drag = 0.035,
                                     .lift_drag = 0.03,
                                     .pull_load = 12.0,
                                     .push_load = -12.0,
                                     .most_held_load = 6.0,
                                     .most_pulled_rad = 0.27,
                                     .key_roll_rad_s = 180.0 * radians_per_degree,
                                     .motor_at_start = 0.50,
                                     .cruise_speed_m_s = 250.0,
                                     .start_over_ground_m = 1500.0};

// Without a source, set so that it flies well.
inline constexpr double flight_slip_drag = 0.17;
inline constexpr double flight_side_force = 0.31;
inline constexpr double flight_stall_drag = 1.0;
// The angle of the highest lift in lift_at.
inline constexpr double stall_angle_rad = 0.28;

inline constexpr double flight_step_s = 1.0 / 120.0;  // the longest step
inline constexpr double crash_height_m = 2.0;
// How far ahead of the eye's place and view the ground's tiles are made (camera_ahead).
inline constexpr double reserve_ahead_s = 1.5;

struct Flight {
    const PlaneKind* kind = &small_plane;  // never null
    vec3 at;
    double speed_m_s = small_plane.cruise_speed_m_s;
    vec3 way{0.0, 1.0, 0.0};    // unit: the direction of flight
    vec3 right{1.0, 0.0, 0.0};  // unit, square to way: to the right wing
    double alpha_rad = 0.0;     // the angle of attack: the nose above way
    double slip_rad = 0.0;      // the nose to the right of way
    double roll_rad_s = 0.0;    // by the stick, to the right above 0
    double nose_rad_s = 0.0;    // the nose's turn, up above 0
    double kept_climb_rad = 0.0;
    double motor = small_plane.motor_at_start;  // 0 to 1
    // THE STICK, -1 to 1: pulled, to the right, and the rudder to the right above 0.
    double stick_pitch = 0.0;
    double stick_roll = 0.0;
    double stick_yaw = 0.0;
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
// Stalled, and by S: letting go of it ends the stall.
bool pulled_into_stall(const Flight& flight, HeldKeys keys);

// The lift (CL) at an angle of attack: from -0.09 to 0.36 rad a Cessna 172's (JSBSim, c172x.xml,
// table CLwbh without its hysteresis), linear between its points. Both ends are without a source:
// above it goes over to a flat plate's, and below it is the upper side's mirrored about no lift,
// to at most 1.1.
double lift_at(double alpha_rad);

// The height of the ground at a place, or nothing where there is none.
using TrueGround = std::function<std::optional<double>(WorldPoint)>;

// Level, at cruising speed, with motor_at_start and the angle of attack that carries it, the stick
// in the middle and the eye behind the nose. The flight keeps the address of kind.
Flight start_flight(vec3 at, double heading_rad, const PlaneKind& kind = small_plane);

// Moves the plane on by seconds with these keys held, in equal steps of at most flight_step_s.
// Stops and returns true at the first step that ends less than crash_height_m above the ground.
bool fly(Flight& flight, HeldKeys keys, double seconds, const TrueGround& ground);

// The plane's own axes AS DRAWN: forward is the nose.
CameraBasis drawn_attitude(const Flight& flight, double exaggeration);

// Where its model is drawn (AS DRAWN, core/model.hpp), with the propeller turned so far.
ModelPlace plane_place(const Flight& flight, double exaggeration, double propeller_rad);

// The propeller's angle, from 0 to 2 pi, this many seconds later with this motor, 0 to 1.
double propeller_after(double propeller_rad, double motor, double seconds);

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
