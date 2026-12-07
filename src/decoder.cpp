#include "toyisa/decoder.hpp"

namespace toyisa {
namespace {

template <unsigned Width>
constexpr std::int32_t signed_low(Word word) noexcept {
  constexpr Word sign = Word{1} << (Width - 1);
  constexpr Word mask = (sign << 1) - 1;
  return static_cast<std::int32_t>((word & mask) ^ sign) -
         static_cast<std::int32_t>(sign);
}

} // namespace

std::optional<Instruction> decode(Word word) noexcept {
  const auto r25 = static_cast<std::uint8_t>((word >> 21) & 31);
  const auto r20 = static_cast<std::uint8_t>((word >> 16) & 31);
  const auto r15 = static_cast<std::uint8_t>((word >> 11) & 31);

  switch (word >> 26) {
  case 0b000000:
    switch (word & 63) {
    case 0b100011:
      if ((word & 0xFFC0) == 0)
        return Instruction{Op::clz, r25, r20};
      break;
    case 0b000111:
      return Instruction{Op::syscall};
    case 0b001111:
      if ((word & 0x07C0) == 0)
        return Instruction{Op::selc, r25, r20, r15};
      break;
    case 0b000011:
      if ((word & 0x07C0) == 0)
        return Instruction{Op::add, r15, r25, r20};
      break;
    }
    break;
  case 0b111101:
    if (r25 == 0)
      return Instruction{Op::li, r20, 0, 0, signed_low<16>(word)};
    break;
  case 0b001010:
    if ((word & 0xC000) == 0)
      return Instruction{Op::st, r20, r25, 0, signed_low<14>(word)};
    break;
  case 0b011110:
    return Instruction{Op::stp, r20, r25, r15, signed_low<11>(word)};
  case 0b001011:
    return Instruction{Op::bne, r25, r20, 0, signed_low<16>(word)};
  case 0b110110:
    return Instruction{Op::beq, r25, r20, 0, signed_low<16>(word)};
  case 0b101001:
    if ((word & 0xC000) == 0x4000) {
      return Instruction{Op::st_pre, r20, r25, 0, signed_low<14>(word)};
    }
    break;
  case 0b000110:
    return Instruction{Op::j, 0, 0, 0,
                       static_cast<std::int32_t>(word & 0x03FFFFFF)};
  case 0b101011:
    if ((word & 0x07FF) == 0)
      return Instruction{Op::ssat, r25, r20, 0, r15};
    break;
  case 0b001001:
    if ((word & 0xC000) == 0)
      return Instruction{Op::ld, r20, r25, 0, signed_low<14>(word)};
    break;
  case 0b000100:
    if ((word & 0x07FF) == 0)
      return Instruction{Op::sbit, r25, r20, 0, r15};
    break;
  case 0b011100:
    return Instruction{Op::addi, r20, r25, 0, signed_low<16>(word)};
  }
  return std::nullopt;
}

} // namespace toyisa
