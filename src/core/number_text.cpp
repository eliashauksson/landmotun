#include "core/number_text.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <system_error>

namespace lm {

std::string number_text(double value) {
    char shown[32];
    std::snprintf(shown, sizeof shown, "%.10g", value + 0.0);  // + 0.0: no "-0"
    std::string text = shown;
    // C writes at least two digits of an exponent: 1.5e-05.
    if (const std::size_t e = text.find('e'); e != std::string::npos && text[e + 2] == '0') {
        text.erase(e + 2, 1);
    }
    return text;
}

std::string grouped_text(double value) {
    std::string text = number_text(value);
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

std::optional<double> typed_number(std::string text) {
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
    double number = 0.0;
    const char* end = text.data() + text.size();
    const auto [rest, error] = std::from_chars(text.data(), end, number);
    return error == std::errc() && rest == end ? std::optional(number) : std::nullopt;
}

std::optional<std::uint64_t> typed_whole(std::string_view text, std::uint64_t least,
                                         std::uint64_t most) {
    std::uint64_t value = 0;
    const char* const end = text.data() + text.size();
    const auto [stopped, error] = std::from_chars(text.data(), end, value);
    if (error != std::errc{} || stopped != end || value < least || value > most) {
        return std::nullopt;
    }
    return value;
}

// By way of its digits, since arithmetic often ends one step beside the number meant.
double two_digits(double value) {
    char text[32];
    std::snprintf(text, sizeof text, "%.1e", value);
    return std::strtod(text, nullptr);
}

double two_digits_within(double value, double low, double high) {
    if (value <= low) {
        return low;
    }
    return value >= high ? high : std::clamp(two_digits(value), low, high);
}

}  // namespace lm
