#include <limits>
#include <stdexcept>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/view2d.hpp"

using Catch::Matchers::WithinAbs;

namespace {

// Wider than tall, with a cell size and origin that are not 1 and 0.
constexpr lm::MapExtent map{.nx = 40, .ny = 20, .dx = 25.0, .origin_x = 1000.0,
                            .origin_y = -500.0};  // 1000 m x 500 m

}  // namespace

TEST_CASE("fit centres the map and the tighter axis decides the scale") {
    // 1000 m in 500 px needs 2 m/px; 500 m in 500 px only 1 m/px.
    const lm::View2D tall = lm::fit_view(map, {500, 500});
    CHECK(tall.centre_x == 1500.0);
    CHECK(tall.centre_y == -250.0);
    CHECK(tall.metres_per_pixel == 2.0);

    // 500 m in 100 px needs 5 m/px; 1000 m in 1000 px only 1 m/px.
    CHECK(lm::fit_view(map, {1000, 100}).metres_per_pixel == 5.0);
}

TEST_CASE("pixels have the same size along both axes, with y up") {
    const lm::ViewportPx viewport{300, 200};
    const lm::View2D view{.centre_x = 10.0, .centre_y = 20.0, .metres_per_pixel = 4.0};

    const lm::WorldPoint lower_left = lm::pixel_to_world(view, viewport, 0.0, 0.0);
    CHECK(lower_left.x == 10.0 - 600.0);
    CHECK(lower_left.y == 20.0 - 400.0);
    const lm::WorldPoint upper_right = lm::pixel_to_world(view, viewport, 300.0, 200.0);
    CHECK(upper_right.x == 10.0 + 600.0);
    CHECK(upper_right.y == 20.0 + 400.0);

    // 100 m east of the middle and 40 m north of it, at 4 m a pixel.
    CHECK(lm::world_to_pixel(view, viewport, {110.0, 60.0}) == lm::vec2{175.0, 110.0});
}

TEST_CASE("at one pixel per cell, pixel (k, l) shows cell (k, l)") {
    const lm::ViewportPx viewport{map.nx, map.ny};
    const lm::View2D view = lm::fit_view(map, viewport);
    REQUIRE(view.metres_per_pixel == map.dx);

    for (int l = 0; l < map.ny; ++l) {
        for (int k = 0; k < map.nx; ++k) {
            CAPTURE(k, l);
            const lm::WorldPoint centre = lm::pixel_to_world(view, viewport, k + 0.5, l + 0.5);
            const auto cell = lm::cell_at(map, centre);
            REQUIRE(cell.has_value());
            CHECK(*cell == lm::CellIndex{k, l});
        }
    }
}

TEST_CASE("cell_at covers each cell's lower edges and nothing outside the map") {
    CHECK(lm::cell_at(map, {1000.0, -500.0}) == lm::CellIndex{0, 0});
    CHECK(lm::cell_at(map, {1025.0, -475.0}) == lm::CellIndex{1, 1});
    CHECK(lm::cell_at(map, {1999.9, -0.1}) == lm::CellIndex{39, 19});

    CHECK_FALSE(lm::cell_at(map, {999.9, -250.0}).has_value());
    CHECK_FALSE(lm::cell_at(map, {2000.0, -250.0}).has_value());
    CHECK_FALSE(lm::cell_at(map, {1500.0, -500.1}).has_value());
    CHECK_FALSE(lm::cell_at(map, {1500.0, 0.0}).has_value());
    CHECK_FALSE(lm::cell_at(map, {1e300, -1e300}).has_value());
    CHECK_FALSE(
        lm::cell_at(map, {std::numeric_limits<double>::quiet_NaN(), -250.0}).has_value());
}

TEST_CASE("panning moves the picture with the mouse") {
    const lm::ViewportPx viewport{400, 300};
    lm::View2D view{.centre_x = 100.0, .centre_y = 50.0, .metres_per_pixel = 2.5};
    const lm::WorldPoint grabbed = lm::pixel_to_world(view, viewport, 120.0, 80.0);

    lm::pan_by_pixels(view, 30.0, -10.0);

    CHECK(view.centre_x == 100.0 - 75.0);
    CHECK(view.centre_y == 50.0 + 25.0);
    CHECK(view.metres_per_pixel == 2.5);
    // The grabbed point is now 30 px right and 10 px down from where it was.
    const lm::WorldPoint after = lm::pixel_to_world(view, viewport, 150.0, 70.0);
    CHECK_THAT(after.x, WithinAbs(grabbed.x, 1e-9));
    CHECK_THAT(after.y, WithinAbs(grabbed.y, 1e-9));
}

TEST_CASE("zoom keeps the point under the cursor fixed") {
    const lm::ViewportPx viewport{500, 400};
    const double px = 431.5;
    const double py = 57.25;

    // The last factors run into each limit.
    for (const double factor : {1.1, 1.0 / 1.1, 3.0, 0.4, 1e6, 1e-6}) {
        CAPTURE(factor);
        lm::View2D view = lm::fit_view(map, viewport);
        const lm::WorldPoint before = lm::pixel_to_world(view, viewport, px, py);
        lm::zoom_about(view, map, viewport, px, py, factor);
        const lm::WorldPoint after = lm::pixel_to_world(view, viewport, px, py);
        CHECK_THAT(after.x, WithinAbs(before.x, 1e-9));
        CHECK_THAT(after.y, WithinAbs(before.y, 1e-9));
    }
}

TEST_CASE("zoom factors above one zoom in") {
    const lm::ViewportPx viewport{500, 500};
    lm::View2D view{.metres_per_pixel = 8.0};  // well inside the limits
    lm::zoom_about(view, map, viewport, 250.0, 250.0, 2.0);
    CHECK(view.metres_per_pixel == 4.0);
    lm::zoom_about(view, map, viewport, 250.0, 250.0, 0.5);
    CHECK(view.metres_per_pixel == 8.0);
}

TEST_CASE("zoom stops at the limits") {
    const lm::ViewportPx viewport{500, 500};  // fitted: 2 m/px
    lm::View2D view = lm::fit_view(map, viewport);

    lm::zoom_about(view, map, viewport, 10.0, 10.0, 1e9);
    CHECK(view.metres_per_pixel == 25.0 / 256.0);
    lm::zoom_about(view, map, viewport, 10.0, 10.0, 1e-9);
    CHECK(view.metres_per_pixel == 16.0);
}

TEST_CASE("a map that fits at more than 256 pixels per cell can still be fitted") {
    const lm::MapExtent tiny{.nx = 2, .ny = 2, .dx = 100.0};
    const lm::ViewportPx viewport{800, 800};  // fitted: 400 pixels per cell
    const lm::ScaleLimits limits = lm::scale_limits(tiny, viewport);
    CHECK(limits.min_metres_per_pixel == 0.25);
    CHECK(limits.max_metres_per_pixel == 2.0);
}

TEST_CASE("a view beyond a limit does not jump when zoomed") {
    const lm::ViewportPx viewport{500, 500};  // limits: 25/256 to 16 m/px
    lm::View2D view{.metres_per_pixel = 100.0};

    lm::zoom_about(view, map, viewport, 0.0, 0.0, 0.5);  // further out: refused
    CHECK(view.metres_per_pixel == 100.0);
    lm::zoom_about(view, map, viewport, 0.0, 0.0, 2.0);  // back towards the range
    CHECK(view.metres_per_pixel == 50.0);
}

TEST_CASE("zoom rejects a factor that is not finite and positive") {
    const lm::ViewportPx viewport{500, 500};
    lm::View2D view = lm::fit_view(map, viewport);
    for (const double factor : {0.0, -1.0, std::numeric_limits<double>::infinity(),
                                std::numeric_limits<double>::quiet_NaN()}) {
        CHECK_THROWS_AS(lm::zoom_about(view, map, viewport, 0.0, 0.0, factor),
                        std::invalid_argument);
    }
}
