#include "core/kept_blocks.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <mutex>

#ifdef __GLIBC__
#include <malloc.h>
#endif

namespace lm {

namespace {

struct Block {
    void* block = nullptr;
    std::size_t size = 0;
    long kept_in = 0;  // the step
};

// A block may be larger than what is asked for by this part of it.
constexpr std::size_t slack = 8;

constinit std::mutex mutex;
// Under the mutex. A fixed number, since operator delete must not ask for memory. Far more
// than the large arrays of a step.
constinit std::array<Block, 128> blocks;
constinit std::size_t count = 0;
constinit std::size_t total_bytes = 0;  // of them
constinit std::size_t most_bytes = 0;
constinit long step = 0;

// Frees the blocks for which test is true. Outside the mutex, as the system takes a while.
template <class Test>
bool free_if(Test test) noexcept {
    std::array<Block, 128> out;
    std::size_t found = 0;
    {
        const std::lock_guard lock(mutex);
        std::size_t left = 0;
        for (std::size_t k = 0; k < count; ++k) {
            (test(blocks[k]) ? out[found++] : blocks[left++]) = blocks[k];
        }
        count = left;
        for (std::size_t k = 0; k < found; ++k) {
            total_bytes -= out[k].size;
        }
    }
    for (std::size_t k = 0; k < found; ++k) {
        std::free(out[k].block);
    }
    return found > 0;
}

}  // namespace

KeepBlocks::KeepBlocks(std::size_t most) {
    const std::lock_guard lock(mutex);
    most_bytes = std::max(most_bytes, most);
    ++detail::keepers;
}

KeepBlocks::~KeepBlocks() {
    bool last = false;
    {
        // With the mutex, so that no block is kept after the last one has looked.
        const std::lock_guard lock(mutex);
        last = --detail::keepers == 0;
        most_bytes = last ? 0 : most_bytes;
    }
    if (last && detail::free_kept_blocks()) {
#ifdef __GLIBC__
        // The smaller blocks of the steps were freed too, but glibc holds on to them.
        malloc_trim(0);
#endif
    }
}

void KeepBlocks::next_step() {
    long now = 0;
    {
        const std::lock_guard lock(mutex);
        now = ++step;
    }
    free_if([now](const Block& kept) { return kept.kept_in < now - 1; });
}

std::size_t KeepBlocks::kept_bytes() {
    const std::lock_guard lock(mutex);
    return total_bytes;
}

void* detail::take_kept_block(std::size_t size) noexcept {
    const std::lock_guard lock(mutex);
    std::size_t best = count;
    for (std::size_t k = 0; k < count; ++k) {
        if (blocks[k].size >= size && blocks[k].size - size <= size / slack &&
            (best == count || blocks[k].size < blocks[best].size)) {
            best = k;
        }
    }
    if (best == count) {
        return nullptr;
    }
    void* const block = blocks[best].block;
    total_bytes -= blocks[best].size;
    blocks[best] = blocks[--count];
    return block;
}

bool detail::keep_block(void* block, std::size_t size) noexcept {
    const std::lock_guard lock(mutex);
    if (keepers == 0 || count == blocks.size() || total_bytes + size > most_bytes) {
        return false;
    }
    blocks[count++] = {block, size, step};
    total_bytes += size;
    return true;
}

bool detail::free_kept_blocks() noexcept {
    return free_if([](const Block&) { return true; });
}

}  // namespace lm
