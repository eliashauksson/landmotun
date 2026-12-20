#pragma once

// `lmcli tile` and `lmcli detail`: the ground finer than a cell (detail/ground.hpp).

#include <filesystem>
#include <optional>

#include "core/terrain_lod.hpp"
#include "core/view2d.hpp"

namespace lmcli {

// Both take the world as `run` does (start_world). They return the exit code and throw
// for bad input.

// Writes a tile's ground as a heights file (io/heights.hpp) of 33 x 33 values.
int cmd_tile(const std::filesystem::path& config_path,
             const std::optional<std::filesystem::path>& from, lm::PatchId patch,
             const std::filesystem::path& out_path);

// Writes pictures of a level's ground from the centre of one cell to that of another, with
// water at its level, and prints how far the ground of the dry cells is off their heights, as
// its mean and at their centres, how many of the cells SHORES holds and how far that moves their
// means (over the level's points), how many shore cells are drawn as mounds, how far the beds of
// wet cells beside land are off their cells' heights, the river channels' figures, and how long
// the tiles took.
int cmd_detail(const std::filesystem::path& config_path,
               const std::optional<std::filesystem::path>& from, int level, lm::CellIndex first,
               lm::CellIndex last, const std::filesystem::path& out_dir);

}  // namespace lmcli
