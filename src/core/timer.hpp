#pragma once

// Wall-clock timing of a stretch of code, for reporting how long each stage of
// a run takes. Times are for people to read: no result may depend on them.

#include <chrono>
#include <string>
#include <utility>
#include <vector>

namespace lm {

struct Timing {
    std::string name;
    double seconds = 0.0;
};

// Wall-clock seconds since start, by a clock that never goes backwards.
inline double seconds_since(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

// Appends one Timing to timings when it goes out of scope: the time since it
// was made, by a clock that never goes backwards. timings must outlive it.
// Where timers are nested, the inner one's entry comes first.
class ScopedTimer {
public:
    ScopedTimer(std::string name, std::vector<Timing>& timings)
        : name_(std::move(name)), timings_(timings), start_(std::chrono::steady_clock::now()) {}

    ~ScopedTimer() {
        const double elapsed = seconds_since(start_);
        try {
            timings_.push_back({std::move(name_), elapsed});
        } catch (...) {
            // Out of memory: the time is lost, but a destructor must not throw.
        }
    }

    ScopedTimer(const ScopedTimer&) = delete;
    ScopedTimer& operator=(const ScopedTimer&) = delete;

private:
    std::string name_;
    std::vector<Timing>& timings_;
    std::chrono::steady_clock::time_point start_;
};

}  // namespace lm
