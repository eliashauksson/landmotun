#include <algorithm>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <numbers>
#include <optional>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/flight.hpp"
#include "core/math.hpp"
#include "core/view3d.hpp"

using Catch::Matchers::WithinAbs;

// Expected values are roots of the equation of THE FLIGHT, a rate times a time by hand, or come
// from a second writing of the rules in Python (docs/plans/s49c-plan.md, What was tried).

namespace {

constexpr double degree = std::numbers::pi / 180.0;

std::optional<double> no_ground(lm::WorldPoint) { return std::nullopt; }

// Flies this long at 60 frames a second without ground, with these keys held; seen is called
// after each frame with the time.
void hold(lm::Flight& flight, lm::HeldKeys keys, double seconds,
          const std::function<void(double)>& seen = {}) {
    const int frames = static_cast<int>(std::lround(60.0 * seconds));
    for (int frame = 1; frame <= frames; ++frame) {
        REQUIRE_FALSE(lm::fly(flight, keys, 1.0 / 60.0, no_ground));
        if (seen) {
            seen(frame / 60.0);
        }
    }
}

lm::Flight with_motor(double motor) {
    lm::Flight flight = lm::start_flight({}, 0.0);
    flight.motor = motor;
    return flight;
}

}  // namespace

TEST_CASE("a steady flight has the speed at which motor, drag and weight balance") {
    struct Case {
        double motor, climb_deg, speed_m_s;
    };
    for (const Case& c : {Case{1.0, 0.0, 68.23}, Case{0.75, 0.0, 61.01}, Case{0.5, 0.0, 51.13},
                          Case{0.75, -5.0, 77.89}, Case{0.75, -10.0, 93.05},
                          Case{1.0, 4.0, 55.86}, Case{1.0, 6.0, 49.84}}) {
        CAPTURE(c.motor, c.climb_deg);
        lm::Flight flight = with_motor(c.motor);
        flight.climb_rad = c.climb_deg * degree;
        hold(flight, {}, 300.0);
        CHECK_THAT(flight.speed_m_s, WithinAbs(c.speed_m_s, 0.05));
        CHECK(flight.climb_rad == c.climb_deg * degree);
    }
}

TEST_CASE("the tightest turn at full power") {
    for (const double side : {1.0, -1.0}) {
        lm::Flight flight = with_motor(1.0);
        const lm::HeldKeys keys{.left = side < 0.0, .right = side > 0.0};
        hold(flight, keys, 120.0);
        CHECK_THAT(flight.bank_rad, WithinAbs(side * 60.0 * degree, 1e-6));
        CHECK_THAT(flight.speed_m_s, WithinAbs(59.34, 0.1));
        const double before = flight.heading_rad;
        hold(flight, keys, 1.0);
        CHECK_THAT((flight.heading_rad - before) / degree, WithinAbs(side * 16.41, 0.05));
    }
}

TEST_CASE("a flight is the same at every frame rate") {
    struct Row {
        double from_s;
        lm::HeldKeys keys;
        std::optional<double> motor;  // set at that moment
    };
    const std::initializer_list<Row> script = {
        {3.0, {.right = true}, {}},  {3.5, {}, {}},
        {12.0, {.left = true}, {}},  {12.5, {}, {}},
        {15.0, {.down = true}, {}},  {15.5, {}, {}},
        {22.0, {.up = true}, 1.0},   {23.0, {}, {}},
        {30.0, {.left = true}, {}},  {31.0, {}, {}},
        {36.0, {.right = true}, {}}, {37.0, {}, {}},
        {40.0, {.down = true}, 0.5}, {41.0, {}, {}},
        {50.0, {.right = true, .up = true}, {}}, {50.5, {}, {}}};
    for (const int frames_per_s : {30, 60, 144}) {
        CAPTURE(frames_per_s);
        lm::Flight flight = lm::start_flight({}, 0.0);
        const Row* next = script.begin();
        lm::HeldKeys keys;
        for (int frame = 0; frame < 60 * frames_per_s; ++frame) {
            if (next != script.end() &&
                next->from_s <= static_cast<double>(frame) / frames_per_s + 1e-9) {
                keys = next->keys;
                flight.motor = next->motor.value_or(flight.motor);
                ++next;
            }
            REQUIRE_FALSE(lm::fly(flight, keys, 1.0 / frames_per_s, no_ground));
        }
        CHECK(lm::length(flight.at - lm::vec3{516.41, 3270.81, -2.63}) < 0.3);
        CHECK_THAT(flight.speed_m_s, WithinAbs(59.70, 0.02));
    }
}

TEST_CASE("without the motor the nose drops before the plane is too slow") {
    for (const bool turning : {false, true}) {
        CAPTURE(turning);
        lm::Flight flight = with_motor(0.0);
        double slowest = flight.speed_m_s;
        hold(flight, {.right = turning, .up = true}, 120.0,
             [&](double) { slowest = std::min(slowest, flight.speed_m_s); });
        CHECK(slowest > 25.0);
        CHECK(slowest < 30.0);  // it did slow down
    }
}

TEST_CASE("without a key nothing changes") {
    lm::Flight flight = lm::start_flight({}, 0.0);
    flight.bank_rad = 20.0 * degree;
    flight.climb_rad = 4.0 * degree;
    hold(flight, {}, 60.0);
    CHECK(flight.bank_rad == 20.0 * degree);
    CHECK(flight.climb_rad == 4.0 * degree);
    CHECK(flight.motor == 0.75);
    CHECK(flight.heading_rad > 1.0);  // it went on turning
}

TEST_CASE("a held key turns the plane by its rate times the time") {
    struct Case {
        lm::HeldKeys keys;
        double seconds, bank_deg, climb_deg;
    };
    for (const Case& c : {Case{{.right = true}, 0.5, 22.5, 0.0},
                          Case{{.left = true}, 0.5, -22.5, 0.0},
                          Case{{.up = true}, 0.5, 0.0, 10.0},
                          Case{{.down = true}, 1.0, 0.0, -20.0}}) {
        CAPTURE(c.bank_deg, c.climb_deg);
        lm::Flight flight = lm::start_flight({}, 0.0);
        hold(flight, c.keys, c.seconds);
        hold(flight, {}, 1.5);
        CHECK_THAT(flight.bank_rad / degree, WithinAbs(c.bank_deg, 0.01));
        CHECK_THAT(flight.climb_rad / degree, WithinAbs(c.climb_deg, 0.01));
    }
}

TEST_CASE("a step flies with the mean of its old and new bank and climb") {
    lm::Flight flight = lm::start_flight({}, 0.0);
    const double step_s = 1.0 / 120.0;
    lm::fly(flight, {.right = true, .up = true}, step_s, no_ground);
    // By hand: from rest a rate reaches step / 0.15 s of the wanted one, a turn half of that times
    // the step, and its mean over the step is half of it again. At 61 m/s, to 0.1 %.
    const double share = step_s / 0.15 * step_s / 4.0;
    const double heading = step_s * 9.81 / 61.0 * std::tan(45.0 * degree * share);
    const double height = step_s * 61.0 * std::sin(20.0 * degree * share);
    CHECK_THAT(flight.heading_rad, WithinAbs(heading, 1e-3 * heading));
    CHECK_THAT(flight.at.z, WithinAbs(height, 1e-3 * height));
}

TEST_CASE("the bank eases into its limit") {
    lm::Flight flight = with_motor(1.0);
    double most_deg = 0.0;
    std::optional<double> reached_s;
    hold(flight, {.right = true}, 5.0, [&](double seconds) {
        most_deg = std::max(most_deg, flight.bank_rad / degree);
        if (!reached_s && flight.bank_rad > 57.0 * degree) {
            reached_s = seconds;
        }
    });
    CHECK(most_deg < 60.01);
    REQUIRE(reached_s);
    CHECK(*reached_s > 1.7);
    CHECK(*reached_s < 1.95);
}

TEST_CASE("two opposite keys are none") {
    lm::Flight flight = lm::start_flight({}, 0.0);
    hold(flight, {.left = true, .right = true, .down = true, .up = true, .more = true,
                  .less = true}, 1.0);
    CHECK(flight.bank_rad == 0.0);
    CHECK(flight.climb_rad == 0.0);
    CHECK(flight.motor == 0.75);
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
    const auto until_crash = [](lm::Flight& flight, double climb_deg,
                                const lm::TrueGround& ground) {
        flight.climb_rad = climb_deg * degree;
        for (int frame = 0; frame < 600; ++frame) {
            if (lm::fly(flight, {}, 0.1, ground)) {
                return true;
            }
        }
        return false;
    };
    SECTION("a dive onto flat ground") {
        lm::Flight flight = lm::start_flight({0.0, 0.0, 700.0}, 0.0);
        CHECK(until_crash(flight, -40.0, [](lm::WorldPoint) { return std::optional(400.0); }));
        CHECK(flight.at.z < 402.0);
        CHECK(flight.at.z > 401.0);
    }
    SECTION("a wall") {
        lm::Flight flight = lm::start_flight({0.0, 0.0, 300.0}, 0.0);
        CHECK(until_crash(flight, 0.0, [](lm::WorldPoint at) {
            return std::optional(at.y < 500.0 ? 0.0 : 1000.0);
        }));
        CHECK(flight.at.y >= 500.0);
        CHECK(flight.at.y < 500.6);
    }
    SECTION("no ground") {
        lm::Flight flight = lm::start_flight({0.0, 0.0, 300.0}, 0.0);
        CHECK_FALSE(until_crash(flight, -40.0, no_ground));
        CHECK(flight.at.z < -1000.0);
    }
}

TEST_CASE("the eye flies behind the plane and looks where it is drawn to fly") {
    for (const double exaggeration : {1.0, 2.0, 20.0}) {
        for (const double climb_deg : {-40.0, -10.0, 0.0, 10.0, 25.0}) {
            CAPTURE(exaggeration, climb_deg);
            lm::Flight flight = lm::start_flight({3000.0, -2000.0, 450.0}, 130.0 * degree);
            flight.climb_rad = climb_deg * degree;
            const lm::FreeCamera camera = lm::chase_camera(flight, exaggeration);
            CHECK_THAT(camera.heading_deg, WithinAbs(130.0, 1e-9));
            // Where the plane is drawn.
            const lm::vec3 plane{3000.0, -2000.0, 450.0 * exaggeration};
            const lm::vec4 clip = lm::view_projection(camera, 1.6, {}) *
                                  lm::vec4{plane.x, plane.y, plane.z, 1.0};
            CHECK_THAT(clip.w, WithinAbs(52.0, 1e-9));
            CHECK_THAT(clip.x / clip.w, WithinAbs(0.0, 1e-9));
            CHECK_THAT(clip.y / clip.w,
                       WithinAbs(-7.3 / 52.0 / std::tan(22.5 * degree), 1e-9));  // -0.339
            // A second later the plane is further along the line of sight.
            const lm::vec3 way{std::sin(130.0 * degree) * std::cos(climb_deg * degree),
                               std::cos(130.0 * degree) * std::cos(climb_deg * degree),
                               std::sin(climb_deg * degree) * exaggeration};
            const lm::vec3 forward = lm::EyeView(camera).basis.forward;
            CHECK_THAT(lm::dot(forward, lm::normalize(way)), WithinAbs(1.0, 1e-12));
        }
    }
    lm::Flight climbing = lm::start_flight({}, 0.0);
    climbing.climb_rad = 10.0 * degree;
    CHECK_THAT(lm::chase_camera(climbing, 2.0).pitch_deg, WithinAbs(19.43, 0.005));
}

TEST_CASE("after a flight the view looks at the land ahead, or at the nearest") {
    // The land ends at the cell centre 50,150 m: ten cells are cut on each side.
    const lm::MapExtent land = lm::shown_extent({.nx = 512, .ny = 512, .dx = 100.0});
    const auto ahead = [&land](double x, double y, double heading_deg) {
        return lm::place_ahead(lm::start_flight({x, y, 800.0}, heading_deg * degree), land);
    };
    const auto check = [](lm::WorldPoint place, double x, double y) {
        CHECK_THAT(place.x, WithinAbs(x, 1e-6));
        CHECK_THAT(place.y, WithinAbs(y, 1e-6));
    };
    check(ahead(30000.0, 20000.0, 90.0), 31500.0, 20000.0);
    check(ahead(49500.0, 20000.0, 90.0), 50150.0, 20000.0);
    check(ahead(56000.0, 20000.0, 0.0), 50150.0, 21500.0);
}
