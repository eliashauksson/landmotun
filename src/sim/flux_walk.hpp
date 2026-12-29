#pragma once

// Internal to lm_sim: the walk of FLUX (sim/erosion.hpp), which the rivers' erosion
// and PASSING DOWN (sim/channels.hpp) share.

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>

#include "core/parallel.hpp"
#include "sim/lakes.hpp"

namespace lm::detail {

// Sets to 0 what a FLUX adds to, before its first cell.
inline void start_flux(LakeGroups& lakes, std::span<double> q_in) {
    parallel_for(q_in.size(), cells_per_task, [&](std::size_t begin, std::size_t end) {
        std::ranges::fill(q_in.subspan(begin, end - begin), 0.0);
    });
    std::ranges::fill(lakes.pending, 0.0);
}

// What FLUX does at cell c, whose donors are done: gives its receiver, or its lake's
// group, the flux that c passes on, with the capture of the lakes. q_in has one value per
// cell. Cells of different trees may be done at the same time (PIECES OF THE STACK,
// sim/flow.hpp).
//   source(c)        what cell c adds to the flux that arrives there, m
//   room(g)          what group g can still take of the flux that its lake cells
//                    bring to its exit, m
//   took(g, taken)   is called with what it took; it writes that down in lakes
//   each(out, sum)   is called for every amount that is passed on, with that amount
//                    and the sum it was added to after rounding: a cell's out and
//                    its receiver's q_in, a lake's out and its pending, and the rest
//                    of a lake and q_in of its exit
template <class Source, class Room, class Took, class Each>
void pass_flux_on(std::span<const std::uint32_t> receiver, std::uint32_t c, LakeGroups& lakes,
                  std::span<double> q_in, Source source, Room room, Took took, Each each) {
    const bool lakey = !lakes.empty();
    const std::uint32_t r = receiver[c];
    if (lakey && lakes.is_exit(c)) {
        // All donors of c are done: its lake donors' flux is captured.
        const std::size_t g = lakes.group_of_exit(c);
        assert(lakes.exit[g] == c);
        const double pending = lakes.pending[g];
        const double taken = std::min(std::max(pending, 0.0), room(g));
        took(g, taken);
        const double rest = pending - taken;
        q_in[c] += rest;
        each(rest, q_in[c]);
    }
    if (r == c) {
        return;
    }
    const double out = q_in[c] + source(c);
    if (lakey && lakes.is_lake(c) && !lakes.is_lake(r)) {
        const auto g = static_cast<std::size_t>(lakes.slot[c]);
        assert(lakes.exit[g] == r);  // so only donors of r add to this group
        double& pending = lakes.pending[g];
        pending += out;
        each(out, pending);
    } else {
        q_in[r] += out;
        each(out, q_in[r]);
    }
}

}  // namespace lm::detail
