#include "session/number_settings.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "core/number_text.hpp"
#include "io/config.hpp"
#include "io/settings_help.hpp"

namespace lm {

namespace {

constexpr double zero_below = 1.5;  // places of a logarithmic slider from zero
constexpr double lowest_at = 3.0;
constexpr double last_place = 100.0;

// config by value: the accessor needs one that can be written.
double config_value(const NumberSetting& setting, Config config) {
    return setting.value(config);
}

double shown_from(const NumberSetting& setting, double value) {
    return value * setting.per / setting.times;
}

RealRange shown_range(const NumberSetting& setting) {
    RealRange shown = allowed_range<RealRange>(setting.section, setting.key);
    shown.lo = shown_from(setting, shown.lo);
    if (shown.hi) {
        shown.hi = shown_from(setting, *shown.hi);
    }
    return shown;
}

}  // namespace

double shown_value(const NumberSetting& setting, const Config& config) {
    return shown_from(setting, config_value(setting, config));
}

void set_shown_value(const NumberSetting& setting, Config& config, double shown) {
    setting.value(config) = shown * setting.times / setting.per;
}

bool is_changed(const NumberSetting& setting, const Config& config, const Config& defaults) {
    return config_value(setting, config) != config_value(setting, defaults);
}

double slider_place(const SliderRange& range, double shown) {
    if (!range.logarithmic) {
        return std::clamp(last_place * (shown - range.lo) / (range.hi - range.lo), 0.0,
                          last_place);
    }
    if (!(shown > 0.0)) {
        return 0.0;
    }
    const double first = range.from_zero ? lowest_at : 0.0;
    const double part = std::log(shown / range.lo) / std::log(range.hi / range.lo);
    return std::clamp(first + (last_place - first) * part, first, last_place);
}

double slider_value(const SliderRange& range, double place) {
    if (!range.logarithmic) {
        return range.lo + (range.hi - range.lo) * std::round(place) / last_place;
    }
    if (range.from_zero && place < zero_below) {
        return 0.0;
    }
    const double first = range.from_zero ? lowest_at : 0.0;
    const double part = (std::max(place, first) - first) / (last_place - first);
    return two_digits(range.lo * std::pow(range.hi / range.lo, part));
}

std::string unit_text(const NumberSetting& setting, double shown) {
    if (shown == 0.0 && !setting.at_zero.empty()) {
        return std::string(setting.at_zero);
    }
    if (!setting.angle) {
        return std::string(setting.unit);
    }
    const double degrees = std::atan(shown) * 180.0 / std::numbers::pi;
    return std::to_string(std::lround(degrees)) + "\u00b0";
}

std::string allowed_values(const NumberSetting& setting) {
    return describe(shown_range(setting));
}

std::optional<std::string> refusal(const NumberSetting& setting, const Config& config) {
    const RealRange range = shown_range(setting);
    const double shown = shown_value(setting, config);
    const bool high_enough = range.above_lo ? shown > range.lo : shown >= range.lo;
    if (!high_enough || (range.hi && shown > *range.hi)) {
        return "must be " + describe(range);
    }
    if (const auto problem = config_problem(config)) {
        return with_names(*problem);
    }
    return std::nullopt;
}

}  // namespace lm
