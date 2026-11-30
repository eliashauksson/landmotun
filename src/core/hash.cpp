#include "core/hash.hpp"

namespace lm {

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
