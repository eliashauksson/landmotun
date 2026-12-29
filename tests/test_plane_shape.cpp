#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <map>
#include <numbers>
#include <set>
#include <tuple>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/flight.hpp"
#include "core/math.hpp"
#include "core/plane_shape.hpp"
#include "core/view3d.hpp"

using Catch::Matchers::WithinAbs;

namespace {

constexpr double degree = std::numbers::pi / 180.0;

using Corner = std::tuple<double, double, double>;

Corner corner(lm::vec3 v) { return {v.x, v.y, v.z}; }

// The triangles of each part: those that share corners.
std::vector<std::vector<lm::PlaneTriangle>> parts() {
    std::vector<std::vector<lm::PlaneTriangle>> found;
    std::vector<std::set<Corner>> corners;
    for (const lm::PlaneTriangle& triangle : lm::plane_shape()) {
        std::vector<lm::PlaneTriangle> part{triangle};
        std::set<Corner> of_part;
        for (const lm::vec3& at : triangle.corners) {
            of_part.insert(corner(at));
        }
        for (std::size_t k = found.size(); k-- > 0;) {
            if (std::ranges::any_of(triangle.corners, [&](lm::vec3 at) {
                    return corners[k].contains(corner(at));
                })) {
                part.insert(part.end(), found[k].begin(), found[k].end());
                of_part.insert(corners[k].begin(), corners[k].end());
                found.erase(found.begin() + static_cast<std::ptrdiff_t>(k));
                corners.erase(corners.begin() + static_cast<std::ptrdiff_t>(k));
            }
        }
        found.push_back(part);
        corners.push_back(of_part);
    }
    return found;
}

// The plane level, heading north, with this bank to the right.
lm::Flight banked(double degrees) {
    lm::Flight flight = lm::start_flight({3000.0, -2000.0, 450.0}, 0.0);
    flight.alpha_rad = 0.0;  // the nose along the flight
    flight.right = {std::cos(degrees * degree), 0.0, -std::sin(degrees * degree)};
    return flight;
}

// Where the corner of plane_shape() that is furthest to the right is drawn, from the plane.
lm::vec3 right_wing_tip(const lm::Flight& flight) {
    std::size_t tip = 0;
    double furthest = 0.0;
    const std::vector<lm::PlaneTriangle>& shape = lm::plane_shape();
    for (std::size_t k = 0; k < 3 * shape.size(); ++k) {
        const double x = shape[k / 3].corners[k % 3].x;
        if (x > furthest) {
            furthest = x;
            tip = k;
        }
    }
    // An eye in the plane itself.
    const lm::EyeView eye(lm::FreeCamera{.eye = {flight.at.x, flight.at.y, 2.0 * flight.at.z}});
    const std::array<float, 3> at =
        lm::plane_vertices(flight, 2.0, eye, {0.0, 0.0, 1.0}, 0.0)[tip].from_eye;
    return {at[0], at[1], at[2]};
}

}  // namespace

TEST_CASE("the plane is 11 m wide and the same on both sides") {
    double widest = 0.0;
    double nose = 0.0;
    double tail = 0.0;
    std::multiset<std::set<Corner>> right;
    std::multiset<std::set<Corner>> left;
    for (const lm::PlaneTriangle& triangle : lm::plane_shape()) {
        std::set<Corner> as_is;
        std::set<Corner> mirrored;
        for (const lm::vec3& at : triangle.corners) {
            widest = std::max(widest, std::abs(at.x));
            nose = std::max(nose, at.y);
            tail = std::min(tail, at.y);
            as_is.insert(corner(at));
            mirrored.insert(corner({-at.x, at.y, at.z}));
        }
        right.insert(as_is);
        left.insert(mirrored);
        CHECK(lm::length(lm::cross(triangle.corners[1] - triangle.corners[0],
                                   triangle.corners[2] - triangle.corners[0])) > 1e-4);
    }
    CHECK(2.0 * widest == 11.0);
    CHECK_THAT(nose - tail, WithinAbs(8.3, 1e-9));
    CHECK(right == left);
}

TEST_CASE("the plane's parts are closed and face outwards") {
    std::map<std::pair<Corner, Corner>, int> edges;
    for (const lm::PlaneTriangle& triangle : lm::plane_shape()) {
        for (std::size_t k = 0; k < 3; ++k) {
            const Corner from = corner(triangle.corners[k]);
            const Corner to = corner(triangle.corners[(k + 1) % 3]);
            ++edges[{from, to}];
            --edges[{to, from}];
        }
    }
    CHECK(std::ranges::all_of(edges, [](const auto& edge) { return edge.second == 0; }));

    const auto all = parts();
    CHECK(all.size() == 5);  // body, wing, tail, fin and cabin
    for (const std::vector<lm::PlaneTriangle>& part : all) {
        double volume = 0.0;
        for (const lm::PlaneTriangle& triangle : part) {
            volume += lm::dot(triangle.corners[0],
                              lm::cross(triangle.corners[1], triangle.corners[2])) / 6.0;
        }
        CHECK(volume > 0.0);
    }
}

TEST_CASE("the plane is drawn banked and along its flight") {
    CHECK_THAT(right_wing_tip(banked(0.0)).x, WithinAbs(5.5, 1e-5));
    const double level_z = right_wing_tip(banked(0.0)).z;
    // By hand: the tip is 5.5 m to the right, so half of that lower, but for its height.
    CHECK_THAT(right_wing_tip(banked(30.0)).z,
               WithinAbs(-2.75 + level_z * std::cos(30.0 * degree), 1e-5));
    CHECK(right_wing_tip(banked(-30.0)).z > 2.75);
    // Heading east, the right wing points south.
    CHECK_THAT(right_wing_tip(lm::start_flight({}, 90.0 * degree)).y, WithinAbs(-5.5, 1e-5));
}

TEST_CASE("the plane is lit and hazed as the ground is") {
    const lm::Rgb white{1.0, 1.0, 1.0};
    const lm::vec3 up{0.0, 0.0, 1.0};
    const lm::vec3 sun{0.0, std::sqrt(0.5), std::sqrt(0.5)};  // 45 degrees high
    const auto check = [](const lm::Rgb& colour, const lm::Rgb& expected) {
        for (std::size_t c = 0; c < colour.size(); ++c) {
            CHECK_THAT(colour[c], WithinAbs(expected[c], 5e-5));
        }
    };
    // By hand: 0.25 + 0.75 sin 45 degrees, and the mean of that and the horizon's colour.
    check(lm::plane_colour(white, up, sun, 0.0), {0.7803, 0.7803, 0.7803});
    check(lm::plane_colour(white, up, sun, 0.5), {0.7502, 0.7902, 0.8302});
    check(lm::plane_colour(white, up * -1.0, sun, 0.0), {0.25, 0.25, 0.25});
}

TEST_CASE("a lower sea with the plane as much lower leaves the plane's colours as they are") {
    constexpr double exaggeration = 2.0;
    constexpr double lower_m = 2000.0;  // deep, so that the haze would change by much
    const auto seen_at = [](double height_m, double sea_m) {
        const lm::Flight flight = lm::start_flight({0.0, 0.0, height_m}, 0.0);
        const lm::EyeView eye(lm::chase_camera(flight, exaggeration));
        return lm::plane_vertices(flight, exaggeration, eye, {0.0, 0.0, 1.0}, sea_m);
    };
    const std::vector<lm::PlaneVertex> here = seen_at(500.0, 0.0);
    const std::vector<lm::PlaneVertex> lower = seen_at(500.0 - lower_m, -lower_m);
    REQUIRE(here.size() == lower.size());
    for (std::size_t k = 0; k < here.size(); ++k) {
        for (std::size_t c = 0; c < 3; ++c) {
            CHECK_THAT(lower[k].colour[c], WithinAbs(here[k].colour[c], 1e-6));
        }
    }
    // With the sea left up the plane is in thicker haze: 0.6 % of it from 52 m away, not 0.1 %.
    const std::vector<lm::PlaneVertex> under = seen_at(500.0 - lower_m, 0.0);
    double most = 0.0;
    for (std::size_t k = 0; k < here.size(); ++k) {
        most = std::max(most, std::abs(static_cast<double>(under[k].colour[2]) - here[k].colour[2]));
    }
    CHECK(most > 1e-3);
}
