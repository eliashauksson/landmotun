#include "detail/tile_cache.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace lm {
namespace {

// Far more than the two views of one frame go through (some 2000 to 4000 each), and 10 MB.
constexpr std::size_t most_bounds = 1u << 17;

HeightRange times(HeightRange levels, double exaggeration) {
    return {.min_m = levels.min_m * exaggeration, .max_m = levels.max_m * exaggeration};
}

// Whether a patch drawn within these heights may be in the picture.
bool in_view(PatchId patch, const DetailView& view, HeightRange drawn, double widening = 1.0) {
    if (widening == 0.0) return true;
    return patch_in_view(patch, view.map, drawn, view.view_projection, view.anchor, widening);
}

// The test for in_view of a choice (core/terrain_lod.hpp): whether any patch inside a
// square may be in the picture, down to the floor. Every choice of a frame goes by it.
auto any_in_view(const DetailView& view, double widening = 1.0) {
    const HeightRange of_any = times(
        map_level_bound(view.elevations, view.map.dx, view.lod.floor_level, view.sea_level_m),
        view.exaggeration);
    return [&view, of_any, widening](PatchId square) {
        return in_view(square, view, of_any, widening);
    };
}

// Whether a patch or square lies in a square.
bool covers(PatchId square, PatchId patch) {
    const int levels = square.level - patch.level;
    return levels >= 0 && patch.x >> levels == square.x && patch.y >> levels == square.y;
}

// How much coarser than wanted each wanted patch is drawn, by the patch drawn over it.
// Both lists are in the order of one walk, so the patches under one chosen follow each
// other.
void count_coarser(std::span<const ChosenPatch> wanted, std::span<const ChosenPatch> chosen,
                   DetailStats& stats) {
    auto over = chosen.begin();
    for (const ChosenPatch& one : wanted) {
        while (!covers(over->patch, one.patch)) {
            ++over;
        }
        const int levels = over->patch.level - one.patch.level;
        stats.coarser_patches += levels > 0 ? 1 : 0;
        stats.coarser_levels += static_cast<std::size_t>(levels);
        stats.coarsest_by = std::max(stats.coarsest_by, levels);
    }
}

}  // namespace

OrbitCamera lifted(OrbitCamera camera, const DetailSource& source, int level,
                   double exaggeration) {
    const vec3 eye = eye_position(camera);
    camera.target.z +=
        eye_lift(camera, exaggeration * drawn_level_at(source, level, {eye.x, eye.y}));
    return camera;
}

DetailView detail_view(const EyeView& eye, ViewportPx viewport, double exaggeration,
                       const MapExtent& map, HeightRange elevations, double sea_m) {
    const double aspect =
        static_cast<double>(viewport.width) / static_cast<double>(viewport.height);
    const CellIndex cell = anchor_cell(map, eye.anchor_at);
    const vec3 anchor = anchor_position(map, cell);
    return {.lod = lod_view(eye, map, shown_heights(elevations, exaggeration, sea_m), viewport),
            .map = map,
            .elevations = elevations,
            .sea_level_m = sea_m,
            .exaggeration = exaggeration,
            .view_projection = view_projection(eye, aspect, anchor),
            .anchor_cell = cell,
            .anchor = anchor};
}

TileCache::TileCache(int tiles, int tiles_per_frame) : tiles_per_frame_(tiles_per_frame) {
    if (tiles < 1 || tiles_per_frame < 0) {
        throw std::invalid_argument("TileCache: it needs a tile, and a count of at least 0");
    }
    slots_.resize(static_cast<std::size_t>(tiles));
}

void TileCache::clear() {
    slot_of_.clear();
    bounds_.clear();
    std::ranges::fill(slots_, Slot{});
}

bool TileCache::bound_in_view(const DetailSource& source, PatchId patch, const DetailView& view,
                              double widening) {
    const auto [found, added] = bounds_.try_emplace(patch);
    Bound& bound = found->second;
    if (added) {
        bound.levels = level_bound_without_channels(source, patch);
    }
    if (in_view(patch, view, times(bound.levels, view.exaggeration), widening)) {
        return true;
    }
    if (bound.with_channels) {
        return false;
    }
    bound = {.levels = with_channels(bound.levels, source, patch), .with_channels = true};
    return in_view(patch, view, times(bound.levels, view.exaggeration), widening);
}

TileCache::Wanted TileCache::want(const DetailSource* source, const DetailView& view,
                                  double widening) {
    const HeightRange of_cells =
        shown_heights(view.elevations, view.exaggeration, view.sea_level_m);
    Wanted wanted;
    // Most of the map is out of view at any height: no need to go into it.
    for (const PatchId patch :
         choose_patches(view.lod, view.map, any_in_view(view, widening))) {
        if (!(patch.level >= 0 ? in_view(patch, view, of_cells, widening)
                               : bound_in_view(*source, patch, view, widening))) {
            continue;
        }
        // Up to a square that the patch before lies in too: it has been added. (The patches
        // inside a square follow each other.)
        for (PatchId square = patch;
             square.level < 0 &&
             (wanted.patches.empty() || !covers(square, wanted.patches.back().patch));
             square = above(square)) {
            wanted.needed.push_back(square);
        }
        wanted.patches.push_back({.patch = patch});
    }
    std::ranges::stable_sort(wanted.needed, std::greater{}, &PatchId::level);
    return wanted;
}

std::vector<PatchId> TileCache::hold(std::span<const PatchId> needed) {
    std::vector<PatchId> to_make;
    for (const PatchId patch : needed.first(std::min(needed.size(), slots_.size()))) {
        const auto cached = slot_of_.find(patch);
        if (cached == slot_of_.end()) {
            to_make.push_back(patch);
        } else {
            slots_[static_cast<std::size_t>(cached->second)].last_used = frame_;
        }
    }
    return to_make;
}

std::vector<int> TileCache::slots_for(std::size_t most) const {
    std::vector<int> slots;
    for (std::size_t k = 0; k < slots_.size(); ++k) {
        if (slots_[k].last_used != frame_) {
            slots.push_back(static_cast<int>(k));
        }
    }
    const std::size_t count = std::min(most, slots.size());
    std::ranges::partial_sort(slots, slots.begin() + static_cast<std::ptrdiff_t>(count), {},
                              [&](int slot) {
                                  return std::pair(
                                      slots_[static_cast<std::size_t>(slot)].last_used, slot);
                              });
    slots.resize(count);
    return slots;
}

void TileCache::make(const DetailSource& source, std::span<const PatchId> patches,
                     std::size_t most, DetailFrame& frame) {
    const std::size_t count = std::min(patches.size(), most - frame.made.size());
    if (count == 0) {
        return;
    }
    const std::vector<int> slots = slots_for(count);
    // Made before a slot is given up: should that throw, the cache has not changed.
    std::vector<Tile> tiles = make_tiles(source, patches.first(slots.size()));
    for (std::size_t k = 0; k < slots.size(); ++k) {
        Slot& slot = slots_[static_cast<std::size_t>(slots[k])];
        slot_of_.erase(slot.patch);  // nothing for an unused slot, whose patch is of level 0
        slot = {.patch = tiles[k].patch,
                .levels = tiles[k].levels,
                .last_used = frame_};
        slot_of_.emplace(slot.patch, slots[k]);
        frame.made.push_back({.slot = slots[k], .tile = std::move(tiles[k])});
    }
}

void TileCache::add_drawn(std::span<const ChosenPatch> chosen, const DetailView& view,
                          DetailFrame& frame) const {
    const HeightRange of_cells =
        shown_heights(view.elevations, view.exaggeration, view.sea_level_m);
    double nearest = std::numeric_limits<double>::infinity();
    frame.patches.reserve(chosen.size());
    for (const auto& [patch, coarser] : chosen) {
        int slot = -1;
        HeightRange drawn = of_cells;
        if (patch.level < 0) {
            const auto cached = slot_of_.find(patch);
            if (cached == slot_of_.end()) {
                continue;
            }
            slot = cached->second;
            drawn = times(slots_[static_cast<std::size_t>(slot)].levels, view.exaggeration);
        }
        if (!in_view(patch, view, drawn)) {
            continue;
        }
        frame.patches.push_back(
            {.patch = patch, .slot = slot, .coarser = static_cast<int>(coarser)});
        const double distance = patch_distance(view.lod, view.map, patch);
        if (distance < nearest) {
            nearest = distance;
            frame.stats.near_level = patch.level;
        }
    }
}

DetailFrame TileCache::frame(const DetailSource* source, const DetailView& view) {
    return frame_making(static_cast<std::size_t>(tiles_per_frame_), source, view);
}

std::vector<DetailFrame::Made> TileCache::fill(const DetailSource& source,
                                               const DetailView& view) {
    return frame_making(slots_.size(), &source, view).made;
}

void TileCache::adopt(TileCache&& filled) {
    if (filled.slots_.size() != slots_.size()) {
        throw std::invalid_argument("TileCache: the adopted cache has another size");
    }
    slots_ = std::move(filled.slots_);
    slot_of_ = std::move(filled.slot_of_);
    bounds_ = std::move(filled.bounds_);
    frame_ = filled.frame_;
}

DetailFrame TileCache::frame_making(std::size_t most, const DetailSource* source,
                                    const DetailView& asked) {
    ++frame_;
    if (bounds_.size() > most_bounds) {
        bounds_.clear();
    }
    DetailView view = asked;
    view.lod.floor_level = source != nullptr ? detail_finest_level(view.map.dx) : 0;

    DetailFrame result;
    DetailStats& stats = result.stats;
    const Wanted wanted = want(source, view, 1.0);
    stats.wanted = wanted.patches.size();
    stats.needed = wanted.needed.size();
    if (const std::vector<PatchId> to_make = hold(wanted.needed); !to_make.empty()) {
        make(*source, to_make, most, result);
    }
    // Looked up after the tiles are made: one that is not held can have been dropped.
    std::unordered_set<PatchId, PatchIdHash> missing;
    std::ranges::copy_if(wanted.needed, std::inserter(missing, missing.end()),
                         [&](PatchId patch) { return !slot_of_.contains(patch); });
    stats.missing = missing.size();

    if (stats.settled()) {
        add_drawn(wanted.patches, view, result);
        if (view.lod.floor_level < 0 && result.made.size() < most) {
            make(*source, hold(want(source, view, margin_widening).needed), most, result);
        }
    } else {
        const std::vector<ChosenPatch> chosen =
            choose_ready(view.lod, view.map, any_in_view(view),
                         [&](PatchId square) { return !missing.contains(square); });
        count_coarser(wanted.patches, chosen, stats);
        add_drawn(chosen, view, result);
    }
    stats.made = result.made.size();
    return result;
}

DetailFrame TileCache::frame_ahead(const DetailSource* source, const DetailView& asked, std::span<const DetailView> ahead, double widening) {
    DetailFrame result = frame(source, asked);
    const std::size_t most = static_cast<std::size_t>(tiles_per_frame_);
    ahead_needed = 0; ahead_ms = 0;
    if (!result.stats.settled()) return result;
    timespec t0, t1; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t0);
    std::vector<PatchId> to_make;
    for (DetailView view : ahead) {
        view.lod.floor_level = detail_finest_level(view.map.dx);
        const Wanted w = want(source, view, widening);
        ahead_needed = std::max(ahead_needed, w.needed.size());
        std::ranges::copy(hold(w.needed), std::back_inserter(to_make));
        if (result.made.size() + to_make.size() >= most) break;
    }
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t1);
    ahead_ms = 1e3 * double(t1.tv_sec - t0.tv_sec) + 1e-6 * double(t1.tv_nsec - t0.tv_nsec);
    std::vector<PatchId> once; for (PatchId q : to_make) if (std::ranges::find(once, q) == once.end()) once.push_back(q);
    const char* cap = std::getenv("AHEAD_MOST");  // of these views' tiles a frame
    if (cap && once.size() > std::size_t(std::atoi(cap))) once.resize(std::size_t(std::atoi(cap)));
    if (result.made.size() < most) make(*source, once, most, result);
    result.stats.made = result.made.size();
    return result;
}

}  // namespace lm
