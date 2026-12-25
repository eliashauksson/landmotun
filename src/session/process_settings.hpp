#pragma once

// The 20 values of the five processes ([erosion], [valley_floors], [hillslope],
// [landslides], [delta]) as the app's panel "Processes" shows and changes them: the unit on
// screen, the slider of each group's main value, and what a value may be. Their names are in
// the help table (io/settings_help.hpp).

#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "core/config.hpp"

namespace lm {

struct SliderRange {
    double lo;  // in shown units
    double hi;
    bool logarithmic;
};

struct ProcessSetting {
    std::string_view section;  // as in settings_help
    std::string_view key;
    std::string_view group;  // "Rivers", "Valley floors", ...
    std::string_view unit;   // on screen; empty if it has none
    double& (*value)(Config&);
    std::optional<SliderRange> slider = {};  // only the main value of a group has one
    double times = 1.0;                      // config value = shown * times / per
    double per = 1.0;
    bool angle = false;             // a slope, whose angle stands in place of the unit
    std::string_view at_zero = {};  // what stands there at 0
};

// All 20, group by group, the main value of a group first.
std::span<const ProcessSetting> process_settings();

// The entry for a section and key, or nullptr.
const ProcessSetting* find_process_setting(std::string_view section, std::string_view key);

double shown_value(const ProcessSetting& setting, const Config& config);

// Sets the value. The two rates of the valley floors are both 0 or both above 0: with one set
// to 0 the other becomes 0, and with one set from 0 the other becomes the default's.
void set_shown_value(const ProcessSetting& setting, Config& config, double shown,
                     const Config& defaults);
// The same with the default's own value.
void set_to_default(const ProcessSetting& setting, Config& config, const Config& defaults);

bool is_changed(const ProcessSetting& setting, const Config& config, const Config& defaults);

// base with the five tables of from.
Config with_processes(const Config& base, const Config& from);

// A slider's place, 0 to 100, and the value there. Logarithmic: 0 is the value 0, and 3 to 100
// is lo to hi, so that 0 has a place of its own.
// A value outside the range stands at the nearer end.
double slider_place(const SliderRange& range, double shown);
// Logarithmic: two digits, 0 below 1.5 and lo from there to 3. Linear: whole numbers.
double slider_value(const SliderRange& range, double place);

// What stands after a shown value: the unit, or "31\u00b0", or "off".
std::string unit_text(const ProcessSetting& setting, double shown);

// The values it may have, in words and in shown units: "0 to 100".
std::string allowed_values(const ProcessSetting& setting);

// Why the setting's value in config cannot be taken, or nothing. Outside the range of its help
// entry: "must be 0 to 100", in shown units. Inside it: what check_config says of the whole
// config, as for two values that don't go together.
std::optional<std::string> refusal(const ProcessSetting& setting, const Config& config);

}  // namespace lm
