#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>
#include <optional>
#include <random>
#include <tuple>
#include <utility>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/flight.hpp"
#include "core/math.hpp"
#include "core/view3d.hpp"

using Catch::Matchers::WithinAbs;

// Expected values that are not worked out by hand are "of the model": a second writing of THE
// FLIGHT, THE STICK, THE KEYS and THE EYE IN FLIGHT in Python, from their description and with
// other steps (Runge-Kutta of 4th order; docs/plans/s49d-trial/stick/stick_model.py, at 240 steps
// a second; the steady speeds: check/steady.py beside it). For the jet the same model has its
// numbers (docs/plans/s49e-trial/jet_model.py).

namespace {

constexpr double degree = std::numbers::pi / 180.0;

std::optional<double> no_ground(lm::WorldPoint) { return std::nullopt; }

double climb_deg(const lm::Flight& flight) { return lm::climb_rad(flight) / degree; }
double bank_deg(const lm::Flight& flight) { return lm::bank_rad(flight) / degree; }
double heading_deg(const lm::Flight& flight) { return lm::heading_rad(flight) / degree; }

// How far up the picture looks.
double picture_deg(const lm::Flight& flight) {
    return std::asin(std::clamp(flight.eye_way.z, -1.0, 1.0)) / degree;
}
// Where the nose points, without the slip.
lm::vec3 nose_of(const lm::Flight& flight) {
    return std::cos(flight.alpha_rad) * flight.way +
           std::sin(flight.alpha_rad) * lm::cross(flight.right, flight.way);
}

double angle_between(lm::vec3 a, lm::vec3 b) {
    return std::atan2(lm::length(lm::cross(a, b)), lm::dot(a, b));
}

// Flies this long at 60 frames a second without ground, with these keys held, or until seen, which
// is called after each frame, returns true. Returns the seconds flown.
double hold(lm::Flight& flight, lm::HeldKeys keys, double seconds,
            const std::function<bool()>& seen = {}) {
    const int frames = static_cast<int>(std::lround(60.0 * seconds));
    for (int frame = 1; frame <= frames; ++frame) {
        REQUIRE_FALSE(lm::fly(flight, keys, 1.0 / 60.0, no_ground));
        if (seen && seen()) {
            return frame / 60.0;
        }
    }
    return seconds;
}

// At this speed, level or on a slope that it keeps, with the wings level.
lm::Flight flying(double speed_m_s, double motor, double slope_deg = 0.0, lm::vec3 at = {},
                  double heading = 0.0, const lm::PlaneKind& kind = lm::small_plane) {
    lm::Flight flight = lm::start_flight(at, heading, kind);
    flight.speed_m_s = speed_m_s;
    flight.motor = motor;
    const double climb = slope_deg * degree;
    flight.way = {std::sin(heading) * std::cos(climb), std::cos(heading) * std::cos(climb),
                  std::sin(climb)};
    flight.kept_climb_rad = climb;
    flight.eye_way = flight.way;
    flight.eye_up = lm::cross(flight.right, flight.way);
    return flight;
}

// Where a place is on screen, -1 to 1, x to the right and y up; w is its distance ahead.
struct OnScreen {
    double x, y, w;
};
OnScreen on_screen(const lm::FreeCamera& camera, lm::vec3 place) {
    const lm::vec4 clip = lm::view_projection(camera, 1.6, {}) *
                          lm::vec4{place.x, place.y, place.z, 1.0};
    return {clip.x / clip.w, clip.y / clip.w, clip.w};
}

}  // namespace

TEST_CASE("the lift is the table's, and goes on past both its ends") {
    // The points of JSBSim's table, but for the hysteresis.
    for (const auto& [angle, lift] :
         {std::pair{-0.09, -0.22}, {0.0, 0.25}, {0.09, 0.73}, {0.10, 0.83}, {0.12, 0.92},
          {0.14, 1.02}, {0.16, 1.08}, {0.17, 1.13}, {0.19, 1.19}, {0.21, 1.25}, {0.24, 1.35},
          {0.26, 1.44}, {0.28, 1.47}, {0.30, 1.43}, {0.32, 1.38}, {0.34, 1.30}, {0.36, 1.15}}) {
        CAPTURE(angle);
        CHECK_THAT(lm::lift_at(angle), WithinAbs(lift, 1e-12));
    }
    // By hand: half way between two points, a flat plate, and the mirror of 0.09.
    CHECK_THAT(lm::lift_at(0.15), WithinAbs(1.05, 1e-12));
    CHECK_THAT(lm::lift_at(0.60), WithinAbs(0.9320, 5e-5));  // sin(1.2)
    CHECK_THAT(lm::lift_at(-0.186), WithinAbs(-0.73, 1e-12));
}

TEST_CASE("a steady flight has the speed at which motor, drag, lift and weight balance") {
    struct Case {
        double motor, slope_deg, speed_m_s;
    };
    for (const Case& c : {Case{0.5, 0.0, 51.18}, Case{0.75, 0.0, 61.02}, Case{1.0, 0.0, 68.23},
                          Case{0.75, -5.0, 77.90}, Case{0.75, -10.0, 93.07},
                          Case{1.0, 4.0, 55.89}, Case{1.0, 6.0, 49.91}}) {
        CAPTURE(c.motor, c.slope_deg);
        lm::Flight flight = flying(61.0, c.motor, c.slope_deg);
        hold(flight, {}, 200.0);
        CHECK_THAT(flight.speed_m_s, WithinAbs(c.speed_m_s, 0.05));
        CHECK_THAT(climb_deg(flight), WithinAbs(c.slope_deg, 0.01));
    }
}

TEST_CASE("the jet has the speed at which its thrust, drag, lift and weight balance") {
    struct Case {
        double motor, slope_deg, speed_m_s;
    };
    // Of the model. Level, by hand, with the thrust along the path: 251.4 and 356.9.
    for (const Case& c : {Case{0.5, 0.0, 251.34}, Case{1.0, 0.0, 356.66},
                          Case{0.5, -10.0, 312.29}, Case{1.0, 10.0, 304.78}}) {
        CAPTURE(c.motor, c.slope_deg);
        lm::Flight flight = flying(250.0, c.motor, c.slope_deg, {}, 0.0, lm::jet_plane);
        hold(flight, {}, 200.0);
        CHECK_THAT(flight.speed_m_s, WithinAbs(c.speed_m_s, 0.05));
        CHECK_THAT(climb_deg(flight), WithinAbs(c.slope_deg, 0.01));
    }
}

TEST_CASE("the jet's highest lift carries it down to the speed worked out by hand") {
    // v = sqrt(2 m g / (air density * wing area * highest lift)), with 12,000 kg, 27.87 m2 and the
    // table's 1.47: 68.49 m/s.
    const double lift_n = 0.5 * 1.225 * 27.87 * 68.49 * 68.49 * lm::lift_at(lm::stall_angle_rad);
    CHECK_THAT(lift_n / (12000.0 * 9.81), WithinAbs(1.0, 1e-3));
    lm::Flight flight = flying(68.49, 0.0, 0.0, {}, 0.0, lm::jet_plane);
    flight.alpha_rad = lm::stall_angle_rad;
    CHECK_THAT(lm::load_g(flight), WithinAbs(1.0, 1e-3));
}

TEST_CASE("the jet starts level at its own speed and motor, and stays so") {
    lm::Flight flight = lm::start_flight({10.0, 20.0, 900.0}, 0.0, lm::jet_plane);
    CHECK(flight.kind == &lm::jet_plane);
    CHECK(flight.speed_m_s == 250.0);
    CHECK(flight.motor == 0.5);
    CHECK_THAT(lm::load_g(flight), WithinAbs(1.0, 1e-9));
    hold(flight, {}, 60.0);
    CHECK_THAT(flight.at.z, WithinAbs(900.0, 0.5));
    CHECK_THAT(flight.at.y, WithinAbs(15020.0, 60.0));  // 60 s at 250 m/s, a little faster at last
    CHECK(flight.motor == 0.5);
}

TEST_CASE("the jet answers its keys") {
    for (const auto& [keys, seconds, bank, climb] :
         {std::tuple{lm::HeldKeys{.right = true}, 0.3, 34.20, 0.0},
          {lm::HeldKeys{.up = true}, 0.5, 0.0, 9.665},
          {lm::HeldKeys{.down = true}, 0.5, 0.0, -11.439}}) {  // of the model
        CAPTURE(keys.right, keys.up, keys.down);
        lm::Flight flight = lm::start_flight({}, 0.0, lm::jet_plane);
        hold(flight, keys, seconds);
        hold(flight, {}, 5.0);
        CHECK_THAT(bank_deg(flight), WithinAbs(bank, 0.1));
        CHECK_THAT(climb_deg(flight), WithinAbs(climb, 0.05));
        // Without a key they stay, and the motor too.
        const double kept_bank = bank_deg(flight);
        const double kept_climb = climb_deg(flight);
        hold(flight, {}, 30.0);
        CHECK_THAT(bank_deg(flight), WithinAbs(kept_bank, 0.1));
        CHECK_THAT(climb_deg(flight), WithinAbs(kept_climb, 0.1));
        CHECK(flight.motor == 0.5);
    }
}

TEST_CASE("steeply banked, the jet keeps its height without a key and turns fast") {
    lm::Flight flight = lm::start_flight({}, 0.0, lm::jet_plane);
    hold(flight, {.right = true}, 5.0, [&] { return bank_deg(flight) >= 49.0; });
    hold(flight, {}, 2.0);
    const double bank = lm::bank_rad(flight);
    REQUIRE(bank > 70.0 * degree);  // more than a load of 2 or 3 carries
    REQUIRE(bank < 80.0 * degree);
    const double height = flight.at.z;
    double turned = 0.0;
    double by_hand = 0.0;
    double before = lm::heading_rad(flight);
    hold(flight, {}, 10.0, [&] {
        const double now = lm::heading_rad(flight);
        turned += std::remainder(now - before, 2.0 * std::numbers::pi);
        before = now;
        // Of any plane that turns level: g tan(bank) / v.
        by_hand += 9.81 * std::tan(lm::bank_rad(flight)) / flight.speed_m_s / 60.0;
        return false;
    });
    CHECK_THAT(flight.at.z, WithinAbs(height, 5.0));
    CHECK_THAT(turned / by_hand, WithinAbs(1.0, 0.01));
}

TEST_CASE("with W held a plane flies a reverse loop, which fits between its start and the ground") {
    struct Case {
        const lm::PlaneKind& kind;
        double seconds, lowest_m, load;
    };
    for (const Case& c : {Case{lm::small_plane, 13.54, 2707.8, -4.06},
                          Case{lm::jet_plane, 17.40, 1668.4, -11.44}}) {  // of the model
        CAPTURE(c.seconds);
        lm::Flight flight = lm::start_flight({0.0, 0.0, 3000.0}, 0.0, c.kind);
        double turned = 0.0;
        double lowest = 3000.0;
        double least_load = 0.0;
        lm::vec3 way = flight.way;
        const double loop_s = hold(flight, {.down = true}, 40.0, [&] {
            turned += angle_between(way, flight.way);
            way = flight.way;
            lowest = std::min(lowest, flight.at.z);
            least_load = std::min(least_load, lm::load_g(flight));
            return turned >= 2.0 * std::numbers::pi;
        });
        CHECK_THAT(loop_s, WithinAbs(c.seconds, 0.15));
        CHECK_THAT(lowest, WithinAbs(c.lowest_m, 5.0));
        CHECK_THAT(least_load, WithinAbs(c.load, 0.05));
        CHECK(3000.0 - lowest < c.kind.start_over_ground_m);
    }
}

TEST_CASE("S does not stall the jet, however long and slowly it is pulled") {
    for (const double speed : {40.0, 90.0, 250.0}) {
        for (const double roll_s : {0.0, 0.3}) {
            CAPTURE(speed, roll_s);
            lm::Flight flight = flying(speed, 0.5, 0.0, {}, 0.0, lm::jet_plane);
            hold(flight, {.right = true}, roll_s);
            bool stalled = false;
            hold(flight, {.up = true}, 20.0, [&] { return stalled = lm::stalled(flight); });
            CHECK_FALSE(stalled);
        }
    }
    // Falling over at the top of a climb takes it past the stall for a moment, but not by S.
    lm::Flight flight = flying(25.0, 0.0, 85.0, {}, 0.0, lm::jet_plane);
    double stalled_s = 0.0;
    hold(flight, {.up = true}, 20.0, [&] {
        stalled_s += lm::stalled(flight) ? 1.0 / 60.0 : 0.0;
        CHECK_FALSE(lm::pulled_into_stall(flight, {.up = true}));
        return false;
    });
    CHECK(stalled_s > 0.0);
    CHECK(stalled_s < 1.5);
}

TEST_CASE("a held key moves the stick to its end, and let go it goes back to the middle") {
    // Each part of the stick with the key to its end at 1, the key to the other and its value.
    struct Part {
        lm::HeldKeys to_end, back;
        double lm::Flight::* stick;
        double sense;
    };
    const lm::HeldKeys a{.left = true}, d{.right = true}, w{.down = true}, s{.up = true};
    const lm::HeldKeys q{.nose_left = true}, e{.nose_right = true};
    for (const Part& part :
         {Part{d, a, &lm::Flight::stick_roll, 1.0}, Part{a, d, &lm::Flight::stick_roll, -1.0},
          Part{s, w, &lm::Flight::stick_pitch, 1.0}, Part{w, s, &lm::Flight::stick_pitch, -1.0},
          Part{e, q, &lm::Flight::stick_yaw, 1.0}, Part{q, e, &lm::Flight::stick_yaw, -1.0}}) {
        const auto after = [](lm::Flight flight, lm::HeldKeys keys, double seconds) {
            REQUIRE_FALSE(lm::fly(flight, keys, seconds, no_ground));
            return flight;
        };
        const auto check = [&part](const lm::Flight& flight, double stick) {
            CHECK_THAT(flight.*part.stick, WithinAbs(part.sense * stick, 1e-9));
        };
        CAPTURE(part.to_end.left, part.to_end.right, part.to_end.up, part.to_end.down,
                part.to_end.nose_left, part.to_end.nose_right);
        // By hand: 0.30 s out and 0.08 s back.
        const lm::Flight level = lm::start_flight({}, 0.0);
        check(after(level, part.to_end, 0.15), 0.5);
        const lm::Flight at_end = after(level, part.to_end, 0.30);
        check(at_end, 1.0);
        check(after(at_end, part.to_end, 0.30), 1.0);
        check(after(at_end, {}, 0.04), 0.5);
        check(after(at_end, {}, 0.08), 0.0);
        check(after(at_end, part.back, 0.08), 0.0);
        check(after(at_end, part.back, 0.23), -0.5);
    }
    // By hand: 250 (0.25 - 0.1 (1 - exp(-2.5))).
    lm::Flight rolling = lm::start_flight({}, 0.0);
    lm::fly(rolling, d, 0.25, no_ground);
    CHECK_THAT(rolling.roll_rad_s / degree, WithinAbs(39.55, 0.2));
}

TEST_CASE("a key let go leaves the nose where it is") {
    for (const auto& [pitch, seconds] :
         {std::pair{1.0, 0.1}, {1.0, 0.3}, {1.0, 0.5}, {1.0, 1.0}, {-1.0, 0.5}}) {
        CAPTURE(pitch, seconds);
        lm::Flight flight = lm::start_flight({}, 0.0);
        hold(flight, {.down = pitch < 0.0, .up = pitch > 0.0}, seconds);
        double farthest = pitch * picture_deg(flight);
        double comes_back = 0.0;
        hold(flight, {}, 3.0, [&] {
            const double now = pitch * picture_deg(flight);
            farthest = std::max(farthest, now);
            comes_back = std::max(comes_back, farthest - now);
            return false;
        });
        CHECK(comes_back <= 0.15);  // 0.07 of the model
    }
}

TEST_CASE("the picture answers the stick at once") {
    lm::Flight flight = lm::start_flight({}, 0.0);
    hold(flight, {.up = true}, 1.0);
    CHECK_THAT(picture_deg(flight), WithinAbs(18.14, 0.15));  // both of the model
    hold(flight, {}, 0.5);
    CHECK_THAT(picture_deg(flight), WithinAbs(23.68, 0.1));
}

TEST_CASE("the stick turns the nose by at most 45 degrees a second") {
    // The load alone would let it turn by 67 at this speed.
    lm::Flight flight = flying(20.0, 0.0);
    double fastest = 0.0;
    hold(flight, {.down = true}, 1.0, [&] {
        fastest = std::max(fastest, -flight.nose_rad_s / degree);
        return false;
    });
    CHECK_THAT(fastest, WithinAbs(45.0, 0.1));
}

TEST_CASE("let go near the vertical the plane keeps the climb it comes to") {
    lm::Flight flight = flying(85.0, 1.0);
    CHECK(hold(flight, {.up = true}, 9.0, [&] { return climb_deg(flight) > 75.0; }) < 9.0);
    hold(flight, {}, 2.0);
    CHECK_THAT(climb_deg(flight), WithinAbs(81.25, 0.4));  // of the model
}

TEST_CASE("a held key rolls the plane or turns its nose up or down") {
    for (const double side : {1.0, -1.0}) {
        for (const auto& [seconds, bank, within] :
             {std::tuple{0.1, 1.583, 0.05}, {0.5, 29.25, 0.1}}) {  // of the model
            CAPTURE(side, seconds);
            lm::Flight flight = lm::start_flight({}, 0.0);
            hold(flight, {.left = side < 0.0, .right = side > 0.0}, seconds);
            hold(flight, {}, 1.0);
            CHECK_THAT(bank_deg(flight), WithinAbs(side * bank, within));
        }
    }
    for (const auto& [up, seconds, climb, within] :
         {std::tuple{true, 0.5, 10.03, 0.1}, {false, 0.5, -17.16, 0.1},
          {true, 0.1, 0.547, 0.05}}) {  // of the model
        CAPTURE(up, seconds);
        lm::Flight flight = lm::start_flight({}, 0.0);
        hold(flight, {.down = !up, .up = up}, seconds);
        hold(flight, {}, 5.0);
        CHECK_THAT(climb_deg(flight), WithinAbs(climb, within));
    }
}

TEST_CASE("without a key bank, climb and motor stay as they are") {
    const auto check_stays = [](lm::Flight& flight) {
        const lm::Flight before = flight;
        double off_bank = 0.0;  // the most at any moment
        double off_climb = 0.0;
        hold(flight, {}, 35.0, [&] {
            off_bank = std::max(off_bank, std::abs(bank_deg(flight) - bank_deg(before)));
            off_climb = std::max(off_climb, std::abs(climb_deg(flight) - climb_deg(before)));
            return false;
        });
        CHECK(off_bank < 0.1);
        CHECK(off_climb < 0.1);
        CHECK(flight.motor == before.motor);
    };
    for (const lm::HeldKeys& keys : {lm::HeldKeys{.right = true}, lm::HeldKeys{.left = true},
                                     lm::HeldKeys{.up = true}, lm::HeldKeys{.down = true}}) {
        CAPTURE(keys.left, keys.right, keys.up, keys.down);
        lm::Flight flight = lm::start_flight({}, 0.0);
        hold(flight, keys, 0.5);
        hold(flight, {}, 5.0);
        check_stays(flight);
    }
    // A climbing turn.
    lm::Flight flight = flying(61.0, 1.0);
    hold(flight, {.up = true}, 0.5);
    hold(flight, {.right = true}, 0.5);
    hold(flight, {}, 5.0);
    CHECK_THAT(bank_deg(flight), WithinAbs(29.24, 0.1));  // of the model
    CHECK_THAT(climb_deg(flight), WithinAbs(10.05, 0.1));
    check_stays(flight);
}

TEST_CASE("the climb that a steep bank leaves is the one that is kept") {
    lm::Flight flight = lm::start_flight({}, 0.0);
    hold(flight, {.right = true}, 1.1);
    hold(flight, {}, 8.0);
    CHECK_THAT(bank_deg(flight), WithinAbs(74.2, 0.4));  // all four of the model
    CHECK_THAT(climb_deg(flight), WithinAbs(-27.0, 0.7));
    CHECK(hold(flight, {.left = true}, 5.0,
               [&] { return bank_deg(flight) < 11.5; }) < 5.0);
    hold(flight, {}, 1.0);
    CHECK_THAT(climb_deg(flight), WithinAbs(-27.4, 0.7));
    hold(flight, {}, 10.0);
    CHECK_THAT(climb_deg(flight), WithinAbs(-27.4, 0.7));
}

TEST_CASE("too slow for its climb the plane drops its nose and keeps the climb it comes to") {
    lm::Flight flight = lm::start_flight({}, 0.0);
    hold(flight, {.up = true}, 1.0);
    hold(flight, {}, 5.0);
    CHECK_THAT(climb_deg(flight), WithinAbs(22.69, 0.1));  // both of the model
    hold(flight, {}, 35.0);
    CHECK_THAT(climb_deg(flight), WithinAbs(-7.09, 0.1));
}

TEST_CASE("a banked plane turns as its bank and speed say") {
    lm::Flight flight = lm::start_flight({}, 0.0);
    hold(flight, {.right = true}, 0.5);
    hold(flight, {}, 1.0);
    const double before = heading_deg(flight);
    hold(flight, {}, 5.0);
    // Of the model. By hand 5 s of g tan(bank) / v give 25.90.
    CHECK_THAT(heading_deg(flight) - before, WithinAbs(25.88, 0.1));
    CHECK_THAT(climb_deg(flight), WithinAbs(0.0, 0.1));
}

TEST_CASE("S held flies a loop, but not from too low a speed") {
    SECTION("from cruising speed, with the motor raised") {
        lm::Flight flight = lm::start_flight({}, 0.0);
        hold(flight, {.more = true}, 1.0);
        double turned = 0.0;
        double top = 0.0;
        double slowest = flight.speed_m_s;
        double most_load = 0.0;
        lm::vec3 way = flight.way;
        const double seconds = hold(flight, {.up = true}, 30.0, [&] {
            turned += angle_between(way, flight.way);
            way = flight.way;
            top = std::max(top, flight.at.z);
            slowest = std::min(slowest, flight.speed_m_s);
            most_load = std::max(most_load, lm::load_g(flight));
            return turned >= 2.0 * std::numbers::pi;
        });
        // Of the model.
        CHECK_THAT(seconds, WithinAbs(13.19, 0.1));
        CHECK_THAT(top, WithinAbs(161.62, 0.5));
        CHECK_THAT(slowest, WithinAbs(20.76, 0.1));
        CHECK_THAT(most_load, WithinAbs(4.10, 0.03));
    }
    SECTION("from 50 m/s") {
        lm::Flight flight = flying(50.0, 0.5);
        double steepest = 0.0;
        hold(flight, {.up = true, .more = true}, 14.0, [&] {
            steepest = std::max(steepest, climb_deg(flight));
            return false;
        });
        CHECK(steepest < 70.0);  // 60.4 of the model
        CHECK(steepest > 40.0);  // it did pull up
    }
}

TEST_CASE("D held rolls the plane all the way round") {
    lm::Flight flight = flying(61.0, 1.0);
    double rolled = 0.0;
    double before = 0.0;
    const double seconds = hold(flight, {.right = true}, 20.0, [&] {
        const double now = lm::bank_rad(flight);
        rolled += std::remainder(now - before, 2.0 * std::numbers::pi);
        before = now;
        return rolled >= 2.0 * std::numbers::pi;
    });
    CHECK_THAT(seconds, WithinAbs(4.88, 0.05));  // of the model
    CHECK_THAT(flight.at.z, WithinAbs(-36.6, 1.0));
}

TEST_CASE("the jet flies a loop and a roll") {
    lm::Flight flight = lm::start_flight({}, 0.0, lm::jet_plane);
    hold(flight, {.more = true}, 1.0);
    double turned = 0.0;
    double top = 0.0;
    double slowest = flight.speed_m_s;
    double most_load = 0.0;
    lm::vec3 way = flight.way;
    const double loop_s = hold(flight, {.up = true}, 40.0, [&] {
        turned += angle_between(way, flight.way);
        way = flight.way;
        top = std::max(top, flight.at.z);
        slowest = std::min(slowest, flight.speed_m_s);
        most_load = std::max(most_load, lm::load_g(flight));
        return turned >= 2.0 * std::numbers::pi;
    });
    // All of the model.
    CHECK_THAT(loop_s, WithinAbs(14.82, 0.15));
    CHECK_THAT(top, WithinAbs(1005.4, 3.0));
    CHECK_THAT(slowest, WithinAbs(195.04, 0.3));
    CHECK_THAT(most_load, WithinAbs(10.92, 0.05));

    lm::Flight rolling = flying(250.0, 1.0, 0.0, {}, 0.0, lm::jet_plane);
    double rolled = 0.0;
    double before = 0.0;
    const double roll_s = hold(rolling, {.right = true}, 20.0, [&] {
        const double now = lm::bank_rad(rolling);
        rolled += std::remainder(now - before, 2.0 * std::numbers::pi);
        before = now;
        return rolled >= 2.0 * std::numbers::pi;
    });
    CHECK_THAT(roll_s, WithinAbs(2.225, 0.03));
    CHECK_THAT(rolling.at.z, WithinAbs(-11.7, 1.0));
}

TEST_CASE("pulled too hard when slow the plane stalls, and flies again when let go") {
    lm::Flight flight = flying(32.0, 0.0);
    hold(flight, {.up = true}, 10.0);
    CHECK(lm::stalled(flight));
    CHECK(lm::pulled_into_stall(flight, {.up = true}));
    CHECK_FALSE(lm::pulled_into_stall(flight, {}));
    CHECK_THAT(flight.at.z, WithinAbs(-56.6, 1.0));  // of the model
    hold(flight, {}, 0.4);
    CHECK_FALSE(lm::stalled(flight));  // after 0.26 s of the model
    hold(flight, {}, 4.6);
    CHECK_THAT(flight.speed_m_s, WithinAbs(32.17, 0.2));  // of the model
}

TEST_CASE("S stalls the plane only once the stick pulls") {
    // Slow, and the stick still pushed: until it is past the middle S does what no key does.
    lm::Flight pulled = flying(10.0, 0.0);
    pulled.alpha_rad = lm::held_angle_rad;
    pulled.stick_pitch = -0.5;
    lm::Flight let_go = pulled;
    lm::fly(pulled, {.up = true}, 1.0 / 120.0, no_ground);
    lm::fly(let_go, {}, 1.0 / 120.0, no_ground);
    CHECK(pulled.stick_pitch < 0.0);
    CHECK(pulled.nose_rad_s == let_go.nose_rad_s);
    hold(pulled, {.up = true}, 0.5);
    CHECK(lm::stalled(pulled));
}

TEST_CASE("the rudder swings the nose to its side, and goes back to the middle") {
    for (const double side : {1.0, -1.0}) {
        CAPTURE(side);
        lm::Flight flight = lm::start_flight({}, 0.0);
        hold(flight, {.nose_left = side < 0.0, .nose_right = side > 0.0}, 3.0);
        // Of the model.
        CHECK_THAT(flight.slip_rad / degree, WithinAbs(side * 14.0, 0.05));
        CHECK_THAT(heading_deg(flight), WithinAbs(side * 5.81, 0.1));
        CHECK_THAT(flight.speed_m_s, WithinAbs(57.91, 0.05));
        hold(flight, {}, 3.0);
        CHECK_THAT(flight.slip_rad / degree, WithinAbs(0.0, 0.01));
    }
}

TEST_CASE("a flight is the same at every frame rate") {
    const auto keys_at = [](double s) {
        const auto within = [s](double from, double to) {
            return s > from - 1e-6 && s < to - 1e-6;
        };
        return lm::HeldKeys{.left = within(26.0, 26.5),
                            .right = within(16.0, 21.0),
                            .down = within(34.0, 35.0),
                            .up = within(1.0, 14.0) || within(28.0, 30.0),
                            .more = within(0.0, 1.0)};
    };
    for (const int frames_per_s : {30, 60, 144}) {
        CAPTURE(frames_per_s);
        lm::Flight flight = lm::start_flight({0.0, 0.0, 2000.0}, 0.0);
        int frame = 0;
        const auto fly_until = [&](int seconds) {
            for (; frame < seconds * frames_per_s; ++frame) {
                REQUIRE_FALSE(lm::fly(flight, keys_at(static_cast<double>(frame) / frames_per_s),
                                      1.0 / frames_per_s, no_ground));
            }
        };
        // Of the model.
        fly_until(14);
        CHECK(lm::length(flight.at - lm::vec3{0.0, 236.33, 1981.52}) < 0.5);
        fly_until(40);
        CHECK(lm::length(flight.at - lm::vec3{-349.0, 541.2, 1778.5}) < 12.0);
        CHECK_THAT(flight.speed_m_s, WithinAbs(81.34, 0.6));
    }
}

TEST_CASE("a flight in the jet is the same at every frame rate") {
    // The keys of the flight above, up to 14 s.
    for (const int frames_per_s : {30, 60, 144}) {
        CAPTURE(frames_per_s);
        lm::Flight flight = lm::start_flight({0.0, 0.0, 2000.0}, 0.0, lm::jet_plane);
        for (int frame = 0; frame < 14 * frames_per_s; ++frame) {
            const bool first = frame < frames_per_s;
            REQUIRE_FALSE(lm::fly(flight, {.up = !first, .more = first}, 1.0 / frames_per_s,
                                  no_ground));
        }
        // Of the model.
        CHECK(lm::length(flight.at - lm::vec3{0.0, 279.53, 2208.47}) < 1.0);
        CHECK_THAT(flight.speed_m_s, WithinAbs(224.74, 0.3));
    }
}

TEST_CASE("whatever the keys, load, numbers and axes stay in order") {
    double least = 0.0;
    double most = 0.0;
    double furthest = 0.0;  // from unit vectors at right angles
    bool finite = true;
    for (unsigned seed = 1; seed <= 20; ++seed) {
        std::mt19937 random(seed);
        const auto one_of = [&random](unsigned count) {
            return static_cast<unsigned>(random() % count);
        };
        lm::Flight flight = flying(61.0, one_of(101) / 100.0);
        lm::HeldKeys keys;
        double left_s = 0.0;
        hold(flight, keys, 1.0 / 60.0);
        for (int frame = 0; frame < 60 * 60; ++frame) {
            if (left_s <= 0.0) {
                left_s = 0.1 + one_of(2901) / 1000.0;
                const unsigned pitch = one_of(4);  // half of the time up
                const unsigned roll = one_of(3);
                const unsigned yaw = one_of(4);
                const unsigned motor = one_of(3);
                keys = {.left = roll == 1, .right = roll == 2, .down = pitch == 1,
                        .up = pitch >= 2, .more = motor == 1, .less = motor == 2,
                        .nose_left = yaw == 1, .nose_right = yaw == 2};
            }
            left_s -= 1.0 / 60.0;
            lm::fly(flight, keys, 1.0 / 60.0, no_ground);
            const double load = lm::load_g(flight);
            least = std::min(least, load);
            most = std::max(most, load);
            finite = finite && std::isfinite(load) && std::isfinite(lm::length(flight.at)) &&
                     std::isfinite(flight.slip_rad) && std::isfinite(flight.kept_climb_rad) &&
                     std::isfinite(flight.nose_rad_s) &&
                     std::isfinite(lm::length(flight.eye_way)) &&
                     std::isfinite(lm::length(flight.eye_up));
            for (const double off :
                 {lm::length(flight.way) - 1.0, lm::length(flight.right) - 1.0,
                  lm::dot(flight.way, flight.right), lm::length(flight.eye_way) - 1.0,
                  lm::length(flight.eye_up) - 1.0, lm::dot(flight.eye_way, flight.eye_up)}) {
                furthest = std::max(furthest, std::abs(off));
            }
        }
    }
    CHECK(finite);
    CHECK(least > -4.2);  // -4.01 and 4.21 of the model
    CHECK(most < 4.3);
    CHECK(least < -3.0);  // the keys did something
    CHECK(most > 3.0);
    CHECK(furthest < 1e-12);
}

TEST_CASE("straight up and down, at rest and upside down nothing divides by zero") {
    for (const double slope_deg : {90.0, -90.0, 0.0}) {
        for (const double speed_m_s : {0.0, 61.0}) {
            for (const bool upside_down : {false, true}) {
                CAPTURE(slope_deg, speed_m_s, upside_down);
                lm::Flight flight = flying(speed_m_s, 0.0, slope_deg);
                if (upside_down) {
                    flight.right = flight.right * -1.0;
                }
                hold(flight, {}, 20.0, [&] {
                    REQUIRE(std::isfinite(lm::length(flight.at)));
                    REQUIRE_THAT(lm::length(flight.right), WithinAbs(1.0, 1e-12));
                    REQUIRE_THAT(lm::dot(flight.right, flight.way), WithinAbs(0.0, 1e-12));
                    REQUIRE_THAT(lm::dot(flight.eye_up, flight.eye_way), WithinAbs(0.0, 1e-12));
                    return false;
                });
                // The eye does not go on looking up at a plane that falls.
                CHECK(lm::dot(flight.eye_way, nose_of(flight)) > 0.99);
            }
        }
    }
    // Exactly on its side and at its kept climb, what is missing of the climb is 0 / 0 but for the
    // least u.
    lm::Flight side = lm::start_flight({}, 0.0);
    side.right = {0.0, 0.0, -1.0};
    hold(side, {}, 0.1);
    CHECK(std::isfinite(side.speed_m_s));
    CHECK(std::isfinite(side.nose_rad_s));
}

TEST_CASE("a plane that hardly moves falls as one with the least speed does") {
    lm::Flight flight = lm::start_flight({}, 0.0);
    flight.speed_m_s = 0.5;
    flight.motor = 0.0;
    hold(flight, {}, 0.1);
    CHECK_THAT(flight.speed_m_s, WithinAbs(1.101, 0.0005));  // both of the model
    CHECK_THAT(climb_deg(flight), WithinAbs(-62.944, 0.002));
}

TEST_CASE("two opposite keys are none") {
    lm::Flight flight = lm::start_flight({}, 0.0);
    hold(flight, {.left = true, .right = true, .down = true, .up = true, .more = true,
                  .less = true, .nose_left = true, .nose_right = true}, 1.0);
    CHECK(lm::bank_rad(flight) == 0.0);
    CHECK(flight.slip_rad == 0.0);
    CHECK(flight.motor == 0.75);
    // The start is not exactly in balance.
    CHECK_THAT(climb_deg(flight), WithinAbs(0.0, 0.01));
}

TEST_CASE("two keys set the motor") {
    const auto motor_after = [](lm::HeldKeys keys, double seconds) {
        lm::Flight flight = lm::start_flight({}, 0.0);
        hold(flight, keys, seconds);
        return flight.motor;
    };
    CHECK_THAT(motor_after({.more = true}, 0.4), WithinAbs(0.85, 1e-12));
    CHECK_THAT(motor_after({.less = true}, 0.4), WithinAbs(0.65, 1e-12));
    CHECK(motor_after({.more = true}, 5.0) == 1.0);
    CHECK(motor_after({.less = true}, 5.0) == 0.0);
}

TEST_CASE("a crash is found within a step of the ground") {
    // Frames as long as the app lets them be.
    const auto until_crash = [](lm::Flight& flight, const lm::TrueGround& ground) {
        for (int frame = 0; frame < 600; ++frame) {
            if (lm::fly(flight, {}, 0.1, ground)) {
                return true;
            }
        }
        return false;
    };
    SECTION("a dive onto flat ground") {
        lm::Flight flight = flying(61.0, 0.75, -40.0, {0.0, 0.0, 700.0});
        CHECK(until_crash(flight, [](lm::WorldPoint) { return std::optional(400.0); }));
        CHECK(flight.at.z < 402.0);
        CHECK(flight.at.z > 401.0);
    }
    SECTION("a wall") {
        lm::Flight flight = lm::start_flight({0.0, 0.0, 300.0}, 0.0);
        CHECK(until_crash(flight, [](lm::WorldPoint at) {
            return std::optional(at.y < 500.0 ? 0.0 : 1000.0);
        }));
        CHECK(flight.at.y >= 500.0);
        CHECK(flight.at.y < 500.6);
    }
    SECTION("no ground") {
        lm::Flight flight = flying(61.0, 0.75, -40.0, {0.0, 0.0, 300.0});
        CHECK_FALSE(until_crash(flight, no_ground));
        CHECK(flight.at.z < -1000.0);
    }
}

TEST_CASE("the eye flies behind the plane and looks where it is drawn to fly") {
    for (const double exaggeration : {1.0, 2.0, 20.0}) {
        for (const double climb : {-80.0, -40.0, -10.0, 0.0, 10.0, 25.0, 80.0}) {
            CAPTURE(exaggeration, climb);
            const lm::Flight flight =
                flying(61.0, 0.75, climb, {3000.0, -2000.0, 450.0}, 130.0 * degree);
            const lm::FreeCamera camera = lm::chase_camera(flight, exaggeration);
            // Where the plane is drawn.
            const OnScreen plane = on_screen(camera, {3000.0, -2000.0, 450.0 * exaggeration});
            CHECK_THAT(plane.w, WithinAbs(30.0, 1e-9));
            CHECK_THAT(plane.x, WithinAbs(0.0, 1e-9));
            CHECK_THAT(plane.y, WithinAbs(-4.2 / 30.0 / std::tan(22.5 * degree), 1e-9));  // -0.338
            // A second later the plane is further along the line of sight.
            const lm::vec3 way{std::sin(130.0 * degree) * std::cos(climb * degree),
                               std::cos(130.0 * degree) * std::cos(climb * degree),
                               std::sin(climb * degree) * exaggeration};
            CHECK_THAT(lm::dot(camera.axes.forward, lm::normalize(way)), WithinAbs(1.0, 1e-12));
            CHECK_THAT(camera.axes.right.z, WithinAbs(0.0, 1e-12));  // the wings are level
        }
    }
    const lm::FreeCamera climbing = lm::chase_camera(flying(61.0, 0.75, 10.0), 2.0);
    CHECK_THAT(std::asin(climbing.axes.forward.z) / degree, WithinAbs(19.43, 0.005));  // by hand
}

TEST_CASE("the picture tilts with the plane") {
    lm::Flight flight = lm::start_flight({0.0, 0.0, 1000.0}, 0.0);
    hold(flight, {.right = true}, 0.5);
    hold(flight, {}, 2.0);
    for (const double exaggeration : {1.0, 2.0}) {
        CAPTURE(exaggeration);
        const lm::FreeCamera camera = lm::chase_camera(flight, exaggeration);
        const lm::CameraBasis plane = lm::drawn_attitude(flight, exaggeration);
        const lm::vec3 at{flight.at.x, flight.at.y, exaggeration * flight.at.z};
        const auto tip = [&](double x) {
            return on_screen(camera, at + x * plane.right + 1.21 * plane.up);
        };
        CHECK_THAT(tip(5.5).y, WithinAbs(tip(-5.5).y, 1e-3));
        CHECK(tip(5.5).x > tip(-5.5).x + 0.1);
    }
    lm::Flight over = lm::start_flight({}, 0.0);
    hold(over, {.right = true}, 2.4);
    hold(over, {}, 2.0);
    CHECK(lm::chase_camera(over, 2.0).axes.up.z < 0.0);
}

TEST_CASE("the eye turns at most by a quarter turn a second") {
    // Straight up it stops in the air and falls over.
    lm::Flight flight = flying(61.0, 0.0, 80.0);
    double fastest_way = 0.0;
    double fastest_eye = 0.0;
    lm::Flight before = flight;
    for (int step = 0; step < 12 * 120; ++step) {
        lm::fly(flight, {}, 1.0 / 120.0, no_ground);
        const auto by_the_second = [](lm::vec3 from, lm::vec3 to) {
            return 120.0 * angle_between(from, to) / degree;
        };
        fastest_way = std::max(fastest_way, by_the_second(before.way, flight.way));
        fastest_eye = std::max(fastest_eye, by_the_second(before.eye_way, flight.eye_way));
        before = flight;
    }
    CHECK(fastest_way > 300.0);  // 347 of the model
    CHECK(fastest_eye > 89.0);
    CHECK(fastest_eye <= 90.1);

    // From a look straight back too, where every turn is as short.
    lm::Flight level = lm::start_flight({}, 0.0);
    lm::Flight a_step_on = level;
    lm::fly(a_step_on, {}, 1.0 / 120.0, no_ground);
    level.eye_way = nose_of(a_step_on) * -1.0;
    level.eye_up = lm::cross(level.eye_way, a_step_on.right);
    const lm::vec3 back = level.eye_way;
    lm::fly(level, {}, 1.0 / 120.0, no_ground);
    CHECK_THAT(angle_between(back, level.eye_way) / degree, WithinAbs(0.75, 1e-9));
    hold(level, {}, 6.0);
    CHECK(lm::dot(level.eye_way, nose_of(level)) > 1.0 - 1e-9);
}

TEST_CASE("the eye rolls towards the wings, not at once") {
    // Its roll in the first step of 1/120 s, from a horizon that is this far off the wings. By
    // hand: 20 degrees (1 - exp(-1 / 24)), and for 90 degrees no more than 4 rad/s.
    const auto rolled_deg = [](double off_deg) {
        lm::Flight flight = lm::start_flight({}, 0.0);
        const lm::vec3 right = lm::cross(flight.eye_way, flight.eye_up);
        flight.eye_up = std::cos(off_deg * degree) * flight.eye_up +
                        std::sin(off_deg * degree) * right;
        const lm::vec3 before = flight.eye_up;
        lm::fly(flight, {}, 1.0 / 120.0, no_ground);
        return angle_between(before, flight.eye_up) / degree;
    };
    CHECK_THAT(rolled_deg(20.0), WithinAbs(0.8162, 0.002));
    CHECK_THAT(rolled_deg(90.0), WithinAbs(1.9099, 0.002));

    // Looking along the wings' up it has nothing to roll to: its up stays along the wing.
    lm::Flight flight = lm::start_flight({}, 0.0);
    flight.eye_way = lm::cross(flight.right, flight.way);
    flight.eye_up = flight.right;
    lm::fly(flight, {}, 1.0 / 120.0, no_ground);
    CHECK_THAT(lm::dot(flight.eye_up, flight.right), WithinAbs(1.0, 1e-9));
}

TEST_CASE("the camera ahead is where the eye will be with the same keys held") {
    for (const lm::HeldKeys& keys : {lm::HeldKeys{.up = true}, lm::HeldKeys{.right = true},
                                     lm::HeldKeys{}}) {
        CAPTURE(keys.up, keys.right);
        lm::Flight flight = lm::start_flight({100.0, 200.0, 900.0}, 1.0);
        hold(flight, keys, 1.0);
        const lm::FreeCamera ahead = lm::camera_ahead(flight, keys, 2.0);
        hold(flight, keys, 1.5);
        const lm::FreeCamera later = lm::chase_camera(flight, 2.0);
        CHECK(lm::length(ahead.eye - later.eye) < 1e-9);
        CHECK(lm::length(ahead.axes.forward - later.axes.forward) < 1e-9);
        CHECK(lm::length(ahead.axes.right - later.axes.right) < 1e-9);
        CHECK(lm::length(ahead.axes.up - later.axes.up) < 1e-9);
    }
}

TEST_CASE("the nose is drawn off the line of flight by its two angles") {
    lm::Flight flight = lm::start_flight({}, 0.0);
    flight.alpha_rad = 0.2;
    flight.slip_rad = 0.1;
    for (const double exaggeration : {1.0, 2.0}) {
        CAPTURE(exaggeration);
        const lm::CameraBasis axes = lm::drawn_attitude(flight, exaggeration);
        // By hand: sin(0.1), cos(0.1) cos(0.2) and cos(0.1) sin(0.2).
        CHECK_THAT(axes.forward.x, WithinAbs(0.0998, 5e-5));
        CHECK_THAT(axes.forward.y, WithinAbs(0.9752, 5e-5));
        CHECK_THAT(axes.forward.z, WithinAbs(0.1977, 5e-5));
        CHECK(lm::length(lm::cross(axes.right, axes.forward) - axes.up) < 1e-12);
    }
    // In a climb it stands off the drawn line: 10 degrees at 2x are 19.43, and 0.1 rad 5.73 more.
    lm::Flight climbing = flying(61.0, 0.75, 10.0);
    climbing.alpha_rad = 0.1;
    CHECK_THAT(std::asin(lm::drawn_attitude(climbing, 2.0).forward.z) / degree,
               WithinAbs(25.16, 0.01));
}

TEST_CASE("after a flight the view looks at the land ahead, or at the nearest") {
    // The land ends at the cell centre 50,150 m: ten cells are cut on each side.
    const lm::MapExtent land = lm::shown_extent({.nx = 512, .ny = 512, .dx = 100.0});
    const auto ahead = [&land](double x, double y, double heading) {
        return lm::place_ahead(lm::start_flight({x, y, 800.0}, heading * degree), land);
    };
    const auto check = [](lm::WorldPoint place, double x, double y) {
        CHECK_THAT(place.x, WithinAbs(x, 1e-6));
        CHECK_THAT(place.y, WithinAbs(y, 1e-6));
    };
    check(ahead(30000.0, 20000.0, 90.0), 31500.0, 20000.0);
    check(ahead(49500.0, 20000.0, 90.0), 50150.0, 20000.0);
    check(ahead(56000.0, 20000.0, 0.0), 50150.0, 21500.0);
}
