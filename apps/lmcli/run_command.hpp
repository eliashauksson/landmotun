#pragma once

#include <filesystem>
#include <optional>

namespace lmcli {

// `lmcli run`: steps a world `years` on and saves it, with the water of the
// saved ground if save_routing. Returns the exit code; throws for bad input.
int cmd_run(const std::filesystem::path& config_path,
            const std::optional<std::filesystem::path>& from, double years,
            const std::filesystem::path& save_path, bool save_routing);

}  // namespace lmcli
