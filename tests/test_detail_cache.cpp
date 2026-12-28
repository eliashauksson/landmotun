#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <set>
#include <span>
#include <stdexcept>
#include <tuple>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/terrain_lod.hpp"
#include "core/view3d.hpp"
#include "detail/ground.hpp"
#include "detail/tile.hpp"
#include "detail/tile_cache.hpp"
#include "detail_maps.hpp"
#include "detail_rivers.hpp"
#include "patch_edges.hpp"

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

// The same eye, looking this much further to the right.
lm::OrbitCamera turned_by(lm::OrbitCamera camera, double degrees) {
    const lm::vec3 eye = lm::eye_position(camera);
    camera.azimuth_deg += degrees;
    camera.target = camera.target + (eye - lm::eye_position(camera));
    return camera;
}

lm::DetailView view_of(const DetailMap& map, const lm::OrbitCamera& camera) {
    return lm::detail_view(camera, viewport, 1.0, map.extent(), lm::height_range(map.ground),
                           map.fill.sea_level_m);
}

lm::LodView down_to(lm::LodView lod, int floor) {
    lod.floor_level = floor;
    return lod;
}

// What the rule asks for, worked out anew: the wanted patches in order, and the tiles of
// those below level 0 and of the squares above them.
struct Asked {
    std::vector<Key> wanted;
    std::set<Key> needed;
};

Asked asked_for(const lm::DetailSource& source, const lm::DetailView& view, int finest) {
    Asked asked;
    for (const lm::PatchId patch : lm::choose_patches(down_to(view.lod, finest), view.map)) {
        const lm::HeightRange drawn = patch.level < 0
                                          ? lm::tile_level_bound(source, patch)
                                          : lm::shown_heights(view.elevations, 1.0,
                                                              view.sea_level_m);
        if (!lm::patch_in_view(patch, view.map, drawn, view.view_projection, view.anchor)) {
            continue;
        }
        asked.wanted.push_back(key(patch));
        for (lm::PatchId square = patch; square.level < 0; square = lm::above(square)) {
            asked.needed.insert(key(square));
        }
    }
    return asked;
}

// Draws as the renderer does: copies the made tiles to their slots, and checks that each
// patch finds its own tile in its slot, and what holds for every frame. slots is what the
// GPU then has, so also what the cache does.
struct Drawer {
    lm::TileCache cache;
    std::map<int, Key> slots = {};
    std::map<Key, lm::HeightRange> levels = {};  // of every tile made

    std::set<Key> cached() const {
        std::set<Key> tiles;
        for (const auto& [slot, tile] : slots) {
            tiles.insert(tile);
        }
        return tiles;
    }

    void adopt(lm::TileCache&& filled, const std::vector<lm::DetailFrame::Made>& made) {
        cache.adopt(std::move(filled));
        slots.clear();
        for (const lm::DetailFrame::Made& one : made) {
            REQUIRE(slots.emplace(one.slot, key(one.tile.patch)).second);
            levels[key(one.tile.patch)] = one.tile.levels;
        }
    }

    lm::DetailFrame frame(const lm::DetailSource* source, const lm::DetailView& view,
                          const lm::DetailView* ahead = nullptr) {
        const std::set<Key> before = cached();
        lm::DetailFrame frame = cache.frame(source, view, ahead);
        for (const lm::DetailFrame::Made& made : frame.made) {
            slots[made.slot] = key(made.tile.patch);
            levels[key(made.tile.patch)] = made.tile.levels;
        }
        const std::set<Key> after = cached();
        REQUIRE(after.size() == cache.size());
        std::set<Key> drawn;
        for (const lm::DetailFrame::Drawn& one : frame.patches) {
            REQUIRE(drawn.insert(key(one.patch)).second);
            if (one.patch.level >= 0) {
                REQUIRE(one.slot == -1);
                continue;
            }
            REQUIRE(slots.at(one.slot) == key(one.patch));
            // All that could be drawn in its place is there.
            for (lm::PatchId square = one.patch; square.level < 0; square = lm::above(square)) {
                REQUIRE(after.contains(key(square)));
            }
        }
        for (const lm::DetailFrame::Drawn& one : frame.patches) {
            for (lm::PatchId square = lm::above(one.patch); square.level <= view.lod.top_level;
                 square = lm::above(square)) {
                REQUIRE(!drawn.contains(key(square)));  // no two on one place
            }
        }
        if (source != nullptr) {
            const Asked asked =
                asked_for(*source, view, lm::detail_finest_level(view.map.dx));
            REQUIRE(frame.stats.needed == asked.needed.size());
            REQUIRE(frame.stats.wanted == asked.wanted.size());
            std::size_t missing = 0;
            for (const Key& tile : asked.needed) {
                missing += after.contains(tile) ? 0u : 1u;
                if (before.contains(tile) && !after.contains(tile)) {
                    // Dropped: only for want of room, and for tiles no finer.
                    REQUIRE(after.size() < asked.needed.size());
                    for (const lm::DetailFrame::Made& made : frame.made) {
                        REQUIRE(made.tile.patch.level >= std::get<0>(tile));
                    }
                }
            }
            REQUIRE(frame.stats.missing == missing);
            for (const Key& wanted : asked.wanted) {
                REQUIRE(shown(wanted, drawn, after, view));
            }
        }
        return frame;
    }

    // Whether a patch is drawn over this place, or is there and has its ground out of view.
    bool shown(const Key& wanted, const std::set<Key>& drawn, const std::set<Key>& there,
               const lm::DetailView& view) const {
        const auto [level, x, y] = wanted;
        for (lm::PatchId square{level, x, y}; square.level <= view.lod.top_level;
             square = lm::above(square)) {
            if (drawn.contains(key(square)) ||
                (there.contains(key(square)) &&
                 !lm::patch_in_view(square, view.map, levels.at(key(square)),
                                    view.view_projection, view.anchor))) {
                return true;
            }
        }
        return false;
    }

    // Draws until no tile is missing, and returns how many frames it took.
    int settle(const lm::DetailSource& source, const lm::DetailView& view) {
        for (int n = 1; n <= 500; ++n) {
            if (frame(&source, view).stats.missing == 0) {
                return n;
            }
        }
        FAIL("tiles were still missing after 500 frames");
        return 0;
    }
};

// Whether no needed tile is there that is finer than one that is missing.
bool coarsest_are_there(const Drawer& drawer, const Asked& asked) {
    const std::set<Key> there = drawer.cached();
    int coarsest_missing = -100;
    int finest_there = 0;
    for (const Key& tile : asked.needed) {
        const int level = std::get<0>(tile);
        if (there.contains(tile)) {
            finest_there = std::min(finest_there, level);
        } else {
            coarsest_missing = std::max(coarsest_missing, level);
        }
    }
    return finest_there >= coarsest_missing;
}

std::vector<Key> keys_of(const lm::DetailFrame& frame) {
    std::vector<Key> keys;
    for (const lm::DetailFrame::Drawn& drawn : frame.patches) {
        keys.push_back(key(drawn.patch));
    }
    return keys;
}

}  // namespace

TEST_CASE("an eye far outside the map still gives a picture's levels, anchor and matrix") {
    const lm::MapExtent map{
        .nx = 300, .ny = 200, .dx = 25.0, .origin_x = 1000.0, .origin_y = -500.0};
    const lm::WorldPoint centre = lm::map_centre(map);
    constexpr double far_m = 1.0e6;
    for (const lm::vec3 off :
         {lm::vec3{far_m, 0.0, -50000.0}, lm::vec3{-far_m, 0.0, -50000.0},
          lm::vec3{0.0, far_m, -50000.0}, lm::vec3{far_m, -far_m, 50000.0}}) {
        CAPTURE(off.x, off.y, off.z);
        const lm::FreeCamera camera{.eye = {centre.x + off.x, centre.y + off.y, off.z},
                                    .axes = lm::level_axes(30.0, 20.0)};
        const lm::DetailView view =
            lm::detail_view(camera, viewport, 2.0, map, {-100.0, 600.0}, 0.0);
        CHECK((view.anchor_cell.i >= 0 && view.anchor_cell.i < map.nx));
        CHECK((view.anchor_cell.j >= 0 && view.anchor_cell.j < map.ny));
        CHECK(std::ranges::all_of(view.view_projection.m,
                                  [](double value) { return std::isfinite(value); }));
        const double haze =
            lm::haze_amount(lm::length(off), camera.eye.z, 2.0 * view.elevations.max_m);
        CHECK((haze >= 0.0 && haze <= 1.0));

        // Every quad between cell centres lies in one patch.
        std::vector<int> covered(static_cast<std::size_t>((map.nx - 1) * (map.ny - 1)));
        for (const lm::PatchId patch :
             lm::choose_patches(down_to(view.lod, lm::detail_finest_level(map.dx)), map)) {
            REQUIRE(patch.level >= 0);  // too far for finer ground
            const int side = lm::patch_quads << patch.level;
            for (int j = patch.y * side; j < std::min((patch.y + 1) * side, map.ny - 1); ++j) {
                for (int i = patch.x * side; i < std::min((patch.x + 1) * side, map.nx - 1);
                     ++i) {
                    ++covered[static_cast<std::size_t>(j * (map.nx - 1) + i)];
                }
            }
        }
        CHECK(std::ranges::all_of(covered, [](int times) { return times == 1; }));
    }
}

TEST_CASE("without a source, or a tile made, the cells alone are drawn", "[detail][cache]") {
    const DetailMap map = wet_map(24, 24, 100.0);
    const lm::DetailSource source = map.source();
    const lm::DetailView view = view_of(map, low_camera(map));
    Drawer off{lm::TileCache(100, 8)};
    const lm::DetailFrame cells = off.frame(nullptr, view);
    CHECK(cells.stats.near_level == 0);
    CHECK(cells.made.empty());
    CHECK(cells.stats.needed == 0);
    CHECK(cells.stats.missing == 0);
    CHECK(!cells.patches.empty());

    Drawer none{lm::TileCache(100, 0)};
    const lm::DetailFrame waiting = none.frame(&source, view);
    CHECK(waiting.stats.near_level == 0);
    CHECK(waiting.made.empty());
    CHECK(waiting.stats.missing > 0);
    CHECK(waiting.stats.missing == waiting.stats.needed);
    CHECK(waiting.stats.coarser_patches > 0);
    CHECK(waiting.stats.coarsest_by == 7);
    CHECK(keys_of(waiting) == keys_of(cells));

    // Cells of 1 m have nothing finer.
    const DetailMap fine = rough_map(24, 24, 1.0);
    const lm::DetailSource fine_source = fine.source();
    Drawer finest{lm::TileCache(100, 8)};
    CHECK(finest.frame(&fine_source, view_of(fine, low_camera(fine))).stats.needed == 0);
    CHECK(finest.cache.size() == 0);

    CHECK_THROWS_AS(lm::TileCache(0, 8), std::invalid_argument);
    CHECK_THROWS_AS(lm::TileCache(8, -1), std::invalid_argument);
}

TEST_CASE("a patch that only its channel brings into view is wanted", "[detail][cache]") {
    // A river 15 m deep in the middle of a plain.
    const DetailMap map = valley_map({river_path({{1, 12}, {22, 12}})}, 100.0, 0.0, 1e12);
    const lm::DetailSource source = map.source();
    Drawer drawer{lm::TileCache(4000, 48)};
    lm::OrbitCamera camera = low_camera(map);
    camera.target.z = lm::drawn_level_at(source, -7, {camera.target.x, camera.target.y});
    int by_channel = 0;
    for (int k = 0; k < 12; ++k) {
        camera.azimuth_deg = 30.0 * k;
        const lm::DetailView view = view_of(map, camera);
        drawer.frame(&source, view);  // compares what is wanted with the rule
        for (const auto& [level, x, y] : asked_for(source, view, -7).wanted) {
            const lm::PatchId patch{level, x, y};
            by_channel += level < 0 && !lm::patch_in_view(
                                           patch, view.map,
                                           lm::level_bound_without_channels(source, patch),
                                           view.view_projection, view.anchor)
                              ? 1
                              : 0;
        }
    }
    CHECK(by_channel > 0);
}

TEST_CASE("a view draws the same patches with the ground and the sea 60 m lower",
          "[detail][cache]") {
    const DetailMap map = wet_map(96, 96, 100.0);
    const DetailMap low = moved(map, -60.0);
    const lm::DetailSource source = map.source();
    const lm::DetailSource low_source = low.source();
    const lm::MapExtent extent = map.extent();
    // The patches of a view: of the cells alone, or with every tile it wants.
    const auto drawn = [](const DetailMap& of, const lm::DetailSource* tiles,
                          const lm::OrbitCamera& camera, double exaggeration) {
        lm::TileCache cache(3000, 400);
        const lm::DetailView view =
            lm::detail_view(camera, viewport, exaggeration, of.extent(),
                            lm::height_range(of.ground), of.fill.sea_level_m);
        if (tiles != nullptr) {
            cache.fill(*tiles, view);
        }
        const lm::DetailFrame frame = cache.frame(tiles, view);
        REQUIRE(frame.stats.missing == 0);
        return keys_of(frame);
    };
    // Over the coast.
    const auto camera_at = [&](double distance, double elevation, double azimuth,
                               double exaggeration) {
        lm::OrbitCamera camera;
        camera.target = {extent.origin_x + 0.02 * extent.nx * extent.dx,
                         extent.origin_y + 0.5 * extent.ny * extent.dx, 0.0};
        camera.target.z =
            exaggeration * lm::drawn_level_at(source, 0, {camera.target.x, camera.target.y});
        camera.azimuth_deg = azimuth;
        camera.elevation_deg = elevation;
        camera.distance_m = distance;
        return camera;
    };
    const auto lowered = [](lm::OrbitCamera camera, double exaggeration) {
        camera.target.z -= 60.0 * exaggeration;
        return camera;
    };
    for (const double distance : {60.0, 700.0, 4000.0, 20000.0}) {
        for (const double elevation : {5.0, 20.0, 60.0}) {
            for (const double azimuth : {20.0, 110.0, 200.0, 290.0}) {
                for (const double exaggeration : {1.0, 2.0}) {
                    CAPTURE(distance, elevation, azimuth, exaggeration);
                    const lm::OrbitCamera camera =
                        camera_at(distance, elevation, azimuth, exaggeration);
                    const std::vector<Key> cells = drawn(map, nullptr, camera, exaggeration);
                    CHECK((elevation < 60.0 || !cells.empty()));
                    CHECK(drawn(low, nullptr, lowered(camera, exaggeration), exaggeration) ==
                          cells);
                }
            }
        }
        CAPTURE(distance);
        const lm::OrbitCamera camera = camera_at(distance, 20.0, 20.0, 2.0);
        const std::vector<Key> settled = drawn(map, &source, camera, 2.0);
        REQUIRE_FALSE(settled.empty());
        CHECK((distance > 1000.0 || std::get<0>(std::ranges::min(settled)) < 0));
        CHECK(drawn(low, &low_source, lowered(camera, 2.0), 2.0) == settled);
    }

    // An eye between the sea and the highest ground is at no height over the map.
    lm::OrbitCamera camera = low_camera(map);
    camera.target.z += -40.0 - lm::eye_position(camera).z;
    const lm::DetailView view =
        lm::detail_view(camera, viewport, 1.0, extent, {-300.0, 50.0}, -60.0);
    CHECK(view.lod.height_m == 0.0);
}

TEST_CASE("tiles are made the coarsest first, within the count", "[detail][cache]") {
    const DetailMap map = wet_map(24, 24, 100.0);
    const lm::DetailSource source = map.source();
    const lm::DetailView view = view_of(map, low_camera(map));
    constexpr int count = 10;
    Drawer drawer{lm::TileCache(1000, count)};
    std::set<Key> there;
    int level = -1;
    std::size_t missing = 0;
    for (int n = 0; n < 200; ++n) {
        const lm::DetailFrame frame = drawer.frame(&source, view);
        CHECK(frame.made.size() <= count);
        missing = frame.stats.missing;
        if (missing == 0) {
            break;  // the rest of this frame's count goes to tiles around the view
        }
        CHECK(frame.made.size() == count);
        for (const lm::DetailFrame::Made& made : frame.made) {
            const lm::PatchId patch = made.tile.patch;
            CHECK(patch.level <= level);
            level = patch.level;
            CHECK((level == -1 || there.contains(key(lm::above(patch)))));
            there.insert(key(patch));
        }
    }
    REQUIRE(missing == 0);
    CHECK(level == -7);

    // Settled: only tiles that are not drawn are made.
    for (int n = 0; n < 200; ++n) {
        const lm::DetailFrame frame = drawer.frame(&source, view);
        REQUIRE(frame.stats.missing == 0);
        const std::vector<Key> drawn = keys_of(frame);
        for (const lm::DetailFrame::Made& made : frame.made) {
            CHECK(std::ranges::find(drawn, key(made.tile.patch)) == drawn.end());
        }
        if (frame.made.empty()) {
            break;
        }
    }
    const lm::DetailFrame settled = drawer.frame(&source, view);
    CHECK(settled.made.empty());
    CHECK(settled.stats.near_level == -7);
    CHECK(settled.stats.needed > 50);
    CHECK(drawer.cache.size() > settled.stats.needed);

    // The same eye, looking a little to the side: ready at once.
    lm::OrbitCamera turned = low_camera(map);
    const lm::vec3 eye = lm::eye_position(turned);
    turned.azimuth_deg += 4.0;
    const lm::vec3 moved = lm::eye_position(turned);
    turned.target = turned.target + (eye - moved);
    CHECK(drawer.frame(&source, view_of(map, turned)).stats.missing == 0);
    // Back to back with the first view, it is not.
    turned.azimuth_deg += 180.0;
    CHECK(drawer.frame(&source, view_of(map, turned)).stats.missing > 0);

    drawer.cache.clear();
    CHECK(drawer.cache.size() == 0);
    drawer.slots.clear();
    const lm::DetailFrame again = drawer.frame(&source, view);
    CHECK(again.stats.missing > 0);
    CHECK(again.made.size() == count);
}

TEST_CASE("a settled view draws the wanted patches, as if each bit were set", "[detail][cache]") {
    const DetailMap map = wet_map(96, 96, 100.0);
    const lm::DetailSource source = map.source();
    const lm::MapExtent extent = map.extent();
    std::size_t forced = 0;
    for (const double distance_m : {60.0, 700.0, 4000.0}) {
        lm::OrbitCamera camera = low_camera(map);
        camera.distance_m = distance_m;
        const lm::DetailView view = view_of(map, camera);
        Drawer drawer{lm::TileCache(3000, 400)};
        drawer.settle(source, view);
        const lm::DetailFrame settled = drawer.frame(&source, view);
        CHECK(settled.stats.coarser_patches == 0);
        CHECK(settled.stats.coarser_levels == 0);
        // What is drawn of the wanted patches, in their order.
        const std::vector<Key> drawn = keys_of(settled);
        std::vector<Key> wanted = asked_for(source, view, -7).wanted;
        std::erase_if(wanted, [&](const Key& patch) {
            return std::ranges::find(drawn, patch) == drawn.end();
        });
        CHECK(drawn == wanted);

        std::map<Key, unsigned> bits;
        for (const lm::ChosenPatch& one :
             lm::choose_ready(down_to(view.lod, -7), extent, {}, {})) {
            bits[key(one.patch)] = one.coarser;
        }
        bool same = true;
        for (const lm::DetailFrame::Drawn& one : settled.patches) {
            CHECK(one.coarser == 0);
            const unsigned coarser = bits.at(key(one.patch));
            if (one.patch.level >= 0 || coarser == 0) {
                continue;
            }
            const lm::Tile tile = lm::make_tile(source, one.patch);
            for (int row = 0; row <= lm::patch_quads; ++row) {
                for (int column = 0; column <= lm::patch_quads; ++column) {
                    const auto with = [&](unsigned these) {
                        return lm::tile_vertex(tile, view.lod, extent, these, column, row);
                    };
                    forced += lm::touches_coarser(coarser, column, row) ? 1u : 0u;
                    same = same && same_vertex(with(0u), with(coarser)) &&
                           with(0u).slide == with(coarser).slide;
                }
            }
        }
        CHECK(same);
    }
    CHECK(forced > 100);
}

TEST_CASE("a cache too small for a view keeps the coarser tiles, and makes none over again",
          "[detail][cache]") {
    const DetailMap map = wet_map(24, 24, 100.0);
    const lm::DetailSource source = map.source();
    const lm::DetailView view = view_of(map, low_camera(map));
    Drawer large{lm::TileCache(1000, 1000)};
    large.settle(source, view);
    const std::size_t needed = large.frame(&source, view).stats.needed;
    CHECK(!large.frame(&source, view).stats.full());

    Drawer small{lm::TileCache(static_cast<int>(needed) - 20, 20)};
    for (int n = 0; n < 50; ++n) {
        small.frame(&source, view);
    }
    for (int n = 0; n < 20; ++n) {
        const lm::DetailFrame frame = small.frame(&source, view);
        CHECK(frame.stats.full());
        CHECK(frame.made.empty());
        CHECK(frame.stats.missing == 20);
        CHECK(frame.stats.coarser_patches > 0);
        CHECK(frame.stats.near_level < 0);
    }
    CHECK(coarsest_are_there(small, asked_for(source, view, -7)));
}

TEST_CASE("in a full cache the finest tiles give way to coarser ones of new ground",
          "[detail][cache]") {
    const DetailMap map = wet_map(24, 24, 100.0);
    const lm::DetailSource source = map.source();
    lm::OrbitCamera camera = low_camera(map);
    const lm::DetailView first = view_of(map, camera);
    Drawer probe{lm::TileCache(1000, 1000)};
    probe.settle(source, first);
    // Just room for the first view.
    Drawer drawer{lm::TileCache(static_cast<int>(probe.frame(&source, first).stats.needed), 20)};
    drawer.settle(source, first);

    // The same, wider: it needs all of those tiles too.
    lm::DetailView wide = first;
    for (const int row : {0, 1}) {
        for (int column = 0; column < 4; ++column) {
            wide.view_projection.at(row, column) *= 0.6;
        }
    }
    const Asked asked = asked_for(source, wide, -7);
    for (int n = 0; n < 60; ++n) {
        drawer.frame(&source, wide);
    }
    const lm::DetailFrame last = drawer.frame(&source, wide);
    CHECK(last.stats.full());
    CHECK(last.made.empty());
    CHECK(last.stats.missing == last.stats.needed - drawer.cache.size());
    CHECK(coarsest_are_there(drawer, asked));
}

// Drawer checks every frame.
TEST_CASE("moving about never drops a needed tile or draws one that is not there",
          "[detail][cache]") {
    const DetailMap map = wet_map(24, 24, 100.0);
    const lm::DetailSource source = map.source();
    // Small enough that tiles are dropped all the time.
    Drawer drawer{lm::TileCache(260, 25)};
    lm::OrbitCamera camera = low_camera(map);
    std::set<int> levels;
    std::size_t missing = 0;
    for (int n = 0; n < 60; ++n) {
        camera.azimuth_deg = std::fmod(camera.azimuth_deg + 3.0, 360.0);
        camera.target.x += n % 20 < 10 ? 25.0 : -25.0;
        camera.distance_m = 60.0 * (1.0 + n % 7);
        const lm::DetailFrame frame =
            drawer.frame(n % 20 == 19 ? nullptr : &source, view_of(map, camera));
        levels.insert(frame.stats.near_level);
        missing += frame.stats.missing > 0 ? 1u : 0u;
        CHECK(drawer.cache.size() <= 260);
    }
    CHECK(levels.size() > 2);
    CHECK(missing > 10);
}

TEST_CASE("a place is drawn coarser only where a tile beside it is missing", "[detail][cache]") {
    const DetailMap map = wet_map(96, 96, 100.0);
    const lm::DetailSource source = map.source();
    std::size_t coarser = 0;  // places, over all frames
    const auto check = [&](Drawer& drawer, const lm::OrbitCamera& camera) {
        const lm::DetailView view = view_of(map, camera);
        const lm::DetailFrame frame = drawer.frame(&source, view);
        const Asked asked = asked_for(source, view, -7);
        const std::set<Key> there = drawer.cached();
        std::set<Key> excused;  // the 3 x 3 squares around the parent of a missing tile
        for (const auto& [level, x, y] : asked.needed) {
            if (!there.contains({level, x, y})) {
                for (const int dy : {-1, 0, 1}) {
                    for (const int dx : {-1, 0, 1}) {
                        excused.insert({level + 1, x / 2 + dx, y / 2 + dy});
                    }
                }
            }
        }
        const std::vector<Key> in_order = keys_of(frame);
        const std::set<Key> drawn(in_order.begin(), in_order.end());
        std::size_t here = 0;
        std::size_t wrong = 0;
        for (const auto& [level, x, y] : asked.wanted) {
            bool over = false;
            bool may_be = false;
            for (lm::PatchId square = lm::above({level, x, y});
                 square.level <= view.lod.top_level; square = lm::above(square)) {
                over = over || drawn.contains(key(square));
                may_be = may_be || excused.contains(key(square));
            }
            here += over ? 1u : 0u;
            wrong += over && !may_be ? 1u : 0u;
        }
        CHECK(wrong == 0);
        // It also counts those over which the drawn patch is itself out of view.
        CHECK(here <= frame.stats.coarser_patches);
        coarser += here;
    };
    for (const double step_deg : {1.0, 2.0}) {
        Drawer drawer{lm::TileCache(2000, 8)};
        lm::OrbitCamera camera = low_camera(map);
        drawer.settle(source, view_of(map, camera));
        for (int n = 0; n < 15; ++n) {
            camera.azimuth_deg = std::fmod(camera.azimuth_deg + step_deg, 360.0);
            check(drawer, camera);
        }
    }
    Drawer drawer{lm::TileCache(2000, 8)};
    lm::OrbitCamera camera = low_camera(map);
    camera.distance_m = 4000.0;
    drawer.settle(source, view_of(map, camera));
    while (camera.distance_m > 50.0) {
        camera.distance_m = std::max(camera.distance_m / 1.2, 50.0);
        check(drawer, camera);
    }
    CHECK(coarser > 1000);
}

// Drawer checks that each patch finds its own tile in the slot that fill gave it.
TEST_CASE("after a filled cache is adopted, a frame of the same view makes nothing",
          "[detail][cache]") {
    const DetailMap map = wet_map(96, 96, 100.0);
    const lm::DetailSource source = map.source();
    for (const double distance_m : {60.0, 700.0}) {
        lm::OrbitCamera camera = low_camera(map);
        camera.distance_m = distance_m;
        const lm::DetailView view = view_of(map, camera);

        lm::TileCache filled(3000, 1);  // more than its own count
        const std::vector<lm::DetailFrame::Made> made = filled.fill(source, view);
        std::vector<lm::PatchId> patches;
        for (const lm::DetailFrame::Made& one : made) {
            patches.push_back(one.tile.patch);
        }
        CHECK(std::ranges::equal(made, lm::make_tiles(source, patches),
                                 [](const lm::DetailFrame::Made& one, const lm::Tile& tile) {
                                     return same_tile(one.tile, tile);
                                 }));

        Drawer drawer{lm::TileCache(3000, 8)};
        drawer.settle(source, view_of(map, low_camera(map)));  // tiles that must go
        drawer.adopt(std::move(filled), made);
        const lm::DetailFrame frame = drawer.frame(&source, view);
        CHECK(frame.stats.settled());
        CHECK(frame.made.empty());
        CHECK(frame.stats.coarser_patches == 0);
        CHECK(made.size() > frame.stats.needed);

        // The tiles, and the picture, that frames of their own come to.
        Drawer frames{lm::TileCache(3000, 400)};
        frames.settle(source, view);
        while (!frames.frame(&source, view).made.empty()) {
        }
        CHECK(frames.cached() == drawer.cached());
        CHECK(keys_of(frames.frame(&source, view)) == keys_of(frame));
    }
}

TEST_CASE("a cache too small for a view is filled with the coarsest of its tiles",
          "[detail][cache]") {
    const DetailMap map = wet_map(24, 24, 100.0);
    const lm::DetailSource source = map.source();
    const lm::DetailView view = view_of(map, low_camera(map));
    const std::size_t needed = asked_for(source, view, -7).needed.size();
    const int slots = static_cast<int>(needed) - 20;
    lm::TileCache filled(slots, 1);
    const std::vector<lm::DetailFrame::Made> made = filled.fill(source, view);
    CHECK(made.size() == static_cast<std::size_t>(slots));

    Drawer drawer{lm::TileCache(slots, 20)};
    drawer.adopt(std::move(filled), made);
    CHECK(coarsest_are_there(drawer, asked_for(source, view, -7)));
    const lm::DetailFrame frame = drawer.frame(&source, view);
    CHECK(frame.stats.full());
    CHECK(frame.stats.missing == 20);
}

TEST_CASE("a cache that adopts another keeps its own count of tiles a frame",
          "[detail][cache]") {
    const DetailMap map = wet_map(24, 24, 100.0);
    const lm::DetailSource source = map.source();
    lm::OrbitCamera camera = low_camera(map);
    lm::TileCache filled(1000, 100);
    const std::vector<lm::DetailFrame::Made> made = filled.fill(source, view_of(map, camera));
    Drawer drawer{lm::TileCache(1000, 8)};
    drawer.adopt(std::move(filled), made);
    camera.azimuth_deg += 180.0;
    const lm::DetailFrame frame = drawer.frame(&source, view_of(map, camera));
    CHECK(frame.stats.missing > 0);
    CHECK(frame.made.size() == 8);

    CHECK_THROWS_AS(drawer.cache.adopt(lm::TileCache(999, 8)), std::invalid_argument);
    CHECK(drawer.cache.size() == made.size() + 8);
}

TEST_CASE("a view ahead finds its tiles ready", "[detail][cache]") {
    const DetailMap map = wet_map(24, 24, 100.0);
    const lm::DetailSource source = map.source();
    const lm::OrbitCamera camera = low_camera(map);
    const lm::DetailView view = view_of(map, camera);
    const lm::DetailView behind = view_of(map, turned_by(camera, 180.0));
    // The tiles missing in the first frame of the view behind, after frames of the first one.
    const auto missing_then = [&](const lm::DetailView* ahead) {
        Drawer drawer{lm::TileCache(4000, 48)};
        drawer.settle(source, view);
        for (int n = 0; !drawer.frame(&source, view, ahead).made.empty(); ++n) {
            REQUIRE(n < 500);
        }
        return drawer.frame(&source, behind).stats.missing;
    };
    CHECK(missing_then(&behind) == 0);
    CHECK(missing_then(nullptr) > 0);
}

TEST_CASE("a view ahead takes no tile from the view or from around it", "[detail][cache]") {
    const DetailMap map = wet_map(24, 24, 100.0);
    const lm::DetailSource source = map.source();
    const lm::OrbitCamera camera = low_camera(map);
    const lm::DetailView view = view_of(map, camera);
    const lm::DetailView behind = view_of(map, turned_by(camera, 180.0));
    Drawer probe{lm::TileCache(4000, 48)};
    probe.settle(source, view);
    while (!probe.frame(&source, view).made.empty()) {
    }
    const std::size_t needed = probe.frame(&source, view).stats.needed;
    REQUIRE(needed < probe.cache.size());
    // Just room for the view, and for it and those around it.
    for (const std::size_t room : {needed, probe.cache.size()}) {
        CAPTURE(room);
        Drawer drawer{lm::TileCache(static_cast<int>(room), 48)};
        drawer.settle(source, view);
        while (!drawer.frame(&source, view).made.empty()) {
        }
        const std::set<Key> before = drawer.cached();
        for (int n = 0; n < 20; ++n) {
            const lm::DetailFrame frame = drawer.frame(&source, view, &behind);
            CHECK(frame.stats.settled());
            CHECK(frame.stats.ahead_needed > 0);
        }
        CHECK(drawer.cached() == before);
    }
}

TEST_CASE("a view ahead gets what is left of a frame's tiles, and changes no picture",
          "[detail][cache]") {
    const DetailMap map = wet_map(24, 24, 100.0);
    const lm::DetailSource source = map.source();
    const lm::OrbitCamera camera = low_camera(map);
    const lm::DetailView view = view_of(map, camera);
    const lm::DetailView behind = view_of(map, turned_by(camera, 180.0));
    constexpr std::size_t count = 11;  // the last tile around the view is not a frame's last
    Drawer with{lm::TileCache(4000, count)};
    Drawer without{lm::TileCache(4000, count)};
    int for_both = 0;
    for (bool more = true; more;) {
        const lm::DetailFrame ahead = with.frame(&source, view, &behind);
        const lm::DetailFrame alone = without.frame(&source, view);
        CHECK(ahead.made.size() <= count);
        CHECK(ahead.stats.made == ahead.made.size());
        CHECK(ahead.stats.missing == alone.stats.missing);
        CHECK(keys_of(ahead) == keys_of(alone));
        CHECK(alone.stats.ahead_needed == 0);
        // Only with something left for it.
        CHECK((ahead.stats.ahead_needed > 0) == (alone.made.size() < count));
        // The view's own tiles and those around it come first.
        REQUIRE(ahead.made.size() >= alone.made.size());
        CHECK(std::ranges::equal(alone.made, std::span(ahead.made).first(alone.made.size()),
                                 [](const auto& a, const auto& b) {
                                     return a.tile.patch == b.tile.patch;
                                 }));
        for_both += !alone.made.empty() && ahead.made.size() > alone.made.size() ? 1 : 0;
        more = !ahead.made.empty();
    }
    CHECK(for_both == 1);
    CHECK(with.cache.size() > without.cache.size());

    // Without finer ground there is nothing to make for it.
    const lm::DetailFrame cells = with.frame(nullptr, view, &behind);
    CHECK(cells.made.empty());
    CHECK(cells.stats.ahead_needed == 0);
}
