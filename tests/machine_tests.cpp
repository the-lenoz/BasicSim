#include "encoding.hpp"
#include "programs.hpp"
#include "toyisa/machine.hpp"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <iostream>
#include <source_location>
#include <stdexcept>
#include <string>

namespace {

using namespace toyisa;
using namespace toyisa::images;

void check(bool passed, const char* expression,
           const std::source_location source = std::source_location::current()) {
    if (!passed) {
        throw std::runtime_error(std::string{source.file_name()} + ':' + std::to_string(source.line()) +
                                 ": check failed: " + expression);
    }
}

#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)), #__VA_ARGS__)

void load_words(Machine& machine, std::initializer_list<Word> words) {
    CHECK(machine.load(as_image(words)));
}

void steps(Machine& machine, CacheMode mode, int count) {
    for (int i = 0; i < count; ++i) {
        CHECK(machine.step(mode));
    }
}

void check_registers_and_arithmetic(Machine& machine, CacheMode mode) {
    load_words(machine, {
        0xF4008000, // LI X0, -32768
        0xF401FFFF, // LI X1, -1
        0xF4020002, // LI X2, 2
        0x00221803, // ADD X3, X1, X2
        0x0081100F, // SELC X4, X1, X2
        0x70258000, // ADDI X5, X1, -32768
        0x00C2080F, // SELC X6, X2, X1
        0x00E20023, // CLZ X7, X2
        0x01210023, // CLZ X9, X1
        0x014B0023, // CLZ X10, X11
    });
    steps(machine, mode, 10);
    const auto& regs = machine.state().registers;
    CHECK(regs[0] == 0xFFFF8000);
    CHECK(regs[1] == 0xFFFFFFFF);
    CHECK(regs[2] == 2);
    CHECK(regs[3] == 1);
    CHECK(regs[4] == 2);
    CHECK(regs[5] == 0xFFFF7FFF);
    CHECK(regs[6] == 2);
    CHECK(regs[7] == 30);
    CHECK(regs[9] == 0);
    CHECK(regs[10] == 32);
    CHECK(machine.state().pc == 40);

    load_words(machine, {
        0xF401012C, // LI X1, 300
        0xF402FED4, // LI X2, -300
        0xAC614000, // SSAT X3, X1, #8
        0xAC824000, // SSAT X4, X2, #8
        0xACA20800, // SSAT X5, X2, #1
        0xACC10000, // SSAT X6, X1, #0
        0x10E2F800, // SBIT X7, X2, #31
        0x11220000, // SBIT X9, X2, #0
        0xAC47F800, // SSAT X2, X7, #31
        0x70EAFFFF, // ADDI X10, X7, -1
        0xAD4AF800, // SSAT X10, X10, #31
    });
    steps(machine, mode, 11);
    CHECK(regs[3] == 127);
    CHECK(regs[4] == 0xFFFFFF80);
    CHECK(regs[5] == 0xFFFFFFFF);
    CHECK(regs[6] == 0);
    CHECK(regs[7] == 0x80000000);
    CHECK(regs[9] == 1);
    CHECK(regs[2] == 0xC0000000);
    CHECK(regs[10] == 0x3FFFFFFF);
}

void check_control_flow(Machine& machine, CacheMode mode) {
    load_words(machine, {0xF4010001, 0xF4020002, 0x2C22FFFF}); // BNE X1, X2, #-1
    steps(machine, mode, 3);
    CHECK(machine.state().pc == 4);
    load_words(machine, {0xF4010001, 0xF4020001, 0x2C22FFFF});
    steps(machine, mode, 3);
    CHECK(machine.state().pc == 12);

    load_words(machine, {0xF4010001, 0xF4020002, 0xD8220002}); // BEQ X1, X2, #2
    steps(machine, mode, 3);
    CHECK(machine.state().pc == 12);
    load_words(machine, {0xF4010002, 0xF4020002, 0xF41F0010, 0xD8220002, 0, 0x18000007});
    steps(machine, mode, 4);
    CHECK(machine.state().pc == 20);
    steps(machine, mode, 1); // J 0x1c
    CHECK(machine.state().pc == 28);
    CHECK(machine.state().registers[31] == 16);

    load_words(machine, {0xF400FFFF, 0xF4010042, 0xF408005D, 0x03FFFFC7, 0});
    // The code field in SYSCALL is populated and X1 is distinct from the exit status.
    CHECK(machine.run(mode) == 0xFFFFFFFFU);
    CHECK(machine.state().exit_status == 0xFFFFFFFFU);
    CHECK(machine.state().pc == 12);

    load_words(machine, {0xF408005E, 0x00000007});
    const auto unsupported = machine.run(mode);
    CHECK(!unsupported && unsupported.error().kind == ErrorKind::unsupported_syscall);
    CHECK(unsupported.error().pc == 4 && unsupported.error().detail == 94);
    CHECK(!machine.state().exit_status);
}

void check_illegal_encodings(Machine& machine, CacheMode mode) {
    for (const Word illegal : {
             0xFC000000U, 0x00000000U, 0x00410063U, 0x0081104FU, 0x00221843U,
             0xF4208000U, 0x28227FFCU, 0xA4213FF8U, 0x24237FFCU, 0xAC814001U, 0x1081F801U,
         }) {
        load_words(machine, {0xF4010002, illegal});
        const auto result = machine.run(mode);
        CHECK(!result && result.error().kind == ErrorKind::illegal_instruction);
        CHECK(result.error().pc == 4 && result.error().detail == illegal);
        CHECK(machine.state().pc == 4);
    }
}

void test_instructions() {
    Machine machine;
    for (const auto mode : {CacheMode::on, CacheMode::off}) {
        check_registers_and_arithmetic(machine, mode);
        check_control_flow(machine, mode);
        check_illegal_encodings(machine, mode);
    }
}

void check_memory_instructions(Machine& machine, CacheMode mode) {
    load_words(machine, {
        0xF4010104, // LI X1, 0x104
        0xF402FFFE, // LI X2, -2
        0x28223FFC, // ST X2, [X1, #-4]
        0x24233FFC, // LD X3, [X1, #-4]
        0xA4217FF8, // ST X1, [X1, #-8]!
        0xF4030077, // LI X3, 0x77
        0x78221FFC, // STP X2, X3, -4(X1)
    });
    steps(machine, mode, 4);
    CHECK(machine.state().registers[1] == 0x104);
    CHECK(machine.state().registers[3] == 0xFFFFFFFEU);
    CHECK(machine.read_word(0x100) == 0xFFFFFFFEU);
    constexpr std::array little_endian{std::byte{0xFE}, std::byte{0xFF}, std::byte{0xFF}, std::byte{0xFF}};
    CHECK(std::ranges::equal(machine.ram().subspan(0x100, 4), little_endian));
    steps(machine, mode, 1);
    CHECK(machine.state().registers[1] == 0xFC);
    CHECK(machine.read_word(0xFC) == 0x104); // ST! stores the original base when rt == base.
    steps(machine, mode, 2);
    CHECK(machine.state().registers[1] == 0xFC);
    CHECK(machine.read_word(0xF8) == 0xFFFFFFFEU);
    CHECK(machine.read_word(0xFC) == 0x77);

    load_words(machine, {li(1, -4), li(2, 0x1234), st(2, 1, 4)});
    steps(machine, mode, 3);
    CHECK(machine.read_word(0) == 0x1234); // Effective address wraps before bounds checking.
}

void check_memory_errors(Machine& machine, CacheMode mode) {
    for (const Word misaligned : {ld(2, 1, 1), st(2, 1, 1), st_pre(2, 1, 1), stp(2, 3, 1, 1)}) {
        load_words(machine, {li(1, 0x100), li(2, 0x77), misaligned});
        steps(machine, mode, 2);
        const auto before = machine.state();
        const auto result = machine.step(mode);
        CHECK(!result && result.error().kind == ErrorKind::misaligned_access);
        CHECK(result.error().pc == 8 && result.error().detail == 0x101);
        CHECK(machine.state() == before);
        CHECK(machine.read_word(0x100) == 0 && machine.read_word(0x104) == 0);
    }

    for (const Word out_of_bounds : {ld(3, 1, 4), st_pre(3, 1, 4), stp(3, 2, 1, 0)}) {
        constexpr Word last_word = Machine::ram_size - 4;
        load_words(machine, {ld(1, 9, 16), li(2, 0x1234), st(2, 1, 0), out_of_bounds, last_word});
        steps(machine, mode, 3);
        const auto before = machine.state();
        const auto result = machine.step(mode);
        CHECK(!result && result.error().kind == ErrorKind::out_of_bounds);
        CHECK(result.error().pc == 12);
        CHECK(machine.state() == before);
        CHECK(machine.read_word(last_word) == 0x1234);
    }

    load_words(machine, {0xD800FFFF}); // BEQ X0, X0, #-1
    steps(machine, mode, 1);
    CHECK(machine.state().pc == 0xFFFFFFFCU);
    const auto fetch = machine.step(mode);
    CHECK(!fetch && fetch.error().kind == ErrorKind::out_of_bounds);
    CHECK(fetch.error().pc == 0xFFFFFFFCU);
}

void test_memory() {
    Machine machine;
    for (const auto mode : {CacheMode::on, CacheMode::off}) {
        check_memory_instructions(machine, mode);
        check_memory_errors(machine, mode);
    }

    const std::array raw{
        std::byte{0x5D}, std::byte{0x00}, std::byte{0x08}, std::byte{0xF4}, // LI X8, 93
        std::byte{0x07}, std::byte{0x00}, std::byte{0x00}, std::byte{0x00}, // SYSCALL
    };
    CHECK(machine.load(raw));
    CHECK(machine.run() == 0);
    const auto before = machine.state();
    const std::vector<std::byte> oversized(Machine::ram_size + 4);
    for (auto bad : {std::span<const std::byte>{}, std::span{raw}.first(3), std::span<const std::byte>{oversized}}) {
        const auto result = machine.load(bad);
        CHECK(!result && result.error().kind == ErrorKind::invalid_image);
        CHECK(machine.state() == before);
    }
    CHECK(machine.load(std::span{oversized}.first(Machine::ram_size)));
    CHECK(machine.state() == CpuState{});
    CHECK(machine.read_word(4) == 0);
}

std::vector<std::byte> self_modifying_image(Op store, bool other_tag) {
    constexpr Word target = 0x80;
    const Word base = other_tag ? target + 4096 : target;
    Builder program;
    program.emit(li(1, static_cast<std::int32_t>(base + (store == Op::st_pre ? 4 : 0))));
    const Word load_first = program.emit();
    const Word load_second = program.emit();
    program.emit(li(4, 3));
    program.emit(li(8, 93));
    program.emit(jump(target));
    const Word modify = program.pc();
    switch (store) {
    case Op::st: program.emit(st(2, 1, 0)); break;
    case Op::st_pre: program.emit(st_pre(2, 1, -4)); break;
    case Op::stp: program.emit(stp(2, 3, 1, 0)); break;
    default: throw std::logic_error("expected a store instruction");
    }
    program.emit(jump(target));
    program.pad_to(target);
    program.emit(addi(0, 0, 1));
    program.emit(addi(0, 0, 2));
    const Word check_round = program.emit();
    program.emit(jump(modify));
    const Word exit = program.emit(syscall);
    const Word first = program.emit(addi(0, 0, 4));
    const Word second = program.emit(addi(0, 0, 8));
    program.patch(check_round, bne(0, 4, check_round, exit));
    program.patch(load_first, ld(2, 9, static_cast<std::int32_t>(first)));
    program.patch(load_second, ld(3, 9, static_cast<std::int32_t>(second)));
    return program.image();
}

void test_cache() {
    Machine on;
    Machine off;
    RunStats cached;
    RunStats uncached;
    CHECK(on.load(fib_program(10)));
    CHECK(on.run_counted(CacheMode::on, cached) == 55);
    CHECK(cached.instructions == 55 && cached.misses == 10 && cached.hits == 45);
    CHECK(cached.decodes == 10 && cached.evictions == 0);

    CHECK(on.load(conflict_program(64)));
    CHECK(on.run_counted(CacheMode::on, cached) == 64);
    CHECK(cached.evictions == 126 && cached.hits > 0 && cached.invalidations == 0);
    CHECK(cached.misses + cached.hits == cached.instructions && cached.decodes == cached.misses);
    CHECK(on.load(fib_program(1)));
    CHECK(on.run_counted(CacheMode::on, cached) == 1);
    CHECK(cached.misses == 10 && cached.hits == 0 && cached.evictions == 0);
    CHECK(on.read_word(0x1100) == 0);

    struct Case {
        Op store;
        bool other_tag;
        Word result;
        std::uint64_t invalidations;
    };
    for (const auto scenario : {
             Case{Op::st, false, 9, 1}, Case{Op::st_pre, false, 9, 1},
             Case{Op::stp, false, 15, 2}, Case{Op::st, true, 6, 0},
         }) {
        const auto image = self_modifying_image(scenario.store, scenario.other_tag);
        CHECK(on.load(image));
        CHECK(off.load(image));
        CHECK(on.run_counted(CacheMode::on, cached) == scenario.result);
        CHECK(off.run_counted(CacheMode::off, uncached) == scenario.result);
        CHECK(cached.invalidations == scenario.invalidations);
        CHECK(cached.hits == 3 - scenario.invalidations);
        CHECK(cached.evictions == 0);
        CHECK(uncached.hits == 0 && uncached.misses == 0 && uncached.invalidations == 0);
        CHECK(uncached.decodes == uncached.instructions && uncached.instructions == cached.instructions);
        CHECK(on.state() == off.state());
        CHECK(std::ranges::equal(on.ram(), off.ram()));
    }

    CHECK(on.load(self_modifying_image(Op::st, false)));
    steps(on, CacheMode::on, 10); // Cache both target words, then reach the store.
    steps(on, CacheMode::off, 1);
    CHECK(on.run(CacheMode::on) == 9);
}

void test_programs() {
    Machine machine;
    const std::array<std::uint8_t, 9> check_bytes{'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    const auto input = crc_benchmark_input();
    CHECK(crc_reference(check_bytes) == 0xF4);
    CHECK(crc_reference(input) == 0x4D);
    for (const auto mode : {CacheMode::on, CacheMode::off}) {
        for (const auto [n, expected] : std::array<std::array<Word, 2>, 4>{
                 {{0, 0}, {1, 1}, {10, 55}, {48, 512559680}},
             }) {
            CHECK(machine.load(fib_program(n)));
            CHECK(machine.run(mode) == expected);
            CHECK(fib_reference(n) == expected);
        }
        CHECK(machine.load(crc_program(check_bytes)));
        CHECK(machine.run(mode) == 0xF4);
        CHECK(machine.load(crc_program(input)));
        RunStats stats;
        CHECK(machine.run_counted(mode, stats) == 0x4D);
        CHECK(stats.branches_taken > 50'000 && stats.branches_not_taken > 50'000);
        CHECK(machine.load(crc_program({})));
        CHECK(machine.run(mode) == 0);
        CHECK(machine.load(conflict_program(0)));
        CHECK(machine.run(mode) == 0);
    }
}

} // namespace

int main(int argc, char** argv) {
    const std::string_view suite = argc == 2 ? argv[1] : "";
    try {
        if (suite == "instructions") {
            test_instructions();
        } else if (suite == "memory") {
            test_memory();
        } else if (suite == "cache") {
            test_cache();
        } else if (suite == "programs") {
            test_programs();
        } else {
            std::cerr << "Expected suite: instructions, memory, cache, or programs\n";
            return 2;
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
