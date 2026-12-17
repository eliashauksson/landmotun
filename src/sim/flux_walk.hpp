#pragma once

// Internal to lm_sim: the walk of FLUX (sim/erosion.hpp), which the rivers' erosion
// and PASSING DOWN (sim/channels.hpp) share.

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory>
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

// What the walks of the pieces write down for a sum that depends on its order: each
// piece's terms, in the order in which its walk meets them.
class WalkTerms {
public:
    // Room for per_cell terms a cell and per_group terms a group of lakes.
    WalkTerms(const FlowRouting& routing, const LakeGroups& lakes, std::size_t per_cell,
              std::size_t per_group) {
        std::size_t cells = 0;
        for (std::size_t i = 0; i < routing.pieces(); ++i) {
            const auto groups = std::ranges::lower_bound(lakes.first_at, cells);
            begins_.push_back(per_cell * cells +
                              per_group * static_cast<std::size_t>(groups - lakes.first_at.begin()));
            cells += routing.piece(i).size();
        }
        begins_.push_back(per_cell * cells + per_group * lakes.exit.size());
        ends_.assign(begins_.begin(), begins_.end() - 1);
        // Left unset: a walk writes a term before it is read.
        terms_ = std::make_unique_for_overwrite<double[]>(begins_.back());
    }

    // Where the walk of piece i writes its first term; after its last, it says so.
    double* begin(std::size_t i) { return terms_.get() + begins_[i]; }
    void finish(std::size_t i, const double* end) {
        ends_[i] = static_cast<std::size_t>(end - terms_.get());
        assert(ends_[i] <= begins_[i + 1]);
    }

    // Calls add(term) for every term, in the order in which one walk of the whole stack
    // meets them: it goes backwards, so the last piece comes first.
    template <class Add>
    void add_in_walk_order(Add add) const {
        for (std::size_t i = ends_.size(); i > 0; --i) {
            for (std::size_t t = begins_[i - 1]; t < ends_[i - 1]; ++t) {
                add(terms_[t]);
            }
        }
    }

private:
    std::vector<std::size_t> begins_;  // one more than there are pieces
    std::vector<std::size_t> ends_;
    std::unique_ptr<double[]> terms_;
};

}  // namespace lm::detail
