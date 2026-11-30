#include "core/hash.hpp"

#include <array>

namespace lm {

namespace {

// crc32_table[b] is the CRC register after shifting the byte b through it.
constexpr std::array<std::uint32_t, 256> make_crc32_table() {
    std::array<std::uint32_t, 256> table{};
    for (std::uint32_t b = 0; b < 256; ++b) {
        std::uint32_t c = b;
        for (int bit = 0; bit < 8; ++bit) {
            c = (c & 1u) != 0 ? (c >> 1) ^ 0xEDB88320u : c >> 1;
        }
        table[b] = c;
    }
    return table;
}

constexpr auto crc32_table = make_crc32_table();

}  // namespace

std::uint32_t crc32(std::span<const std::byte> bytes, std::uint32_t crc) {
    std::uint32_t c = ~crc;
    for (const std::byte b : bytes) {
        c = crc32_table[(c ^ static_cast<std::uint32_t>(b)) & 0xFFu] ^ (c >> 8);
    }
    return ~c;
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
