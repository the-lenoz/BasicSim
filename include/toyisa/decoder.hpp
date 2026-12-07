#pragma once

#include <cstdint>
#include <optional>

namespace toyisa {

using Word = std::uint32_t;

enum class Op : std::uint8_t {
    clz, li, syscall, st, stp, bne, beq, selc, st_pre, j, ssat, ld, sbit, add, addi,
};

struct Instruction {
    Op op{};
    // for memory operations, a is rt/rt1
    // and b is base. For STP, c is rt2
    std::uint8_t a{};
    std::uint8_t b{};
    std::uint8_t c{};
    std::int32_t immediate{};
};

[[nodiscard]] std::optional<Instruction> decode(Word word) noexcept;

} // namespace toyisa
