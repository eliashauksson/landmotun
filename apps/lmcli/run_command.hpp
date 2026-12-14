#pragma once

#include <filesystem>
#include <optional>
#include <vector>

#include "core/config.hpp"
#include "sim/commands.hpp"
#include "sim/world.hpp"

namespace lmcli {

// The world of the snapshot `from`, which must fit the config's [map], or without one a
// new world of the config. Prints what the snapshot lacks, or disagrees about with the
// config; that its forcing came from the config is only said in the result.
lm::LoadedWorld start_world(const std::optional<std::filesystem::path>& from,
                            const lm::Config& config);

// `lmcli run`: steps a world `years` on, applying `changes` as they fall due
// (sim/commands.hpp), and saves it, with the water of the saved ground if
// save_routing. Saves nothing if a change is left over. Returns the exit code;
// throws for bad input.
int cmd_run(const std::filesystem::path& config_path,
            const std::optional<std::filesystem::path>& from, double years,
            const std::filesystem::path& save_path, const std::vector<lm::Command>& changes,
            bool save_routing);

}  // namespace lmcli
