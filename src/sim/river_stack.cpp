#include "sim/river_stack.hpp"

#include <algorithm>
#include <atomic>
#include <cassert>
#include <stdexcept>
#include <utility>

namespace lm::detail {

namespace {

// Values of active_.
constexpr std::uint8_t active = 1;
constexpr std::uint8_t heavy = 2;  // active, with more than branch_cells in its subtree

// Makes all cells downstream of an active cell active too. Two walks that meet at a cell
// both stop only at one that another walk has marked, and that walk goes on from it.
void mark_downstream(const FlowRouting& routing, std::vector<std::uint8_t>& marks) {
    const auto receiver = routing.receiver.values();
    parallel_for(marks.size(), cells_per_task, [&](std::size_t begin, std::size_t end) {
        for (std::size_t c = begin; c < end; ++c) {
            const std::uint8_t mark = std::atomic_ref(marks[c]).load(std::memory_order_relaxed);
            if (mark == 0) {
                continue;
            }
            if (mark != active) {
                throw std::invalid_argument("river stack: a mark must be 0 or 1");
            }
            std::uint32_t r = receiver[c];
            while (std::atomic_ref(marks[r]).load(std::memory_order_relaxed) == 0) {
                std::atomic_ref(marks[r]).store(active, std::memory_order_relaxed);
                r = receiver[r];
            }
        }
    });
}

}  // namespace

RiverStack::RiverStack(const FlowRouting& routing, std::vector<std::uint8_t> named,
                       const RiverTaskSizes& sizes)
    : active_(std::move(named)) {
    if (active_.size() != routing.stack.size()) {
        throw std::invalid_argument("river stack: one value per cell is needed");
    }
    mark_downstream(routing, active_);

    // The active cells before each block of the stack, then the cells themselves.
    const std::span<const std::uint32_t> stack = routing.stack;
    const std::size_t blocks = (stack.size() + cells_per_task - 1) / cells_per_task;
    std::vector<std::size_t> before(blocks + 1, 0);
    parallel_for(stack.size(), cells_per_task, [&](std::size_t begin, std::size_t end) {
        before[begin / cells_per_task + 1] = static_cast<std::size_t>(
            std::ranges::count_if(stack.subspan(begin, end - begin),
                                  [this](std::uint32_t c) { return active_[c] != 0; }));
    });
    for (std::size_t b = 0; b < blocks; ++b) {
        before[b + 1] += before[b];
    }
    cells_.resize(before[blocks]);
    parallel_for(stack.size(), cells_per_task, [&](std::size_t begin, std::size_t end) {
        std::size_t at = before[begin / cells_per_task];
        for (const std::uint32_t c : stack.subspan(begin, end - begin)) {
            if (active_[c] != 0) {
                cells_[at++] = c;
            }
        }
    });

    // Where the stack's place k is in cells_.
    const auto place = [&](std::size_t k) {
        const std::size_t block = k / cells_per_task;
        const std::size_t first = block * cells_per_task;
        return before[block] + static_cast<std::size_t>(std::ranges::count_if(
                                   stack.subspan(first, k - first),
                                   [this](std::uint32_t c) { return active_[c] != 0; }));
    };
    std::size_t begin = 0;
    std::size_t passed = 0;
    for (std::size_t i = 0; i < routing.pieces(); ++i) {
        passed += routing.piece(i).size();
        const std::size_t end = passed == stack.size() ? cells_.size() : place(passed);
        if (end - begin > sizes.split_above) {
            split(routing, begin, end, sizes);
        } else if (end > begin) {
            tasks_.push_back({begin, end, trunk_.size(), trunk_.size()});
        }
        begin = end;
    }
}

void RiverStack::split(const FlowRouting& routing, std::size_t begin, std::size_t end,
                       const RiverTaskSizes& sizes) {
    const auto receiver = routing.receiver.values();
    // The places of the cells whose subtree is not over yet: a cell and those downstream.
    std::vector<std::size_t> open;
    const auto close_until = [&](std::size_t at, auto is_last) {
        while (!open.empty() && !is_last(cells_[open.back()])) {
            if (at - open.back() > sizes.branch_cells) {
                active_[cells_[open.back()]] = heavy;
            }
            open.pop_back();
        }
    };
    for (std::size_t at = begin; at < end; ++at) {
        const std::uint32_t c = cells_[at];
        close_until(at, [r = receiver[c]](std::uint32_t downstream) { return downstream == r; });
        assert(!open.empty() || receiver[c] == c);  // in preorder
        open.push_back(at);
    }
    close_until(end, [](std::uint32_t) { return false; });

    const std::size_t trunk_begin = trunk_.size();
    std::size_t task_trunk = trunk_begin;
    std::size_t task_begin = begin;
    for (std::size_t at = begin; at < end; ++at) {
        const std::uint32_t r = receiver[cells_[at]];
        const bool on_trunk = r == cells_[at] || active_[cells_[at]] == heavy || active_[r] == heavy;
        if (!on_trunk) {
            continue;
        }
        if (at - task_begin >= sizes.task_cells) {
            tasks_.push_back({task_begin, at, task_trunk, trunk_.size()});
            task_begin = at;
            task_trunk = trunk_.size();
        }
        trunk_.push_back(static_cast<std::uint32_t>(at));
    }
    tasks_.push_back({task_begin, end, task_trunk, trunk_.size()});
    trunks_.push_back({trunk_begin, trunk_.size()});  // a root at least
}

}  // namespace lm::detail
