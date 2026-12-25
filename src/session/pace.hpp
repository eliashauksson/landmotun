#pragma once

// How fast a run plays, as the app's bar offers and shows it: in simulated years a second
// of the clock on the wall. The engine knows only "at most so many steps a second"
// (SimThread::set_max_steps_per_second), so a pace is turned into that.

#include <array>
#include <chrono>
#include <deque>
#include <optional>
#include <string>

namespace lm {

// The paces the bar offers, in simulated years a second. 0 is "as fast as it can" and the
// fastest.
inline constexpr std::array<double, 5> paces_yr_per_s{1000.0, 2000.0, 5000.0, 10000.0, 0.0};
inline constexpr double start_pace_yr_per_s = 5000.0;
inline constexpr std::array<double, 4> step_sizes_yr{500.0, 1000.0, 2000.0, 5000.0};
inline constexpr double usual_step_yr = 1000.0;  // the config's default

// The next pace in the list; at the list's end, or for a pace not in it, the same.
double faster_pace(double pace_yr_per_s);
double slower_pace(double pace_yr_per_s);

// For SimThread::set_max_steps_per_second; 0 (no limit) for pace 0. Throws
// std::invalid_argument unless step_yr is finite and above 0.
double steps_per_second(double pace_yr_per_s, double step_yr);

std::string years_text(double years);         // 1234567.5 -> "1,234,567.5"
// What was typed as years. Spaces don't count, and commas only stand where years_text puts
// them, so "0,5" is not read as 5. Nothing if it is not a number.
std::optional<double> typed_years(std::string text);
std::string pace_text(double pace_yr_per_s);  // "5,000 yr a second", "as fast as it can"
double two_digits(double value);              // 3412 -> 3400

// How fast the pictures on screen really get older.
class PaceMeter {
public:
    using Time = std::chrono::steady_clock::time_point;

    void clear() { pictures_.clear(); }
    // A picture of a run, shown now. Those of the last 3 s are kept, and always two, so
    // that a slow pace has a figure as well.
    void add(Time shown, double world_yr);
    // From the oldest picture kept to the newest; nothing until they are 1 s apart.
    std::optional<double> yr_per_s() const;

private:
    struct Shown {
        Time at;
        double world_yr;
    };
    std::deque<Shown> pictures_;
};

// Whether reached is less than 0.9 of a pace that is not 0.
bool falls_short(double pace_yr_per_s, double reached_yr_per_s);

}  // namespace lm
