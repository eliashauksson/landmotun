#pragma once

#include <filesystem>
#include <optional>
#include <vector>

#include "sim/commands.hpp"

namespace lmcli {

// `lmcli run`: steps a world `years` on, applying `changes` as they fall due
// (sim/commands.hpp), and saves it, with the water of the saved ground if
// save_routing. Saves nothing if a change is left over. Returns the exit code;
// throws for bad input.
int cmd_run(const std::filesystem::path& config_path,
            const std::optional<std::filesystem::path>& from, double years,
            const std::filesystem::path& save_path, const std::vector<lm::Command>& changes,
            bool save_routing);

}  // namespace lmcli
