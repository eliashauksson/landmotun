#pragma once

// What `route` and `run` share: the water of a snapshot and the stage times.

#include <vector>

#include "core/timer.hpp"
#include "io/snapshot.hpp"
#include "sim/depressions.hpp"
#include "sim/drainage.hpp"
#include "sim/flow.hpp"

namespace lmcli {

// The largest relative residual of a water ledger that is accepted.
inline constexpr double water_tolerance = 1e-12;

bool water_balances(const lm::Drainage& drainage);

// The drainage and lake depth of a snapshot's ground and, with `routing`, what
// tools/python/check_routing.py also compares.
void add_water_fields(lm::Snapshot& snapshot, const lm::DepressionFill& fill,
                      const lm::FlowRouting& flow, const lm::Drainage& drainage, bool routing);

// One indented line per stage, in seconds. Leaves std::cout fixed.
void print_timings(const std::vector<lm::Timing>& timings);

}  // namespace lmcli
