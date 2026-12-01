#pragma once

// The command queue (D12): changes to a running world, each with the time at
// which it should act. They are applied between steps, never during one.
//
// WHEN A COMMAND ACTS. Before a step of length dt_s that starts at time t, a
// command with time c is due if
//     c - t < 0.5 * dt_s
// in IEEE double arithmetic. While steps keep one length, a command therefore
// acts from the step boundary nearest to its time, and one exactly half way
// between two boundaries acts from the later one. The rule allows for the
// rounding in a time built up by adding steps: a command meant for a boundary
// acts there even if the time has drifted a little either way. (A command
// meant to be exactly half way has no such margin.) A command whose time has
// already passed is due at once.
//
// ORDER. Due commands are applied in order of their times; commands with equal
// times in the order they were queued. So the one applied last wins.
//
// SAVING. The queue is not part of a world and is not saved in snapshots: it
// belongs to whoever drives the run. A snapshot holds the forcing as it was
// after the last step, so a command that is due only before the next step is
// still pending then. To continue a run from a snapshot, queue the commands
// that were still pending again.

#include <cstddef>
#include <deque>

#include "sim/world.hpp"

namespace lm {

enum class CommandKind {
    set_uplift_rate,  // Forcing::uplift_m_per_yr, m/yr
    set_rain,         // Forcing::rain_m_per_yr, m/yr
};

struct Command {
    double time_s = 0.0;  // simulation time at which to act, seconds
    CommandKind kind = CommandKind::set_uplift_rate;
    double value = 0.0;  // the new rate, in the unit given at CommandKind
};

class CommandQueue {
public:
    // Queues a command. Throws std::invalid_argument, and queues nothing, for a
    // time that is not finite or a value that is negative or not finite.
    void push(const Command& command);

    // Applies to forcing, and removes, every command that is due before a step
    // of length dt_s starting at time_s. Returns how many there were.
    std::size_t apply_due(Forcing& forcing, double time_s, double dt_s);

    std::size_t pending() const { return commands_.size(); }

private:
    std::deque<Command> commands_;  // in the order they are to be applied
};

}  // namespace lm
