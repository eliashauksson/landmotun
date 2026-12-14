#include "detail/tile_cache.hpp"

#include <algorithm>
#include <functional>
#include <iterator>
#include <limits>
#include <stdexcept>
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
    return patch_in_view(patch, view.map, drawn, view.view_projection, view.anchor, widening);
}

// The drawn heights that hold every tile down to the finest level.
HeightRange of_any_tile(const DetailView& view, int finest) {
    return times(map_level_bound(view.elevations, view.map.dx, finest), view.exaggeration);
}

LodView with_floor(LodView lod, int floor_level) {
    lod.floor_level = floor_level;
    return lod;
}

PatchId above(PatchId patch) { return {patch.level + 1, patch.x / 2, patch.y / 2}; }

// How much coarser than wanted each wanted patch is drawn, by the patch drawn over it.
void count_coarser(const std::vector<PatchId>& wanted, const std::vector<ChosenPatch>& chosen,
                   DetailFrame& frame) {
    std::unordered_set<PatchId, PatchIdHash> drawn;
    for (const ChosenPatch& one : chosen) {
        drawn.insert(one.patch);
    }
    for (const PatchId patch : wanted) {
        PatchId over = patch;
        while (!drawn.contains(over)) {
            over = above(over);
        }
        const int levels = over.level - patch.level;
        frame.coarser_patches += levels > 0 ? 1 : 0;
        frame.coarser_levels += static_cast<std::size_t>(levels);
        frame.coarsest_by = std::max(frame.coarsest_by, levels);
    }
}

}  // namespace

TileCache::TileCache(int tiles, int tiles_per_frame) : tiles_per_frame_(tiles_per_frame) {
    if (tiles < 1 || tiles_per_frame < 0) {
        throw std::invalid_argument("TileCache: it needs a tile, and a count of at least 0");
    }
    slots_.resize(static_cast<std::size_t>(tiles));
}

void TileCache::clear() {
    slot_of_.clear();
    bounds_.clear();
    missing_.clear();
    std::ranges::fill(slots_, Slot{});
}

HeightRange TileCache::bound(const DetailSource& source, PatchId patch) {
    const auto [found, added] = bounds_.try_emplace(patch);
    if (added) {
        found->second = tile_level_bound(source, patch);
    }
    return found->second;
}

TileCache::Wanted TileCache::want(const DetailSource* source, const DetailView& view,
                                  double widening) {
    const int finest = source != nullptr ? detail_finest_level(view.map.dx) : 0;
    const HeightRange of_cells = shown_heights(view.elevations, view.exaggeration);
    const HeightRange of_tiles = of_any_tile(view, finest);
    Wanted wanted;
    std::unordered_set<PatchId, PatchIdHash> missing;
    // Most of the map is out of view at any height: no need to go into it.
    for (const PatchId patch : choose_patches(
             with_floor(view.lod, finest), view.map,
             [&](PatchId square) { return in_view(square, view, of_tiles, widening); })) {
        if (!in_view(patch, view,
                     patch.level >= 0 ? of_cells
                                      : times(bound(*source, patch), view.exaggeration),
                     widening)) {
            continue;
        }
        wanted.patches.push_back(patch);
        // Up to a square already seen in this look: those above it are seen too.
        for (PatchId square = patch; square.level < 0; square = above(square)) {
            const auto cached = slot_of_.find(square);
            if (cached == slot_of_.end()) {
                if (!missing.insert(square).second) {
                    break;
                }
                wanted.missing.push_back(square);
            } else {
                Slot& slot = slots_[static_cast<std::size_t>(cached->second)];
                if (slot.last_used == frame_) {
                    break;
                }
                slot.last_used = frame_;
            }
            wanted.needed.push_back(square);
        }
    }
    std::ranges::stable_sort(wanted.missing, std::greater{}, &PatchId::level);
    return wanted;
}

void TileCache::let_go_beyond_room(std::vector<PatchId> needed) {
    if (needed.size() <= slots_.size()) {
        return;
    }
    std::ranges::stable_sort(needed, std::greater{}, &PatchId::level);
    for (const PatchId patch : std::span(needed).subspan(slots_.size())) {
        const auto cached = slot_of_.find(patch);
        if (cached != slot_of_.end()) {
            slots_[static_cast<std::size_t>(cached->second)].last_used = frame_ - 1;
        }
    }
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

int TileCache::make(const DetailSource& source, std::span<const PatchId> patches, int most,
                    DetailFrame& frame) {
    const std::size_t count = std::min(patches.size(), static_cast<std::size_t>(most));
    if (count == 0) {
        return 0;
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
    return static_cast<int>(slots.size());
}

std::vector<ChosenPatch> TileCache::drawn_over(const Wanted& wanted, const DetailView& view,
                                               int finest) const {
    if (missing_.empty()) {
        std::vector<ChosenPatch> chosen;
        chosen.reserve(wanted.patches.size());
        for (const PatchId patch : wanted.patches) {
            chosen.push_back({.patch = patch});
        }
        return chosen;
    }
    const HeightRange of_tiles = of_any_tile(view, finest);
    return choose_ready(
        with_floor(view.lod, finest), view.map,
        [&](PatchId square) { return in_view(square, view, of_tiles); },
        [&](PatchId square) { return !missing_.contains(square); });
}

void TileCache::add_drawn(const std::vector<ChosenPatch>& chosen, const DetailView& view,
                          DetailFrame& frame) const {
    const HeightRange of_cells = shown_heights(view.elevations, view.exaggeration);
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
            frame.near_level = patch.level;
        }
    }
}

DetailFrame TileCache::frame(const DetailSource* source, const DetailView& view) {
    ++frame_;
    if (bounds_.size() > most_bounds) {
        bounds_.clear();
    }
    DetailFrame result;
    const int finest = source != nullptr ? detail_finest_level(view.map.dx) : 0;

    const Wanted wanted = want(source, view, 1.0);
    result.needed = wanted.needed.size();
    result.wanted = wanted.patches.size();
    result.cache_too_small = result.needed > slots_.size();
    let_go_beyond_room(wanted.needed);

    int made = 0;
    if (!wanted.missing.empty()) {
        made = make(*source, wanted.missing, tiles_per_frame_, result);
    }
    missing_.clear();
    if (!wanted.missing.empty()) {
        // Looked up again: making tiles may have dropped some that were let go.
        std::ranges::copy_if(wanted.needed, std::inserter(missing_, missing_.end()),
                             [&](PatchId patch) { return !slot_of_.contains(patch); });
    }
    result.missing = missing_.size();

    const int left = tiles_per_frame_ - made;
    if (finest < 0 && missing_.empty() && left > 0) {
        make(*source, want(source, view, margin_widening).missing, left, result);
    }

    const std::vector<ChosenPatch> chosen = drawn_over(wanted, view, finest);
    if (!missing_.empty()) {
        count_coarser(wanted.patches, chosen, result);
    }
    add_drawn(chosen, view, result);
    return result;
}

}  // namespace lm
