#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <set>
#include <stdexcept>
#include <tuple>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/terrain_lod.hpp"
#include "core/view3d.hpp"
#include "detail/ground.hpp"
#include "detail/tile.hpp"
#include "detail/tile_cache.hpp"
#include "detail_maps.hpp"

namespace {

using Key = std::tuple<int, int, int>;

Key key(lm::PatchId patch) { return {patch.level, patch.x, patch.y}; }

constexpr lm::ViewportPx viewport{400, 300};

// A camera low over the middle of the map, where the finest level is drawn.
lm::OrbitCamera low_camera(const DetailMap& map) {
    const lm::MapExtent extent = map.extent();
    const lm::WorldPoint centre = lm::map_centre(extent);
    lm::OrbitCamera camera;
    camera.target = {centre.x, centre.y, 60.0};
    camera.azimuth_deg = 20.0;
    camera.elevation_deg = 20.0;
    camera.distance_m = 60.0;
    return camera;
}

lm::DetailView view_of(const DetailMap& map, const lm::OrbitCamera& camera) {
    const auto [low, high] =
        std::minmax_element(map.ground.values().begin(), map.ground.values().end());
    const lm::MapExtent extent = map.extent();
    const lm::HeightRange elevations{*low, *high};
    const lm::vec3 anchor = lm::anchor_position(
        extent, lm::anchor_cell(extent, {camera.target.x, camera.target.y}));
    return {.lod = lm::lod_view(camera, extent, lm::shown_heights(elevations, 1.0), viewport),
            .map = extent,
            .elevations = elevations,
            .exaggeration = 1.0,
            .view_projection = lm::view_projection(camera, 4.0 / 3.0, anchor),
            .anchor = anchor};
}

// Draws as the renderer does: copies the made tiles to their slots, and checks that
// each patch finds its own tile in its slot.
struct Drawer {
    lm::TileCache cache;
    std::map<int, Key> slots = {};

    lm::DetailFrame frame(const lm::DetailSource* source, const lm::DetailView& view) {
        lm::DetailFrame frame = cache.frame(source, view);
        for (const lm::DetailFrame::Made& made : frame.made) {
            slots[made.slot] = key(made.tile.patch);
        }
        for (const lm::DetailFrame::Drawn& drawn : frame.patches) {
            REQUIRE(drawn.patch.level >= frame.floor_level);
            if (drawn.patch.level < 0) {
                REQUIRE(slots.at(drawn.slot) == key(drawn.patch));
            } else {
                REQUIRE(drawn.slot == -1);
            }
        }
        return frame;
    }

    // Draws until this floor is, and returns how many frames it took.
    int draw_until(const lm::DetailSource& source, const lm::DetailView& view, int floor) {
        for (int n = 1; n <= 500; ++n) {
            if (frame(&source, view).floor_level == floor) {
                return n;
            }
        }
        FAIL("the floor was not reached in 500 frames");
        return 0;
    }
};

// The tiles of a floor that may be in view, by their bounds.
std::set<Key> set_of(const DetailMap& map, const lm::DetailView& view, int floor) {
    lm::LodView lod = view.lod;
    lod.floor_level = floor;
    std::set<Key> tiles;
    for (const lm::PatchId patch : lm::choose_patches(lod, view.map)) {
        if (patch.level < 0 &&
            lm::patch_in_view(patch, view.map, lm::tile_level_bound(map.source(), patch),
                              view.view_projection, view.anchor)) {
            tiles.insert(key(patch));
        }
    }
    return tiles;
}

}  // namespace

TEST_CASE("without a source, or a tile made, the cells alone are drawn", "[detail][cache]") {
    const DetailMap map = wet_map(24, 24, 100.0);
    const lm::DetailSource source = map.source();
    const lm::DetailView view = view_of(map, low_camera(map));
    Drawer off{lm::TileCache(100, 8)};
    const lm::DetailFrame cells = off.frame(nullptr, view);
    CHECK(cells.floor_level == 0);
    CHECK(cells.made.empty());
    CHECK(cells.needed == 0);
    CHECK(!cells.patches.empty());

    Drawer none{lm::TileCache(100, 0)};
    const lm::DetailFrame waiting = none.frame(&source, view);
    CHECK(waiting.floor_level == 0);
    CHECK(waiting.made.empty());
    CHECK(waiting.needed > 0);

    // Cells of 1 m have nothing finer.
    const DetailMap fine = rough_map(24, 24, 1.0);
    const lm::DetailSource fine_source = fine.source();
    Drawer finest{lm::TileCache(100, 8)};
    CHECK(finest.frame(&fine_source, view_of(fine, low_camera(fine))).needed == 0);
    CHECK(finest.cache.size() == 0);

    CHECK_THROWS_AS(lm::TileCache(0, 8), std::invalid_argument);
    CHECK_THROWS_AS(lm::TileCache(8, -1), std::invalid_argument);
}

TEST_CASE("detail arrives level by level, within the count", "[detail][cache]") {
    const DetailMap map = wet_map(24, 24, 100.0);
    const lm::DetailSource source = map.source();
    const lm::DetailView view = view_of(map, low_camera(map));
    constexpr int count = 10;
    Drawer drawer{lm::TileCache(1000, count)};
    int floor = 0;
    std::set<int> floors;
    std::size_t needed = 0;
    for (int n = 0; n < 200 && floor > -7; ++n) {
        const lm::DetailFrame frame = drawer.frame(&source, view);
        CHECK(frame.made.size() <= count);
        CHECK(frame.floor_level <= floor);
        floor = frame.floor_level;
        floors.insert(floor);
        needed = frame.needed;
        for (const lm::DetailFrame::Made& made : frame.made) {
            CHECK(made.tile.patch.level >= std::max(floor - 1, -7));
        }
    }
    REQUIRE(floor == -7);
    CHECK(floors.size() >= 5);
    CHECK(needed > 50);

    // Complete: the finest level at once, and only tiles outside the view are made.
    std::set<Key> drawn;
    for (int n = 0; n < 200; ++n) {
        const lm::DetailFrame frame = drawer.frame(&source, view);
        REQUIRE(frame.floor_level == -7);
        drawn.clear();
        for (const lm::DetailFrame::Drawn& patch : frame.patches) {
            drawn.insert(key(patch.patch));
        }
        for (const lm::DetailFrame::Made& made : frame.made) {
            CHECK(!drawn.contains(key(made.tile.patch)));
        }
        if (frame.made.empty()) {
            break;
        }
    }
    const lm::DetailFrame settled = drawer.frame(&source, view);
    CHECK(settled.made.empty());
    CHECK(drawer.cache.size() > settled.needed);

    // The same eye, looking a little to the side: ready at once.
    lm::OrbitCamera turned = low_camera(map);
    const lm::vec3 eye = lm::eye_position(turned);
    turned.azimuth_deg += 4.0;
    const lm::vec3 moved = lm::eye_position(turned);
    turned.target = turned.target + (eye - moved);
    CHECK(drawer.frame(&source, view_of(map, turned)).floor_level == -7);
    // Back to back with the first view, it is not.
    turned.azimuth_deg += 180.0;
    CHECK(drawer.frame(&source, view_of(map, turned)).floor_level > -7);

    drawer.cache.clear();
    CHECK(drawer.cache.size() == 0);
    drawer.slots.clear();
    const lm::DetailFrame again = drawer.frame(&source, view);
    CHECK(again.floor_level > -7);
    CHECK(again.made.size() == count);
}

TEST_CASE("a view with more tiles than the cache keeps the finest level that fits",
          "[detail][cache]") {
    const DetailMap map = wet_map(24, 24, 100.0);
    const lm::DetailSource source = map.source();
    const lm::DetailView view = view_of(map, low_camera(map));
    Drawer large{lm::TileCache(1000, 1000)};
    large.draw_until(source, view, -7);
    const std::size_t needed = large.frame(&source, view).needed;

    Drawer small{lm::TileCache(static_cast<int>(needed) - 1, 20)};
    int floor = 0;
    for (int n = 0; n < 50; ++n) {
        floor = small.frame(&source, view).floor_level;
    }
    CHECK(floor < 0);
    CHECK(floor > -7);
    for (int n = 0; n < 20; ++n) {
        const lm::DetailFrame frame = small.frame(&source, view);
        CHECK(frame.floor_level == floor);
        CHECK(frame.cache_too_small);
    }
    CHECK(!large.frame(&source, view).cache_too_small);
}

TEST_CASE("tiles of floors left behind make room for finer ones", "[detail][cache]") {
    const DetailMap map = wet_map(24, 24, 100.0);
    const lm::DetailSource source = map.source();
    const lm::DetailView view = view_of(map, low_camera(map));
    // What the rule needs at its tightest: a floor's set and the next one's.
    std::size_t capacity = 0;
    std::set<Key> all;
    std::set<Key> above;
    for (int floor = -1; floor >= -7; --floor) {
        const std::set<Key> here = set_of(map, view, floor);
        std::set<Key> both = here;
        both.insert(above.begin(), above.end());
        all.insert(here.begin(), here.end());
        capacity = std::max(capacity, both.size());
        above = here;
    }
    REQUIRE(capacity < all.size());

    Drawer drawer{lm::TileCache(static_cast<int>(capacity), 7)};
    std::set<Key> made;
    int floor = 0;
    for (int n = 0; n < 500 && floor > -7; ++n) {
        const lm::DetailFrame frame = drawer.frame(&source, view);
        floor = frame.floor_level;
        for (const lm::DetailFrame::Made& one : frame.made) {
            // None of the two sets is dropped, so none is made twice.
            CHECK(made.insert(key(one.tile.patch)).second);
        }
    }
    CHECK(floor == -7);
}

TEST_CASE("moving about never draws a tile that is not there", "[detail][cache]") {
    const DetailMap map = wet_map(24, 24, 100.0);
    const lm::DetailSource source = map.source();
    // Small enough that tiles are dropped all the time. Drawer checks every frame.
    Drawer drawer{lm::TileCache(260, 25)};
    lm::OrbitCamera camera = low_camera(map);
    std::set<int> floors;
    for (int n = 0; n < 60; ++n) {
        camera.azimuth_deg = std::fmod(camera.azimuth_deg + 3.0, 360.0);
        camera.target.x += n % 20 < 10 ? 25.0 : -25.0;
        camera.distance_m = 60.0 * (1.0 + n % 7);
        floors.insert(drawer.frame(n % 20 == 19 ? nullptr : &source, view_of(map, camera))
                          .floor_level);
        CHECK(drawer.cache.size() <= 260);
    }
    CHECK(floors.size() > 2);
}
