#pragma once

// The 20 values of the five processes ([erosion], [valley_floors], [hillslope],
// [landslides], [delta]) as the app's panel "Processes" shows and changes them.

#include <span>
#include <string_view>

#include "core/config.hpp"
#include "session/number_settings.hpp"

namespace lm {

// All 20, group by group, the main value of a group first; only that has a slider.
std::span<const NumberSetting> process_settings();

// The entry for a section and key, or nullptr.
const NumberSetting* find_process_setting(std::string_view section, std::string_view key);

// base with the five tables of from.
Config with_processes(const Config& base, const Config& from);

}  // namespace lm
