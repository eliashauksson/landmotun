#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <numbers>
#include <optional>
#include <random>
#include <stdexcept>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/field2d.hpp"
#include "core/river_shape.hpp"
#include "core/units.hpp"
#include "core/view3d.hpp"
#include "sim/flow.hpp"
#include "sim/hillshade.hpp"
#include "sim/noise.hpp"

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

// 4000 m x 2000 m, with a cell size and origin that are not 1 and 0.
constexpr lm::MapExtent map{.nx = 160, .ny = 80, .dx = 25.0, .origin_x = 1000.0,
                            .origin_y = -500.0};
constexpr lm::HeightRange heights{.min_m = -100.0, .max_m = 300.0};

// Square, 100 km across, as in S13's "done when".
constexpr lm::MapExtent large{.nx = 1024, .ny = 1024, .dx = 100.0, .origin_x = 0.0,
                              .origin_y = 0.0};
constexpr lm::HeightRange large_heights{.min_m = -1500.0, .max_m = 1500.0};

struct Ndc {
    double x, y, z, w;  // w is the depth along the view direction
};

Ndc project(const lm::mat4& m, lm::vec3 p) {
    const lm::vec4 clip = m * lm::vec4{p.x, p.y, p.z, 1.0};
    return {clip.x / clip.w, clip.y / clip.w, clip.z / clip.w, clip.w};
}

void check_vec(lm::vec3 actual, lm::vec3 expected, double tolerance) {
    CHECK_THAT(actual.x, WithinAbs(expected.x, tolerance));
    CHECK_THAT(actual.y, WithinAbs(expected.y, tolerance));
    CHECK_THAT(actual.z, WithinAbs(expected.z, tolerance));
}

// Every corner of the box around the map is in front of the near plane and inside
// the screen.
void check_box_in_view(const lm::OrbitCamera& camera, const lm::MapExtent& extent,
                       lm::HeightRange range, double aspect) {
    const lm::mat4 m = lm::view_projection(camera, aspect, {});
    for (const double x : {extent.origin_x, extent.origin_x + extent.nx * extent.dx}) {
        for (const double y : {extent.origin_y, extent.origin_y + extent.ny * extent.dx}) {
            for (const double z : {range.min_m, range.max_m}) {
                CAPTURE(x, y, z);
                const Ndc corner = project(m, {x, y, z});
                CHECK(corner.w > 0.0);
                CHECK(std::abs(corner.x) <= 1.0);
                CHECK(std::abs(corner.y) <= 1.0);
                CHECK(corner.z > 0.0);
                CHECK(corner.z <= 1.0);
            }
        }
    }
}

// Random orbit cameras over the map above.
lm::OrbitCamera random_camera(std::mt19937_64& random) {
    const auto between = [&random](double low, double high) {
        return std::uniform_real_distribution<double>(low, high)(random);
    };
    return {.target = {between(1000.0, 5000.0), between(-500.0, 1500.0), between(-100.0, 900.0)},
            .azimuth_deg = between(0.0, 360.0),
            .elevation_deg = between(1.0, 89.0),
            .distance_m = between(500.0, 20000.0)};
}

}  // namespace

TEST_CASE("the mesh runs from the first cell to the last without longer gaps") {
    for (const int n : {2, 3, 157, 301, 1023, 1025, 2048, 4096, 16383, 16384}) {
        for (const int stride : {1, 2, 3, 4, 16}) {
            CAPTURE(n, stride);
            const int count = lm::mesh_vertices(n, stride);
            REQUIRE(count >= 2);
            CHECK(lm::mesh_vertex_cell(0, n, stride) == 0);
            CHECK(lm::mesh_vertex_cell(count - 1, n, stride) == n - 1);
            bool steps_ok = true;
            for (int k = 1; k < count; ++k) {
                const int step =
                    lm::mesh_vertex_cell(k, n, stride) - lm::mesh_vertex_cell(k - 1, n, stride);
                // No gap wider than the stride, and no doubled vertex.
                steps_ok = steps_ok && step >= 1 && step <= stride;
            }
            CHECK(steps_ok);
        }
    }
    // 2048 at stride 2: cells 0, 2, ..., 2046 and then 2047.
    CHECK(lm::mesh_vertices(2048, 2) == 1025);
    CHECK(lm::mesh_vertices(4096, 4) == 1025);
    CHECK(lm::mesh_vertices(301, 1) == 301);
    CHECK(lm::mesh_vertices(157, 1) == 157);
}

TEST_CASE("the eye stands opposite the bearing the camera looks along") {
    lm::OrbitCamera camera;
    camera.target = {100.0, 200.0, 50.0};
    camera.distance_m = 1000.0;
    camera.elevation_deg = 30.0;
    const double ground = 1000.0 * std::sqrt(3.0) / 2.0;  // 1000 cos 30
    const double up = 500.0;                              // 1000 sin 30

    camera.azimuth_deg = 0.0;  // looks north: the eye is to the south
    check_vec(lm::eye_position(camera), {100.0, 200.0 - ground, 50.0 + up}, 1e-9);
    camera.azimuth_deg = 90.0;  // looks east: the eye is to the west
    check_vec(lm::eye_position(camera), {100.0 - ground, 200.0, 50.0 + up}, 1e-9);
    camera.azimuth_deg = 180.0;
    check_vec(lm::eye_position(camera), {100.0, 200.0 + ground, 50.0 + up}, 1e-9);
}

TEST_CASE("the target is at the middle of the screen, east is right when facing north") {
    lm::OrbitCamera camera;
    camera.target = {3000.0, 500.0, 40.0};
    camera.distance_m = 2500.0;
    camera.azimuth_deg = 0.0;
    const lm::mat4 m = lm::view_projection(camera, 1.6, {});

    const Ndc middle = project(m, camera.target);
    CHECK_THAT(middle.x, WithinAbs(0.0, 1e-12));
    CHECK_THAT(middle.y, WithinAbs(0.0, 1e-12));
    CHECK_THAT(middle.w, WithinRel(2500.0, 1e-12));
    CHECK(project(m, camera.target + lm::vec3{100.0, 0.0, 0.0}).x > 0.0);
    CHECK(project(m, camera.target + lm::vec3{0.0, 100.0, 0.0}).y > 0.0);  // north is up screen
}

TEST_CASE("an orbit camera's matrix is that of look_at, bit for bit") {
    std::mt19937_64 random(49);
    for (int k = 0; k < 200; ++k) {
        const lm::OrbitCamera camera = random_camera(random);
        const lm::vec3 anchor = lm::anchor_position(
            map, lm::anchor_cell(map, {camera.target.x, camera.target.y}));
        const double aspect = 0.5 + 0.01 * k;
        const lm::mat4 expected =
            lm::perspective_reversed(45.0 * std::numbers::pi / 180.0, aspect,
                                     lm::near_distance(camera)) *
            lm::look_at(lm::eye_position(camera), camera.target, {0.0, 0.0, 1.0}) *
            lm::translation(anchor);
        CHECK(lm::view_projection(lm::EyeView(camera), aspect, anchor) == expected);
    }
}

TEST_CASE("a free camera in an orbit camera's place sees the same") {
    std::mt19937_64 random(50);
    for (int k = 0; k < 200; ++k) {
        const lm::OrbitCamera orbit = random_camera(random);
        const lm::FreeCamera free{.eye = lm::eye_position(orbit),
                                  .axes = lm::level_axes(orbit.azimuth_deg,
                                                         -orbit.elevation_deg)};
        const lm::vec3 anchor{orbit.target.x, orbit.target.y, 0.0};
        const lm::mat4 expected = lm::view_projection(orbit, 1.6, anchor);
        const lm::mat4 actual = lm::view_projection(free, 1.6, anchor);
        double furthest = 0.0;
        for (int row = 0; row < 4; ++row) {
            for (int column = 0; column < 4; ++column) {
                if (row != 2 || column != 3) {  // the near plane's
                    furthest = std::max(furthest, std::abs(actual.at(row, column) -
                                                           expected.at(row, column)));
                }
            }
        }
        CHECK(furthest <= 1e-9);
        CHECK_THAT(actual.at(2, 3), WithinAbs(lm::free_near_m, 1e-12));
    }
}

TEST_CASE("a free camera shows what is ahead, to the right and above") {
    const lm::vec3 eye{3000.0, 500.0, 300.0};
    const auto check = [&eye](double heading_deg, lm::vec3 point) {
        const lm::FreeCamera camera{.eye = eye, .axes = lm::level_axes(heading_deg, 0.0)};
        const Ndc at = project(lm::view_projection(camera, 1.6, {}), eye + point);
        CHECK_THAT(at.x, WithinAbs(0.3018, 5e-5));
        CHECK_THAT(at.y, WithinAbs(0.2414, 5e-5));
        CHECK_THAT(at.w, WithinAbs(1000.0, 1e-9));
    };
    check(0.0, {200.0, 1000.0, 100.0});    // north: east is right
    check(90.0, {1000.0, -200.0, 100.0});  // east: south is right
}

TEST_CASE("a free camera's axes are unit vectors at right angles") {
    for (int heading = 0; heading < 360; heading += 5) {
        for (int pitch = -90; pitch <= 90; pitch += 5) {
            CAPTURE(heading, pitch);
            const lm::CameraBasis axes =
                lm::EyeView(lm::FreeCamera{
                                .eye = {},
                                .axes = lm::level_axes(static_cast<double>(heading),
                                                       static_cast<double>(pitch))})
                    .basis;
            CHECK_THAT(lm::length(axes.forward), WithinAbs(1.0, 1e-12));
            CHECK_THAT(lm::length(axes.right), WithinAbs(1.0, 1e-12));
            CHECK_THAT(lm::dot(axes.forward, axes.right), WithinAbs(0.0, 1e-12));
            check_vec(lm::cross(axes.right, axes.forward), axes.up, 1e-12);
            CHECK(axes.right.z == 0.0);  // the horizon is level
        }
    }
}

TEST_CASE("a fitted camera keeps the whole map in view from any angle") {
    for (const lm::MapExtent& extent : {map, large}) {
        const lm::HeightRange range = extent.nx == map.nx ? heights : large_heights;
        for (const double aspect : {0.2, 1.0, 5.0}) {
            // A target at the lowest and at the highest ground, not just between.
            for (const double ground : {range.min_m, range.max_m}) {
                lm::OrbitCamera camera = lm::fit_orbit(extent, range, ground, aspect);
                const lm::WorldPoint centre = lm::map_centre(extent);
                CHECK(camera.target == lm::vec3{centre.x, centre.y, ground});
                CHECK(camera.azimuth_deg == 0.0);
                CHECK(camera.elevation_deg == 35.0);
                for (const double elevation : {1.0, 35.0, 89.0}) {
                    for (const double azimuth : {0.0, 45.0, 90.0, 200.0, 315.0}) {
                        CAPTURE(extent.nx, aspect, ground, elevation, azimuth);
                        camera.elevation_deg = elevation;
                        camera.azimuth_deg = azimuth;
                        check_box_in_view(camera, extent, range, aspect);
                    }
                }
            }
        }
    }
    CHECK(lm::map_centre(map).x == 3000.0);
    CHECK(lm::map_centre(map).y == 500.0);
}

TEST_CASE("near is a thousandth of the distance") {
    lm::OrbitCamera camera = lm::fit_orbit(large, large_heights, 0.0, 1.6);
    camera.distance_m = 2000.0;
    CHECK(lm::near_distance(camera) == 2.0);

    // The matrix uses it: the ray to the target meets the near plane there.
    const lm::mat4 m = lm::view_projection(camera, 1.6, {});
    const lm::vec3 ahead = lm::camera_basis(camera).forward;
    CHECK_THAT(project(m, lm::eye_position(camera) + ahead * 2.0).z, WithinAbs(1.0, 1e-9));
    CHECK_THAT(project(m, camera.target).z, WithinAbs(1e-3, 1e-12));
}

TEST_CASE("zoom stops at 50 m or two cells and at four times the fitted distance") {
    const lm::OrbitLimits limits = lm::orbit_limits(large, large_heights, 1.6);
    CHECK(limits.min_distance_m == 50.0);
    const double fitted = lm::fit_orbit(large, large_heights, 0.0, 1.6).distance_m;
    CHECK_THAT(limits.max_distance_m, WithinRel(4.0 * fitted, 1e-12));

    lm::OrbitCamera camera = lm::fit_orbit(large, large_heights, 0.0, 1.6);
    const lm::vec3 target = camera.target;
    lm::zoom_orbit(camera, limits, 2.0);
    CHECK_THAT(camera.distance_m, WithinRel(0.5 * fitted, 1e-12));
    CHECK(camera.target == target);
    lm::zoom_orbit(camera, limits, 1e9);
    CHECK(camera.distance_m == limits.min_distance_m);
    lm::zoom_orbit(camera, limits, 1e-9);
    CHECK(camera.distance_m == limits.max_distance_m);

    // Already beyond a limit: no jump back, no further out.
    camera.distance_m = 2.0 * limits.max_distance_m;
    lm::zoom_orbit(camera, limits, 0.5);
    CHECK(camera.distance_m == 2.0 * limits.max_distance_m);
    lm::zoom_orbit(camera, limits, 1.25);
    CHECK_THAT(camera.distance_m, WithinRel(1.6 * limits.max_distance_m, 1e-12));
    camera.distance_m = 0.5 * limits.min_distance_m;
    lm::zoom_orbit(camera, limits, 2.0);
    CHECK(camera.distance_m == 0.5 * limits.min_distance_m);

    CHECK_THROWS_AS(lm::zoom_orbit(camera, limits, 0.0), std::invalid_argument);
    CHECK_THROWS_AS(lm::zoom_orbit(camera, limits, std::numeric_limits<double>::infinity()),
                    std::invalid_argument);
    CHECK_THROWS_AS(lm::zoom_orbit(camera, limits, std::numeric_limits<double>::quiet_NaN()),
                    std::invalid_argument);

    lm::MapExtent fine = large;
    fine.dx = 10.0;
    CHECK(lm::orbit_limits(fine, large_heights, 1.6).min_distance_m == 20.0);

    // A map of a single cell fits closer than two cells.
    const lm::MapExtent tiny{.nx = 1, .ny = 1, .dx = 10.0};
    const lm::OrbitLimits tiny_limits = lm::orbit_limits(tiny, {}, 1.0);
    CHECK(tiny_limits.min_distance_m < 20.0);
    CHECK(tiny_limits.min_distance_m <= tiny_limits.max_distance_m);
}

TEST_CASE("the camera rises by what its eye lacks above the ground") {
    lm::OrbitCamera camera;
    camera.target = {1000.0, 2000.0, 300.0};
    camera.azimuth_deg = 70.0;
    camera.elevation_deg = 30.0;
    camera.distance_m = 100.0;  // so the eye is 50 m above the target
    CHECK(lm::eye_lift(camera, 340.0) == 0.0);
    CHECK(lm::eye_lift(camera, -1000.0) == 0.0);
    CHECK_THAT(lm::eye_lift(camera, 349.0), WithinAbs(1.0, 1e-9));
    const double lift = lm::eye_lift(camera, 420.0);
    CHECK_THAT(lift, WithinAbs(72.0, 1e-9));
    camera.target.z += lift;
    CHECK_THAT(lm::eye_position(camera).z, WithinAbs(420.0 + lm::eye_clearance_m, 1e-9));

    // Far from the target the near plane is far from the eye, and so is the ground.
    camera.target.z = 300.0;
    camera.elevation_deg = 5.0;
    camera.distance_m = 20000.0;
    camera.target.z += lm::eye_lift(camera, 5000.0);
    const double clear = lm::eye_position(camera).z - 5000.0;
    CHECK_THAT(clear, WithinAbs(lm::eye_clearance_of_near * lm::near_distance(camera), 1e-9));
    // The depth at which the picture's lowest ray meets ground that rises 3 m a metre.
    const double down = std::tan((5.0 + lm::orbit_fovy_deg / 2.0) * std::numbers::pi / 180.0);
    const double along = clear / (down + 3.0);
    const double depth = along / std::cos((5.0 + lm::orbit_fovy_deg / 2.0) * std::numbers::pi /
                                          180.0) *
                         std::cos(lm::orbit_fovy_deg / 2.0 * std::numbers::pi / 180.0);
    CHECK(depth > lm::near_distance(camera));
}

TEST_CASE("dragging turns the camera and the angles stay in range") {
    const lm::ViewportPx viewport{800, 600};
    lm::OrbitCamera camera;
    camera.azimuth_deg = 10.0;
    camera.elevation_deg = 35.0;

    lm::orbit_by_pixels(camera, viewport, 200.0, 0.0);  // a quarter of the width
    CHECK_THAT(camera.azimuth_deg, WithinAbs(100.0, 1e-12));
    CHECK(camera.elevation_deg == 35.0);
    lm::orbit_by_pixels(camera, viewport, 0.0, -100.0);  // down: more from above
    CHECK_THAT(camera.elevation_deg, WithinAbs(65.0, 1e-12));
    lm::orbit_by_pixels(camera, viewport, -400.0, 0.0);  // back past north
    CHECK_THAT(camera.azimuth_deg, WithinAbs(280.0, 1e-12));
    lm::orbit_by_pixels(camera, viewport, 800.0, 0.0);  // once round
    CHECK_THAT(camera.azimuth_deg, WithinAbs(280.0, 1e-9));

    camera.azimuth_deg = 0.0;
    lm::orbit_by_pixels(camera, viewport, -1e-15, 0.0);
    CHECK(camera.azimuth_deg >= 0.0);
    CHECK(camera.azimuth_deg < 360.0);

    lm::orbit_by_pixels(camera, viewport, 0.0, -1e7);
    CHECK(camera.elevation_deg == lm::orbit_max_elevation_deg);
    lm::orbit_by_pixels(camera, viewport, 0.0, 1e7);
    CHECK(camera.elevation_deg == lm::orbit_min_elevation_deg);
}

TEST_CASE("view_projection works at every limit") {
    // A throw here would end the app.
    const lm::MapExtent huge{.nx = 16384, .ny = 16384, .dx = 6.25};
    const lm::MapExtent tiny{.nx = 2, .ny = 2, .dx = 1.0};
    for (const lm::MapExtent& extent : {map, large, huge, tiny}) {
        for (const lm::HeightRange range : {heights, lm::HeightRange{}, large_heights}) {
            for (const double aspect : {0.01, 1.0, 100.0}) {
                const lm::OrbitLimits limits = lm::orbit_limits(extent, range, aspect);
                lm::OrbitCamera camera = lm::fit_orbit(extent, range, range.min_m, aspect);
                for (const double distance :
                     {limits.min_distance_m, limits.max_distance_m}) {
                    camera.distance_m = distance;
                    for (const double elevation :
                         {lm::orbit_min_elevation_deg, lm::orbit_max_elevation_deg}) {
                        camera.elevation_deg = elevation;
                        for (double azimuth = 0.0; azimuth < 360.0; azimuth += 15.0) {
                            camera.azimuth_deg = azimuth;
                            CAPTURE(extent.nx, aspect, distance, elevation, azimuth);
                            REQUIRE_NOTHROW(lm::view_projection(camera, aspect, {}));
                        }
                    }
                }
            }
        }
    }
}

TEST_CASE("the switch to 3D keeps the size of a pixel on the ground") {
    const lm::ViewportPx window{1280, 800};
    const lm::View2D view{.centre_x = 51200.0, .centre_y = 51200.0, .metres_per_pixel = 100.0};
    // 100 x 800 / (2 tan 22.5 degrees)
    CHECK_THAT(lm::orbit_from_flat({}, view, large, window).distance_m,
               WithinAbs(96568.5, 0.1));
}

TEST_CASE("switching to 2D and back changes nothing, also beyond the zoom limits") {
    const lm::ViewportPx window{1280, 800};
    const lm::MapExtent extent{.nx = 512, .ny = 512, .dx = 100.0, .origin_x = 0.0,
                               .origin_y = 0.0};
    for (const double distance_m : {50.0, 10000.0, 400000.0}) {
        CAPTURE(distance_m);
        const lm::OrbitCamera before{.target = {10050.0, 20050.0, 321.0},  // cell (100, 200)
                                     .azimuth_deg = 200.0,
                                     .elevation_deg = 60.0,
                                     .distance_m = distance_m};
        const lm::View2D view = lm::flat_from_orbit(before, window);
        const lm::OrbitCamera after =
            lm::orbit_from_flat(before, view, lm::shown_extent(extent), window);
        CHECK(after.target == before.target);
        CHECK_THAT(after.distance_m, WithinRel(distance_m, 1e-12));
        CHECK(after.azimuth_deg == before.azimuth_deg);
        CHECK(after.elevation_deg == before.elevation_deg);
    }
    // Also with a target that a zoom has left beside the map.
    const lm::OrbitCamera beside{.target = {-3000.0, 20000.0, 5.0}, .distance_m = 10000.0};
    CHECK(lm::orbit_from_flat(beside, lm::flat_from_orbit(beside, window),
                              lm::shown_extent(extent), window)
              .target == beside.target);
}

TEST_CASE("the switch to 3D keeps the target on the ground shown") {
    // The outermost 10 cells are not shown, and the target stays at a cell's centre.
    const lm::View2D view{.centre_x = -10000.0, .centre_y = 30000.0, .metres_per_pixel = 50.0};
    const lm::OrbitCamera camera =
        lm::orbit_from_flat({.target = {20000.0, 20000.0, 0.0}}, view, lm::shown_extent(large),
                            {1280, 800});
    CHECK(camera.target.x == 1050.0);
    CHECK(camera.target.y == 30000.0);
}

TEST_CASE("the compass points north") {
    const auto check = [](double azimuth_deg, lm::vec2 expected) {
        CAPTURE(azimuth_deg);
        const lm::vec2 north = lm::north_on_screen(azimuth_deg);
        CHECK_THAT(north.x, WithinAbs(expected.x, 1e-12));
        CHECK_THAT(north.y, WithinAbs(expected.y, 1e-12));
    };
    check(0.0, {0.0, 1.0});
    check(90.0, {-1.0, 0.0});
    check(180.0, {0.0, -1.0});
    check(270.0, {1.0, 0.0});
    const lm::OrbitCamera camera{.target = {}, .azimuth_deg = 37.0, .distance_m = 1000.0};
    CHECK_THAT(lm::north_on_screen(37.0).x, WithinAbs(lm::camera_basis(camera).right.y, 1e-12));
}

TEST_CASE("a place is as far from the middle of the screen in both views") {
    const lm::ViewportPx window{1280, 800};
    const lm::View2D view{.centre_x = 40000.0, .centre_y = 60000.0, .metres_per_pixel = 20.0};
    const lm::OrbitCamera camera =
        lm::orbit_from_flat({.target = {}, .elevation_deg = 89.0}, view, large, window);
    const Ndc east = project(lm::view_projection(camera, 1280.0 / 800.0, {}),
                             {view.centre_x + 1000.0, view.centre_y, 0.0});
    const double in_3d = std::hypot(0.5 * 1280.0 * east.x, 0.5 * 800.0 * east.y);
    // The pixel that the 2D view has there.
    CHECK_THAT(lm::pixel_to_world(view, window, 640.0 + in_3d, 400.0).x - view.centre_x,
               WithinRel(1000.0, 1e-3));
}

TEST_CASE("panning moves the target along the camera's own directions") {
    const lm::ViewportPx viewport{800, 600};
    lm::OrbitCamera camera;
    camera.target = {3000.0, 500.0, 7.0};
    camera.distance_m = 600.0;
    // What a pixel covers at the target's distance.
    const double pixel = 2.0 * 600.0 * std::tan(22.5 * std::numbers::pi / 180.0) / 600.0;

    camera.azimuth_deg = 0.0;  // right is east
    lm::pan_orbit(camera, map, viewport, 100.0, 0.0);
    check_vec(camera.target, {3000.0 - 100.0 * pixel, 500.0, 7.0}, 1e-9);
    lm::pan_orbit(camera, map, viewport, 0.0, 100.0);  // forward is north
    check_vec(camera.target, {3000.0 - 100.0 * pixel, 500.0 - 100.0 * pixel, 7.0}, 1e-9);

    camera.target = {3000.0, 500.0, 7.0};
    camera.azimuth_deg = 90.0;  // right is south, forward is east
    lm::pan_orbit(camera, map, viewport, 100.0, 0.0);
    check_vec(camera.target, {3000.0, 500.0 + 100.0 * pixel, 7.0}, 1e-9);
    lm::pan_orbit(camera, map, viewport, 0.0, 100.0);
    check_vec(camera.target, {3000.0 - 100.0 * pixel, 500.0 + 100.0 * pixel, 7.0}, 1e-9);

    // The right axis agrees with what is on screen: what was under the middle
    // moves right when dragged right.
    camera.azimuth_deg = 230.0;
    camera.target = {3000.0, 500.0, 0.0};
    const lm::vec3 before = camera.target;
    lm::pan_orbit(camera, map, viewport, 50.0, 0.0);
    const lm::mat4 m = lm::view_projection(camera, 800.0 / 600.0, {});
    const Ndc moved = project(m, before);
    CHECK_THAT(moved.x, WithinAbs(2.0 * 50.0 / 800.0, 1e-9));
    CHECK_THAT(moved.y, WithinAbs(0.0, 1e-9));

    // The target stays between the first and last cell centres.
    camera.azimuth_deg = 0.0;
    lm::pan_orbit(camera, map, viewport, 1e9, 1e9);
    CHECK(camera.target.x == 1012.5);
    CHECK(camera.target.y == -487.5);
    lm::pan_orbit(camera, map, viewport, -1e9, -1e9);
    CHECK(camera.target.x == 4987.5);
    CHECK(camera.target.y == 1487.5);
}

TEST_CASE("a pan moves a target beside the map with the mouse, and no further out") {
    const lm::ViewportPx viewport{800, 600};
    lm::OrbitCamera camera;  // looks north
    camera.distance_m = 600.0;
    const double pixel = 2.0 * 600.0 * std::tan(22.5 * std::numbers::pi / 180.0) / 600.0;
    // 3 km west of the first cell centre, as a zoom out can leave it.
    camera.target = {1012.5 - 3000.0, 500.0, 7.0};
    lm::pan_orbit(camera, map, viewport, 0.0, 5.0);
    check_vec(camera.target, {1012.5 - 3000.0, 500.0 - 5.0 * pixel, 7.0}, 1e-9);
    lm::pan_orbit(camera, map, viewport, 5.0, 0.0);  // the ground east, so the target west
    check_vec(camera.target, {1012.5 - 3000.0, 500.0 - 5.0 * pixel, 7.0}, 1e-9);
    lm::pan_orbit(camera, map, viewport, -5.0, 0.0);
    check_vec(camera.target, {1012.5 - 3000.0 + 5.0 * pixel, 500.0 - 5.0 * pixel, 7.0}, 1e-9);
    // Once it is back, the map holds it again.
    lm::pan_orbit(camera, map, viewport, -4000.0 / pixel, 0.0);
    lm::pan_orbit(camera, map, viewport, 1e9, 0.0);
    CHECK(camera.target.x == 1012.5);
}

TEST_CASE("the 3D view leaves out the same strip on every side, and less of a small map") {
    const lm::MapExtent large{.nx = 512, .ny = 600, .dx = 100.0, .origin_x = 50.0, .origin_y = -7.0};
    const lm::MapExtent shown = lm::shown_extent(large);
    CHECK(shown.nx == 492);
    CHECK(shown.ny == 580);
    CHECK(shown.dx == 100.0);
    CHECK(shown.origin_x == 1050.0);
    CHECK(shown.origin_y == 993.0);

    const lm::MapExtent small = lm::shown_extent({.nx = 64, .ny = 200, .dx = 100.0});
    CHECK(small.nx == 60);
    CHECK(small.ny == 196);
    const lm::MapExtent strip = lm::shown_extent({.nx = 1030, .ny = 24, .dx = 1.0});
    CHECK(strip.nx == 1030);
    CHECK(strip.ny == 24);
}

TEST_CASE("the anchor is the centre of the cell under a point") {
    CHECK(lm::anchor_cell(map, {1000.0, -500.0}) == lm::CellIndex{0, 0});
    CHECK(lm::anchor_cell(map, {1030.0, -460.0}) == lm::CellIndex{1, 1});
    CHECK(lm::anchor_cell(map, {-1e300, 1e300}) == lm::CellIndex{0, 79});
    CHECK(lm::anchor_cell(map, {1e300, -1e300}) == lm::CellIndex{159, 0});
    CHECK(lm::anchor_position(map, {1, 2}) == lm::vec3{1037.5, -437.5, 0.0});
}

TEST_CASE("an anchored matrix puts relative positions where the world ones go") {
    lm::OrbitCamera camera = lm::fit_orbit(large, large_heights, 200.0, 1.6);
    camera.target = {81234.0, 90567.0, 200.0};
    camera.distance_m = 1500.0;
    camera.azimuth_deg = 123.0;
    camera.elevation_deg = 12.0;
    const lm::CellIndex cell = lm::anchor_cell(large, {camera.target.x, camera.target.y});
    const lm::vec3 anchor = lm::anchor_position(large, cell);
    const lm::mat4 world = lm::view_projection(camera, 1.6, {});
    const lm::mat4 relative = lm::view_projection(camera, 1.6, anchor);

    for (const lm::vec3 offset : {lm::vec3{0.0, 0.0, 200.0}, lm::vec3{300.0, -400.0, -50.0},
                                  lm::vec3{-700.0, 100.0, 900.0}}) {
        const Ndc a = project(world, anchor + offset);
        const Ndc b = project(relative, offset);
        CHECK_THAT(b.x, WithinAbs(a.x, 1e-9));
        CHECK_THAT(b.y, WithinAbs(a.y, 1e-9));
        CHECK_THAT(b.z, WithinAbs(a.z, 1e-9));
        CHECK_THAT(b.w, WithinRel(a.w, 1e-9));
    }
}

namespace {

// z = a x + b y + c on 37 x 23 cells of 25 m, with an origin that is not 0.
lm::Field2D<double> tilted_plane(double a, double b) {
    lm::Field2D<double> z(37, 23, 25.0, 1000.0, -500.0);
    for (int j = 0; j < z.ny(); ++j) {
        for (int i = 0; i < z.nx(); ++i) {
            const double x = z.origin_x() + (i + 0.5) * z.dx();
            const double y = z.origin_y() + (j + 0.5) * z.dx();
            z(i, j) = a * x + b * y + 40.0;
        }
    }
    return z;
}

}  // namespace

TEST_CASE("a tilted plane has its exact normal at every cell, edges included") {
    constexpr double a = 0.3;  // rises eastwards
    constexpr double b = -0.7;  // falls northwards
    const lm::Field2D<double> z = tilted_plane(a, b);
    const lm::vec3 expected = lm::normalize(lm::vec3{-a, -b, 1.0});
    for (const int stride : {1, 3, 7, 100}) {
        for (int j = 0; j < z.ny(); ++j) {
            for (int i = 0; i < z.nx(); ++i) {
                CAPTURE(stride, i, j);
                check_vec(lm::mesh_normal(z, i, j, stride, 1.0), expected, 1e-12);
            }
        }
    }
}

TEST_CASE("exaggeration lights a plane as a plane that many times steeper") {
    const lm::Field2D<double> z = tilted_plane(0.3, -0.7);
    check_vec(lm::mesh_normal(z, 5, 7, 2, 5.0), lm::normalize(lm::vec3{-1.5, 3.5, 1.0}), 1e-12);
}

TEST_CASE("flat ground and a single row of cells have no slope across them") {
    const lm::Field2D<double> flat(5, 4, 100.0, 0.0, 0.0, 12.0);
    check_vec(lm::mesh_normal(flat, 0, 0, 1, 20.0), {0.0, 0.0, 1.0}, 0.0);

    lm::Field2D<double> row(4, 1, 10.0);
    for (int i = 0; i < row.nx(); ++i) {
        row(i, 0) = 5.0 * i;  // dz/dx = 0.5
    }
    check_vec(lm::mesh_normal(row, 2, 0, 1, 1.0), lm::normalize(lm::vec3{-0.5, 0.0, 1.0}), 1e-12);
}

TEST_CASE("at stride 1 the mesh normal gives the 2D hillshade away from the edges") {
    lm::Field2D<double> z(48, 32, 100.0);
    for (int j = 0; j < z.ny(); ++j) {
        for (int i = 0; i < z.nx(); ++i) {
            // Steep enough that some cells face away from the sun entirely.
            z(i, j) = 900.0 * lm::gradient_noise2(i / 6.0, j / 6.0, 3);
        }
    }
    const lm::Field2D<double> shade = lm::hillshade(z);
    const lm::SunDirection sun = lm::sun_direction(lm::hillshade_default_azimuth_deg,
                                                   lm::hillshade_default_altitude_deg);
    int dark = 0;
    for (int j = 1; j < z.ny() - 1; ++j) {
        for (int i = 1; i < z.nx() - 1; ++i) {
            CAPTURE(i, j);
            const double lit = lm::dot(lm::mesh_normal(z, i, j, 1, 1.0),
                                       lm::vec3{sun.east, sun.north, sun.up});
            dark += lit <= 0.0 ? 1 : 0;
            CHECK_THAT(std::max(lit, 0.0), WithinAbs(shade(i, j), 1e-12));
        }
    }
    CHECK(dark > 0);
}

TEST_CASE("ground below sea level is drawn at sea level, and the rest exaggerated") {
    CHECK(lm::shown_height(250.0, 1.0, 0.0) == 250.0);
    CHECK(lm::shown_height(250.0, 4.0, 0.0) == 1000.0);
    CHECK(lm::shown_height(0.0, 4.0, 0.0) == 0.0);
    CHECK(lm::shown_height(-250.0, 4.0, 0.0) == 0.0);

    const auto check_range = [](lm::HeightRange range, double low, double high) {
        CHECK(range.min_m == low);
        CHECK(range.max_m == high);
    };
    check_range(lm::shown_heights({100.0, 900.0}, 1.0, 0.0), 100.0, 900.0);    // all land
    check_range(lm::shown_heights({100.0, 900.0}, 3.0, 0.0), 300.0, 2700.0);
    check_range(lm::shown_heights({-900.0, -100.0}, 3.0, 0.0), 0.0, 0.0);      // all sea
    check_range(lm::shown_heights({-900.0, 500.0}, 3.0, 0.0), 0.0, 1500.0);    // a coast

    // With the sea at -60 m its surface is exaggerated like any other height.
    CHECK(lm::shown_height(-250.0, 4.0, -60.0) == -240.0);
    CHECK(lm::shown_height(-30.0, 4.0, -60.0) == -120.0);
    check_range(lm::shown_heights({-900.0, 500.0}, 3.0, -60.0), -180.0, 1500.0);
}

TEST_CASE("haze matches the density added up along the line of sight") {
    // distance, one height, the other height, all metres
    const double lines[][3] = {{40000.0, 0.0, 0.0},       {10000.0, 500.0, 500.0},
                               {95000.0, 54000.0, 100.0}, {2500.0, 1500.0, 20.0},
                               {200000.0, 4000.0, 0.0},   {30000.0, 300.0, 300.001}};
    for (const auto& line : lines) {
        const double distance = line[0];
        const double from = line[1];
        const double to = line[2];
        CAPTURE(distance, from, to);
        // Midpoint rule over many short pieces.
        constexpr int pieces = 200000;
        double depth = 0.0;
        for (int k = 0; k < pieces; ++k) {
            const double height = from + (to - from) * (k + 0.5) / pieces;
            depth += std::exp(-height / lm::haze_scale_height_m) / lm::haze_distance_m *
                     distance / pieces;
        }
        CHECK_THAT(lm::haze_amount(distance, from, to), WithinRel(1.0 - std::exp(-depth), 1e-6));
    }
}

TEST_CASE("haze grows with distance and thins with height") {
    CHECK(lm::haze_amount(0.0, 0.0, 0.0) == 0.0);
    CHECK(lm::haze_amount(0.0, 800.0, 100.0) == 0.0);
    CHECK_THAT(lm::haze_amount(lm::haze_distance_m, 0.0, 0.0),
               WithinRel(1.0 - std::exp(-1.0), 1e-12));
    // Either end may be the eye.
    CHECK(lm::haze_amount(5000.0, 3000.0, 10.0) == lm::haze_amount(5000.0, 10.0, 3000.0));

    double previous = 0.0;
    for (const double distance : {1.0, 100.0, 1000.0, 10000.0, 100000.0, 1000000.0}) {
        const double haze = lm::haze_amount(distance, 100.0, 100.0);
        CHECK(haze > previous);
        CHECK(haze <= 1.0);
        previous = haze;
    }
    CHECK(lm::haze_amount(10000.0, 3000.0, 3000.0) < lm::haze_amount(10000.0, 0.0, 0.0));
    // Heights far outside any map neither overflow nor give NaN.
    CHECK(lm::haze_amount(1000.0, 1e9, 0.0) >= 0.0);
    CHECK(lm::haze_amount(1000.0, 1e9, 0.0) < 0.001);
}

TEST_CASE("the fitted camera sees little haze, a low view across the map much more") {
    // 10 km, the default 51.2 km and 100 km across.
    for (const double width : {10000.0, 51200.0, 100000.0}) {
        CAPTURE(width);
        const lm::MapExtent extent{.nx = 512, .ny = 512, .dx = width / 512.0};
        const lm::OrbitCamera camera = lm::fit_orbit(extent, {0.0, 750.0}, 100.0, 1.6);
        const double eye_height = lm::eye_position(camera).z;
        // The target, in the middle of the screen.
        CHECK(lm::haze_amount(camera.distance_m, eye_height, camera.target.z) < 0.10);
    }
    // From 500 m up to ground 100 km away.
    CHECK(lm::haze_amount(100000.0, 500.0, 0.0) > 0.8);
}

TEST_CASE("haze refuses a distance or height that is not usable") {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double infinity = std::numeric_limits<double>::infinity();
    CHECK_THROWS_AS(lm::haze_amount(-1.0, 0.0, 0.0), std::invalid_argument);
    CHECK_THROWS_AS(lm::haze_amount(nan, 0.0, 0.0), std::invalid_argument);
    CHECK_THROWS_AS(lm::haze_amount(infinity, 0.0, 0.0), std::invalid_argument);
    CHECK_THROWS_AS(lm::haze_amount(1.0, nan, 0.0), std::invalid_argument);
    CHECK_THROWS_AS(lm::haze_amount(1.0, 0.0, infinity), std::invalid_argument);
}

TEST_CASE("the camera basis is the one the view matrix uses") {
    for (const double azimuth : {0.0, 70.0, 200.0, 315.0}) {
        for (const double elevation : {1.0, 35.0, 89.0}) {
            CAPTURE(azimuth, elevation);
            const lm::OrbitCamera camera{.target = {3000.0, 500.0, 120.0},
                                         .azimuth_deg = azimuth,
                                         .elevation_deg = elevation,
                                         .distance_m = 5000.0};
            const lm::CameraBasis basis = lm::camera_basis(camera);
            CHECK_THAT(lm::length(basis.forward), WithinAbs(1.0, 1e-12));
            CHECK_THAT(lm::length(basis.right), WithinAbs(1.0, 1e-12));
            CHECK_THAT(lm::length(basis.up), WithinAbs(1.0, 1e-12));
            check_vec(lm::cross(basis.right, basis.forward), basis.up, 1e-12);
            const lm::vec3 eye = lm::eye_position(camera);
            check_vec(eye + basis.forward * camera.distance_m, camera.target, 1e-8);
            CHECK(basis.up.z > 0.0);

            // The sky's ray for a screen position projects back to it.
            constexpr double aspect = 1.6;
            const double half = std::tan(lm::orbit_fovy_deg * std::numbers::pi / 360.0);
            const lm::mat4 m = lm::view_projection(camera, aspect, {});
            for (const double x : {-1.0, 0.0, 0.5}) {
                for (const double y : {-0.5, 0.0, 1.0}) {
                    const lm::vec3 ray = basis.forward + basis.right * (x * half * aspect) +
                                         basis.up * (y * half);
                    const Ndc ndc = project(m, eye + ray * 1000.0);
                    CHECK_THAT(ndc.x, WithinAbs(x, 1e-9));
                    CHECK_THAT(ndc.y, WithinAbs(y, 1e-9));
                }
            }
        }
    }
    // At azimuth 0 the camera looks north, with east on its right.
    const lm::CameraBasis north =
        lm::camera_basis({.target = {}, .azimuth_deg = 0.0, .elevation_deg = 35.0,
                          .distance_m = 100.0});
    CHECK(north.forward.y > 0.0);
    CHECK_THAT(north.forward.x, WithinAbs(0.0, 1e-12));
    CHECK_THAT(north.right.x, WithinAbs(1.0, 1e-12));
}

TEST_CASE("the water value and the drawn level tell sea, lakes and dry ground apart") {
    CHECK(lm::water_value(0.0, true) == lm::water_sea);
    CHECK(lm::water_value(2.5, false) == 2.5);
    CHECK(lm::water_value(0.0, false) == 0.0);

    // A lake shallower than the drawing cutoff is dry; sea and deeper lakes are as they are.
    CHECK(lm::drawn_water(lm::min_drawn_depth_m * 0.99, false) == 0.0);
    CHECK(lm::drawn_water(lm::min_drawn_depth_m, false) == lm::min_drawn_depth_m);
    CHECK(lm::drawn_water(2.5, false) == 2.5);
    CHECK(lm::drawn_water(0.0, true) == lm::water_sea);

    CHECK(lm::drawn_level(-40.0, lm::water_sea, 0.0) == 0.0);  // sea: sea level
    CHECK(lm::drawn_level(-40.0, 55.0, 0.0) == 15.0);          // lake: its surface
    CHECK(lm::drawn_level(120.0, 5.0, 0.0) == 125.0);
    CHECK(lm::drawn_level(120.0, 0.0, 0.0) == 120.0);          // dry: the ground

    CHECK(lm::drawn_level(-100.0, lm::water_sea, -60.0) == -60.0);
    CHECK(lm::drawn_level(-40.0, 55.0, -60.0) == 15.0);
    CHECK(lm::drawn_level(-30.0, 0.0, -60.0) == -30.0);
    CHECK(lm::drawn_level(-80.0, 0.0, -60.0) == -80.0);
}

namespace {

struct WetGrid {
    lm::Field2D<double> z;
    lm::Field2D<double> water;
};

// One row of cells, the same in every row of rows.
WetGrid row_grid(std::initializer_list<double> ground, std::initializer_list<double> water,
                 int rows = 1) {
    const int nx = static_cast<int>(ground.size());
    WetGrid g{lm::Field2D<double>(nx, rows, 10.0), lm::Field2D<double>(nx, rows, 10.0)};
    for (int j = 0; j < rows; ++j) {
        std::copy(ground.begin(), ground.end(), g.z.values().begin() + j * nx);
        std::copy(water.begin(), water.end(), g.water.values().begin() + j * nx);
    }
    return g;
}

double depth_at(const WetGrid& g, int column, int row = 0, int stride = 1, double sea_m = 0.0) {
    return lm::vertex_water_depth(g.z, g.water, column, row, stride, sea_m);
}

constexpr double sea = lm::water_sea;

}  // namespace

TEST_CASE("on a sea coast the water depth is minus the ground, so water ends at sea level") {
    const WetGrid g = row_grid({-30.0, -10.0, 20.0, 50.0, 80.0}, {sea, sea, 0.0, 0.0, 0.0});
    CHECK(depth_at(g, 0) == 30.0);
    CHECK(depth_at(g, 1) == 10.0);
    CHECK(depth_at(g, 2) == -20.0);  // dry, beside the sea: -z
    CHECK(depth_at(g, 3) == 0.0);    // dry among dry: never water
    CHECK(depth_at(g, 4) == 0.0);
}

TEST_CASE("beside a lake the water depth ends where the ground reaches the lake's level") {
    // A lake at 105 m: ground 101 and 103 under water, a rim at 108 and 112.
    const WetGrid g = row_grid({112.0, 101.0, 103.0, 108.0, 90.0}, {0.0, 4.0, 2.0, 0.0, 0.0});
    CHECK(depth_at(g, 0) == -7.0);
    CHECK(depth_at(g, 1) == 4.0);
    CHECK(depth_at(g, 2) == 2.0);
    CHECK(depth_at(g, 3) == -3.0);
    CHECK(depth_at(g, 4) == 0.0);  // low ground away from the lake stays dry
    // The ground falling away beyond the rim (cell 4) does not lower cell 3.
}

TEST_CASE("a lake below sea level lies at its own level") {
    // Cut off from the sea, filled to 15 m.
    const WetGrid g = row_grid({25.0, -40.0, 25.0}, {0.0, 55.0, 0.0});
    CHECK(depth_at(g, 0) == -10.0);
    CHECK(depth_at(g, 1) == 55.0);
}

TEST_CASE("the water depth looks at all 8 neighbours, the lowest water level first") {
    WetGrid g{lm::Field2D<double>(3, 3, 10.0, 0.0, 0.0, 50.0),
              lm::Field2D<double>(3, 3, 10.0, 0.0, 0.0, 0.0)};
    CHECK(depth_at(g, 1, 1) == 0.0);  // a flat plateau
    for (int j = 0; j < 3; ++j) {
        for (int i = 0; i < 3; ++i) {
            if (i == 1 && j == 1) {
                continue;
            }
            CAPTURE(i, j);
            WetGrid one = g;
            one.z(i, j) = 40.0;
            one.water(i, j) = 3.0;  // a lake at 43 m
            CHECK(depth_at(one, 1, 1) == -7.0);
            one.z((i + 1) % 3, j) = -5.0;
            one.water((i + 1) % 3, j) = sea;
            if ((i + 1) % 3 != 1 || j != 1) {
                CHECK(depth_at(one, 1, 1) == -50.0);
            }
        }
    }
}

TEST_CASE("with a stride the water depth uses the neighbouring mesh vertices") {
    // Cells 0..7 at stride 3 give vertices at cells 0, 3, 6 and 7.
    const WetGrid g = row_grid({60.0, 1.0, 60.0, 60.0, 1.0, 60.0, 20.0, 50.0},
                               {0.0, 9.0, 0.0, 0.0, 9.0, 0.0, 2.0, 0.0});
    REQUIRE(lm::mesh_vertices(8, 3) == 4);
    // Lakes in cells 1 and 4 lie between vertices and are not seen.
    CHECK(depth_at(g, 0, 0, 3) == 0.0);
    // Vertex 1 (cell 3) sees the lake at vertex 2 (cell 6), at 22 m.
    CHECK(depth_at(g, 1, 0, 3) == -38.0);
    // The last vertex (cell 7) is one cell past vertex 2: cell 7 - 3 = 4 is no
    // vertex, cell 6 is.
    CHECK(depth_at(g, 3, 0, 3) == -28.0);
}

TEST_CASE("the water depth is the same with the ground and the sea 60 m lower") {
    // The grids of the tests above.
    std::vector<WetGrid> grids{
        row_grid({-30.0, -10.0, 20.0, 50.0, 80.0}, {sea, sea, 0.0, 0.0, 0.0}),
        row_grid({112.0, 101.0, 103.0, 108.0, 90.0}, {0.0, 4.0, 2.0, 0.0, 0.0}),
        row_grid({25.0, -40.0, 25.0}, {0.0, 55.0, 0.0}),
        row_grid({60.0, 1.0, 60.0, 60.0, 1.0, 60.0, 20.0, 50.0},
                 {0.0, 9.0, 0.0, 0.0, 9.0, 0.0, 2.0, 0.0})};
    // A plateau with the sea in each of the 9 cells and a lake in the next one.
    for (int k = 0; k < 9; ++k) {
        WetGrid& g = grids.emplace_back(WetGrid{lm::Field2D<double>(3, 3, 10.0, 0.0, 0.0, 50.0),
                                                lm::Field2D<double>(3, 3, 10.0, 0.0, 0.0, 0.0)});
        g.z(k % 3, k / 3) = -5.0;
        g.water(k % 3, k / 3) = sea;
        g.z((k + 1) % 3, k / 3) = 40.0;
        g.water((k + 1) % 3, k / 3) = 3.0;
    }
    for (std::size_t n = 0; n < grids.size(); ++n) {
        const WetGrid& g = grids[n];
        WetGrid low = g;
        for (double& z : low.z.values()) {
            z -= 60.0;
        }
        for (int stride = 1; stride <= g.z.nx(); ++stride) {
            for (int row = 0; row < lm::mesh_vertices(g.z.ny(), stride); ++row) {
                for (int column = 0; column < lm::mesh_vertices(g.z.nx(), stride); ++column) {
                    CAPTURE(n, stride, column, row);
                    CHECK_THAT(depth_at(low, column, row, stride, -60.0),
                               WithinAbs(depth_at(g, column, row, stride), 1e-9));
                }
            }
        }
    }
}

namespace {

// The discharge of a river 1 m wide, m^3/s. Its line is the thinnest, 1.5 pixels.
constexpr double one_metre_wide =
    1.0 / (lm::river_width_coefficient_m * lm::river_width_coefficient_m);

// A 6 x 6 grid of rivers: link bytes and areas, all dry with no segment. As made, its
// cells are 1 m and its rivers one cell wide.
struct RiverGrid {
    explicit RiverGrid(double dx = 1.0)
        : links(6, 6, dx, 0.0, 0.0, std::uint8_t{0}), area(6, 6, dx, 0.0, 0.0, 0.0) {}

    lm::Field2D<std::uint8_t> links;
    lm::Field2D<double> area;
    double threshold_m2 = 5.0;
    double discharge_per_m2 = one_metre_wide / 10.0;
    lm::Look look = lm::Look::accurate;

    // Dry cell (i, j) with this area, flowing (di, dj).
    void add(int i, int j, int di, int dj, double area_m2 = 10.0) {
        links(i, j) = lm::river_link_byte(di, dj, 0.0, 0.0);
        area(i, j) = area_m2;
    }

    lm::RiverPaint paint(double x, double y, lm::vec2 across, lm::vec2 up) const {
        return lm::river_paint({links, area, threshold_m2, discharge_per_m2, look}, {x, y},
                               across, up);
    }
    // Square pixels of k cells.
    lm::RiverPaint paint(double x, double y, double k) const {
        return paint(x, y, {k, 0.0}, {0.0, k});
    }
    double at(double x, double y, double k = 0.01) const { return paint(x, y, k).coverage; }
};

// The same, with areas that are discharges in m^3/s and no threshold.
RiverGrid discharge_grid(double dx, lm::Look look = lm::Look::accurate) {
    RiverGrid g(dx);
    g.threshold_m2 = 1e-9;
    g.discharge_per_m2 = 1.0;
    g.look = look;
    return g;
}

}  // namespace

TEST_CASE("river link bytes number the directions as FlowDirection does") {
    for (int dj = -1; dj <= 1; ++dj) {
        for (int di = -1; di <= 1; ++di) {
            CAPTURE(di, dj);
            lm::Field2D<std::uint32_t> receiver(3, 3, 1.0, 0.0, 0.0, 0u);
            receiver(1, 1) = static_cast<std::uint32_t>((1 + dj) * 3 + (1 + di));
            const auto direction = static_cast<int>(lm::flow_direction(receiver, 1, 1));
            CHECK((lm::river_link_byte(di, dj, 0.0, 0.0) & 15) == direction);
        }
    }
    CHECK_THROWS_AS(lm::river_link_byte(2, 0, 0.0, 0.0), std::invalid_argument);
    CHECK_THROWS_AS(lm::river_link_byte(0, -2, 0.0, 0.0), std::invalid_argument);
}

TEST_CASE("which cells can start a river segment") {
    const auto starts = [](int di, double water, double receiver_water) {
        return (lm::river_link_byte(di, 0, water, receiver_water) & lm::river_source_bit) != 0;
    };
    const double lake = 2.0;
    CHECK(starts(1, 0.0, 0.0));             // dry to dry
    CHECK(starts(1, 0.0, lake));            // into a lake
    CHECK(starts(1, 0.0, lm::water_sea));   // into the sea
    CHECK(starts(1, lake, 0.0));            // out of a lake
    CHECK_FALSE(starts(1, lake, lake));
    CHECK_FALSE(starts(1, lake, lm::water_sea));
    CHECK_FALSE(starts(1, lm::water_sea, 0.0));
    CHECK_FALSE(starts(0, 0.0, 0.0));       // its own receiver
}

TEST_CASE("a diagonal river is unbroken where its cells meet at corners") {
    RiverGrid g;
    g.add(1, 1, 1, 1);
    g.add(2, 2, 1, 1);
    for (double p = 1.5; p <= 3.0; p += 0.1) {
        CAPTURE(p);
        CHECK(g.at(p, p) == 1.0);
    }
    // One cell wide across the diagonal, also where one piece ends and the next starts:
    // covered just inside, not just outside.
    const double side = 1.0 / std::numbers::sqrt2;
    for (const double p : {2.0, 2.5}) {
        CHECK(g.at(p - 0.45 * side, p + 0.45 * side) == 1.0);
        CHECK(g.at(p - 0.55 * side, p + 0.55 * side) == 0.0);
    }
}

TEST_CASE("a river starts half a cell below its first cell and has round ends") {
    RiverGrid g;
    g.add(2, 2, 1, 0);
    // The receiver has no segment: its centre is reached, so the line passes the edge
    // (x = 2.5) of a receiver under water.
    CHECK(g.at(2.5, 2.0) == 1.0);
    CHECK(g.at(3.0, 2.0) == 1.0);
    CHECK(g.at(3.45, 2.0) == 1.0);
    CHECK(g.at(3.55, 2.0) == 0.0);
    CHECK(g.at(2.05, 2.0) == 1.0);
    CHECK(g.at(1.95, 2.0) == 0.0);
    CHECK_THAT(g.at(2.5, 2.5), WithinAbs(0.5, 1e-9));
}

TEST_CASE("river segments need the threshold area and the source bit") {
    RiverGrid g;
    g.add(2, 2, 1, 0);
    g.area(2, 2) = 4.999;
    CHECK(g.at(2.5, 2.0) == 0.0);
    g.area(2, 2) = 5.0;
    CHECK(g.at(2.5, 2.0) == 1.0);
    g.links(2, 2) = lm::river_link_byte(1, 0, lm::water_sea, 0.0);
    CHECK(g.at(2.5, 2.0) == 0.0);
    // The area of the receiver does not matter.
    g.links(2, 2) = 0;
    g.area(3, 2) = 100.0;
    CHECK(g.at(2.5, 2.0) == 0.0);
}

TEST_CASE("scenic distant rivers keep 1.5 pixels up to the cap, then keep that shape") {
    RiverGrid g;
    g.look = lm::Look::scenic;
    g.discharge_per_m2 = 1e-12;  // so little that the law's width, widened, is nothing
    g.add(2, 2, 1, 0);
    // 1 cell per pixel: the half-width is 0.75 cells, with half coverage there.
    CHECK_THAT(g.at(2.5, 2.75, 1.0), WithinAbs(0.5, 1e-9));
    CHECK(g.at(2.5, 2.0, 1.0) == 1.0);

    const double cap = lm::river_max_cells_per_pixel;
    CHECK_THAT(cap, WithinRel(1.2, 1e-12));
    CHECK_THAT(g.at(2.5, 2.0, cap), WithinAbs(1.0, 1e-9));
    CHECK_THAT(g.at(2.5, 2.9, cap), WithinAbs(0.5, 1e-9));
    // Beyond the cap, however far: the shape in cells is that of the cap.
    for (const double k : {2.0 * cap, 100.0 * cap}) {
        CAPTURE(k);
        CHECK_THAT(g.at(2.5, 2.0, k), WithinAbs(1.0, 1e-9));
        CHECK_THAT(g.at(2.5, 2.9, k), WithinAbs(0.5, 1e-9));
        CHECK(g.at(2.5, 3.45, k) > 0.0);
        CHECK(g.at(2.5, 3.51, k) == 0.0);
    }
}

TEST_CASE("river widths are measured along their own direction on screen") {
    // A foreshortened view: pixels are 0.1 cells across and 1 cell upwards.
    RiverGrid across_view;
    across_view.add(2, 2, 1, 0);
    RiverGrid along_view;
    along_view.add(2, 2, 0, 1);
    const auto at = [](const RiverGrid& g, double x, double y) {
        return g.paint(x, y, {0.1, 0.0}, {0.0, 1.0}).coverage;
    };
    // East-west: 1 cell wide, with an edge as soft as the pixels are tall.
    CHECK(at(across_view, 2.5, 2.0) == 1.0);
    CHECK_THAT(at(across_view, 2.5, 2.5), WithinAbs(0.5, 1e-9));
    CHECK_THAT(at(across_view, 2.5, 2.75), WithinAbs(0.25, 1e-9));
    // North-south: 1 cell wide, with a narrow edge.
    CHECK_THAT(at(along_view, 2.5, 2.5), WithinAbs(0.5, 1e-9));
    CHECK(at(along_view, 2.56, 2.5) == 0.0);
}

TEST_CASE("a river's width follows the law") {
    CHECK(lm::river_width_m(0.0) == 0.0);
    CHECK_THAT(lm::river_width_m(1.0), WithinRel(7.2, 1e-12));
    CHECK_THAT(lm::river_width_m(100.0), WithinRel(72.0, 1e-12));
    CHECK_THROWS_AS(lm::river_width_m(-1.0), std::invalid_argument);
    CHECK_THROWS_AS(lm::river_width_m(std::numeric_limits<double>::quiet_NaN()),
                    std::invalid_argument);
    CHECK_THROWS_AS(lm::river_width_m(std::numeric_limits<double>::infinity()),
                    std::invalid_argument);
    // 100 km^2 under 1 m of rain a year.
    const double per_m2 = 1.0 / lm::seconds_per_year;
    const double width = 7.2 * std::sqrt(1e8 / lm::seconds_per_year);
    CHECK_THAT(lm::river_true_half_width_cells(1e8 * per_m2, 100.0),
               WithinRel(0.5 * width / 100.0, 1e-12));
}

TEST_CASE("a river's size is the place of its discharge on a logarithmic scale") {
    CHECK(lm::river_size(0.0) == 0.0);
    CHECK(lm::river_size(0.03) == 0.0);
    CHECK_THAT(lm::river_size(std::sqrt(0.03 * 1000.0)), WithinAbs(0.5, 1e-12));
    CHECK_THAT(lm::river_size(1000.0), WithinAbs(1.0, 1e-12));
    CHECK(lm::river_size(1e6) == 1.0);
}

TEST_CASE("a river close up is as wide as its own cell's discharge says") {
    for (const double dx : {10.0, 100.0}) {
        CAPTURE(dx);
        RiverGrid g = discharge_grid(dx);
        g.add(2, 1, 1, 0, 1.0);
        g.add(2, 4, 1, 0, 4.0);
        const double k = 0.1 / dx;  // 0.1 m a pixel
        const double half = 3.6 / dx;
        CHECK_THAT(g.at(2.5, 1.0 + half, k), WithinAbs(0.5, 1e-9));
        CHECK_THAT(g.at(2.5, 4.0 - 2.0 * half, k), WithinAbs(0.5, 1e-9));
        CHECK(g.paint(2.5, 1.0, k).rule == lm::RiverWidthRule::law);
        // Four times the rain, twice the width.
        g.discharge_per_m2 = 4.0;
        CHECK_THAT(g.at(2.5, 1.0 + 2.0 * half, k), WithinAbs(0.5, 1e-9));
        CHECK_THAT(g.at(2.5, 4.0 - 4.0 * half, k), WithinAbs(0.5, 1e-9));
    }
}

TEST_CASE("the scenic look widens rivers from afar and not close up") {
    constexpr double dx = 100.0;
    RiverGrid scenic = discharge_grid(dx, lm::Look::scenic);
    scenic.add(2, 2, 1, 0, 25.0);
    scenic.add(3, 2, 1, 1, 30.0);
    RiverGrid accurate = scenic;
    accurate.look = lm::Look::accurate;
    // Short of 1 m a pixel, where rounding can take the factor just above 1.
    for (const double metres : {0.05, 0.5, 0.999}) {
        for (double y = 1.0; y <= 4.0; y += 0.013) {
            CAPTURE(metres, y);
            const lm::RiverPaint a = accurate.paint(3.2, y, metres / dx);
            const lm::RiverPaint b = scenic.paint(3.2, y, metres / dx);
            CHECK(a.coverage == b.coverage);
            CHECK(a.shade == b.shade);
            CHECK(a.rule == b.rule);
        }
    }
    // 25 m^3/s alone: 18 m to each side.
    scenic.links(3, 2) = accurate.links(3, 2) = 0;
    const auto half_covered_at = [&](const RiverGrid& g, double metres, double half_m) {
        CAPTURE(metres, half_m);
        CHECK_THAT(g.at(2.7, 2.0 - half_m / dx, metres / dx), WithinAbs(0.5, 1e-9));
    };
    half_covered_at(scenic, 4.0, 2.0 * 18.0);
    half_covered_at(scenic, 25.0, 5.0 * 18.0);
    half_covered_at(scenic, 100.0, 10.0 * 18.0);
    half_covered_at(scenic, 110.0, 10.0 * 18.0);
    half_covered_at(accurate, 5.0, 18.0);
    half_covered_at(accurate, 10.0, 18.0);
    CHECK(scenic.paint(2.7, 2.0, 0.05).rule == lm::RiverWidthRule::widened);
    CHECK(accurate.paint(2.7, 2.0, 0.05).rule == lm::RiverWidthRule::law);
}

TEST_CASE("no river is wider than the cap, nor reaches further than the search") {
    CHECK_THAT(lm::river_max_half_width_cells, WithinRel(1.8, 1e-12));
    CHECK_THAT(lm::river_max_reach_cells, WithinRel(2.4, 1e-12));
    // Wider than that by the law alone, and by the scenic factor.
    RiverGrid accurate = discharge_grid(100.0);
    accurate.add(2, 2, 1, 0, 1e5);
    RiverGrid scenic = discharge_grid(100.0, lm::Look::scenic);
    scenic.add(2, 2, 1, 0, 300.0);
    for (const RiverGrid* g : {&accurate, &scenic}) {
        CHECK_THAT(g->at(2.5, 3.8, 0.2), WithinAbs(0.5, 1e-9));
        CHECK(g->paint(2.5, 2.0, 0.2).rule == lm::RiverWidthRule::cap);
        for (const double k : {0.2, 1.0, 1.2, 5.0, 100.0}) {
            CAPTURE(k);
            CHECK(g->at(2.5, 4.4 + 1e-9, k) == 0.0);
        }
    }
    CHECK(accurate.at(2.5, 4.35, 5.0) > 0.0);
}

TEST_CASE("each block has the largest river that can cover a pixel of its cells") {
    // Of 23 x 18 cells, so that the last blocks are narrower; a cell in seven has a river
    // and another a large area without one.
    lm::Field2D<std::uint8_t> links(23, 18, 100.0);
    lm::Field2D<double> area(23, 18, 100.0);
    std::mt19937 random(5);
    for (int j = 0; j < 18; ++j) {
        for (int i = 0; i < 23; ++i) {
            area(i, j) = std::exp(std::uniform_real_distribution(0.0, 12.0)(random));
            if (random() % 7 == 0 && i > 0 && j > 0 && i < 22 && j < 17) {
                const int d = static_cast<int>(random() % 4);
                links(i, j) = lm::river_link_byte(d == 0 ? 1 : d == 1 ? -1 : 0,
                                                  d == 2 ? 1 : d == 3 ? -1 : 0, 0.0, 0.0);
            }
        }
    }
    const lm::Field2D<float> nearby = lm::nearby_river_areas(links, area);
    REQUIRE(nearby.nx() == 6);
    REQUIRE(nearby.ny() == 5);
    for (int v = 0; v < 5; ++v) {
        for (int u = 0; u < 6; ++u) {
            CAPTURE(u, v);
            float most = 0.0f;
            for (int j = 0; j < 18; ++j) {
                for (int i = 0; i < 23; ++i) {
                    if (links(i, j) != 0 && std::abs(i / 4 - u) <= 1 && std::abs(j / 4 - v) <= 1) {
                        most = std::max(most, static_cast<float>(area(i, j)));
                    }
                }
            }
            CHECK(nearby(u, v) == most);
        }
    }
    CHECK_THROWS_AS(
        lm::nearby_river_areas(links, lm::Field2D<double>(23, 17, 100.0)),
        std::invalid_argument);
}

TEST_CASE("no pixel has a river where its block's area is below the threshold") {
    // One river as wide and as far-reaching as there is, in every place within its block
    // and every direction, seen from pixels all around it.
    int covered = 0;
    int skipped = 0;
    for (int place = 0; place < 16; ++place) {
        for (int direction = 0; direction < 9; ++direction) {
            const int di = direction % 3 - 1;
            const int dj = direction / 3 - 1;
            if (di == 0 && dj == 0) {
                continue;
            }
            const int i = 8 + place % 4;
            const int j = 8 + place / 4;
            lm::Field2D<std::uint8_t> links(20, 20, 100.0);
            lm::Field2D<double> area(20, 20, 100.0);
            links(i, j) = lm::river_link_byte(di, dj, 0.0, 0.0);
            links(i + di, j + dj) = lm::river_link_byte(di, dj, 0.0, 0.0);
            area(i, j) = 1e5;
            area(i + di, j + dj) = 1.0;  // below the threshold: it only leads the line on
            const lm::Field2D<float> nearby = lm::nearby_river_areas(links, area);
            const lm::Rivers rivers{links, area, 5.0, 1.0, lm::Look::scenic};
            for (double y = 0.0; y < 19.0; y += 0.24) {
                for (double x = 0.0; x < 19.0; x += 0.24) {
                    const bool any =
                        lm::river_paint(rivers, {x, y}, {5.0, 0.0}, {0.0, 5.0}).coverage > 0.0;
                    const float near = nearby(static_cast<int>(std::floor(x + 0.5)) / 4,
                                              static_cast<int>(std::floor(y + 0.5)) / 4);
                    if (any && near < 5.0f) {
                        CAPTURE(i, j, di, dj, x, y);
                        FAIL_CHECK("a river that the shader would leave out");
                    }
                    covered += any ? 1 : 0;
                    skipped += near < 5.0f ? 1 : 0;
                }
            }
        }
    }
    CHECK(covered > 0);
    CHECK(skipped > covered);
}

TEST_CASE("a river thinner than its line is drawn as that line, wider for more water") {
    const double middle = std::sqrt(0.03 * 1000.0);
    for (const auto& [discharge, half_px] :
         {std::pair{0.001, 0.75}, {0.03, 0.75}, {middle, 1.125}, {1000.0, 1.5}, {1e4, 1.5}}) {
        CAPTURE(discharge);
        CHECK_THAT(lm::river_line_half_width_px(discharge), WithinAbs(half_px, 1e-12));
        // Scenic, on cells so large that the law's width, widened, is nothing.
        RiverGrid g = discharge_grid(1e5, lm::Look::scenic);
        g.add(2, 2, 1, 0, discharge);
        for (const double k : {0.05, 0.6, 1.2}) {
            CAPTURE(k);
            CHECK_THAT(g.at(2.5, 2.0 + half_px * k, k), WithinAbs(0.5, 1e-9));
        }
        CHECK_THAT(g.at(2.5, 2.0 + half_px * 1.2, 30.0), WithinAbs(0.5, 1e-9));
        CHECK(g.paint(2.5, 2.0, 0.6).rule == lm::RiverWidthRule::line);
    }
}

namespace {

// The width of what is drawn across (x, y) along the unit direction (ux, uy), cells.
double width_across(const RiverGrid& g, double x, double y, double ux, double uy, double k) {
    constexpr double step = 1e-3;
    double width = 0.0;
    for (double d = -1.4; d <= 1.4; d += step) {
        width += step * g.at(x + d * ux, y + d * uy, k);
    }
    return width;
}

}  // namespace

TEST_CASE("below a confluence a river is wider than each that joined it") {
    const double side = 1.0 / std::numbers::sqrt2;
    for (const lm::Look look : {lm::Look::accurate, lm::Look::scenic}) {
        RiverGrid g = discharge_grid(60.0, look);
        for (int i = 0; i < 2; ++i) {
            g.add(i, i, 1, 1, 1.0);
            g.add(i, 4 - i, 1, -1, 0.5);
        }
        for (int i = 2; i < 5; ++i) {
            g.add(i, 2, 1, 0, 1.5);
        }
        const bool scenic = look == lm::Look::scenic;
        const lm::RiverWidthRule widened =
            scenic ? lm::RiverWidthRule::widened : lm::RiverWidthRule::law;
        const lm::RiverWidthRule from_afar =
            scenic ? lm::RiverWidthRule::line : lm::RiverWidthRule::law;
        for (const auto& [metres, rule] :
             {std::pair{0.5, lm::RiverWidthRule::law}, {1.5, widened}, {60.0, from_afar}}) {
            const double k = metres / 60.0;
            CAPTURE(look == lm::Look::scenic, metres);
            CHECK(g.paint(0.5, 0.5, k).rule == rule);
            CHECK(g.paint(4.5, 2.0, k).rule == rule);
            const double trunk = width_across(g, 4.5, 2.0, 0.0, 1.0, k);
            const double larger = width_across(g, 0.5, 0.5, side, -side, k);
            const double smaller = width_across(g, 0.5, 3.5, side, side, k);
            CHECK(trunk > 1.02 * larger);
            CHECK(larger > 1.02 * smaller);
        }
    }
}

TEST_CASE("the accurate look draws a river its true width, also thinner than a pixel") {
    RiverGrid g = discharge_grid(100.0);
    g.add(2, 2, 1, 0, 1.0);  // 7.2 m wide
    const double width = 0.072;
    for (const double k : {0.01, 0.5, 1.0, 3.0}) {
        CAPTURE(k);
        // What the pixels cover across it adds up to its width, in cells.
        CHECK_THAT(width_across(g, 2.5, 2.0, 0.0, 1.0, k), WithinAbs(width, 2e-3));
        CHECK(g.paint(2.5, 2.0, k).rule == lm::RiverWidthRule::law);
    }
    // At 50 m a pixel it covers 7.2 m of the 50 under it.
    CHECK_THAT(g.at(2.5, 2.0, 0.5), WithinAbs(0.144, 1e-9));
}

TEST_CASE("a river's shade is its size, and over another the larger one's") {
    RiverGrid g = discharge_grid(30.0);
    g.add(1, 2, 1, 0, 100.0);  // 36 m to each side
    g.add(2, 2, 1, 0, 100.0);
    g.add(3, 2, 1, 0, 1.0);
    g.add(4, 2, 1, 0, 1.0);
    g.add(3, 4, 1, 0, 1.0);
    const double of_large = lm::river_size(100.0);
    const double of_small = lm::river_size(1.0);
    REQUIRE(of_small < of_large);
    const double k = 0.01;
    CHECK(g.paint(0.5, 5.5, k).coverage == 0.0);
    CHECK(g.paint(0.5, 5.5, k).shade == 0.0);
    CHECK_THAT(g.paint(1.5, 2.0, k).shade, WithinAbs(of_large, 1e-12));
    // Alone, in the middle and where it covers half the pixel.
    CHECK_THAT(g.paint(3.5, 4.0, k).shade, WithinAbs(of_small, 1e-12));
    CHECK_THAT(g.paint(3.5, 4.0 + 3.6 / 30.0, k).coverage, WithinAbs(0.5, 1e-9));
    CHECK_THAT(g.paint(3.5, 4.0 + 3.6 / 30.0, k).shade, WithinAbs(of_small, 1e-12));
    // The small one starts inside the round end of the large one.
    CHECK_THAT(g.paint(3.6, 2.0, k).shade, WithinAbs(of_large, 1e-12));
    const lm::RiverPaint edge = g.paint(3.6, 2.0 + 3.6 / 30.0, k);
    CHECK(edge.coverage == 1.0);
    CHECK_THAT(edge.shade, WithinAbs(of_large, 1e-12));
    // Where the large one ends, over the small one, the shade goes from one to the other.
    const double end = 3.5 + 36.0 / 30.0;
    CHECK_THAT(g.paint(end - 2.0 * k, 2.0, k).shade, WithinAbs(of_large, 1e-12));
    const double between = g.paint(end - 0.2 * k, 2.0, k).shade;
    CHECK(between > of_small);
    CHECK(between < of_large);
}

namespace {

// The paint's coverage worked out here over every cell's piece, with no search and no
// piece skipped. The grid's cells are 100 m.
double coverage_of_every_piece(const RiverGrid& g, lm::vec2 at, lm::vec2 across, lm::vec2 up) {
    const auto step_of = [&g](int i, int j) {
        static constexpr int di[9] = {0, 0, 1, 1, 1, 0, -1, -1, -1};
        static constexpr int dj[9] = {0, 1, 1, 0, -1, -1, -1, 0, 1};
        const int code = g.links(i, j) & 15;
        return std::pair{di[code], dj[code]};
    };
    const bool scenic = g.look == lm::Look::scenic;
    double most = 0.0;
    for (int j = 0; j < 6; ++j) {
        for (int i = 0; i < 6; ++i) {
            if ((g.links(i, j) & 16) == 0) {
                continue;
            }
            const auto [di, dj] = step_of(i, j);
            const double bx = i + di;
            const double by = j + dj;
            double ex = bx;
            double ey = by;
            if ((g.links(i + di, j + dj) & 16) != 0) {
                const auto [ri, rj] = step_of(i + di, j + dj);
                ex += 0.5 * ri;
                ey += 0.5 * rj;
            }
            const auto point = [&](double t) {
                // The curve through its control polygon, by de Casteljau's halving.
                const double fx = i + 0.5 * di;
                const double fy = j + 0.5 * dj;
                return lm::vec2{std::lerp(std::lerp(fx, bx, t), std::lerp(bx, ex, t), t),
                                std::lerp(std::lerp(fy, by, t), std::lerp(by, ey, t), t)};
            };
            lm::vec2 nearest{1e9, 1e9};
            for (int part = 0; part < 4; ++part) {
                const lm::vec2 a = point(0.25 * part);
                const lm::vec2 along = point(0.25 * (part + 1)) - a;
                const lm::vec2 from = at - a;
                const double t = std::clamp((from.x * along.x + from.y * along.y) /
                                                (along.x * along.x + along.y * along.y),
                                            0.0, 1.0);
                const lm::vec2 away = from - t * along;
                if (std::hypot(away.x, away.y) < std::hypot(nearest.x, nearest.y)) {
                    nearest = away;
                }
            }
            const double q = g.area(i, j) * g.discharge_per_m2;
            const double d = std::hypot(nearest.x, nearest.y);
            // On the line itself any direction will do: such pixels are square here.
            const lm::vec2 u = d > 1e-6 ? nearest / d : lm::vec2{1.0, 0.0};
            const double k = std::hypot(across.x * u.x + across.y * u.y,
                                        up.x * u.x + up.y * u.y);
            const double factor = scenic ? std::clamp(std::sqrt(100.0 * k), 1.0, 10.0) : 1.0;
            const double capped = std::min(k, 1.2);
            const double line = scenic ? capped * lm::river_line_half_width_px(q) : 0.0;
            const double half = std::max(
                std::min(factor * lm::river_true_half_width_cells(q, 100.0), 1.8), line);
            most = std::max(most, std::clamp(std::min((half - d) / capped + 0.5,
                                                      2.0 * half / capped),
                                             0.0, 1.0));
        }
    }
    return most;
}

// Rivers from the smallest to wider than the cap, with bends and junctions.
RiverGrid winding_rivers() {
    RiverGrid g = discharge_grid(100.0);
    for (int j = 1; j < 5; ++j) {
        for (int i = 1; i < 5; ++i) {
            g.add(i, j, (i + j) % 3 - 1, j % 2 == 0 ? 1 : -1, std::pow(10.0, i + j - 4));
        }
    }
    return g;
}

// The eight steps to a neighbour, in order around the cell.
constexpr std::array<std::array<int, 2>, 8> steps_around = {
    {{0, 1}, {1, 1}, {1, 0}, {1, -1}, {0, -1}, {-1, -1}, {-1, 0}, {-1, 1}}};

// The piece of cell (2, 2) whose water goes by `step`, then by `next`; on from a dry
// receiver, or ending at a wet one.
lm::RiverPiece piece_of(const std::array<int, 2>& step, const std::array<int, 2>& next,
                        double receiver_water = 0.0) {
    return lm::river_piece({2, 2}, lm::river_link_byte(step[0], step[1], 0.0, receiver_water),
                           lm::river_link_byte(next[0], next[1], receiver_water, receiver_water));
}

}  // namespace

TEST_CASE("the river search misses no piece") {
    // In square pixels up to far beyond the cap, also from outside the grid.
    RiverGrid all = winding_rivers();
    for (const lm::Look look : {lm::Look::accurate, lm::Look::scenic}) {
        all.look = look;
        for (const double k : {0.005, 0.05, 1.0, 3.0}) {
            for (double y = -4.0; y <= 9.0; y += 0.37) {
                for (double x = -4.0; x <= 9.0; x += 0.37) {
                    CAPTURE(look == lm::Look::scenic, k, x, y);
                    const double expected =
                        coverage_of_every_piece(all, {x, y}, {k, 0.0}, {0.0, k});
                    CHECK_THAT(all.at(x, y, k), WithinAbs(expected, 1e-9));
                }
            }
        }
    }
}

TEST_CASE("skipping a river's piece changes nothing") {
    // Random pixels, stretched and turned any way, over rivers with bends.
    RiverGrid all = winding_rivers();
    std::mt19937 random(47);
    const auto between = [&random](double low, double high) {
        return std::uniform_real_distribution<double>(low, high)(random);
    };
    int covered = 0;
    for (int n = 0; n < 2000; ++n) {
        all.look = n % 2 == 0 ? lm::Look::accurate : lm::Look::scenic;
        const double size = std::pow(10.0, between(-2.5, 0.7));
        const lm::vec2 at{between(-2.0, 8.0), between(-2.0, 8.0)};
        const lm::vec2 across{size * between(-1.0, 1.0), size * between(-1.0, 1.0)};
        const lm::vec2 up{size * between(-1.0, 1.0), size * between(-1.0, 1.0)};
        CAPTURE(n, at.x, at.y, across.x, across.y, up.x, up.y);
        const double expected = coverage_of_every_piece(all, at, across, up);
        CHECK_THAT(all.paint(at.x, at.y, across, up).coverage, WithinAbs(expected, 1e-9));
        covered += expected > 0.0 && expected < 1.0 ? 1 : 0;
    }
    CHECK(covered > 100);  // pixels on an edge, where a missed piece shows
}

TEST_CASE("a river's corner is rounded") {
    int bends = 0;
    for (std::size_t a = 0; a < 8; ++a) {
        for (const std::size_t turn : {1u, 2u, 3u, 5u, 6u, 7u}) {  // 45, 90, 135 degrees
            const std::array<int, 2> step = steps_around[a];
            const std::array<int, 2> next = steps_around[(a + turn) % 8];
            CAPTURE(step[0], step[1], next[0], next[1]);
            const lm::RiverPiece piece = piece_of(step, next);
            const lm::vec2 bend{2.0 + step[0], 2.0 + step[1]};
            CHECK(lm::river_piece_point(piece, 0.0) ==
                  lm::vec2{2.0 + 0.5 * step[0], 2.0 + 0.5 * step[1]});
            CHECK(lm::river_piece_point(piece, 1.0) ==
                  lm::vec2{bend.x + 0.5 * next[0], bend.y + 0.5 * next[1]});

            // A tenth of a cell wide, close up: it goes round the bend's centre.
            RiverGrid g;
            g.discharge_per_m2 = 0.01 * one_metre_wide / 10.0;
            g.add(2, 2, step[0], step[1]);
            g.add(2 + step[0], 2 + step[1], next[0], next[1]);
            const lm::vec2 middle = lm::river_piece_point(piece, 0.5);
            CHECK(g.at(middle.x, middle.y) == 1.0);
            CHECK(g.at(bend.x, bend.y) == 0.0);
            ++bends;
        }
    }
    CHECK(bends == 48);
}

TEST_CASE("rivers join at one point in one direction") {
    // Into (2, 2) from the west and from the south, and on to the north-east.
    const std::uint8_t onward = lm::river_link_byte(1, 1, 0.0, 0.0);
    const lm::RiverPiece a = lm::river_piece({1, 2}, lm::river_link_byte(1, 0, 0.0, 0.0), onward);
    const lm::RiverPiece b = lm::river_piece({2, 1}, lm::river_link_byte(0, 1, 0.0, 0.0), onward);
    const lm::RiverPiece on =
        lm::river_piece({2, 2}, onward, lm::river_link_byte(0, 1, 0.0, 0.0));
    CHECK(a.to == b.to);
    CHECK(a.to == on.from);
    // The curves' directions there, which the two share with the piece they go on in.
    const auto turn_between = [](lm::vec2 p, lm::vec2 q) {
        return std::abs(p.x * q.y - p.y * q.x);
    };
    CHECK(turn_between(a.to - a.bend, b.to - b.bend) < 1e-12);
    CHECK(turn_between(a.to - a.bend, on.bend - on.from) < 1e-12);

    // Thin, close up: no gap along either, nor where they go on.
    RiverGrid g;
    g.discharge_per_m2 = 0.01 * one_metre_wide / 10.0;
    g.add(1, 2, 1, 0);
    g.add(2, 1, 0, 1);
    g.add(2, 2, 1, 1);
    g.add(3, 3, 0, 1);
    for (const lm::RiverPiece& piece : {a, b, on}) {
        for (int k = 0; k <= 40; ++k) {
            const lm::vec2 p = lm::river_piece_point(piece, k / 40.0);
            CAPTURE(p.x, p.y);
            CHECK(g.at(p.x, p.y) == 1.0);
        }
    }
}

TEST_CASE("three centres in line give a straight river line") {
    for (const std::array<int, 2>& step : steps_around) {
        const lm::RiverPiece piece = piece_of(step, step);
        for (int k = 0; k <= lm::river_line_parts; ++k) {
            const double t = static_cast<double>(k) / lm::river_line_parts;
            const lm::vec2 p = lm::river_piece_point(piece, t);
            CAPTURE(step[0], step[1], t);
            CHECK_THAT(p.x, WithinAbs(2.0 + (0.5 + t) * step[0], 1e-12));
            CHECK_THAT(p.y, WithinAbs(2.0 + (0.5 + t) * step[1], 1e-12));
        }
    }
}

TEST_CASE("a river ends at the centre of a wet cell or of one that is its own receiver") {
    const lm::vec2 centre{3.0, 1.0};
    for (const double water : {lm::water_sea, 2.0}) {
        CHECK(piece_of({1, -1}, {1, 0}, water).to == centre);
    }
    CHECK(piece_of({1, -1}, {0, 0}).to == centre);
}

TEST_CASE("a river's piece stays within 1.5 cells of its cell") {
    for (const std::array<int, 2>& step : steps_around) {
        for (const std::array<int, 2>& next : steps_around) {
            for (int k = 0; k <= 16; ++k) {
                const lm::vec2 p = lm::river_piece_point(piece_of(step, next), k / 16.0);
                CHECK(std::abs(p.x - 2.0) <= 1.5);
                CHECK(std::abs(p.y - 2.0) <= 1.5);
            }
        }
    }
}

TEST_CASE("the river paint rejects grids of different sizes") {
    const RiverGrid g;
    const lm::Field2D<double> small(5, 6, 1.0, 0.0, 0.0, 0.0);
    CHECK_THROWS_AS(lm::river_paint({g.links, small, 5.0, 1.0, lm::Look::accurate}, {0.0, 0.0},
                                    {1.0, 0.0}, {0.0, 1.0}),
                    std::invalid_argument);
}

TEST_CASE("the ground's value lies between those of the cells around it") {
    const std::array<double, 4> corners = {0.0, 1.0, 0.2, 0.6};  // sw, se, nw, ne
    for (const lm::GroundColour colour : {lm::GroundColour::uplift, lm::GroundColour::sediment,
                                          lm::GroundColour::hardness}) {
        // 0.25 in the south, 0.3 in the north, 0.4 of the way.
        CHECK_THAT(lm::ground_value(colour, corners, {0.25, 0.4}), WithinAbs(0.27, 1e-12));
    }
    // The nearest cell's.
    CHECK(lm::ground_value(lm::GroundColour::area, corners, {0.25, 0.4}) == 0.0);
    CHECK(lm::ground_value(lm::GroundColour::area, corners, {0.75, 0.6}) == 0.6);
    CHECK(lm::ground_value(lm::GroundColour::area, corners, {0.75, 0.4}) == 1.0);
    CHECK(lm::ground_value(lm::GroundColour::area, corners, {0.25, 0.6}) == 0.2);
}

TEST_CASE("hard rock ends in an edge one pixel wide") {
    CHECK_THAT(lm::hard_share(0.5, 0.1), WithinAbs(0.5, 1e-12));
    CHECK_THAT(lm::hard_share(0.45, 0.1), WithinAbs(0.0, 1e-12));
    CHECK_THAT(lm::hard_share(0.48, 0.1), WithinAbs(0.3, 1e-12));
    CHECK(lm::hard_share(0.7, 0.1) == 1.0);
    // The same value all over the pixel.
    CHECK(lm::hard_share(0.0, 0.0) == 0.0);
    CHECK(lm::hard_share(1.0, 0.0) == 1.0);

    // The slope east is 0.6 * 1 + 0.4 * 0.4 = 0.76 and north 0.75 * 0.2 - 0.25 * 0.4 = 0.05.
    const std::array<double, 4> corners = {0.0, 1.0, 0.2, 0.6};
    CHECK_THAT(lm::value_change(corners, {0.25, 0.4}, {0.1, 0.0}, {0.0, 0.2}),
               WithinAbs(0.086, 1e-12));
    // Each step's own size counts, whichever way it goes.
    CHECK_THAT(lm::value_change(corners, {0.25, 0.4}, {-0.1, 0.0}, {0.0, 0.2}),
               WithinAbs(0.086, 1e-12));
}

// ---- the spot under the mouse ----------------------------------------------

namespace {

constexpr lm::ViewportPx screen{.width = 1280, .height = 800};
constexpr std::array<lm::vec2, 5> pixels{
    {{640.0, 400.0}, {0.0, 0.0}, {1280.0, 800.0}, {100.5, 650.25}, {1000.0, 37.0}}};

// 6400 m across.
constexpr lm::MapExtent hilly{.nx = 64, .ny = 64, .dx = 100.0, .origin_x = 0.0,
                              .origin_y = 0.0};

lm::OrbitCamera camera_at(lm::vec3 target, double azimuth_deg, double elevation_deg,
                          double distance_m) {
    return {.target = target,
            .azimuth_deg = azimuth_deg,
            .elevation_deg = elevation_deg,
            .distance_m = distance_m};
}

void check_pixel(const lm::OrbitCamera& camera, lm::vec3 point, lm::vec2 expected) {
    const std::optional<lm::vec2> at = lm::pixel_of(camera, screen, point);
    REQUIRE(at.has_value());
    CHECK_THAT(at->x, WithinAbs(expected.x, 1e-6));
    CHECK_THAT(at->y, WithinAbs(expected.y, 1e-6));
}

// Hills up to 300 m high, given at the cells' centres and bilinear between them.
double hills(lm::WorldPoint at) {
    const auto cell = [](int i, int j) {
        return 150.0 + 75.0 * std::sin(1.1 * i + 0.4 * j) + 75.0 * std::sin(0.9 * j - 0.5 * i);
    };
    const double u = std::clamp(at.x / hilly.dx - 0.5, 0.0, hilly.nx - 1.0);
    const double v = std::clamp(at.y / hilly.dx - 0.5, 0.0, hilly.ny - 1.0);
    const int i = std::min(static_cast<int>(u), hilly.nx - 2);
    const int j = std::min(static_cast<int>(v), hilly.ny - 2);
    return std::lerp(std::lerp(cell(i, j), cell(i + 1, j), u - i),
                     std::lerp(cell(i, j + 1), cell(i + 1, j + 1), u - i), v - j);
}

// The first hill on a ray by steps of 1 m, halved. Written apart from pick_ground.
std::optional<double> first_hill(lm::vec3 eye, lm::vec3 ray) {
    const auto under = [&](double s) {
        const lm::vec3 at = eye + s * ray;
        return at.z <= hills({at.x, at.y});
    };
    bool over = false;  // the ray comes from over the ground, not from beside the map
    for (double s = 0.0; s < 20e3; s += 1.0) {
        const lm::vec3 at = eye + s * ray;
        if (at.x < 0.0 || at.y < 0.0 || at.x > 6400.0 || at.y > 6400.0) {
            continue;
        }
        if (!under(s) || !over) {
            over = !under(s);
            continue;
        }
        double low = s - 1.0;
        double high = s;
        while (high - low > 1e-4) {
            const double middle = 0.5 * (low + high);
            (under(middle) ? high : low) = middle;
        }
        return high;
    }
    return std::nullopt;
}

}  // namespace

TEST_CASE("a pixel's ray and the pixel of a point are each other's opposite") {
    const lm::OrbitCamera camera = camera_at({5000.0, 3000.0, 120.0}, 35.0, 28.0, 4000.0);
    check_vec(lm::pixel_ray(camera, screen, 640.0, 400.0), lm::camera_basis(camera).forward,
              1e-12);
    const lm::vec3 eye = lm::eye_position(camera);
    const lm::mat4 m = lm::view_projection(camera, 1280.0 / 800.0, {});
    for (const lm::vec2 at : pixels) {
        CAPTURE(at.x, at.y);
        const lm::vec3 point = eye + 1000.0 * lm::pixel_ray(camera, screen, at.x, at.y);
        check_pixel(camera, point, at);
        const Ndc ndc = project(m, point);
        CHECK_THAT(640.0 * (ndc.x + 1.0), WithinAbs(at.x, 1e-6));
        CHECK_THAT(400.0 * (ndc.y + 1.0), WithinAbs(at.y, 1e-6));
    }
    CHECK_FALSE(lm::pixel_of(camera, screen,
                             eye - 1000.0 * lm::camera_basis(camera).forward));
}

TEST_CASE("the pick meets a plane where the ray does") {
    const lm::OrbitCamera camera = camera_at({3200.0, 3200.0, 300.0}, 20.0, 30.0, 3000.0);
    const lm::vec3 eye = lm::eye_position(camera);
    for (const double slope : {0.0, 0.1}) {
        const auto plane = [slope](lm::WorldPoint at) { return slope * at.x; };
        const lm::HeightRange range{0.0, slope * 6400.0};
        for (const lm::vec2 at : {lm::vec2{640.0, 400.0}, {300.0, 200.0}, {900.0, 500.0},
                                  {1100.0, 100.0}}) {
            CAPTURE(slope, at.x, at.y);
            const lm::vec3 ray = lm::pixel_ray(camera, screen, at.x, at.y);
            // eye.z + s ray.z = slope (eye.x + s ray.x)
            const double s = (slope * eye.x - eye.z) / (ray.z - slope * ray.x);
            const lm::vec3 expected = eye + s * ray;
            REQUIRE(expected.x > 0.0);
            REQUIRE(expected.x < 6400.0);
            REQUIRE(expected.y > 0.0);
            REQUIRE(expected.y < 6400.0);
            const auto spot =
                lm::pick_ground(camera, screen, at.x, at.y, hilly, range, plane);
            REQUIRE(spot.has_value());
            CHECK(lm::length(*spot - expected) < 0.01);
        }
    }
}

TEST_CASE("the pick finds the first hill on the ray") {
    const lm::OrbitCamera camera = camera_at({3200.0, 3200.0, 150.0}, 35.0, 12.0, 5000.0);
    const lm::vec3 eye = lm::eye_position(camera);
    const auto ground = [](lm::WorldPoint at) { return hills(at); };
    std::mt19937 random(1);
    std::uniform_real_distribution<double> across(0.0, 1280.0);
    std::uniform_real_distribution<double> up(0.0, 800.0);
    const auto truth = [&](double x, double y) {
        return first_hill(eye, lm::pixel_ray(camera, screen, x, y));
    };
    int checked = 0;
    while (checked < 40) {
        const double x = across(random);
        const double y = up(random);
        const std::optional<double> s = truth(x, y);
        // Not within 2 pixels of a skyline, where the distance jumps.
        const std::optional<double> higher = truth(x, y + 2.0);
        const std::optional<double> lower = truth(x, y - 2.0);
        if (!s || !higher || !lower || *higher - *lower > 0.05 * *s) {
            continue;
        }
        CAPTURE(x, y, *s);
        const auto spot = lm::pick_ground(camera, screen, x, y, hilly, {0.0, 300.0}, ground);
        REQUIRE(spot.has_value());
        CHECK_THAT(lm::length(*spot - eye), WithinAbs(*s, 0.01));
        ++checked;
    }
}

TEST_CASE("a wall between a point and the eye hides it") {
    const lm::vec3 point{3000.0, 3250.0, 0.0};
    // Whether a wall 100 m high from west to east_edge hides the point from an eye in the west
    // that looks down by so many degrees. Its line of sight is d tan(degrees) high at d.
    const auto hidden = [&point](double west, double east_edge, double degrees,
                                 lm::MapExtent map = hilly) {
        const auto wall = [=](lm::WorldPoint at) {
            return at.x >= west && at.x < east_edge ? 100.0 : 0.0;
        };
        return lm::behind_ground(camera_at(point, 90.0, degrees, 2500.0), point, map, 100.0,
                                 wall);
    };
    CHECK(hidden(2000.0, 2100.0, 5.0));        // 79 to 87 m
    CHECK_FALSE(hidden(2000.0, 2100.0, 8.0));  // 126 m and more
    CHECK(hidden(2750.0, 2810.0, 5.0));        // from 190 m on, just wider than a step
    CHECK_FALSE(hidden(2870.0, 2930.0, 5.0));  // within the first 150 m
    CHECK_FALSE(hidden(400.0, 480.0, 2.0));    // behind the eye, at 501 m
    lm::MapExtent shown = hilly;               // without the wall
    shown.origin_x = 2200.0;
    shown.nx = 40;
    CHECK_FALSE(hidden(2000.0, 2100.0, 5.0, shown));
}

TEST_CASE("the pick finds nothing in the sky, off the ground shown or from under it") {
    const auto flat = [](lm::WorldPoint) { return 0.0; };
    const lm::HeightRange range{0.0, 0.0};
    const lm::OrbitCamera low = camera_at({3200.0, 3200.0, 0.0}, 0.0, 5.0, 3000.0);
    CHECK(lm::pick_ground(low, screen, 640.0, 400.0, hilly, range, flat));
    CHECK_FALSE(lm::pick_ground(low, screen, 640.0, 790.0, hilly, range, flat));

    // Looking down at (300, 3200), which the map has and the part shown leaves out.
    const lm::MapExtent shown{.nx = 44, .ny = 44, .dx = 100.0, .origin_x = 1000.0,
                              .origin_y = 1000.0};
    const lm::OrbitCamera beside = camera_at({300.0, 3200.0, 0.0}, 0.0, 60.0, 500.0);
    CHECK(lm::pick_ground(beside, screen, 640.0, 400.0, hilly, range, flat));
    CHECK_FALSE(lm::pick_ground(beside, screen, 640.0, 400.0, shown, range, flat));

    // Under a hill that ends before the ray does.
    const auto ridge = [](lm::WorldPoint at) { return at.y < 2500.0 ? 2000.0 : 0.0; };
    const lm::OrbitCamera under = camera_at({3200.0, 3200.0, 0.0}, 0.0, 30.0, 2000.0);
    CHECK_FALSE(lm::pick_ground(under, screen, 640.0, 400.0, hilly, {0.0, 2000.0}, ridge));
}

TEST_CASE("the target slides along the line of sight without changing the picture") {
    const lm::OrbitCamera start = camera_at({5000.0, 3000.0, 120.0}, 35.0, 28.0, 4000.0);
    const lm::vec3 eye = lm::eye_position(start);
    for (const double share : {0.3, 5.0}) {
        CAPTURE(share);
        lm::OrbitCamera camera = start;
        lm::set_target_depth(camera, share * start.distance_m);
        CHECK_THAT(camera.distance_m, WithinRel(share * 4000.0, 1e-12));
        check_vec(lm::eye_position(camera), eye, 1e-9 * 4000.0);
        for (const lm::vec2 at : pixels) {
            check_pixel(camera, eye + 1000.0 * lm::pixel_ray(start, screen, at.x, at.y), at);
        }
    }
    lm::OrbitCamera camera = start;
    CHECK_THROWS_AS(lm::set_target_depth(camera, 0.0), std::invalid_argument);
}

namespace {

// Lifted over flat ground at 0, as the app does it before each frame.
void lift(lm::OrbitCamera& camera) { camera.target.z += lm::eye_lift(camera, 0.0); }

// A spot on the ground 300 pixels from the middle, up and to the right, and a target over the
// ground a third as deep.
struct Hanging {
    lm::OrbitCamera camera = camera_at({0.0, 0.0, 0.0}, 35.0, 30.0, 9000.0);
    lm::vec3 spot;
    lm::vec2 at{820.0, 640.0};

    Hanging() {
        const lm::vec3 eye = lm::eye_position(camera);
        const lm::vec3 ray = lm::pixel_ray(camera, screen, at.x, at.y);
        spot = eye + (-eye.z / ray.z) * ray;
        const double depth = lm::dot(spot - eye, lm::camera_basis(camera).forward);
        lm::set_target_depth(camera, depth / 3.0);
    }
};

void notch(lm::OrbitCamera& camera, lm::OrbitLimits limits, double factor, lm::vec3 spot) {
    lm::zoom_orbit_about(camera, limits, factor, spot, lm::deepest_target(camera, 0.0));
    lift(camera);
}

constexpr lm::OrbitLimits wide_limits{.min_distance_m = 50.0, .max_distance_m = 100e3};

}  // namespace

TEST_CASE("the zoom keeps the spot at its pixel and comes back") {
    auto [camera, spot, at] = Hanging();
    const lm::vec3 eye = lm::eye_position(camera);
    check_pixel(camera, spot, at);
    for (const double factor : {1.1, 1.0 / 1.1}) {
        for (int k = 0; k < 20; ++k) {
            CAPTURE(factor, k);
            notch(camera, wide_limits, factor, spot);
            check_pixel(camera, spot, at);
        }
    }
    check_vec(lm::eye_position(camera), eye, 1e-6);
}

TEST_CASE("the zoom about a spot stops at the limits") {
    auto [camera, spot, at] = Hanging();
    for (const double factor : {1.1, 1.0 / 1.1}) {
        for (int k = 0; k < 120; ++k) {
            notch(camera, wide_limits, factor, spot);
        }
        CAPTURE(factor);
        CHECK(camera.distance_m ==
              (factor > 1.0 ? wide_limits.min_distance_m : wide_limits.max_distance_m));
        check_pixel(camera, spot, at);
    }
    CHECK_THROWS_AS(lm::zoom_orbit_about(camera, wide_limits, 0.0, spot, 1.0),
                    std::invalid_argument);
}

TEST_CASE("the target slides only as deep as the eye's height over the ground allows") {
    // The eye 10 m over the ground and 50 m from its target, looking 1 degree down.
    lm::OrbitCamera camera = camera_at({0.0, 0.0, 0.0}, 0.0, 1.0, 50.0);
    camera.target.z = 10.0 - 50.0 * std::sin(1.0 * std::numbers::pi / 180.0);
    const lm::vec3 eye = lm::eye_position(camera);
    CHECK_THAT(eye.z, WithinAbs(10.0, 1e-9));
    CHECK_THAT(lm::deepest_target(camera, 0.0), WithinRel(2500.0, 1e-9));  // 10 m / 0.004
    // A target deeper than that stays where it is.
    lm::OrbitCamera deep = camera;
    lm::set_target_depth(deep, 4000.0);
    CHECK_THAT(lm::deepest_target(deep, 0.0), WithinRel(4000.0, 1e-12));

    const lm::vec3 spot{eye.x, eye.y + 5000.0, 0.0};
    lm::zoom_orbit_about(camera, wide_limits, 1.1, spot, lm::deepest_target(camera, 0.0));
    CHECK_THAT(camera.distance_m, WithinRel(2500.0 / 1.1, 1e-9));
    CHECK(lm::eye_lift(camera, 0.0) < 1e-9);  // 0 but for rounding
}
