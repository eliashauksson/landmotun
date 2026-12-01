#include "sim/commands.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

namespace lm {

void CommandQueue::push(const Command& command) {
    if (!std::isfinite(command.time_s)) {
        throw std::invalid_argument("command: the time must be finite");
    }
    if (!(std::isfinite(command.value) && command.value >= 0.0)) {
        throw std::invalid_argument("command: the value must be finite and at least 0, got " +
                                    std::to_string(command.value));
    }
    // After every command with the same or an earlier time, so that equal times
    // keep the order they were queued in.
    const auto position = std::upper_bound(
        commands_.begin(), commands_.end(), command,
        [](const Command& a, const Command& b) { return a.time_s < b.time_s; });
    commands_.insert(position, command);
}

std::size_t CommandQueue::apply_due(Forcing& forcing, double time_s, double dt_s) {
    std::size_t applied = 0;
    while (!commands_.empty() && commands_.front().time_s - time_s < 0.5 * dt_s) {
        const Command& command = commands_.front();
        switch (command.kind) {
            case CommandKind::set_uplift_rate: forcing.uplift_m_per_yr = command.value; break;
            case CommandKind::set_rain: forcing.rain_m_per_yr = command.value; break;
        }
        commands_.pop_front();
        ++applied;
    }
    return applied;
}

}  // namespace lm
