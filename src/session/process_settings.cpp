#include "session/process_settings.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <variant>

#include "io/config.hpp"
#include "io/settings_help.hpp"

namespace lm {

namespace {

constexpr double zero_below = 1.5;  // places of a logarithmic slider
constexpr double lowest_at = 3.0;
constexpr double last_place = 100.0;

double& soft_rate(Config& c) { return c.floors.soft_rate_per_yr; }
double& hard_rate(Config& c) { return c.floors.hard_rate_per_yr; }

constexpr double m2_per_km2 = 1e6;

constexpr std::array table = {
    ProcessSetting{"erosion", "k", "Rivers", "/yr", 1.0, 1.0,
                   [](Config& c) -> double& { return c.erosion.k; },
                   SliderRange{1e-6, 1e-4, true}},
    ProcessSetting{"erosion", "k_sediment", "Rivers", "/yr", 1.0, 1.0,
                   [](Config& c) -> double& { return c.erosion.k_sediment; }, {}},
    ProcessSetting{"erosion", "m", "Rivers", "", 1.0, 1.0,
                   [](Config& c) -> double& { return c.erosion.m; }, {}},
    ProcessSetting{"erosion", "n", "Rivers", "", 1.0, 1.0,
                   [](Config& c) -> double& { return c.erosion.n; }, {}},
    ProcessSetting{"erosion", "g", "Rivers", "", 1.0, 1.0,
                   [](Config& c) -> double& { return c.erosion.g; }, {}},
    ProcessSetting{"erosion", "g_sediment", "Rivers", "", 1.0, 1.0,
                   [](Config& c) -> double& { return c.erosion.g_sediment; }, {}},
    ProcessSetting{"erosion", "gravel_scale_m", "Rivers", "m", 1.0, 1.0,
                   [](Config& c) -> double& { return c.erosion.gravel_scale_m; }, {}},
    ProcessSetting{"erosion", "channel_area_m2", "Rivers", "km\u00b2", m2_per_km2, 1.0,
                   [](Config& c) -> double& { return c.erosion.channel_area_m2; }, {}},

    ProcessSetting{"valley_floors", "soft_rate_per_yr", "Valley floors", "/yr", 1.0, 1.0,
                   soft_rate, SliderRange{1e-11, 1e-9, true}},
    ProcessSetting{"valley_floors", "hard_rate_per_yr", "Valley floors", "/yr", 1.0, 1.0,
                   hard_rate, {}},
    ProcessSetting{"valley_floors", "belt_depths", "Valley floors", "", 1.0, 1.0,
                   [](Config& c) -> double& { return c.floors.belt_depths; }, {}},

    ProcessSetting{"hillslope", "diffusivity_m2_per_yr", "Hillsides", "m\u00b2/yr", 1.0, 1.0,
                   [](Config& c) -> double& { return c.hillslope.diffusivity_m2_per_yr; },
                   SliderRange{0.001, 10.0, true}},

    ProcessSetting{"landslides", "sediment_slope", "Landslides", "", 1.0, 1.0,
                   [](Config& c) -> double& { return c.landslides.sediment_slope; },
                   SliderRange{0.1, 10.0, true}},
    ProcessSetting{"landslides", "soft_rock_slope", "Landslides", "", 1.0, 1.0,
                   [](Config& c) -> double& { return c.landslides.soft_rock_slope; }, {}},
    ProcessSetting{"landslides", "hard_rock_slope", "Landslides", "", 1.0, 1.0,
                   [](Config& c) -> double& { return c.landslides.hard_rock_slope; }, {}},

    ProcessSetting{"delta", "kept_share", "Deltas", "%", 1.0, 100.0,
                   [](Config& c) -> double& { return c.delta.kept_share; },
                   SliderRange{0.0, 100.0, false}},
    ProcessSetting{"delta", "topset_slope", "Deltas", "", 1.0, 1.0,
                   [](Config& c) -> double& { return c.delta.topset_slope; }, {}},
    ProcessSetting{"delta", "foreset_slope", "Deltas", "", 1.0, 1.0,
                   [](Config& c) -> double& { return c.delta.foreset_slope; }, {}},
    ProcessSetting{"delta", "roughness", "Deltas", "", 1.0, 1.0,
                   [](Config& c) -> double& { return c.delta.roughness; }, {}},
    ProcessSetting{"delta", "lake_topset_slope", "Deltas", "", 1.0, 1.0,
                   [](Config& c) -> double& { return c.delta.lake_topset_slope; }, {}},
};

// config by value: the accessor needs one that can be written.
double config_value(const ProcessSetting& setting, Config config) {
    return setting.value(config);
}

double shown_from(const ProcessSetting& setting, double value) {
    return value * setting.per / setting.times;
}

void set_value(const ProcessSetting& setting, Config& config, double value,
               const Config& defaults) {
    setting.value(config) = value;
    if (setting.value != soft_rate && setting.value != hard_rate) {
        return;
    }
    double& other = setting.value == soft_rate ? config.floors.hard_rate_per_yr
                                               : config.floors.soft_rate_per_yr;
    if (value == 0.0) {
        other = 0.0;
    } else if (other == 0.0) {
        other = setting.value == soft_rate ? defaults.floors.hard_rate_per_yr
                                           : defaults.floors.soft_rate_per_yr;
    }
}

// The number that is written with two digits, such as 1.5e-05, and not one beside it.
double as_two_digits(double value) {
    char text[32];
    std::snprintf(text, sizeof text, "%.1e", value);
    return std::strtod(text, nullptr);
}

RealRange shown_range(const ProcessSetting& setting) {
    const SettingHelp* help = find_setting_help(setting.section, setting.key);
    const RealRange* range = help == nullptr ? nullptr : std::get_if<RealRange>(&help->allowed);
    if (range == nullptr) {
        throw std::logic_error("no range in the help table for " + std::string(setting.key));
    }
    RealRange shown = *range;
    shown.lo = shown_from(setting, range->lo);
    if (range->hi) {
        shown.hi = shown_from(setting, *range->hi);
    }
    return shown;
}

}  // namespace

std::span<const ProcessSetting> process_settings() {
    return table;
}

const ProcessSetting* find_process_setting(std::string_view section, std::string_view key) {
    const auto at = std::ranges::find_if(table, [&](const ProcessSetting& setting) {
        return setting.section == section && setting.key == key;
    });
    return at == table.end() ? nullptr : &*at;
}

double shown_value(const ProcessSetting& setting, const Config& config) {
    return shown_from(setting, config_value(setting, config));
}

void set_shown_value(const ProcessSetting& setting, Config& config, double shown,
                     const Config& defaults) {
    set_value(setting, config, shown * setting.times / setting.per, defaults);
}

void set_to_default(const ProcessSetting& setting, Config& config, const Config& defaults) {
    set_value(setting, config, config_value(setting, defaults), defaults);
}

bool is_changed(const ProcessSetting& setting, const Config& config, const Config& defaults) {
    return config_value(setting, config) != config_value(setting, defaults);
}

Config with_processes(const Config& base, const Config& from) {
    Config config = base;
    config.erosion = from.erosion;
    config.floors = from.floors;
    config.hillslope = from.hillslope;
    config.landslides = from.landslides;
    config.delta = from.delta;
    return config;
}

double slider_place(const SliderRange& range, double shown) {
    if (!range.logarithmic) {
        return std::clamp(last_place * (shown - range.lo) / (range.hi - range.lo), 0.0,
                          last_place);
    }
    if (!(shown > 0.0)) {
        return 0.0;
    }
    const double part = std::log(shown / range.lo) / std::log(range.hi / range.lo);
    return std::clamp(lowest_at + (last_place - lowest_at) * part, lowest_at, last_place);
}

double slider_value(const SliderRange& range, double place) {
    if (!range.logarithmic) {
        return std::round(range.lo + (range.hi - range.lo) * place / last_place);
    }
    if (place < zero_below) {
        return 0.0;
    }
    const double part = (std::max(place, lowest_at) - lowest_at) / (last_place - lowest_at);
    return as_two_digits(range.lo * std::pow(range.hi / range.lo, part));
}

std::string allowed_values(const ProcessSetting& setting) {
    return describe(shown_range(setting));
}

std::optional<std::string> refusal(const ProcessSetting& setting, const Config& config) {
    const RealRange range = shown_range(setting);
    const double shown = shown_value(setting, config);
    const bool high_enough = range.above_lo ? shown > range.lo : shown >= range.lo;
    if (!high_enough || (range.hi && shown > *range.hi)) {
        return "must be " + describe(range);
    }
    try {
        check_config(config);
    } catch (const ConfigError& error) {
        return error.message();
    }
    return std::nullopt;
}

}  // namespace lm
