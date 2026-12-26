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

// Sets the value. The two rates of the valley floors are both 0 or both above 0: with one set
// to 0 the other becomes 0, and with one set from 0 the other becomes the default's.
void set_shown_value(const NumberSetting& setting, Config& config, double shown,
                     const Config& defaults);
// The same with the default's own value.
void set_to_default(const NumberSetting& setting, Config& config, const Config& defaults);

// base with the five tables of from.
Config with_processes(const Config& base, const Config& from);

}  // namespace lm
