#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <stdexcept>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/math.hpp"

using Catch::Matchers::WithinAbs;
using lm::mat4;
using lm::vec2;
using lm::vec3;
using lm::vec4;

namespace {

constexpr double pi = std::numbers::pi;
constexpr double nan_value = std::numeric_limits<double>::quiet_NaN();
constexpr double inf = std::numeric_limits<double>::infinity();

// A matrix written as it looks on paper, row by row.
mat4 from_rows(const std::array<double, 16>& rows) {
    mat4 result;
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            result.at(r, c) = rows[static_cast<std::size_t>(r * 4 + c)];
        }
    }
    return result;
}

void check_close(vec3 actual, vec3 expected, double tolerance) {
    CAPTURE(actual.x, actual.y, actual.z, expected.x, expected.y, expected.z);
    CHECK_THAT(actual.x, WithinAbs(expected.x, tolerance));
    CHECK_THAT(actual.y, WithinAbs(expected.y, tolerance));
    CHECK_THAT(actual.z, WithinAbs(expected.z, tolerance));
}

vec3 transform_point(const mat4& m, vec3 p) {
    const vec4 v = m * vec4{p.x, p.y, p.z, 1.0};
    return {v.x, v.y, v.z};
}

// Clip coordinates divided by w.
vec3 project(const mat4& m, vec3 p) {
    const vec4 v = m * vec4{p.x, p.y, p.z, 1.0};
    return {v.x / v.w, v.y / v.w, v.z / v.w};
}

// Checks a * b = I. Rounding in element (r, c) grows with the sum of
// |a(r, k) * b(k, c)|, so the tolerance is relative to that sum; the absolute
// part covers elements whose sum is about zero. The error of the inverse itself
// adds to that of this product: for view-projection matrices over a 100 km map
// the residual reached 6e-12 of the sum (2000 random cameras).
void check_product_is_identity(const mat4& a, const mat4& b) {
    const mat4 product = a * b;
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            double size = 0.0;
            for (int k = 0; k < 4; ++k) {
                size += std::abs(a.at(r, k) * b.at(k, c));
            }
            CAPTURE(r, c, size, product.at(r, c));
            CHECK_THAT(product.at(r, c), WithinAbs(r == c ? 1.0 : 0.0, 1e-10 + 1e-10 * size));
        }
    }
}

}  // namespace

TEST_CASE("vector arithmetic works component by component") {
    CHECK(vec2{1, 2} + vec2{10, 20} == vec2{11, 22});
    CHECK(vec2{1, 2} - vec2{10, 20} == vec2{-9, -18});
    CHECK(vec2{1, 2} * 3.0 == vec2{3, 6});
    CHECK(3.0 * vec2{1, 2} == vec2{3, 6});
    CHECK(vec2{3, 6} / 3.0 == vec2{1, 2});

    CHECK(vec3{1, 2, 3} + vec3{10, 20, 30} == vec3{11, 22, 33});
    CHECK(vec3{1, 2, 3} - vec3{10, 20, 30} == vec3{-9, -18, -27});
    CHECK(vec3{1, 2, 3} * 2.0 == vec3{2, 4, 6});
    CHECK(2.0 * vec3{1, 2, 3} == vec3{2, 4, 6});
    CHECK(vec3{2, 4, 6} / 2.0 == vec3{1, 2, 3});

    CHECK(vec4{1, 2, 3, 4} + vec4{10, 20, 30, 40} == vec4{11, 22, 33, 44});
    CHECK(vec4{1, 2, 3, 4} - vec4{10, 20, 30, 40} == vec4{-9, -18, -27, -36});
    CHECK(vec4{1, 2, 3, 4} * 2.0 == vec4{2, 4, 6, 8});
    CHECK(2.0 * vec4{1, 2, 3, 4} == vec4{2, 4, 6, 8});
    CHECK(vec4{2, 4, 6, 8} / 2.0 == vec4{1, 2, 3, 4});
}

TEST_CASE("dot, cross and length give hand-computed values") {
    CHECK(lm::dot(vec2{1, 2}, vec2{3, 4}) == 11.0);
    CHECK(lm::dot(vec3{1, 2, 3}, vec3{4, 5, 6}) == 32.0);
    CHECK(lm::dot(vec4{1, 2, 3, 4}, vec4{5, 6, 7, 8}) == 70.0);

    CHECK(lm::cross({1, 0, 0}, {0, 1, 0}) == vec3{0, 0, 1});
    CHECK(lm::cross({0, 1, 0}, {0, 0, 1}) == vec3{1, 0, 0});
    CHECK(lm::cross({0, 0, 1}, {1, 0, 0}) == vec3{0, 1, 0});
    CHECK(lm::cross({1, 2, 3}, {4, 5, 6}) == vec3{-3, 6, -3});

    CHECK(lm::length(vec2{3, 4}) == 5.0);
    CHECK(lm::length(vec3{2, 3, 6}) == 7.0);
    CHECK(lm::length(vec4{2, 4, 5, 6}) == 9.0);
}

TEST_CASE("normalize keeps the direction at length 1, also for extreme lengths") {
    CHECK(lm::normalize(vec2{3, 4}) == vec2{0.6, 0.8});
    check_close(lm::normalize(vec3{2, -3, 6}), {2.0 / 7.0, -3.0 / 7.0, 6.0 / 7.0}, 1e-15);
    CHECK(lm::normalize(vec4{0, 0, 0, -5}) == vec4{0, 0, 0, -1});
    // The squares of these lengths overflow or underflow a double.
    CHECK(lm::normalize(vec3{1e200, 0, 0}) == vec3{1, 0, 0});
    CHECK(lm::normalize(vec3{0, 1e-200, 0}) == vec3{0, 1, 0});
}

TEST_CASE("normalize refuses a zero or non-finite vector") {
    CHECK_THROWS_AS(lm::normalize(vec2{}), std::invalid_argument);
    CHECK_THROWS_AS(lm::normalize(vec3{}), std::invalid_argument);
    CHECK_THROWS_AS(lm::normalize(vec4{}), std::invalid_argument);
    CHECK_THROWS_AS(lm::normalize(vec3{1, nan_value, 0}), std::invalid_argument);
    CHECK_THROWS_AS(lm::normalize(vec3{inf, 0, 0}), std::invalid_argument);
}

// The next three tests look at storage and at values written out by hand. A
// library that was transposed throughout would still pass every algebraic check.

TEST_CASE("mat4 is stored column by column, with the translation at 12 to 14") {
    const mat4 t = lm::translation({1, 2, 3});
    const double expected[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 1, 2, 3, 1};
    const std::array<float, 16> floats = lm::to_float_array(t);
    for (int k = 0; k < 16; ++k) {
        CAPTURE(k);
        CHECK(t.m[k] == expected[k]);
        CHECK(floats[static_cast<std::size_t>(k)] == static_cast<float>(expected[k]));
    }

    mat4 a;
    a.at(1, 2) = 7.0;  // row 1, column 2
    CHECK(a.m[9] == 7.0);

    CHECK(t * vec4{10, 20, 30, 1} == vec4{11, 22, 33, 1});  // a point moves
    CHECK(t * vec4{10, 20, 30, 0} == vec4{10, 20, 30, 0});  // a direction does not
}

TEST_CASE("matrix times vector and matrix times matrix, written out by hand") {
    const mat4 a = from_rows({1, 2, 3, 4,  //
                              5, 6, 7, 8,  //
                              9, 10, 11, 12,  //
                              13, 14, 15, 16});
    CHECK(a * vec4{1, 10, 100, 1000} == vec4{4321, 8765, 13209, 17653});

    const mat4 b = from_rows({1, 0, 0, 2,  //
                              0, 1, 0, 0,  //
                              3, 0, 1, 0,  //
                              0, 4, 0, 1});
    CHECK(a * b == from_rows({10, 18, 3, 6,  //
                              26, 38, 7, 18,  //
                              42, 58, 11, 30,  //
                              58, 78, 15, 42}));
    CHECK(b * a != a * b);

    // (A * B) * v applies B first.
    const vec4 v{1, -2, 3, -4};
    CHECK((a * b) * v == a * (b * v));
}

TEST_CASE("identity and transpose") {
    const mat4 a = from_rows({1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16});
    CHECK(lm::identity() * a == a);
    CHECK(a * lm::identity() == a);
    CHECK(lm::transpose(a) ==
          from_rows({1, 5, 9, 13, 2, 6, 10, 14, 3, 7, 11, 15, 4, 8, 12, 16}));
}

TEST_CASE("reversed perspective puts the near plane at z = 1 and infinity at 0") {
    const mat4 p = lm::perspective_reversed(pi / 3.0, 1.5, 2.0);
    CHECK_THAT(project(p, {0, 0, -2}).z, WithinAbs(1.0, 1e-12));
    CHECK_THAT(project(p, {0, 0, -1000}).z, WithinAbs(0.002, 1e-12));
    // No far plane: however far, it stays in front of infinity.
    CHECK(project(p, {0, 0, -1e12}).z > 0.0);
    CHECK(project(p, {0, 0, -1e12}).z < 1e-11);
    // Closer than the near plane is outside.
    CHECK(project(p, {0, 0, -1.9}).z > 1.0);

    // Nearer is always greater, also off the middle of the view.
    double before = 2.0;
    for (double distance = 1.5; distance < 1e6; distance *= 1.7) {
        CAPTURE(distance);
        const double z = project(p, {0.3 * distance, -0.2 * distance, -distance}).z;
        CHECK(z < before);
        before = z;
    }
}

TEST_CASE("as floats, reversed depths tell 10 cm apart 400 km away") {
    // The closest camera at 100 m cells: 200 m from its target, so near is 0.2 m.
    const mat4 p = lm::perspective_reversed(pi / 4.0, 1.6, 0.2);
    const auto depth = [&](double distance) {
        return static_cast<float>(project(p, {0, 0, -distance}).z);
    };
    CHECK(depth(400e3) > depth(400e3 + 0.1));
    CHECK(depth(200.0) > depth(200.0 + 1e-4));
}

TEST_CASE("reversed perspective maps the edges of the field of view to -1 and 1") {
    const double fovy = pi / 3.0;
    const double aspect = 1.5;
    const mat4 p = lm::perspective_reversed(fovy, aspect, 2.0);

    const double depth = 50.0;
    const double half_height = depth * std::tan(fovy / 2.0);
    const double half_width = half_height * aspect;

    const vec3 upper_right = project(p, {half_width, half_height, -depth});
    CHECK_THAT(upper_right.x, WithinAbs(1.0, 1e-12));
    CHECK_THAT(upper_right.y, WithinAbs(1.0, 1e-12));
    const vec3 lower_left = project(p, {-half_width, -half_height, -depth});
    CHECK_THAT(lower_left.x, WithinAbs(-1.0, 1e-12));
    CHECK_THAT(lower_left.y, WithinAbs(-1.0, 1e-12));

    // In front of the camera, clip w is the distance along the view direction.
    CHECK((p * vec4{3, 4, -depth, 1}).w == depth);
    CHECK((p * vec4{3, 4, depth, 1}).w < 0.0);
}

TEST_CASE("reversed perspective refuses arguments without a meaningful projection") {
    const auto throws = [](double fovy, double aspect, double near_dist) {
        CAPTURE(fovy, aspect, near_dist);
        CHECK_THROWS_AS(lm::perspective_reversed(fovy, aspect, near_dist),
                        std::invalid_argument);
    };
    throws(0.0, 1.0, 1.0);
    throws(pi, 1.0, 1.0);
    throws(-1.0, 1.0, 1.0);
    throws(nan_value, 1.0, 1.0);
    throws(1.0, 0.0, 1.0);
    throws(1.0, -1.0, 1.0);
    throws(1.0, nan_value, 1.0);
    throws(1.0, inf, 1.0);
    throws(1.0, 1.0, 0.0);
    throws(1.0, 1.0, -1.0);
    throws(1.0, 1.0, nan_value);
    throws(1.0, 1.0, inf);
}

TEST_CASE("look_at puts the eye at the origin and the target straight ahead") {
    const vec3 eye{10, 20, 30};
    const vec3 target{13, 24, 18};  // 13 m away: (3, 4, -12)
    const mat4 view = lm::look_at(eye, target, {0, 0, 1});

    check_close(transform_point(view, eye), {0, 0, 0}, 1e-12);
    check_close(transform_point(view, target), {0, 0, -13}, 1e-12);

    // Up is on screen upwards, though not at right angles to this view.
    const vec3 above = transform_point(view, eye + vec3{0, 0, 1});
    CHECK_THAT(above.x, WithinAbs(0.0, 1e-12));
    CHECK(above.y > 0.0);

    // A rotation and a shift: distances stay the same.
    const vec3 p{-7, 2, 5};
    CHECK_THAT(lm::length(transform_point(view, p)), WithinAbs(lm::length(p - eye), 1e-12));
}

TEST_CASE("look_at along +x: south is right, up is up, east is ahead") {
    const vec3 eye{100, 200, 300};
    const mat4 view = lm::look_at(eye, eye + vec3{50, 0, 0}, {0, 0, 1});

    check_close(transform_point(view, eye + vec3{1, 0, 0}), {0, 0, -1}, 1e-12);  // east
    check_close(transform_point(view, eye + vec3{0, 1, 0}), {-1, 0, 0}, 1e-12);  // north
    check_close(transform_point(view, eye + vec3{0, 0, 1}), {0, 1, 0}, 1e-12);  // up
}

TEST_CASE("looking straight down with north up matches the 2D map") {
    const mat4 view = lm::look_at({500, 600, 1000}, {500, 600, 0}, {0, 1, 0});

    check_close(transform_point(view, {501, 600, 0}), {1, 0, -1000}, 1e-12);  // east: right
    check_close(transform_point(view, {500, 601, 0}), {0, 1, -1000}, 1e-12);  // north: up
}

TEST_CASE("look_at refuses a view without a direction or an up side") {
    const auto throws = [](vec3 eye, vec3 target, vec3 up) {
        CHECK_THROWS_AS(lm::look_at(eye, target, up), std::invalid_argument);
    };
    throws({1, 2, 3}, {1, 2, 3}, {0, 0, 1});
    throws({0, 0, 10}, {0, 0, 0}, {0, 0, 1});  // straight down
    throws({0, 0, 0}, {0, 0, 10}, {0, 0, 1});  // straight up
    throws({1, 1, 1}, {8, 8, 8}, {3, 3, 3});  // parallel up to rounding
    throws({10, 0, 0}, {0, 0, 0}, {0, 0, 0});
    throws({nan_value, 0, 0}, {0, 0, 0}, {0, 0, 1});
    throws({10, 0, 0}, {inf, 0, 0}, {0, 0, 1});
    throws({10, 0, 0}, {0, 0, 0}, {0, 0, nan_value});

    // An orbit camera at 90 degrees of elevation: cos(pi / 2) is not exactly 0.
    const double elevation = pi / 2.0;
    const double azimuth = 0.7;
    const vec3 overhead = 1000.0 * vec3{std::cos(elevation) * std::cos(azimuth),
                                        std::cos(elevation) * std::sin(azimuth),
                                        std::sin(elevation)};
    throws(overhead, {0, 0, 0}, {0, 0, 1});
    // 0.001 degrees away from there is fine.
    CHECK_NOTHROW(lm::look_at({1000.0 * std::sin(0.001 * pi / 180.0), 0, 1000}, {0, 0, 0},
                              {0, 0, 1}));
}

TEST_CASE("inverse of a hand-made matrix") {
    const mat4 a = from_rows({2, 0, 0, 1,  //
                              1, 3, 0, 0,  //
                              0, 1, 4, 0,  //
                              0, 0, 1, 5});
    const mat4 a_inverse = lm::inverse(a);
    check_product_is_identity(a, a_inverse);
    check_product_is_identity(a_inverse, a);

    // The determinant is 119, and the cofactor of element (0, 0) is 60.
    CHECK_THAT(a_inverse.at(0, 0), WithinAbs(60.0 / 119.0, 1e-15));

    CHECK(lm::inverse(lm::translation({1, 2, 3})) == lm::translation({-1, -2, -3}));
}

TEST_CASE("inverse of a view-projection matrix over a 100 km map") {
    // Poorly scaled: near 0.1 m, coordinates up to 1e5 m.
    const mat4 view = lm::look_at({-20000, -30000, 40000}, {50000, 50000, 0}, {0, 0, 1});
    const mat4 view_projection = lm::perspective_reversed(pi / 4.0, 16.0 / 9.0, 0.1) * view;
    const mat4 back = lm::inverse(view_projection);
    check_product_is_identity(view_projection, back);
    check_product_is_identity(back, view_projection);

    // World -> NDC -> world returns the same points.
    for (const vec3 p : {vec3{10000, 5000, 0}, vec3{50000, 50000, 2000},
                         vec3{20000, 40000, -500}}) {
        check_close(project(back, project(view_projection, p)), p, 1e-3);
    }
}

TEST_CASE("inverse refuses a singular or non-finite matrix") {
    CHECK_THROWS_AS(lm::inverse(mat4{}), std::invalid_argument);
    // Every row is the one above plus (4, 4, 4, 4).
    CHECK_THROWS_AS(
        lm::inverse(from_rows({1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16})),
        std::invalid_argument);
    mat4 bad = lm::identity();
    bad.at(2, 1) = nan_value;
    CHECK_THROWS_AS(lm::inverse(bad), std::invalid_argument);
    bad.at(2, 1) = inf;
    CHECK_THROWS_AS(lm::inverse(bad), std::invalid_argument);
}
