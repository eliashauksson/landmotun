#pragma once

// A config value that is a number, as the app shows and changes it: the unit on screen, its
// slider, and what it may be. The panel "Processes" (session/process_settings.hpp) and the New
// map page (session/new_map_settings.hpp) have a table of them. Their names are in the help
// table (io/settings_help.hpp).

#include <optional>
#include <string>
#include <string_view>

#include "core/config.hpp"

namespace lm {

struct SliderRange {
    double lo;  // in shown units
    double hi;
    bool logarithmic;
    bool from_zero = true;  // logarithmic: 0 has a place of its own, below lo
};

struct NumberSetting {
    std::string_view section;  // as in settings_help
    std::string_view key;
    std::string_view group;  // "Rivers", "Valley floors", ...
    std::string_view unit;   // on screen; empty if it has none
    double& (*value)(Config&);
    std::optional<SliderRange> slider = {};
    double times = 1.0;  // config value = shown * times / per
    double per = 1.0;
    bool angle = false;             // a slope, whose angle stands in place of the unit
    std::string_view at_zero = {};  // what stands there at 0
};

double shown_value(const NumberSetting& setting, const Config& config);

// Sets the value. The two rates of the valley floors are both 0 or both above 0: with one set
// to 0 the other becomes 0, and with one set from 0 the other becomes the default's.
void set_shown_value(const NumberSetting& setting, Config& config, double shown,
                     const Config& defaults);
// The same with the default's own value.
void set_to_default(const NumberSetting& setting, Config& config, const Config& defaults);

bool is_changed(const NumberSetting& setting, const Config& config, const Config& defaults);

// A slider's place, 0 to 100, and the value there. Logarithmic from zero: 0 is the value 0, and
// 3 to 100 is lo to hi, so that 0 has a place of its own; else 0 to 100 is lo to hi.
// A value outside the range stands at the nearer end.
double slider_place(const SliderRange& range, double shown);
// Logarithmic: two digits, and from zero 0 below 1.5 and lo from there to 3. Linear: steps of
// 1/100 of the range.
double slider_value(const SliderRange& range, double place);

// What stands after a shown value: the unit, or "31\u00b0", or "off".
std::string unit_text(const NumberSetting& setting, double shown);

// The values it may have, in words and in shown units: "0 to 100".
std::string allowed_values(const NumberSetting& setting);

// Why the setting's value in config cannot be taken, or nothing. Outside the range of its help
// entry: "must be 0 to 100", in shown units. Inside it: what check_config says of the whole
// config, as for two values that don't go together.
std::optional<std::string> refusal(const NumberSetting& setting, const Config& config);

}  // namespace lm
