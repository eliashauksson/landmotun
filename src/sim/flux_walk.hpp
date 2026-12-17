#pragma once

// Internal to lm_sim: the walk of FLUX (sim/erosion.hpp), which the rivers' erosion
// and PASSING DOWN (sim/channels.hpp) share.

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/parallel.hpp"
#include "sim/flow.hpp"
#include "sim/lakes.hpp"

namespace lm::detail {

// Sets to 0 what the walks of a FLUX add to. Before the first of them.
inline void start_flux(LakeGroups& lakes, std::span<double> q_in) {
    parallel_for(q_in.size(), cells_per_task, [&](std::size_t begin, std::size_t end) {
        std::ranges::fill(q_in.subspan(begin, end - begin), 0.0);
    });
    std::ranges::fill(lakes.pending, 0.0);
}

// FLUX into q_in (one value per cell), with the capture of the lakes, for the cells
// of one piece of routing's stack (PIECES OF THE STACK, sim/flow.hpp). Walks of
// different pieces may run at the same time.
//   source(c)        what cell c adds to the flux that arrives there, m
//   room(g)          what group g can still take of the flux that its lake cells
//                    bring to its exit, m
//   took(g, taken)   is called with what it took; it writes that down in lakes
//   each(out, sum)   is called for every amount that is passed on, with that amount
//                    and the sum it was added to after rounding: a cell's out and
//                    its receiver's q_in, a lake's out and its pending, and the rest
//                    of a lake and q_in of its exit
template <class Source, class Room, class Took, class Each>
void walk_flux(const FlowRouting& routing, std::span<const std::uint32_t> piece,
               LakeGroups& lakes, std::span<double> q_in, Source source, Room room, Took took,
               Each each) {
    const bool lakey = !lakes.empty();
    const auto receiver = routing.receiver.values();
    for (auto it = piece.rbegin(); it != piece.rend(); ++it) {
        const std::uint32_t c = *it;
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
            continue;
        }
        const double out = q_in[c] + source(c);
        if (lakey && lakes.is_lake(c) && !lakes.is_lake(r)) {
            const auto g = static_cast<std::size_t>(lakes.slot[c]);
            assert(lakes.exit[g] == r);  // so no other piece adds to this group
            double& pending = lakes.pending[g];
            pending += out;
            each(out, pending);
        } else {
            q_in[r] += out;
            each(out, q_in[r]);
        }
    }
}

// Calls add(term) for the terms that the walks of the pieces wrote down, one list a
// piece, in the order in which one walk of the whole stack meets them. For sums that
// depend on their order.
template <class Add>
void add_in_walk_order(const std::vector<std::vector<double>>& terms, Add add) {
    // The walk goes backwards, so the last piece comes first.
    for (auto piece = terms.rbegin(); piece != terms.rend(); ++piece) {
        for (const double term : *piece) {
            add(term);
        }
    }
}

}  // namespace lm::detail
