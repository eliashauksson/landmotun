#pragma once

// Internal to lm_sim: loops over cells on all threads, by the rules of core/parallel.hpp.
// None of them allocates, but find_cells if the list it fills has too little room, so a
// step may use them after it has begun to change the world.

#include <algorithm>
#include <array>
#include <cstddef>
#include <vector>

#include "core/ledger.hpp"
#include "core/parallel.hpp"

namespace lm::detail {

// How many runs of cells_per_task cells make up count.
inline std::size_t cell_blocks(std::size_t count) {
    return (count + cells_per_task - 1) / cells_per_task;
}

// body(k) for every k below count. It may write what belongs to k alone.
template <class Body>
void each_cell(std::size_t count, Body body) {
    parallel_for(count, cells_per_task, [&](std::size_t begin, std::size_t end) {
        for (std::size_t k = begin; k < end; ++k) {
            body(k);
        }
    });
}

// BLOCKS: the cells in runs of one length, at most most_blocks of them. The length depends
// on the count alone.
inline constexpr std::size_t most_blocks = 256;

inline std::size_t block_cells(std::size_t count) {
    return std::max(cells_per_task, (count + most_blocks - 1) / most_blocks);
}

// body(begin, end) for every block. Returns what it gives for each, in the cells' order,
// and Result{} for the blocks there are not.
template <class Result, class Body>
std::array<Result, most_blocks> each_block(std::size_t count, Body body) {
    std::array<Result, most_blocks> of_block{};
    const std::size_t cells = block_cells(count);
    parallel_for(count, cells, [&](std::size_t begin, std::size_t end) {
        of_block[begin / cells] = body(begin, end);
    });
    return of_block;
}

// SUMS IN BLOCKS. body(k, sum) for every k below count, where sum is an array of N
// CompensatedSums that the cells of one block share. The sums of the blocks are then added
// up in order with their corrections, so the result is as good as one sum's (ITS LIMIT,
// sim/evolution.hpp, counts on that). But its last digits can be others: only for what is
// reported (the ledger, its rounding). A sum that moves rock or water is built by one
// thread.
template <std::size_t N, class Body>
std::array<double, N> sum_cells(std::size_t count, Body body) {
    using Sums = std::array<CompensatedSum, N>;
    const auto of_block = each_block<Sums>(count, [&](std::size_t begin, std::size_t end) {
        Sums sum;
        for (std::size_t k = begin; k < end; ++k) {
            body(k, sum);
        }
        return sum;
    });
    std::array<double, N> result{};
    for (std::size_t i = 0; i < N; ++i) {
        CompensatedSum all;
        for (const Sums& sum : of_block) {
            all.add(sum[i]);
        }
        result[i] = all.value();
    }
    return result;
}

// The largest value(k) of all k below count, and at least 0. None may be NaN.
template <class Value>
double largest_of(std::size_t count, Value value) {
    return std::ranges::max(each_block<double>(count, [&](std::size_t begin, std::size_t end) {
        double largest = 0.0;
        for (std::size_t k = begin; k < end; ++k) {
            largest = std::max(largest, value(k));
        }
        return largest;
    }));
}

// Sets out to the k below count for which test(k) is true, increasing. Asks test twice.
template <class Index, class Test>
void find_cells(std::size_t count, std::vector<Index>& out, Test test) {
    auto place = each_block<std::size_t>(count, [&](std::size_t begin, std::size_t end) {
        std::size_t found = 0;
        for (std::size_t k = begin; k < end; ++k) {
            found += test(k) ? 1 : 0;
        }
        return found;
    });
    std::size_t total = 0;
    for (std::size_t& of_block : place) {
        const std::size_t found = of_block;
        of_block = total;  // where the block's cells begin in out
        total += found;
    }
    out.resize(total);
    const std::size_t cells = block_cells(count);
    parallel_for(count, cells, [&](std::size_t begin, std::size_t end) {
        std::size_t to = place[begin / cells];
        for (std::size_t k = begin; k < end; ++k) {
            if (test(k)) {
                out[to++] = static_cast<Index>(k);
            }
        }
    });
}

}  // namespace lm::detail
