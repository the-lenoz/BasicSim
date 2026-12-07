#pragma once

#include "toyisa/decoder.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace toyisa::images {

[[nodiscard]] std::vector<std::byte> fib_program(Word n);
[[nodiscard]] std::vector<std::byte> crc_program(std::span<const std::uint8_t> input);
[[nodiscard]] std::vector<std::byte> conflict_program(Word iterations);

[[nodiscard]] std::vector<std::uint8_t> crc_benchmark_input();
[[nodiscard]] Word fib_reference(Word n);
[[nodiscard]] std::uint8_t crc_reference(std::span<const std::uint8_t> input);

} // namespace toyisa::images
