#include "detail/tile_cache.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace lm {
namespace {

// Far more than the looks of one frame go through (some 2000 to 4000 each), and 10 MB.
constexpr std::size_t most_bounds = 1u << 17;

HeightRange times(HeightRange levels, double exaggeration) {
    return {.min_m = levels.min_m * exaggeration, .max_m = levels.max_m * exaggeration};
}

}  // namespace

std::size_t TileCache::PatchHash::operator()(const PatchId& patch) const {
    std::uint64_t hash = 0;
    for (const int part : {patch.level, patch.x, patch.y}) {
        hash = (hash ^ static_cast<std::uint32_t>(part)) * 0x9e3779b97f4a7c15ULL;
        hash ^= hash >> 32;
    }
    return static_cast<std::size_t>(hash);
}

TileCache::TileCache(int tiles, int tiles_per_frame) : tiles_per_frame_(tiles_per_frame) {
    if (tiles < 1 || tiles_per_frame < 0) {
        throw std::invalid_argument("TileCache: it needs a tile, and a count of at least 0");
    }
    slots_.resize(static_cast<std::size_t>(tiles));
    clear();
}

void TileCache::clear() {
    slot_of_.clear();
    bounds_.clear();
    free_.clear();
    for (int slot = static_cast<int>(slots_.size()) - 1; slot >= 0; --slot) {
        slots_[static_cast<std::size_t>(slot)] = {};
        free_.push_back(slot);
    }
}

HeightRange TileCache::bound(const DetailSource& source, PatchId patch) {
    const auto [found, added] = bounds_.try_emplace(patch);
    if (added) {
        found->second = tile_level_bound(source, patch);
    }
    return found->second;
}

bool TileCache::lacks_a_tile(const DetailSource& source, const DetailView& view,
                             int floor_level) {
    LodView lod = view.lod;
    lod.floor_level = floor_level;
    const HeightRange of_any_tile =
        times(map_level_bound(view.elevations, view.map.dx, floor_level), view.exaggeration);
    const auto in_view = [&](PatchId patch, HeightRange drawn) {
        return patch_in_view(patch, view.map, drawn, view.view_projection, view.anchor);
    };
    bool lacking = false;
    // A square of the floor's own level is not split, so it is a patch of the choice.
    choose_patches(lod, view.map, [&](PatchId square) {
        if (lacking || !in_view(square, of_any_tile)) {
            return false;
        }
        lacking = square.level == floor_level && !slot_of_.contains(square) &&
                  in_view(square, times(bound(source, square), view.exaggeration));
        return !lacking;
    });
    return lacking;
}

TileCache::Floor TileCache::look(const DetailSource* source, const DetailView& view,
                                 int floor_level, double widening) {
    LodView lod = view.lod;
    lod.floor_level = floor_level;
    const HeightRange of_cells = shown_heights(view.elevations, view.exaggeration);
    const HeightRange of_any_tile =
        times(map_level_bound(view.elevations, view.map.dx, floor_level), view.exaggeration);
    const auto in_view = [&](PatchId patch, HeightRange drawn) {
        return patch_in_view(patch, view.map, drawn, view.view_projection, view.anchor, widening);
    };
    Floor floor;
    // Most of the map is out of view at any height: no need to go into it.
    for (const PatchId patch : choose_patches(
             lod, view.map, [&](PatchId square) { return in_view(square, of_any_tile); })) {
        if (!in_view(patch, patch.level >= 0
                                ? of_cells
                                : times(bound(*source, patch), view.exaggeration))) {
            continue;
        }
        floor.patches.push_back(patch);
        if (patch.level < 0) {
            ++floor.tiles;
            if (!slot_of_.contains(patch)) {
                floor.missing.push_back(patch);
            }
        }
    }
    return floor;
}

std::size_t TileCache::hold(const Floor& floor) {
    std::size_t added = 0;
    for (const PatchId patch : floor.patches) {
        const auto cached = slot_of_.find(patch);
        if (cached == slot_of_.end()) {
            continue;
        }
        Slot& slot = slots_[static_cast<std::size_t>(cached->second)];
        slot.last_used = frame_;
        added += slot.held != holding_ ? 1 : 0;
        slot.held = holding_;
    }
    return added;
}

bool TileCache::find_slot(bool spare_used, int& slot) {
    if (!free_.empty()) {
        slot = free_.back();
        free_.pop_back();
        return true;
    }
    const Slot* oldest = nullptr;
    for (const Slot& candidate : slots_) {
        if (candidate.held == holding_ || (spare_used && candidate.last_used == frame_)) {
            continue;
        }
        if (oldest == nullptr || candidate.last_used < oldest->last_used) {
            oldest = &candidate;
        }
    }
    if (oldest == nullptr) {
        return false;
    }
    slot = static_cast<int>(oldest - slots_.data());
    slot_of_.erase(oldest->patch);
    return true;
}

int TileCache::make(const DetailSource& source, std::span<const PatchId> patches, int most,
                    bool spare_used, DetailFrame& frame) {
    const std::size_t count = std::min(patches.size(), static_cast<std::size_t>(most));
    // Made first: should that throw, the cache has not changed.
    std::vector<Tile> tiles = make_tiles(source, patches.first(count));
    int made = 0;
    for (Tile& tile : tiles) {
        int slot = 0;
        if (!find_slot(spare_used, slot)) {
            break;
        }
        slots_[static_cast<std::size_t>(slot)] = {.patch = tile.patch,
                                                  .levels = tile.levels,
                                                  .last_used = frame_,
                                                  .held = spare_used ? 0 : holding_};
        slot_of_.emplace(tile.patch, slot);
        frame.made.push_back({.slot = slot, .tile = std::move(tile)});
        ++made;
    }
    return made;
}

DetailFrame TileCache::frame(const DetailSource* source, const DetailView& view) {
    ++frame_;
    if (bounds_.size() > most_bounds) {
        bounds_.clear();
    }
    DetailFrame result;
    const int finest = source != nullptr ? detail_finest_level(view.map.dx) : 0;

    // 1. The finest floor that is complete.
    int drawn_level = finest;
    Floor drawn = look(source, view, drawn_level, 1.0);
    result.needed = drawn.tiles;
    while (!drawn.missing.empty()) {
        ++drawn_level;
        if (drawn_level < 0 && lacks_a_tile(*source, view, drawn_level)) {
            continue;
        }
        drawn = look(source, view, drawn_level, 1.0);
    }

    // 2. The floors below it.
    int left = tiles_per_frame_;
    ++holding_;
    std::size_t held = hold(drawn);
    while (drawn_level > finest) {
        Floor next = look(source, view, drawn_level - 1, 1.0);
        held += hold(next);
        if (held + next.missing.size() > slots_.size()) {
            break;
        }
        const int made = make(*source, next.missing, left, false, result);
        left -= made;
        if (static_cast<std::size_t>(made) < next.missing.size()) {
            break;
        }
        drawn = std::move(next);
        --drawn_level;
        ++holding_;
        held = hold(drawn);
    }

    // 3. The tiles just outside the view.
    if (left > 0 && drawn_level < 0) {
        const Floor around = look(source, view, drawn_level, margin_widening);
        hold(around);
        make(*source, around.missing, left, true, result);
    }

    result.floor_level = drawn_level;
    result.patches.reserve(drawn.patches.size());
    for (const PatchId patch : drawn.patches) {
        if (patch.level >= 0) {
            result.patches.push_back({.patch = patch, .slot = -1});
            continue;
        }
        const int slot = slot_of_.at(patch);
        const HeightRange levels =
            times(slots_[static_cast<std::size_t>(slot)].levels, view.exaggeration);
        if (patch_in_view(patch, view.map, levels, view.view_projection, view.anchor)) {
            result.patches.push_back({.patch = patch, .slot = slot});
        }
    }
    return result;
}

}  // namespace lm
