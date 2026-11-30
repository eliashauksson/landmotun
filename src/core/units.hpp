#pragma once

// Unit conversions. Quantities are SI inside the program, with time in seconds.

namespace lm {

// A Julian year, 365.25 days of 86400 s. This is what "per year" means in every
// rate; S20's Python check must use the same number.
inline constexpr double seconds_per_year = 31'557'600.0;

}  // namespace lm
