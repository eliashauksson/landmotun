#pragma once

// Internal to lm_sim: the walks that the rivers' erosion makes in every pass, over only
// the cells where something happens and with the large river trees shared between threads
// (S64). No result depends on any of it: a sum gets its terms in the order of one walk
// along the whole stack (STACK, sim/flow.hpp).
//
// THE ACTIVE CELLS are the cells that the caller names and all cells downstream of them,
// in the stack's order. The others, most of the hillsides, neither change nor pass
// anything on: they would add 0.0 to their receiver in every pass.
//
// TASKS. A run of whole trees is one task, as in PIECES OF THE STACK (sim/flow.hpp),
// unless it has more than split_above active cells. That happens where the sea falls
// and the rivers of a dry shelf join: one tree can then hold a quarter of the map. Of
// such a run, with s the active cells of a cell's own subtree, itself included:
//   - a cell with s > branch_cells is on the TRUNK, and so are each donor of one and
//     each root;
//   - what is left are whole subtrees below the size of a branch, without their first
//     cells. In preorder each lies in one run between two trunk cells. The run is cut
//     into tasks at trunk cells, each but the last of at least task_cells.
// So all that a cell in a task reads or writes of another cell, its receiver and its
// lake's group, is in the same task or on the trunk, and
//   downstream: first the tasks, then the trunks;
//   upstream:   first the trunks, then the tasks
// has every cell after its donors, or after its receiver. A trunk cell gets what its
// donors bring from trunk cells alone or from one task alone, so in the stack's order.

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/field2d.hpp"
#include "core/parallel.hpp"
#include "sim/flow.hpp"

namespace lm::detail {

struct RiverTaskSizes {
    std::size_t split_above = 8192;
    std::size_t branch_cells = 1024;
    std::size_t task_cells = 4096;
};

class RiverStack {
public:
    // named: one value per cell, 1 for the cells that are active of themselves, else 0.
    RiverStack(const FlowRouting& routing, RawVector<std::uint8_t> named,
               const RiverTaskSizes& sizes = {});

    // THE ACTIVE CELLS, in the stack's order. `at` below is a place in it.
    std::span<const std::uint32_t> cells() const { return cells_; }
    bool is_active(std::size_t c) const { return active_[c] != 0; }

    // How many different `part` the walks give, below.
    std::size_t parts() const { return tasks_.size() + trunks_.size(); }

    // body(part, at, cell) for every active cell, each after its donors. Calls with
    // different `part` may run at the same time.
    template <class Body>
    void downstream(Body body) const {
        const auto at_place = [&](std::size_t part, std::size_t at) { body(part, at, cells_[at]); };
        for_each_index(tasks_.size(), [&](std::size_t i) { task_down(i, at_place); });
        for_each_index(trunks_.size(), [&](std::size_t i) { trunk_down(i, at_place); });
    }

    // The same, each cell after its receiver.
    template <class Body>
    void upstream(Body body) const {
        const auto at_place = [&](std::size_t part, std::size_t at) { body(part, at, cells_[at]); };
        for_each_index(trunks_.size(), [&](std::size_t i) { trunk_up(i, at_place); });
        for_each_index(tasks_.size(), [&](std::size_t i) { task_up(i, at_place); });
    }

    // up(part, at) for every active cell as upstream does, and then down(part, at) as
    // downstream does. But each task goes up and down again in one go, while its cells are
    // in the cache: so down at a cell of a task may come before up at one of another task,
    // and up must read nothing that down writes but the values of its own cell.
    template <class Up, class Down>
    void up_and_down(Up up, Down down) const {
        for_each_index(trunks_.size(), [&](std::size_t i) { trunk_up(i, up); });
        for_each_index(tasks_.size(), [&](std::size_t i) {
            task_up(i, up);
            task_down(i, down);
        });
        for_each_index(trunks_.size(), [&](std::size_t i) { trunk_down(i, down); });
    }

private:
    // f(i) for every i below count, side by side.
    template <class F>
    static void for_each_index(std::size_t count, F f) {
        parallel_for(count, 1, [&f](std::size_t begin, std::size_t end) {
            for (std::size_t i = begin; i < end; ++i) {
                f(i);
            }
        });
    }

    template <class Body>
    void task_up(std::size_t i, const Body& body) const {
        const Task& task = tasks_[i];
        std::size_t next = task.trunk_begin;
        for (std::size_t at = task.begin; at < task.end; ++at) {
            if (next < task.trunk_end && trunk_[next] == at) {
                ++next;
            } else {
                body(i, at);
            }
        }
    }
    template <class Body>
    void task_down(std::size_t i, const Body& body) const {
        const Task& task = tasks_[i];
        std::size_t next = task.trunk_end;  // the trunk cells before `next` are left
        for (std::size_t at = task.end; at-- > task.begin;) {
            if (next > task.trunk_begin && trunk_[next - 1] == at) {
                --next;
            } else {
                body(i, at);
            }
        }
    }
    template <class Body>
    void trunk_up(std::size_t i, const Body& body) const {
        for (std::size_t t = trunks_[i].begin; t < trunks_[i].end; ++t) {
            body(tasks_.size() + i, trunk_[t]);
        }
    }
    template <class Body>
    void trunk_down(std::size_t i, const Body& body) const {
        for (std::size_t t = trunks_[i].end; t-- > trunks_[i].begin;) {
            body(tasks_.size() + i, trunk_[t]);
        }
    }

    // The places [begin, end), without those of trunk_[trunk_begin .. trunk_end - 1].
    struct Task {
        std::size_t begin, end;
        std::size_t trunk_begin, trunk_end;
    };
    // The trunks of one run of trees, in trunk_.
    struct Trunk {
        std::size_t begin, end;
    };

    void split(const FlowRouting& routing, std::size_t begin, std::size_t end,
               const RiverTaskSizes& sizes);

    RawVector<std::uint8_t> active_;
    std::vector<std::uint32_t> cells_;
    std::vector<std::uint32_t> trunk_;  // places of the trunk cells, increasing
    std::vector<Task> tasks_;
    std::vector<Trunk> trunks_;
};

}  // namespace lm::detail
