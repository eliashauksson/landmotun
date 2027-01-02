#include "shading_check.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <utility>
#include <vector>

#include "detail/ground.hpp"
#include "detail/tile_cache.hpp"
#include "io/preview.hpp"
#include "model_check.hpp"
#include "render/gl_context.hpp"
#include "render/terrain_view.hpp"
#include "sending_check.hpp"
#include "shading_reference.hpp"
#include "shading_scenes.hpp"
#include "sim/hillshade.hpp"

namespace {

// The largest difference allowed in a channel, in bytes. The shaders work in
// float and the CPU in double, so a channel may round to the neighbouring byte;
// anything more is a real difference. Every picture measured has stayed within
// it (the 2D map and the 3D scenes, on Intel Iris Xe).
constexpr int channel_limit = 1;
// Where hard rock ends the colours of two pixels are some 200 bytes apart, and the share between
// them follows a derivative of floats: as measured for the edges of rivers (S46e).
constexpr int hard_edge_limit = 3;
// Single pixels go beyond it on this GPU, by up to 5 (2 of 14747 in "finer ground, hardness"):
// one in so many may, by no more than the second. An edge twice or half as wide fails.
constexpr std::size_t hard_edge_pixels_per_exception = 1000;
constexpr int hard_edge_exception_limit = 20;

// A scene with tiles missing: so few are made a frame, and these frames are compared. In
// the last four a patch touches a coarser one with its corner alone.
constexpr int few_tiles_per_frame = 3;
constexpr std::array<int, 6> frames_missing_tiles = {1, 2, 6, 10, 20, 26};

// So few that the tiles of a filled cache are sent in many parts.
constexpr std::size_t bytes_per_part = 10 * lm::TileTexels::row_bytes;

constexpr std::array<const char*, branch_count> branch_names = {
    "land", "water", "rock", "unlit", "river", "river capped", "line", "law",
    "widened", "width cap", "last band", "sand", "part sand",
    "gravel", "coarse", "sliding", "fine", "fine gravel", "fine sliding", "finest", "to cells",
    "from cells", "held", "held to cells", "held corner", "fine water beyond",
    "fine land beyond",
    "on area", "on uplift", "on sediment", "on hardness", "hard edge", "sea cell's land",
    "river on dark", "river on light", "river on rock"};

using Branches = std::array<std::size_t, branch_count>;

// The largest difference between the channels of two RGB pixels.
int channel_difference(const std::uint8_t* a, const std::uint8_t* b) {
    int worst = 0;
    for (std::size_t c = 0; c < 3; ++c) {
        worst = std::max(worst, std::abs(int{a[c]} - int{b[c]}));
    }
    return worst;
}

struct Largest {
    int difference = 0;         // of a channel
    std::size_t differing = 0;  // pixels that differ at all
    std::size_t over = 0;       // and by more than the limit
    void add(int of_pixel, int limit) {
        difference = std::max(difference, of_pixel);
        differing += of_pixel > 0 ? 1u : 0u;
        over += of_pixel > limit ? 1u : 0u;
    }
};

// Compares two pictures with channel_limit. Nothing if their sizes differ.
std::optional<Largest> compare_flat(const std::vector<std::uint8_t>& cpu,
                                    const std::vector<std::uint8_t>& gpu) {
    if (cpu.size() != gpu.size()) {
        std::fprintf(stderr, "landmotun: shading check: image sizes differ\n");
        return std::nullopt;
    }
    Largest largest;
    for (std::size_t at = 0; at < cpu.size(); at += 3) {
        largest.add(channel_difference(&cpu[at], &gpu[at]), channel_limit);
    }
    return largest;
}

// Renders the map with one pixel per cell and compares it with colour.png's
// pixels.
bool check_map(const lm::MapRenderer& map, const lm::Field2D<double>& z) {
    const std::vector<std::uint8_t> cpu = lm::colour_pixels(z, lm::hillshade(z));
    const std::optional<Largest> largest = compare_flat(cpu, map.render_one_pixel_per_cell());
    if (!largest) {
        return false;
    }
    const bool passed = largest->over == 0;
    std::printf("shading check, 2D map, %d x %d cells, shader against CPU (bytes, 0..255):\n",
                z.nx(), z.ny());
    std::printf("  largest channel difference: %d (limit %d), over it: %zu of %zu pixels\n",
                largest->difference, channel_limit, largest->over, cpu.size() / 3);
    std::printf("  pixels differing at all: %zu\n", largest->differing);
    std::printf("%s\n", passed ? "OK" : "FAILED");
    return passed;
}

void upload(const Scene& scene, lm::MapRenderer& map) {
    map.upload(texels_of(scene));
    map.set_river_threshold_m2(scene_river_threshold_m2);
}

// Every ground colour, with and without rivers and water, on one small map.
bool check_layers(lm::MapRenderer& map) {
    Scene scene = layers_scene();
    upload(scene, map);
    // Only a lake cell with a river's area shows that water lies over rivers, and only such a
    // sea cell that rivers stay off the sea where water is hidden.
    bool lake_river = false;
    bool sea_river = false;
    for (std::size_t k = 0; k < scene.z.size(); ++k) {
        const bool river = scene.area_m2.values()[k] >= scene_river_threshold_m2;
        const bool sea = scene.fill.sea.values()[k] != 0;
        sea_river = sea_river || (river && sea);
        lake_river = lake_river ||
                     (river && lm::drawn_water(scene.fill.lake_depth.values()[k], sea) > 0.0);
    }
    bool passed = lake_river && sea_river;
    int pictures = 0;
    int worst = 0;
    std::array<std::size_t, FlatPicture::shown_count> cells{};
    std::printf("shading check, 2D layers, %d x %d cells, shader against CPU (bytes, 0..255):\n",
                scene.z.nx(), scene.z.ny());
    const auto check = [&](const lm::Layers& layers) {
        const FlatPicture cpu = flat_picture(scene, layers);
        const std::optional<Largest> largest =
            compare_flat(cpu.rgb, map.render_one_pixel_per_cell(layers));
        if (!largest) {
            return false;
        }
        if (largest->over > 0) {
            std::printf("  ground %d, rivers %d, water %d, colours from %g m: largest %d, over it: "
                        "%zu\n",
                        static_cast<int>(layers.ground), layers.rivers ? 1 : 0,
                        layers.water ? 1 : 0, scene.colours_from_m, largest->difference,
                        largest->over);
        }
        ++pictures;
        worst = std::max(worst, largest->difference);
        for (std::size_t k = 0; k < cells.size(); ++k) {
            cells[k] += cpu.cells[k];
        }
        return true;
    };
    for (const lm::GroundColour ground : lm::ground_colours) {
        for (const bool with_rivers : {false, true}) {
            for (const bool with_water : {false, true}) {
                const lm::Layers layers{
                    .water = with_water, .rivers = with_rivers, .ground = ground};
                if (!check(layers)) {
                    return false;
                }
            }
        }
    }
    // The heights' colours from the lowest level of a sea that moves.
    scene.colours_from_m = -120.0;
    upload(scene, map);
    if (!check({.water = true})) {
        return false;
    }
    // A world without an uplift map or hard rock shows natural ground in their place.
    scene.uplift_factor = {};
    scene.k_factor = {};
    upload(scene, map);
    const auto of_ground = [&](lm::GroundColour ground) {
        return map.render_one_pixel_per_cell({.ground = ground});
    };
    const std::vector<std::uint8_t> bare = of_ground(lm::GroundColour::natural);
    const bool missing_is_natural = of_ground(lm::GroundColour::uplift) == bare &&
                                    of_ground(lm::GroundColour::hardness) == bare &&
                                    of_ground(lm::GroundColour::sediment) != bare;
    passed = passed && worst <= channel_limit && std::ranges::min(cells) > 0 &&
             missing_is_natural;
    std::printf("  %d pictures, largest channel difference %d (limit %d)\n", pictures, worst,
                channel_limit);
    std::printf("  a colour without its map is natural ground: %s\n",
                missing_is_natural ? "yes" : "no");
    std::printf("  cells: water %zu, rivers %zu, scale %zu, natural %zu; a river's area under the "
                "lake: %s, under the sea: %s\n%s\n",
                cells[FlatPicture::water], cells[FlatPicture::river], cells[FlatPicture::scale],
                cells[FlatPicture::natural], lake_river ? "yes" : "no",
                sea_river ? "yes" : "no", passed ? "OK" : "FAILED");
    return passed;
}

struct SceneResult {
    Largest largest;           // with channel_limit, but on hard rock's edge
    Largest on_hard_edge;      // there, with hard_edge_limit
    std::size_t compared = 0;  // terrain pixels
    std::size_t left_out = 0;  // on a shore, an edge, a jump of colour or the mesh's outline
    std::size_t stray = 0;     // mesh in one picture only, away from the outline
    bool tiles_as_asked = true;  // in each view, as its scene says (SceneTiles)
    Branches branches{};
};

void compare(const std::vector<Reference::Pixel>& cpu, const lm::OffscreenImage& gpu,
             lm::ViewportPx viewport, SceneResult& result) {
    const auto width = static_cast<std::size_t>(viewport.width);
    // Whether the CPU's coverage changes beside pixel k.
    const auto on_outline = [&](std::size_t k) {
        const bool here = cpu[k].covered;
        return (k % width > 0 && cpu[k - 1].covered != here) ||
               (k % width + 1 < width && cpu[k + 1].covered != here) ||
               (k >= width && cpu[k - width].covered != here) ||
               (k + width < cpu.size() && cpu[k + width].covered != here);
    };
    for (std::size_t k = 0; k < cpu.size(); ++k) {
        const bool drawn = gpu.depth[k] > 0.0f;  // the sky leaves the depth as cleared
        if (cpu[k].on_edge) {
            ++result.left_out;
        } else if (drawn != cpu[k].covered) {
            ++(on_outline(k) ? result.left_out : result.stray);
        } else if (drawn && (cpu[k].on_shore || cpu[k].on_jump)) {
            ++result.left_out;
        } else if (drawn) {
            const int worst = channel_difference(cpu[k].rgb.data(), &gpu.rgb[3 * k]);
            ++result.compared;
            for (std::size_t b = 0; b < branch_count; ++b) {
                result.branches[b] += cpu[k].shows[b] ? 1u : 0u;
            }
            if (cpu[k].shows[static_cast<std::size_t>(Branch::hard_edge)]) {
                result.on_hard_edge.add(worst, hard_edge_limit);
            } else {
                result.largest.add(worst, channel_limit);
            }
        }
    }
}

lm::OffscreenImage draw_once(const SceneView& view, const lm::MapRenderer& map,
                             lm::TerrainRenderer& terrain, const lm::DetailSource* detail,
                             lm::DrawStats& stats) {
    return lm::draw_offscreen(view.viewport.width, view.viewport.height, true, [&] {
        stats = terrain.draw(map, view.eye(), view.viewport, view.exaggeration, detail, view.look);
    });
}

// Draws a view until none of its tiles is missing, which takes some frames. Nothing if
// that does not happen.
std::optional<lm::OffscreenImage> draw_settled(const SceneView& view,
                                               const lm::MapRenderer& map,
                                               lm::TerrainRenderer& terrain,
                                               const lm::DetailSource* detail) {
    constexpr int most_frames = 200;
    for (int frame = 0; frame < most_frames; ++frame) {
        lm::DrawStats stats;
        lm::OffscreenImage image = draw_once(view, map, terrain, detail, stats);
        if (stats.detail.settled()) {
            return image;
        }
    }
    return std::nullopt;
}

// Every patch of the settled view, so that one the renderer leaves out by mistake is seen
// to be missing.
std::vector<lm::ChosenPatch> settled_patches(const SceneView& view, const lm::MapRenderer& map,
                                             const lm::DetailSource* detail) {
    const lm::MapExtent& extent = map.extent();
    lm::LodView lod = lm::lod_view(view.eye(), extent,
                                   lm::drawn_heights(map, view.exaggeration), view.viewport);
    lod.floor_level = detail != nullptr ? lm::detail_finest_level(extent.dx) : 0;
    std::vector<lm::ChosenPatch> patches;
    for (const lm::PatchId patch : lm::choose_patches(lod, extent)) {
        patches.push_back({.patch = patch});
    }
    return patches;
}

// The CPU's picture of the patches that the renderer says it drew last.
std::vector<Reference::Pixel> picture_of_drawn(const Scene& scene, const SceneView& view,
                                               const lm::MapRenderer& map,
                                               const lm::TerrainRenderer& terrain,
                                               const lm::DetailSource& detail) {
    std::vector<lm::ChosenPatch> patches;
    for (const lm::DetailFrame::Drawn& drawn : terrain.drawn()) {
        patches.push_back(
            {.patch = drawn.patch, .coarser = static_cast<unsigned>(drawn.coarser)});
    }
    return Reference(scene, view, map, &detail, patches).picture();
}

// Compares frames of a view whose tiles are still being made.
void compare_missing(const Scene& scene, const SceneView& view, const lm::MapRenderer& map,
                     const lm::DetailSource& detail, SceneResult& result) {
    // Its own, so that no tile is there at first.
    lm::TerrainRenderer terrain(LM_SHADER_DIR, few_tiles_per_frame);
    for (int frame = 1; frame <= frames_missing_tiles.back(); ++frame) {
        lm::DrawStats stats;
        const lm::OffscreenImage gpu = draw_once(view, map, terrain, &detail, stats);
        if (std::ranges::find(frames_missing_tiles, frame) == frames_missing_tiles.end()) {
            continue;
        }
        result.tiles_as_asked = result.tiles_as_asked && !stats.detail.settled();
        compare(picture_of_drawn(scene, view, map, terrain, detail), gpu, view.viewport, result);
    }
}

// Fills a cache for a view as the simulation's worker does, and compares the first frame
// after the renderer has adopted it.
void compare_filled(const Scene& scene, const SceneView& view, const lm::MapRenderer& map,
                    lm::TerrainRenderer& terrain, const lm::DetailSource& detail,
                    SceneResult& result) {
    lm::TileCache cache;
    terrain.begin(lm::tile_texels(cache.fill(
        detail, lm::detail_view(view.eye(), view.viewport, view.exaggeration,
                                lm::map_extent(scene.z), lm::height_range(scene.z),
                                scene.fill.sea_level_m))));
    while (!terrain.send(bytes_per_part)) {
    }
    terrain.adopt(map, std::move(cache));
    lm::DrawStats stats;
    const lm::OffscreenImage gpu = draw_once(view, map, terrain, &detail, stats);
    result.tiles_as_asked =
        result.tiles_as_asked && stats.detail.settled() && stats.detail.made == 0;
    compare(picture_of_drawn(scene, view, map, terrain, detail), gpu, view.viewport, result);
}

// Shows the scene and returns the source of its finer ground, if it has any.
std::optional<lm::DetailSource> show(const Scene& scene, lm::MapRenderer& map) {
    upload(scene, map);
    map.set_show_rivers(scene.rivers);
    map.set_ground_colour(scene.ground);
    return scene.world ? std::optional(detail_of(scene)) : std::nullopt;
}

// The settled picture of one of a scene's views.
std::optional<lm::OffscreenImage> settled_picture(const Scene& scene, std::size_t view,
                                                  lm::MapRenderer& map,
                                                  lm::TerrainRenderer& terrain) {
    const std::optional<lm::DetailSource> detail = show(scene, map);
    return draw_settled(scene.views.at(view), map, terrain, detail ? &*detail : nullptr);
}

// Draws one of a scene's views, and the same with everything 60 m lower: the pictures may differ
// by the rounding of the shader's floats alone. As measured, at most 13 of 120000 pixels differ
// at all, and 1 by more than one step.
bool check_moved(const Scene& scene, std::size_t view, lm::MapRenderer& map,
                 lm::TerrainRenderer& terrain) {
    constexpr std::size_t pixels_per_differing = 2000;
    constexpr std::size_t pixels_per_over = 10000;
    const char* const seen = scene.views.at(view).free ? ", in flight" : "";
    const auto here = settled_picture(scene, view, map, terrain);
    const auto lower = settled_picture(moved_by(scene, -60.0), view, map, terrain);
    const std::optional<Largest> largest =
        here && lower ? compare_flat(here->rgb, lower->rgb) : std::nullopt;
    if (!largest) {
        std::printf("  %-22s 60 m lower%s: no pictures  FAILED\n", scene.name, seen);
        return false;
    }
    const std::size_t pixels = here->rgb.size() / 3;
    const bool passed = largest->differing * pixels_per_differing <= pixels &&
                        largest->over * pixels_per_over <= pixels;
    std::printf("  %-22s 60 m lower%s: of %zu pixels %zu differ, %zu by more than %d  %s\n",
                scene.name, seen, pixels, largest->differing, largest->over, channel_limit,
                passed ? "OK" : "FAILED");
    return passed;
}

SceneResult draw_scene(const Scene& scene, lm::MapRenderer& map, lm::TerrainRenderer& terrain) {
    const std::optional<lm::DetailSource> detail = show(scene, map);
    const lm::DetailSource* source = detail ? &*detail : nullptr;
    SceneResult result;
    for (const SceneView& view : scene.views) {
        if (scene.tiles == SceneTiles::missing) {
            compare_missing(scene, view, map, detail.value(), result);
            continue;
        }
        if (scene.tiles == SceneTiles::filled) {
            compare_filled(scene, view, map, terrain, detail.value(), result);
            continue;
        }
        const std::optional<lm::OffscreenImage> gpu = draw_settled(view, map, terrain, source);
        if (!gpu) {
            result.tiles_as_asked = false;
            continue;
        }
        const Reference reference(scene, view, map, source, settled_patches(view, map, source));
        compare(reference.picture(), *gpu, view.viewport, result);
    }
    return result;
}

bool report(const Scene& scene, const SceneResult& result) {
    const std::size_t edge_pixels =
        result.branches[static_cast<std::size_t>(Branch::hard_edge)];
    const std::size_t most_exceptions = edge_pixels / hard_edge_pixels_per_exception;
    bool passed = result.largest.over == 0 && result.on_hard_edge.over <= most_exceptions &&
                  result.on_hard_edge.difference <= hard_edge_exception_limit &&
                  result.stray == 0 && result.compared > 0 && result.tiles_as_asked;
    if (!result.tiles_as_asked) {
        std::printf("  %-22s a view %s\n", scene.name,
                    scene.tiles == SceneTiles::missing  ? "had all its tiles"
                    : scene.tiles == SceneTiles::filled ? "lacked tiles in its first frame"
                                                        : "never got all its tiles");
    }
    std::printf("  %-22s largest %3d (limit %d), over it: %zu of %zu, left out %zu, stray %zu\n",
                scene.name, result.largest.difference, channel_limit, result.largest.over,
                result.compared, result.left_out, result.stray);
    if (scene.ground == lm::GroundColour::hardness) {
        std::printf("  %-22s hard rock's edge: largest %d (limit %d), over it: %zu of %zu "
                    "(at most %zu, by no more than %d)\n",
                    "", result.on_hard_edge.difference, hard_edge_limit,
                    result.on_hard_edge.over, edge_pixels, most_exceptions,
                    hard_edge_exception_limit);
    }
    std::printf("  %-22s pixels:", "");
    for (const Branch branch : scene.needs) {
        const auto b = static_cast<std::size_t>(branch);
        std::printf(" %s %zu", branch_names[b], result.branches[b]);
        passed = passed && result.branches[b] > 0;
    }
    std::printf("  %s\n", passed ? "OK" : "FAILED");
    return passed;
}

}  // namespace

int check_shading(const lm::MapRenderer& map, const lm::Field2D<double>& z,
                  lm::TerrainRenderer& terrain, const lm::Model& plane) {
    bool passed = check_map(map, z);
    // Its own, so that the loaded map stays as it is.
    lm::MapRenderer scene_map(LM_SHADER_DIR);
    passed = check_layers(scene_map) && passed;
    std::printf("shading check, 3D scenes, shader against CPU (bytes, 0..255):\n");
    for (const Scene& scene : shading_scenes()) {
        passed = report(scene, draw_scene(scene, scene_map, terrain)) && passed;
        passed = check_moved(scene, 0, scene_map, terrain) && passed;
        if (scene.views.back().free) {
            passed = check_moved(scene, scene.views.size() - 1, scene_map, terrain) && passed;
        }
    }
    passed = check_sending() && passed;
    passed = check_model(plane) && passed;
    std::printf("%s\n", passed ? "OK" : "FAILED");
    return passed ? 0 : 1;
}
