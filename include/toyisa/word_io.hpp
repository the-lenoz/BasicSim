#pragma once

#include "toyisa/decoder.hpp"

#include <cstddef>

namespace toyisa {

[[nodiscard]] constexpr Word load_le_word(const std::byte* bytes) noexcept {
    return std::to_integer<Word>(bytes[0]) |
           (std::to_integer<Word>(bytes[1]) << 8) |
           (std::to_integer<Word>(bytes[2]) << 16) |
           (std::to_integer<Word>(bytes[3]) << 24);
}

constexpr void store_le_word(std::byte* bytes, Word value) noexcept {
    bytes[0] = static_cast<std::byte>(value & 0xFF);
    bytes[1] = static_cast<std::byte>((value >> 8) & 0xFF);
    bytes[2] = static_cast<std::byte>((value >> 16) & 0xFF);
    bytes[3] = static_cast<std::byte>(value >> 24);
}

} // namespace toyisa
