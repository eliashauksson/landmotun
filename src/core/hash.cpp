#include "core/hash.hpp"

#include <array>
#include <cstddef>
#include <cstring>
#include <vector>

#include "core/parallel.hpp"

namespace lm {

namespace {

// The CRC register is a remainder over GF(2): what a run of bytes does to it is linear in the
// register and the bytes, with ^ as the sum. So the bytes of a slice, and whole blocks, can be
// taken on their own and added up.

constexpr std::size_t slice = 16;                    // bytes taken at once
constexpr std::size_t block = std::size_t{1} << 20;  // bytes that a thread takes at once

// tables[k][b] is the register after the byte b and then k zero bytes, from a register of 0.
using Tables = std::array<std::array<std::uint32_t, 256>, slice>;
constexpr Tables make_tables() {
    Tables tables{};
    for (std::uint32_t b = 0; b < 256; ++b) {
        std::uint32_t c = b;
        for (int bit = 0; bit < 8; ++bit) {
            c = (c & 1u) != 0 ? (c >> 1) ^ 0xEDB88320u : c >> 1;
        }
        tables[0][b] = c;
    }
    for (std::size_t k = 1; k < slice; ++k) {
        for (std::size_t b = 0; b < 256; ++b) {
            const std::uint32_t c = tables[k - 1][b];
            tables[k][b] = (c >> 8) ^ tables[0][c & 0xFFu];
        }
    }
    return tables;
}

constexpr Tables tables = make_tables();

constexpr std::uint32_t after_byte(std::uint32_t c, std::uint32_t byte) {
    return tables[0][(c ^ byte) & 0xFFu] ^ (c >> 8);
}

// The register c after these bytes.
std::uint32_t after_bytes(std::uint32_t c, std::span<const std::byte> bytes) {
    for (; bytes.size() >= slice; bytes = bytes.subspan(slice)) {
        // Little-endian, as everywhere here: the register meets the first four bytes.
        std::array<std::uint32_t, slice / 4> words;
        std::memcpy(words.data(), bytes.data(), slice);
        words[0] ^= c;
        c = 0;
        for (std::size_t w = 0; w < words.size(); ++w) {
            for (std::size_t b = 0; b < 4; ++b) {
                c ^= tables[slice - 1 - (4 * w + b)][(words[w] >> (8 * b)) & 0xFFu];
            }
        }
    }
    for (const std::byte b : bytes) {
        c = after_byte(c, static_cast<std::uint32_t>(b));
    }
    return c;
}

// What a run of zero bytes does to the register, as a matrix: column i is what it makes of
// bit i.
using ZeroRun = std::array<std::uint32_t, 32>;

std::uint32_t after_zeros(const ZeroRun& run, std::uint32_t c) {
    std::uint32_t out = 0;
    for (std::size_t i = 0; c != 0; ++i, c >>= 1) {
        if ((c & 1u) != 0) {
            out ^= run[i];
        }
    }
    return out;
}

ZeroRun make_block_of_zeros() {
    ZeroRun run{};
    for (std::size_t i = 0; i < run.size(); ++i) {
        run[i] = after_byte(std::uint32_t{1} << i, 0);
    }
    for (std::size_t length = 1; length < block; length *= 2) {
        ZeroRun twice{};
        for (std::size_t i = 0; i < run.size(); ++i) {
            twice[i] = after_zeros(run, run[i]);
        }
        run = twice;
    }
    return run;
}

}  // namespace

std::uint32_t crc32(std::span<const std::byte> bytes, std::uint32_t crc) {
    std::uint32_t c = ~crc;
    if (const std::size_t blocks = bytes.size() / block; blocks >= 2) {
        static const ZeroRun block_of_zeros = make_block_of_zeros();
        std::vector<std::uint32_t> alone(blocks);  // each block's register, from 0
        parallel_for(blocks, 1, [&](std::size_t begin, std::size_t end) {
            for (std::size_t k = begin; k < end; ++k) {
                alone[k] = after_bytes(0, bytes.subspan(k * block, block));
            }
        });
        for (const std::uint32_t own : alone) {
            c = after_zeros(block_of_zeros, c) ^ own;
        }
        bytes = bytes.subspan(blocks * block);
    }
    return ~after_bytes(c, bytes);
}

std::uint64_t fnv1a64(std::span<const std::byte> bytes, std::uint64_t h) {
    for (const std::byte b : bytes) {
        h ^= static_cast<std::uint64_t>(b);
        h *= fnv1a64_prime;
    }
    return h;
}

std::uint64_t fnv1a64(std::string_view text, std::uint64_t h) {
    return fnv1a64(std::as_bytes(std::span(text.data(), text.size())), h);
}

}  // namespace lm
