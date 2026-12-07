#include "programs.hpp"

#include "encoding.hpp"
#include "toyisa/machine.hpp"

namespace toyisa::images {

std::vector<std::byte> fib_program(Word n) {
    constexpr Word a = 0, b = 1, remaining = 2, next = 3, zero = 4;
    Builder program;
    const Word load_count = program.emit();
    program.emit(li(b, 1));
    program.emit(li(8, 93));
    const Word check_empty = program.emit();

    const Word loop = program.pc();
    program.emit(add(next, a, b));
    program.emit(addi(a, b, 0));
    program.emit(addi(b, next, 0));
    program.emit(addi(remaining, remaining, -1));
    program.emit(bne(remaining, zero, program.pc(), loop));

    const Word exit = program.emit(syscall);
    const Word count = program.emit(n);
    program.patch(load_count, ld(remaining, zero, static_cast<std::int32_t>(count)));
    program.patch(check_empty, beq(remaining, zero, check_empty, exit));
    return program.image();
}

std::vector<std::byte> crc_program(std::span<const std::uint8_t> input) {
    constexpr Word crc = 0, cursor = 1, end = 2, byte = 3, threshold = 4, bits = 5,
                   input_msb = 6, crc_msb = 7, zero = 9, index = 10, table = 11;
    Builder program;
    program.emit(li(8, 93));
    program.emit(li(threshold, 128));
    const Word load_cursor = program.emit();
    const Word load_end = program.emit();
    const Word load_table = program.emit();
    const Word check_empty = program.emit();

    const Word byte_loop = program.pc();
    program.emit(ld(byte, cursor, 0));
    program.emit(li(bits, 8));

    const Word bit_loop = program.pc();
    program.emit(selc(input_msb, byte, threshold));
    const Word branch_input_low = program.emit();
    program.emit(li(input_msb, 1));
    program.emit(addi(byte, byte, -128));
    const Word jump_shift_byte = program.emit();
    const Word input_low = program.emit(li(input_msb, 0));
    const Word shift_byte = program.emit(add(byte, byte, byte));

    program.emit(selc(crc_msb, crc, threshold));
    const Word branch_crc_low = program.emit();
    program.emit(li(crc_msb, 1));
    const Word jump_lookup_index = program.emit();
    const Word crc_low = program.emit(li(crc_msb, 0));

    const Word lookup_index = program.emit(add(index, crc, crc));
    const Word branch_skip_polynomial = program.emit();
    program.emit(addi(index, index, 1));
    const Word lookup = program.emit(add(index, index, index));
    program.emit(add(index, index, index));
    program.emit(add(index, table, index));
    program.emit(ld(crc, index, 0));
    program.emit(addi(bits, bits, -1));
    program.emit(bne(bits, zero, program.pc(), bit_loop));
    program.emit(addi(cursor, cursor, 4));
    program.emit(bne(cursor, end, program.pc(), byte_loop));
    const Word exit = program.emit(syscall);

    const Word end_pointer = program.emit();
    const Word table_start = program.pc();
    // Each state has two entries, selected by whether the current MSBs differ.
    for (Word state = 0; state < 256; ++state) {
        const Word shifted = (state << 1) & 0xFF;
        program.emit(shifted);
        program.emit(shifted ^ 0x07);
    }
    const Word input_start = program.pc();
    if (input.size() > (Machine::ram_size - input_start) / 4) {
        throw std::length_error("CRC input does not fit in guest RAM");
    }
    // Each input byte occupies a word because LD has no byte form.
    for (const std::uint8_t input_byte : input) {
        program.emit(input_byte);
    }
    program.patch(end_pointer, program.pc());

    program.patch(load_cursor, li(cursor, static_cast<std::int32_t>(input_start)));
    program.patch(load_end, ld(end, zero, static_cast<std::int32_t>(end_pointer)));
    program.patch(load_table, li(table, static_cast<std::int32_t>(table_start)));
    program.patch(check_empty, beq(cursor, end, check_empty, exit));
    program.patch(branch_input_low, bne(input_msb, byte, branch_input_low, input_low));
    program.patch(jump_shift_byte, jump(shift_byte));
    program.patch(branch_crc_low, bne(crc_msb, crc, branch_crc_low, crc_low));
    program.patch(jump_lookup_index, jump(lookup_index));
    program.patch(branch_skip_polynomial, beq(input_msb, crc_msb, branch_skip_polynomial, lookup));
    return program.image();
}

std::vector<std::byte> conflict_program(Word iterations) {
    constexpr Word slot_a = 0x0100, slot_b = 0x1100;
    constexpr Word count = 1, initial = 2, zero = 3;
    Builder program;
    program.emit(li(8, 93));
    const Word load_count = program.emit();
    program.emit(addi(count, initial, 0));
    const Word check_empty = program.emit();
    program.emit(jump(slot_a));

    program.pad_to(slot_a);
    program.emit(addi(count, count, -1));
    const Word check_loop = program.emit();
    program.emit(jump(slot_b));
    const Word exit = program.emit(addi(0, initial, 0));
    program.emit(syscall);

    program.pad_to(slot_b);
    program.emit(jump(slot_a));
    const Word data = program.emit(iterations);
    program.patch(load_count, ld(initial, zero, static_cast<std::int32_t>(data)));
    program.patch(check_empty, beq(count, zero, check_empty, exit));
    program.patch(check_loop, beq(count, zero, check_loop, exit));
    return program.image();
}

std::vector<std::uint8_t> crc_benchmark_input() {
    Word state = 1;
    std::vector<std::uint8_t> input(4096);
    for (auto& byte : input) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        byte = static_cast<std::uint8_t>(state & 0xFF);
    }
    return input;
}

Word fib_reference(Word n) {
    Word current = 0;
    Word next = 1;
    for (Word i = 0; i < n; ++i) {
        const Word sum = current + next;
        current = next;
        next = sum;
    }
    return current;
}

std::uint8_t crc_reference(std::span<const std::uint8_t> input) {
    Word crc = 0;
    for (const auto byte : input) {
        crc ^= byte;
        for (int bit = 0; bit < 8; ++bit) {
            const Word polynomial = (crc & 0x80) != 0 ? 0x07 : 0;
            crc = ((crc << 1) ^ polynomial) & 0xFF;
        }
    }
    return static_cast<std::uint8_t>(crc);
}

} // namespace toyisa::images
