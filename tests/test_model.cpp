#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/flight.hpp"
#include "core/math.hpp"
#include "core/model.hpp"
#include "core/view3d.hpp"

using Catch::Matchers::WithinAbs;

namespace {

constexpr double degree = std::numbers::pi / 180.0;

void check_near(lm::vec3 v, lm::vec3 expected) {
    CAPTURE(v.x, v.y, v.z, expected.x, expected.y, expected.z);
    CHECK(lm::length(v - expected) < 1e-9);
}

// Where a corner of the plane is drawn, from the plane's place.
lm::vec3 drawn(const lm::Flight& flight, lm::vec3 corner, double exaggeration = 2.0) {
    const lm::PartAxes axes =
        lm::part_axes(std::nullopt, lm::plane_place(flight, exaggeration, 0.0));
    return axes.offset + axes.turned(corner);
}

// The plane level, heading north, with this bank to the right.
lm::Flight banked(double degrees) {
    lm::Flight flight = lm::start_flight({3000.0, -2000.0, 450.0}, 0.0);
    flight.alpha_rad = 0.0;  // the nose along the flight
    flight.right = {std::cos(degrees * degree), 0.0, -std::sin(degrees * degree)};
    return flight;
}

}  // namespace

TEST_CASE("the plane's model is drawn banked, along its flight and in its proportions") {
    check_near(drawn(banked(0.0), {5.5, 1.0, 2.0}), {5.5, 1.0, 2.0});
    // By hand: the right wing sinks by half its length, and what is above the plane leans right.
    const double c = std::cos(30.0 * degree);
    check_near(drawn(banked(30.0), {5.0, 0.0, 0.0}), {5.0 * c, 0.0, -2.5});
    check_near(drawn(banked(30.0), {0.0, 0.0, 2.0}), {1.0, 0.0, 2.0 * c});
    // Heading east, the right wing points south.
    check_near(drawn(lm::start_flight({}, 90.0 * degree), {5.5, 0.0, 0.0}), {0.0, -5.5, 0.0});
    check_near(lm::plane_place(banked(0.0), 2.0, 0.0).at, {3000.0, -2000.0, 900.0});
}

TEST_CASE("a part turns about its axis, and the others stay") {
    // Heading east: the model's x is south and its y east.
    const lm::ModelPlace place{
        .at = {}, .axes = lm::level_axes(90.0, 0.0), .turned_rad = 90.0 * degree};
    // A quarter turn about the way forwards, counter-clockwise seen from ahead, takes up (z) to
    // the right (x), and right to down.
    const lm::ModelAxis axis{.at = {1.0, 7.0, 3.0}, .way = {0.0, 1.0, 0.0}};
    const lm::PartAxes turned = lm::part_axes(axis, place);
    check_near(turned.offset + turned.turned({1.0, 7.0, 3.0}), {7.0, -1.0, 3.0});  // on the axis
    check_near(turned.offset + turned.turned({1.0, 7.0, 5.0}), {7.0, -3.0, 3.0});
    check_near(turned.offset + turned.turned({3.0, 7.0, 3.0}), {7.0, -1.0, 1.0});
    check_near(turned.turned({0.0, 0.0, 1.0}), {0.0, -1.0, 0.0});  // a normal
    const lm::PartAxes still = lm::part_axes(std::nullopt, place);
    check_near(still.offset + still.turned({1.0, 7.0, 5.0}), {7.0, -1.0, 5.0});
}

TEST_CASE("the propeller turns with the motor and stands without") {
    CHECK(lm::propeller_after(1.0, 0.0, 10.0) == 1.0);
    CHECK(lm::propeller_after(1.0, 0.0042, 10.0) == 1.0);  // shown as 0 %
    CHECK(lm::propeller_after(1.0, 0.0051, 10.0) != 1.0);
    // Seven turns a second at full motor: a 60th of a second is 42 degrees.
    CHECK_THAT(lm::propeller_after(0.0, 1.0, 1.0 / 60.0), WithinAbs(42.0 * degree, 1e-12));
    CHECK_THAT(lm::propeller_after(0.0, 0.5, 1.0 / 60.0), WithinAbs(21.0 * degree, 1e-12));
    CHECK_THAT(lm::propeller_after(350.0 * degree, 1.0, 1.0 / 60.0),
               WithinAbs(32.0 * degree, 1e-12));
    // Two blades: from a quarter turn a picture on it would seem to run backwards.
    CHECK(lm::propeller_after(0.0, 1.0, 1.0 / 30.0) < 90.0 * degree);
}

TEST_CASE("a model is lit and hazed as the ground is") {
    const lm::Rgb white{1.0, 1.0, 1.0};
    const lm::vec3 up{0.0, 0.0, 1.0};
    const lm::vec3 sun{0.0, std::sqrt(0.5), std::sqrt(0.5)};  // 45 degrees high
    const auto check = [](const lm::Rgb& colour, const lm::Rgb& expected) {
        for (std::size_t c = 0; c < colour.size(); ++c) {
            CHECK_THAT(colour[c], WithinAbs(expected[c], 5e-5));
        }
    };
    // By hand: 0.25 + 0.75 sin 45 degrees, and the mean of that and the horizon's colour.
    check(lm::model_colour(white, up, sun, 0.0), {0.7803, 0.7803, 0.7803});
    check(lm::model_colour(white, up, sun, 0.5), {0.7502, 0.7902, 0.8302});
    check(lm::model_colour(white, up * -1.0, sun, 0.0), {0.25, 0.25, 0.25});
}

TEST_CASE("a model's radius holds its parts however they are turned") {
    lm::Model model;
    model.parts.resize(2);
    model.parts[0].vertices.resize(1);
    model.parts[0].vertices[0].at = {0.0, 3.0, 4.0};
    CHECK_THAT(lm::model_radius_m(model), WithinAbs(5.0, 1e-12));
    // An axis 6 m away and a corner 2 m from it, now on the near side.
    model.parts[1].vertices.resize(1);
    model.parts[1].vertices[0].at = {4.0, 0.0, 0.0};
    model.parts[1].turns = lm::ModelAxis{.at = {6.0, 0.0, 0.0}, .way = {0.0, 1.0, 0.0}};
    CHECK_THAT(lm::model_radius_m(model), WithinAbs(8.0, 1e-12));
}

TEST_CASE("the box around a ball in the picture holds every point of it") {
    constexpr lm::ViewportPx viewport{800, 600};
    const lm::CameraBasis axes = lm::level_axes(70.0, 15.0);
    const lm::EyeView eye(lm::FreeCamera{.eye = {100.0, 200.0, 300.0}, .axes = axes});
    const auto placed = [&](double right, double forward, double up) {
        return eye.position + right * axes.right + forward * axes.forward + up * axes.up;
    };
    const auto matrix = lm::view_projection(eye, 800.0 / 600.0, eye.position);
    for (const lm::vec3 centre : {placed(0.0, 30.0, -4.0), placed(9.0, 25.0, 6.0),
                                  placed(-14.0, 20.0, 2.0)}) {
        const lm::PixelBox box = lm::shown_box(eye, viewport, centre, 6.0);
        int inside = 0;
        for (int k = 0; k < 2000; ++k) {
            // Points spread over the ball's skin.
            const double z = 1.0 - (2.0 * k + 1.0) / 2000.0;
            const double turn = 2.399963 * k;
            const double r = std::sqrt(1.0 - z * z);
            const lm::vec3 at = centre + 6.0 * lm::vec3{r * std::cos(turn), r * std::sin(turn), z};
            const lm::vec4 clip = matrix * lm::vec4{at.x - eye.position.x, at.y - eye.position.y,
                                                    at.z - eye.position.z, 1.0};
            const double x = 400.0 * (1.0 + clip.x / clip.w);
            const double y = 300.0 * (1.0 + clip.y / clip.w);
            if (x < 0.0 || x >= 800.0 || y < 0.0 || y >= 600.0) {
                continue;
            }
            ++inside;
            CHECK((x >= box.left && x < box.right && y >= box.bottom && y < box.top));
        }
        CHECK(inside > 500);
        // Not much too large: the ball is about 2 * 6 / 30 * 724 = 290 pixels wide.
        CHECK(box.right - box.left < 500);
    }
    const lm::PixelBox whole{.left = 0, .bottom = 0, .right = 800, .top = 600};
    CHECK(lm::shown_box(eye, viewport, placed(0.0, 5.0, 0.0), 6.0) == whole);
    const lm::PixelBox behind = lm::shown_box(eye, viewport, placed(0.0, -30.0, 0.0), 6.0);
    CHECK(behind.left >= behind.right);
    const lm::PixelBox beside = lm::shown_box(eye, viewport, placed(90.0, 30.0, 0.0), 6.0);
    CHECK(beside.left >= beside.right);
}
