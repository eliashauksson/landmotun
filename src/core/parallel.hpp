#pragma once

// Work shared between threads. One pool for the program, on std::thread (not
// OpenMP, which ThreadSanitizer cannot check).
//
// RULES for code that uses it, since results are bit for bit (frozen
// definitions, split runs, the Python checks):
//   - The chunks depend on the count and grain, or on the data (the pieces of
//     the stack, sim/flow.hpp), never on the number of threads.
//   - Each output value is written by one chunk only, and no chunk reads what
//     another writes. Two exceptions, both through atomics: mark_downstream
//     (sim/river_stack.cpp), whose chunks set the same marks, which at the end are the
//     same in any order; and the marks of fans (SIDE BY SIDE, sim/fan.hpp), where each
//     lane has a bit of its own and reads no other.
//   - No sum is built up across chunks: a floating-point sum depends on its
//     order. What moves rock or water is added up in one thread, in the serial order.
//     What is only reported may be added up in blocks of cells, whose sums are then
//     added up in order (SUMS IN BLOCKS, sim/cell_loops.hpp).
// Test "threads do not change results" (tests/test_parallel.cpp) holds the
// users in lm_sim to this, "threads do not change the preview"
// (tests/test_map_preview.cpp) and "threads do not change a world's picture"
// (tests/test_world_files.cpp) those in lm_session.
//
// The calling thread runs chunks itself, and waits only for chunks that other
// threads are already running. So a chunk may itself call these functions, and
// several threads may call them at once.

#include <cstddef>
#include <functional>

namespace lm {

// A grain for loops over the cells of a grid with a few operations a cell:
// large enough that taking a range costs nothing beside running it.
inline constexpr std::size_t cells_per_task = 16384;

namespace detail {
void run_ranges(std::size_t count, std::size_t grain,
                const std::function<void(std::size_t begin, std::size_t end)>& body);
}  // namespace detail

// Calls body(begin, end) for the ranges [0, grain), [grain, 2 * grain), ...
// that make up [0, count), on any threads and in any order, and returns when
// all have ended. If any throw, rethrows the exception of the range with the
// lowest begin; the other ranges are still run. grain must be above 0.
// Allocates nothing itself, so a step may call it after it has begun to change the world.
template <class Body>
void parallel_for(std::size_t count, std::size_t grain, const Body& body) {
    // By reference: a std::function makes room for a copy of any but the smallest body.
    detail::run_ranges(count, grain, std::cref(body));
}

// Runs both, possibly at the same time, and returns when both have ended. If
// both throw, rethrows first's exception.
void parallel_invoke(const std::function<void()>& first, const std::function<void()>& second);

// Changes the number of threads the work is shared between, the caller's
// included, for tests. It starts as the number the machine reports, at least 1;
// 0 sets that again. Not while any work is running.
void set_thread_count(unsigned count);

// GIVING WAY. A step keeps every core busy, so a window's thread that has something to do now
// and then waits some 15 ms for one, which is a frame. A thread that gives way lets
// those that don't go first, and loses nothing while there are none. Only on Linux; elsewhere
// these do nothing. No result depends on it.
//
inline constexpr int giving_way_nice = 10;
// For the thread that calls it, until it ends: there is no way back.
void give_way();
// For the pool's own threads, that is all but the callers. Before this, and with false, they
// have the priority of the thread whose work starts them. Not while any work is running.
void set_pool_gives_way(bool gives_way);

}  // namespace lm
