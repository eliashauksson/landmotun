#include "sending_check.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <utility>
#include <vector>

#include "detail/tile_cache.hpp"
#include "render/gl_context.hpp"
#include "render/map_view.hpp"
#include "render/terrain_view.hpp"
#include "scene_parts.hpp"
#include "shading_scenes.hpp"

namespace {

// Of 64 cells a row: some 19 rows of floats and 78 of bytes, so that the parts end within
// the arrays and not with them.
constexpr std::size_t bytes_per_part = 5000;
constexpr int tile_rows_per_part = 10;  // of texels, so that parts end within tiles

using Pictures = std::vector<std::vector<std::uint8_t>>;
// Which of pictures_of comes from the coloured copy.
constexpr std::size_t zoomed_out = lm::ground_colours.size();

// From above the middle of the map, all of it in the picture.
SceneView whole_map(const lm::MapExtent& extent) {
    SceneView view;
    const lm::WorldPoint middle = lm::map_centre(extent);
    view.camera.target = {middle.x, middle.y, 0.0};
    view.camera.elevation_deg = 50.0;
    view.camera.distance_m = 1.3 * extent.nx * extent.dx;
    view.viewport = {160, 120};
    return view;
}

// What the renderer draws of its map, with every texture that it has in one picture at least.
Pictures pictures_of(const lm::MapRenderer& map, lm::TerrainRenderer& terrain) {
    Pictures all;
    for (const lm::GroundColour ground : lm::ground_colours) {
        all.push_back(
            map.render_one_pixel_per_cell({.water = true, .rivers = true, .ground = ground}));
    }
    const lm::ViewportPx small{20, 20};
    all.push_back(lm::draw_offscreen(small.width, small.height, false, [&] {
                      map.draw(lm::fit_view(map.extent(), small), small, 1.0f, 0.0f, 1.0f);
                  }).rgb);
    const SceneView view = whole_map(map.extent());
    all.push_back(lm::draw_offscreen(view.viewport.width, view.viewport.height, true, [&] {
                      terrain.draw(map, view.eye(), view.viewport, view.exaggeration, nullptr,
                                   view.look);
                  }).rgb);
    return all;
}

bool report(const char* what, bool passed) {
    std::printf("  %-58s %s\n", what, passed ? "OK" : "FAILED");
    return passed;
}

// A map with something in each of its arrays.
Scene full_scene() {
    Scene scene = layers_scene();
    scene.gravel = lm::Field2D<double>(scene.z.nx(), scene.z.ny(), scene.z.dx());
    for (int j = 0; j < scene.z.ny(); ++j) {
        for (int i = 0; i < scene.z.nx(); ++i) {
            scene.gravel(i, j) = (i + 3 * j) % 7 / 6.0;
        }
    }
    return scene;
}

// Sends a map from begin to end and shows it. Returns whether the pictures stayed until then, in
// so many parts at least.
bool sent_unseen(lm::MapRenderer& map, lm::TerrainRenderer& terrain, lm::MapTexels&& texels,
                 int least_parts = 20) {
    const Pictures before = pictures_of(map, terrain);
    map.begin(std::move(texels));
    bool stayed = true;
    int parts = 1;
    for (; !map.send(bytes_per_part); ++parts) {
        stayed = stayed && pictures_of(map, terrain) == before;
    }
    stayed = stayed && pictures_of(map, terrain) == before;
    map.show();
    return stayed && parts >= least_parts;
}

// Sends the map that whole shows, and changes what is drawn of both on the way: in turn after every
// part of the sending, as the coloured copy may be at any row, or done.
bool changed_on_the_way(lm::MapRenderer& whole, lm::MapRenderer& map, lm::TerrainRenderer& terrain,
                        const std::function<void(lm::MapRenderer&, bool after)>& change) {
    change(whole, false);
    const Pictures before = pictures_of(whole, terrain);
    change(whole, true);
    const Pictures after = pictures_of(whole, terrain);
    // The coloured copy, which alone is made ahead, has to show the change.
    bool as_wanted = before.at(zoomed_out) != after.at(zoomed_out);
    bool ready = false;
    for (int at = 1; !ready; ++at) {
        change(map, false);
        map.begin(texels_of(full_scene()));
        for (int part = 0; part < at && !ready; ++part) {
            ready = map.send(bytes_per_part);
        }
        change(map, true);
        while (!map.send(bytes_per_part)) {
        }
        map.show();
        as_wanted = as_wanted && pictures_of(map, terrain) == after;
    }
    return as_wanted;
}

// The first cells of the scene's map, without all that lies on its ground.
lm::MapTexels bare_part(const Scene& scene, int nx, int ny) {
    lm::MapTexels texels = texels_of(scene);
    lm::MapTexels part;
    part.extent = texels.extent;
    part.extent.nx = nx;
    part.extent.ny = ny;
    part.heights = texels.heights;
    part.elevation = std::move(texels.elevation);
    part.elevation.resize(static_cast<std::size_t>(nx) * static_cast<std::size_t>(ny));
    return part;
}

// A map that is sent into the textures of an earlier one shows nothing of it, and what is on
// screen meanwhile is not touched.
bool check_spare_textures() {
    const Scene full = full_scene();
    Scene later = full_scene();
    for (std::size_t k = 0; k < later.z.size(); ++k) {
        later.z.values()[k] += static_cast<double>(k % 5);
    }
    const Scene fewer_layers = moved_by(filled_scene(), 30.0);
    const int nx = full.z.nx();
    const int ny = full.z.ny();
    struct Turn {
        std::function<lm::MapTexels()> texels;
        bool same_uplift = false;  // as in a run
    };
    const std::vector<Turn> turns{
        {[&] { return texels_of(full); }},
        {[&] { return texels_of(later); }, true},
        {[&] { return texels_of(full); }, true},
        {[&] { return texels_of(fewer_layers); }},
        {[&] { return texels_of(later); }},
        {[&] { return bare_part(full, nx, ny); }},
        {[&] { return bare_part(full, nx, ny - 20); }},
        {[&] { return bare_part(later, nx, ny); }},
        {[&] { return bare_part(full, nx - 20, ny); }},
        {[&] { return texels_of(later); }},
        {[&] { return texels_of(full); }, true},
    };
    lm::TerrainRenderer terrain(LM_SHADER_DIR);
    lm::MapRenderer map(LM_SHADER_DIR);
    map.set_river_threshold_m2(scene_river_threshold_m2);
    map.set_ground_colour(lm::GroundColour::uplift);  // in the coloured copy
    bool as_new = true;
    bool stayed = true;
    bool kept = !map.has_spare_textures();
    map.keep_textures(true);
    bool first = true;
    for (const Turn& turn : turns) {
        lm::MapRenderer alone(LM_SHADER_DIR);
        alone.set_river_threshold_m2(scene_river_threshold_m2);
        alone.set_ground_colour(lm::GroundColour::uplift);
        alone.upload(turn.texels());
        lm::MapTexels texels = turn.texels();
        if (turn.same_uplift) {
            texels.uplift.clear();
            texels.same_uplift = true;
        }
        if (first) {
            map.upload(std::move(texels));
        } else {
            stayed = sent_unseen(map, terrain, std::move(texels), 4) && stayed;
        }
        as_new = as_new && pictures_of(map, terrain) == pictures_of(alone, terrain);
        kept = kept && map.has_spare_textures() == !first;
        first = false;
    }
    map.keep_textures(false);
    kept = kept && !map.has_spare_textures();
    map.upload(texels_of(later));
    kept = kept && !map.has_spare_textures();
    bool passed = report("maps in the textures of earlier ones are as new", as_new);
    passed = report("the map shown stays while the next takes old textures", stayed) && passed;
    return report("textures are kept while asked to, and no longer", kept) && passed;
}

bool check_maps() {
    const Scene scene = full_scene();
    const Scene other = moved_by(filled_scene(), 30.0);
    lm::TerrainRenderer terrain(LM_SHADER_DIR);
    lm::MapRenderer whole(LM_SHADER_DIR);
    lm::MapRenderer map(LM_SHADER_DIR);
    for (lm::MapRenderer* one : {&whole, &map}) {
        one->set_river_threshold_m2(scene_river_threshold_m2);
    }
    whole.upload(texels_of(scene));
    const Pictures expected = pictures_of(whole, terrain);
    map.upload(texels_of(other));
    bool passed = report("another map has other pictures", pictures_of(map, terrain) != expected);

    passed = report("the old map stays until the new one is shown",
                    sent_unseen(map, terrain, texels_of(scene))) && passed;
    passed = report("sent in parts as sent whole", pictures_of(map, terrain) == expected) && passed;

    // As the pictures of a run come, without an uplift map, which the coloured copy shows too.
    whole.set_ground_colour(lm::GroundColour::uplift);
    map.set_ground_colour(lm::GroundColour::uplift);
    Scene later = full_scene();
    for (std::size_t k = 0; k < later.z.size(); ++k) {
        later.z.values()[k] += static_cast<double>(k % 5);
    }
    whole.upload(texels_of(later));
    const Pictures on_uplift = pictures_of(whole, terrain);
    passed = report("the later map has other pictures",
                    pictures_of(map, terrain) != on_uplift) && passed;
    lm::MapTexels same = texels_of(later);
    same.uplift.clear();
    same.same_uplift = true;
    passed = report("the old map stays, with its uplift map to go on",
                    sent_unseen(map, terrain, std::move(same))) && passed;
    passed = report("the new map comes, and the uplift map goes on",
                    pictures_of(map, terrain) == on_uplift) && passed;
    whole.upload(texels_of(scene));
    whole.set_ground_colour(lm::GroundColour::natural);
    map.set_ground_colour(lm::GroundColour::natural);

    // Dropped for another on the way.
    map.begin(texels_of(other));
    map.send(bytes_per_part);
    passed = report("a map dropped on the way leaves nothing",
                    sent_unseen(map, terrain, texels_of(scene)) &&
                        pictures_of(map, terrain) == expected) && passed;

    passed = report("rivers switched off on the way",
                    changed_on_the_way(whole, map, terrain, [](lm::MapRenderer& one, bool after) {
                        one.set_show_rivers(!after);
                    })) && passed;
    whole.set_show_rivers(true);
    map.set_show_rivers(true);
    return report("the smallest river changed on the way",
                  changed_on_the_way(whole, map, terrain, [](lm::MapRenderer& one, bool after) {
                      one.set_river_threshold_m2((after ? 8.0 : 1.0) * scene_river_threshold_m2);
                  })) && passed;
}

bool check_tiles() {
    const Scene scene = filled_scene();
    const lm::DetailSource detail = detail_of(scene);
    lm::MapRenderer map(LM_SHADER_DIR);
    map.upload(texels_of(scene));
    const auto draw = [&](lm::TerrainRenderer& terrain, const SceneView& view,
                          lm::DrawStats& stats) {
        return lm::draw_offscreen(view.viewport.width, view.viewport.height, true, [&] {
                   stats = terrain.draw(map, view.eye(), view.viewport, view.exaggeration,
                                        &detail, view.look);
               }).rgb;
    };
    const auto settle = [&](lm::TerrainRenderer& terrain, const SceneView& view) {
        lm::DrawStats stats;
        std::vector<std::uint8_t> picture = draw(terrain, view, stats);
        for (int frame = 0; frame < 200 && !stats.detail.settled(); ++frame) {
            picture = draw(terrain, view, stats);
        }
        return picture;
    };
    const SceneView& before = scene.views.at(0);
    const SceneView& after = scene.views.at(1);
    lm::TerrainRenderer alone(LM_SHADER_DIR);
    const std::vector<std::uint8_t> expected = settle(alone, after);

    lm::TerrainRenderer terrain(LM_SHADER_DIR);
    const std::vector<std::uint8_t> old = settle(terrain, before);
    lm::TileCache cache;
    lm::TileTexels tiles = lm::tile_texels(cache.fill(
        detail, lm::detail_view(after.eye(), after.viewport, after.exaggeration,
                                lm::map_extent(scene.z), lm::height_range(scene.z),
                                scene.fill.sea_level_m)));
    const int rows = tiles.rows;
    terrain.begin(std::move(tiles));
    bool stayed = true;
    int parts = 1;
    lm::DrawStats stats;
    for (; !terrain.send(tile_rows_per_part * lm::TileTexels::row_bytes); ++parts) {
        stayed = draw(terrain, before, stats) == old && stayed;
    }
    bool passed = report("the old tiles stay until the new ones are adopted",
                         stayed && draw(terrain, before, stats) == old &&
                             parts == (rows + tile_rows_per_part - 1) / tile_rows_per_part &&
                             parts > 3);
    terrain.adopt(map, std::move(cache));
    const std::vector<std::uint8_t> adopted = draw(terrain, after, stats);
    return report("tiles sent in parts as made by the frames",
                  adopted == expected && stats.detail.settled() && stats.detail.made == 0) &&
           passed;
}

}  // namespace

bool check_sending() {
    std::printf("shading check, a map and its tiles sent in parts:\n");
    bool passed = check_maps();
    passed = check_spare_textures() && passed;
    passed = check_tiles() && passed;
    std::printf("%s\n", passed ? "OK" : "FAILED");
    return passed;
}
