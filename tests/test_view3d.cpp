#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/view3d.hpp"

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

// Every corner of the box around the map is in front of the camera, between the
// clip planes and inside the screen.
void check_box_in_view(const lm::OrbitCamera& camera, const lm::MapExtent& extent,
                       lm::HeightRange range, double aspect) {
    const lm::mat4 m = lm::view_projection(camera, aspect, extent, range, {});
    for (const double x : {extent.origin_x, extent.origin_x + extent.nx * extent.dx}) {
        for (const double y : {extent.origin_y, extent.origin_y + extent.ny * extent.dx}) {
            for (const double z : {range.min_m, range.max_m}) {
                CAPTURE(x, y, z);
                const Ndc corner = project(m, {x, y, z});
                CHECK(corner.w > 0.0);
                CHECK(std::abs(corner.x) <= 1.0);
                CHECK(std::abs(corner.y) <= 1.0);
                CHECK(std::abs(corner.z) <= 1.0);
            }
        }
    }
}

}  // namespace

TEST_CASE("the mesh stride keeps the longer side at 1024 vertices or fewer") {
    CHECK(lm::mesh_stride(2, 2) == 1);
    CHECK(lm::mesh_stride(512, 512) == 1);
    CHECK(lm::mesh_stride(1024, 1024) == 1);
    CHECK(lm::mesh_stride(1025, 1025) == 2);
    CHECK(lm::mesh_stride(2048, 2048) == 2);
    CHECK(lm::mesh_stride(4096, 4096) == 4);
    CHECK(lm::mesh_stride(16384, 16384) == 16);
    CHECK(lm::mesh_stride(301, 157) == 1);
    CHECK(lm::mesh_stride(100, 4096) == 4);
    CHECK(lm::mesh_stride(4096, 100) == 4);
}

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
    const lm::mat4 m = lm::view_projection(camera, 1.6, map, heights, {});

    const Ndc middle = project(m, camera.target);
    CHECK_THAT(middle.x, WithinAbs(0.0, 1e-12));
    CHECK_THAT(middle.y, WithinAbs(0.0, 1e-12));
    CHECK_THAT(middle.w, WithinRel(2500.0, 1e-12));
    CHECK(project(m, camera.target + lm::vec3{100.0, 0.0, 0.0}).x > 0.0);
    CHECK(project(m, camera.target + lm::vec3{0.0, 100.0, 0.0}).y > 0.0);  // north is up screen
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

TEST_CASE("near is a thousandth of the distance and far reaches past the whole map") {
    lm::OrbitCamera camera = lm::fit_orbit(large, large_heights, 0.0, 1.6);
    camera.distance_m = 2000.0;
    camera.target = {50.0, 50.0, 0.0};  // the south-west corner
    camera.azimuth_deg = 45.0;
    camera.elevation_deg = 1.0;
    const lm::ClipPlanes planes = lm::clip_planes(camera, large, large_heights);
    CHECK(planes.near_m == 2.0);

    const lm::vec3 eye = lm::eye_position(camera);
    const double opposite = lm::length(lm::vec3{102400.0, 102400.0, -1500.0} - eye);
    CHECK(planes.far_m >= opposite);
    CHECK(planes.far_m <= 1.02 * lm::length(lm::vec3{102400.0, 102400.0, 1500.0} - eye) + 1.0);
}

TEST_CASE("zoom stops at ten cells and at four times the fitted distance") {
    const lm::OrbitLimits limits = lm::orbit_limits(large, large_heights, 1.6);
    CHECK(limits.min_distance_m == 1000.0);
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

    // A map of 2 x 2 cells fits closer than ten cells.
    const lm::MapExtent tiny{.nx = 2, .ny = 2, .dx = 10.0};
    const lm::OrbitLimits tiny_limits = lm::orbit_limits(tiny, {}, 1.0);
    CHECK(tiny_limits.min_distance_m < 100.0);
    CHECK(tiny_limits.min_distance_m <= tiny_limits.max_distance_m);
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
                            REQUIRE_NOTHROW(
                                lm::view_projection(camera, aspect, extent, range, {}));
                        }
                    }
                }
            }
        }
    }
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
    const lm::mat4 m = lm::view_projection(camera, 800.0 / 600.0, map, heights, {});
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
    const lm::mat4 world = lm::view_projection(camera, 1.6, large, large_heights, {});
    const lm::mat4 relative = lm::view_projection(camera, 1.6, large, large_heights, anchor);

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
