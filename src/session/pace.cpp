#include "session/pace.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <stdexcept>
#include <system_error>

namespace lm {

namespace {

constexpr std::chrono::seconds kept{3};
constexpr double least_span_s = 1.0;
constexpr double short_of = 0.9;

}  // namespace

double faster_pace(double pace_yr_per_s) {
    const auto at = std::ranges::find(paces_yr_per_s, pace_yr_per_s);
    return at == paces_yr_per_s.end() || at + 1 == paces_yr_per_s.end() ? pace_yr_per_s
                                                                        : *(at + 1);
}

double slower_pace(double pace_yr_per_s) {
    const auto at = std::ranges::find(paces_yr_per_s, pace_yr_per_s);
    return at == paces_yr_per_s.end() || at == paces_yr_per_s.begin() ? pace_yr_per_s
                                                                      : *(at - 1);
}

double steps_per_second(double pace_yr_per_s, double step_yr) {
    if (!(std::isfinite(step_yr) && step_yr > 0.0)) {
        throw std::invalid_argument("a step's length must be a finite number above 0");
    }
    return pace_yr_per_s / step_yr;
}

std::string years_text(double years) {
    char shown[32];
    std::snprintf(shown, sizeof shown, "%.10g", years);
    std::string text = shown;
    if (text.find_first_not_of("0123456789.-") != std::string::npos) {
        return text;  // with an exponent, or not a number
    }
    const std::size_t first = text.starts_with('-') ? 1 : 0;
    for (std::size_t at = std::min(text.find('.'), text.size()); at > first + 3;) {
        at -= 3;
        text.insert(at, ",");
    }
    return text;
}

std::optional<double> typed_years(std::string text) {
    std::erase(text, ' ');
    if (text.find(',') != std::string::npos) {
        const std::size_t first = text.starts_with('-') ? 1 : 0;
        const std::size_t whole =
            std::min(text.find_first_not_of("0123456789,", first), text.size());
        bool in_threes = text[first] != '0' && text[first] != ',';
        for (std::size_t at = first; at < text.size(); ++at) {
            const bool place = at < whole && (whole - at) % 4 == 0;
            in_threes = in_threes && (text[at] == ',') == place;
        }
        if (!in_threes) {
            return std::nullopt;
        }
        std::erase(text, ',');
    }
    double years = 0.0;
    const char* end = text.data() + text.size();
    const auto [rest, error] = std::from_chars(text.data(), end, years);
    return error == std::errc() && rest == end ? std::optional(years) : std::nullopt;
}

std::string pace_text(double pace_yr_per_s) {
    return pace_yr_per_s == 0.0 ? "as fast as it can" : years_text(pace_yr_per_s) + " yr a second";
}

double two_digits(double value) {
    if (!std::isfinite(value) || value == 0.0) {
        return value;
    }
    const double unit = std::pow(10.0, std::floor(std::log10(std::abs(value))) - 1.0);
    return std::round(value / unit) * unit;
}

void PaceMeter::add(Time shown, double world_yr) {
    pictures_.push_back({shown, world_yr});
    while (pictures_.size() > 2 && shown - pictures_[1].at >= kept) {
        pictures_.pop_front();
    }
}

std::optional<double> PaceMeter::yr_per_s() const {
    if (pictures_.empty()) {
        return std::nullopt;
    }
    const Shown& oldest = pictures_.front();
    const Shown& newest = pictures_.back();
    const double span_s = std::chrono::duration<double>(newest.at - oldest.at).count();
    if (span_s < least_span_s) {
        return std::nullopt;
    }
    return (newest.world_yr - oldest.world_yr) / span_s;
}

bool falls_short(double pace_yr_per_s, double reached_yr_per_s) {
    return pace_yr_per_s != 0.0 && reached_yr_per_s < short_of * pace_yr_per_s;
}

}  // namespace lm
