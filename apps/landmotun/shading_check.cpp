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
#include "render/gl_context.hpp"
#include "render/terrain_view.hpp"
#include "shading_reference.hpp"
#include "shading_scenes.hpp"
#include "sim/hillshade.hpp"

namespace {

// The largest difference allowed in a channel, in bytes. The shaders work in
// float and the CPU in double, so a channel may round to the neighbouring byte;
// anything more is a real difference. Every picture measured has stayed within
// it (the 2D map and the 3D scenes, on Intel Iris Xe).
constexpr int channel_limit = 1;

// A scene with tiles missing: so few are made a frame, and these frames are compared. In
// the last four a patch touches a coarser one with its corner alone.
constexpr int few_tiles_per_frame = 3;
constexpr std::array<int, 6> frames_missing_tiles = {1, 2, 6, 10, 20, 26};

constexpr std::array<const char*, branch_count> branch_names = {
    "land", "water", "rock", "unlit", "river", "river capped", "line", "law",
    "widened", "width cap", "last band", "sand", "part sand",
    "gravel", "coarse", "sliding", "fine", "fine gravel", "fine sliding", "finest", "to cells",
    "from cells", "held", "held to cells", "held corner", "fine water beyond",
    "fine land beyond"};

using Branches = std::array<std::size_t, branch_count>;

// The largest difference between the channels of two RGB pixels.
int channel_difference(const std::uint8_t* a, const std::uint8_t* b) {
    int worst = 0;
    for (std::size_t c = 0; c < 3; ++c) {
        worst = std::max(worst, std::abs(int{a[c]} - int{b[c]}));
    }
    return worst;
}

// Renders the map with one pixel per cell and compares it with colour.png's
// pixels.
bool check_map(const lm::MapRenderer& map, const lm::Field2D<double>& z) {
    const std::vector<std::uint8_t> cpu = lm::colour_pixels(z, lm::hillshade(z));
    const std::vector<std::uint8_t> gpu = map.render_one_pixel_per_cell();
    if (cpu.size() != gpu.size()) {
        std::fprintf(stderr, "landmotun: shading check: image sizes differ\n");
        return false;
    }
    int largest = 0;
    std::size_t differing = 0;
    std::size_t too_different = 0;
    for (std::size_t pixel = 0; pixel < cpu.size() / 3; ++pixel) {
        const int worst = channel_difference(&cpu[3 * pixel], &gpu[3 * pixel]);
        largest = std::max(largest, worst);
        differing += worst > 0 ? 1u : 0u;
        too_different += worst > channel_limit ? 1u : 0u;
    }
    const bool passed = largest <= channel_limit;
    std::printf("shading check, 2D map, %d x %d cells, shader against CPU (bytes, 0..255):\n",
                z.nx(), z.ny());
    std::printf("  largest channel difference: %d\n", largest);
    std::printf("  pixels differing at all:    %zu of %zu\n", differing, cpu.size() / 3);
    std::printf("  pixels over the limit:      %zu\n", too_different);
    std::printf("%s\n", passed ? "OK" : "FAILED");
    return passed;
}

struct SceneResult {
    int largest = 0;           // channel difference
    std::size_t compared = 0;  // terrain pixels
    std::size_t over_limit = 0;  // of those, differing by more than channel_limit
    std::size_t left_out = 0;  // on a shore, an edge or the mesh's outline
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
        } else if (drawn && cpu[k].on_shore) {
            ++result.left_out;
        } else if (drawn) {
            const int worst = channel_difference(cpu[k].rgb.data(), &gpu.rgb[3 * k]);
            ++result.compared;
            for (std::size_t b = 0; b < branch_count; ++b) {
                result.branches[b] += cpu[k].shows[b] ? 1u : 0u;
            }
            result.over_limit += worst > channel_limit ? 1u : 0u;
            result.largest = std::max(result.largest, worst);
        }
    }
}

lm::OffscreenImage draw_once(const SceneView& view, const lm::MapRenderer& map,
                             lm::TerrainRenderer& terrain, const lm::DetailSource* detail,
                             lm::DrawStats& stats) {
    return lm::draw_offscreen(view.viewport.width, view.viewport.height, true, [&] {
        stats = terrain.draw(map, view.camera, view.viewport, view.exaggeration, detail, view.look);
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
    lm::LodView lod = lm::lod_view(view.camera, extent,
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
    const std::vector<lm::DetailFrame::Made> tiles = cache.fill(
        detail, lm::detail_view({.camera = view.camera,
                                 .viewport = view.viewport,
                                 .exaggeration = view.exaggeration},
                                lm::map_extent(scene.z), lm::height_range(scene.z)));
    terrain.adopt(map, std::move(cache), tiles);
    lm::DrawStats stats;
    const lm::OffscreenImage gpu = draw_once(view, map, terrain, &detail, stats);
    result.tiles_as_asked =
        result.tiles_as_asked && stats.detail.settled() && stats.detail.made == 0;
    compare(picture_of_drawn(scene, view, map, terrain, detail), gpu, view.viewport, result);
}

SceneResult draw_scene(const Scene& scene, lm::MapRenderer& map, lm::TerrainRenderer& terrain) {
    map.upload(scene.z, scene.fill, scene.area_m2, scene.receiver, {}, scene.sediment, {},
               scene_discharge_per_m2, scene.gravel);
    map.set_river_threshold_m2(scene_river_threshold_m2);
    map.set_overlay(scene.rivers ? lm::Overlay::rivers : lm::Overlay::off);
    std::optional<lm::DetailSource> detail;
    if (scene.world) {
        detail = detail_of(scene);
    }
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
    bool passed = result.largest <= channel_limit && result.stray == 0 && result.compared > 0 &&
                  result.tiles_as_asked;
    if (!result.tiles_as_asked) {
        std::printf("  %-22s a view %s\n", scene.name,
                    scene.tiles == SceneTiles::missing  ? "had all its tiles"
                    : scene.tiles == SceneTiles::filled ? "lacked tiles in its first frame"
                                                        : "never got all its tiles");
    }
    std::printf("  %-22s largest %3d (limit %d), over it: %zu of %zu, left out %zu, stray %zu\n",
                scene.name, result.largest, channel_limit, result.over_limit, result.compared,
                result.left_out, result.stray);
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
                  lm::TerrainRenderer& terrain) {
    bool passed = check_map(map, z);
    std::printf("shading check, 3D scenes, shader against CPU (bytes, 0..255):\n");
    // Its own, so that the loaded map stays as it is.
    lm::MapRenderer scene_map(LM_SHADER_DIR);
    for (const Scene& scene : shading_scenes()) {
        passed = report(scene, draw_scene(scene, scene_map, terrain)) && passed;
    }
    std::printf("%s\n", passed ? "OK" : "FAILED");
    return passed ? 0 : 1;
}
