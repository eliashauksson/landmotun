#pragma once

// Internal to lm_sim: the walk of FLUX (sim/erosion.hpp), which the rivers' erosion
// and PASSING DOWN (sim/channels.hpp) share.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

#include "sim/flow.hpp"
#include "sim/lakes.hpp"

namespace lm::detail {

// FLUX into q_in (one value per cell), with the capture of the lakes.
//   source(c)        what cell c adds to the flux that arrives there, m
//   room(g)          what group g can still take of the flux that its lake cells
//                    bring to its exit, m
//   took(g, taken)   is called with what it took; it writes that down in lakes
//   each(out, sum)   is called for every amount that is passed on, with that amount
//                    and the sum it was added to after rounding: a cell's out and
//                    its receiver's q_in, a lake's out and its pending, and the rest
//                    of a lake and q_in of its exit
template <class Source, class Room, class Took, class Each>
void walk_flux(const FlowRouting& routing, LakeGroups& lakes, std::span<double> q_in,
               Source source, Room room, Took took, Each each) {
    std::fill(q_in.begin(), q_in.end(), 0.0);
    const bool lakey = !lakes.empty();
    if (lakey) {
        std::fill(lakes.pending.begin(), lakes.pending.end(), 0.0);
    }
    const auto receiver = routing.receiver.values();
    for (auto it = routing.stack.rbegin(); it != routing.stack.rend(); ++it) {
        const std::uint32_t c = *it;
        const std::uint32_t r = receiver[c];
        if (lakey && lakes.is_exit(c)) {
            // All donors of c are done: its lake donors' flux is captured.
            const std::size_t g = lakes.group_of_exit(c);
            const double pending = lakes.pending[g];
            const double taken = std::min(std::max(pending, 0.0), room(g));
            took(g, taken);
            const double rest = pending - taken;
            q_in[c] += rest;
            each(rest, q_in[c]);
        }
        if (r == c) {
            continue;
        }
        const double out = q_in[c] + source(c);
        if (lakey && lakes.is_lake(c) && !lakes.is_lake(r)) {
            double& pending = lakes.pending[static_cast<std::size_t>(lakes.slot[c])];
            pending += out;
            each(out, pending);
        } else {
            q_in[r] += out;
            each(out, q_in[r]);
        }
    }
}

}  // namespace lm::detail
