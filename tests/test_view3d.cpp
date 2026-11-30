#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/field2d.hpp"
#include "core/view3d.hpp"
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
    CHECK(lm::shown_height(250.0, 1.0) == 250.0);
    CHECK(lm::shown_height(250.0, 4.0) == 1000.0);
    CHECK(lm::shown_height(0.0, 4.0) == 0.0);
    CHECK(lm::shown_height(-250.0, 4.0) == 0.0);

    const auto check_range = [](lm::HeightRange range, double low, double high) {
        CHECK(range.min_m == low);
        CHECK(range.max_m == high);
    };
    check_range(lm::shown_heights({100.0, 900.0}, 1.0), 100.0, 900.0);    // all land
    check_range(lm::shown_heights({100.0, 900.0}, 3.0), 300.0, 2700.0);
    check_range(lm::shown_heights({-900.0, -100.0}, 3.0), 0.0, 0.0);      // all sea
    check_range(lm::shown_heights({-900.0, 500.0}, 3.0), 0.0, 1500.0);    // a coast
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
            const lm::mat4 m = lm::view_projection(camera, aspect, map, heights, {});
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
