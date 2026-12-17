#pragma once

// The terms that walks along the stack's pieces write down for a sum that depends on
// its order.

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <memory>
#include <vector>

#include "sim/flow.hpp"
#include "sim/lakes.hpp"

namespace lm::detail {

// Each piece's terms, in the order in which its walk meets them.
class WalkTerms {
public:
    // Room for per_cell terms a cell and per_group terms a group of lakes.
    WalkTerms(const FlowRouting& routing, const LakeGroups& lakes, std::size_t per_cell,
              std::size_t per_group)
        : ends_(routing.pieces()) {
        std::size_t cells = 0;
        const auto add_begin = [&] {
            const auto groups = std::ranges::lower_bound(lakes.first_at, cells);
            begins_.push_back(per_cell * cells +
                              per_group * static_cast<std::size_t>(groups - lakes.first_at.begin()));
        };
        for (std::size_t i = 0; i < routing.pieces(); ++i) {
            add_begin();
            cells += routing.piece(i).size();
        }
        add_begin();
        // Left unset: a walk writes a term before it is read.
        terms_ = std::make_unique_for_overwrite<double[]>(begins_.back());
    }

    // Writes the terms of one piece. They count once it is gone.
    class Writer {
    public:
        Writer(WalkTerms& to, std::size_t piece)
            : to_(to), piece_(piece), next_(to.begins_[piece]) {}
        ~Writer() { to_.ends_[piece_] = next_; }
        Writer(const Writer&) = delete;
        Writer& operator=(const Writer&) = delete;

        void add(double term) {
            assert(next_ < to_.begins_[piece_ + 1]);
            to_.terms_[next_++] = term;
        }

    private:
        WalkTerms& to_;
        std::size_t piece_;
        std::size_t next_;
    };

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
