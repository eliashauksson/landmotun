#pragma once

// Numbers as the app shows them and takes them.

#include <optional>
#include <string>

namespace lm {

std::string number_text(double value);   // 10 digits at most: "0.05", "1.5e-5"
std::string grouped_text(double value);  // the same with commas: "1,234,567.5"

// What was typed as a number. Spaces don't count, and commas only stand between groups of
// three digits, so "0,5" is not read as 5. Nothing if it is not a number.
std::optional<double> typed_number(std::string text);

// The number that is written with two digits: 3412 -> 3400, 1.4999e-5 -> 1.5e-5. An exact tie
// goes to the even digit.
double two_digits(double value);
// The same between two ends, which are kept with all their digits.
double two_digits_within(double value, double low, double high);

}  // namespace lm
