#include "toyisa/machine.hpp"

#include "toyisa/word_io.hpp"

#include <algorithm>
#include <bit>
#include <cstring>

namespace toyisa {

std::string_view describe(ErrorKind kind) noexcept {
    switch (kind) {
    case ErrorKind::invalid_image: return "invalid image size (expected 4-byte words within 1 MiB)";
    case ErrorKind::misaligned_access: return "misaligned access";
    case ErrorKind::out_of_bounds: return "address outside RAM";
    case ErrorKind::illegal_instruction: return "illegal instruction";
    case ErrorKind::unsupported_syscall: return "unsupported syscall";
    }
    return "unknown error";
}

Machine::Machine() : ram_(ram_size) {}

std::expected<void, Error> Machine::load(std::span<const std::byte> image) {
    if (image.empty() || image.size() % 4 != 0 || image.size() > ram_.size()) {
        return std::unexpected(Error{ErrorKind::invalid_image, 0});
    }

    std::memmove(ram_.data(), image.data(), image.size());
    std::ranges::fill(std::span{ram_}.subspan(image.size()), std::byte{});
    state_ = {};
    clear_cache();
    return {};
}

void Machine::clear_cache() noexcept {
    for (auto& entry : cache_) {
        entry.valid = false;
    }
}

void Machine::select_mode(CacheMode mode) noexcept {
    if (mode_ != mode) {
        clear_cache();
        mode_ = mode;
    }
}

std::optional<Error> Machine::check_access(Word address, Word size) const noexcept {
    if ((address & 3U) != 0) {
        return Error{ErrorKind::misaligned_access, state_.pc, address};
    }
    if (address > ram_size - size) {
        return Error{ErrorKind::out_of_bounds, state_.pc, address};
    }
    return std::nullopt;
}

Word Machine::read_unchecked(Word address) const noexcept {
    return load_le_word(ram_.data() + address);
}

void Machine::write_unchecked(Word address, Word value) noexcept {
    store_le_word(ram_.data() + address, value);
}

std::expected<Word, Error> Machine::read_word(Word address) const noexcept {
    if (const auto fault = check_access(address)) {
        return std::unexpected(*fault);
    }
    return read_unchecked(address);
}

template<bool Count>
void Machine::invalidate(Word address, RunStats* stats) noexcept {
    auto& entry = cache_entry(address);
    if (entry.valid && entry.tag == address) {
        entry.valid = false;
        if constexpr (Count) {
            ++stats->invalidations;
        }
    }
}

template<CacheMode Mode, bool Count>
std::optional<Error> Machine::step_impl(RunStats* stats) noexcept {
    const Word pc = state_.pc;
    if (const auto fault = check_access(pc)) {
        return fault;
    }

    Instruction local;
    const Instruction* instruction = nullptr;
    if constexpr (Mode == CacheMode::on) {
        auto& entry = cache_entry(pc);
        if (entry.valid && entry.tag == pc) {
            instruction = &entry.instruction;
            if constexpr (Count) {
                ++stats->hits;
            }
        } else if constexpr (Count) {
            ++stats->misses;
        }
    }

    if (instruction == nullptr) {
        const Word word = read_unchecked(pc);
        if constexpr (Count) {
            ++stats->decodes;
        }
        const auto decoded = decode(word);
        if (!decoded) {
            return Error{ErrorKind::illegal_instruction, pc, word};
        }
        if constexpr (Mode == CacheMode::on) {
            auto& entry = cache_entry(pc);
            if constexpr (Count) {
                stats->evictions += entry.valid;
            }
            entry = CacheEntry{pc, *decoded, true};
            instruction = &entry.instruction;
        } else {
            local = *decoded;
            instruction = &local;
        }
    }

    const auto [op, a, b, c, immediate] = *instruction;
    if constexpr (Count) {
        ++stats->instructions;
    }
    auto& regs = state_.registers;
    const Word displacement = static_cast<Word>(immediate);
    Word next_pc = pc + 4;

    switch (op) {
    case Op::clz:
        regs[a] = static_cast<Word>(std::countl_zero(regs[b]));
        break;
    case Op::li:
        regs[a] = displacement;
        break;
    case Op::syscall:
        if (regs[8] != 93) {
            return Error{ErrorKind::unsupported_syscall, pc, regs[8]};
        }
        state_.exit_status = regs[0];
        return std::nullopt;
    case Op::ld:
    case Op::st:
    case Op::st_pre:
    case Op::stp: {
        const Word address = regs[b] + displacement;
        if (const auto fault = check_access(address, op == Op::stp ? 8 : 4)) {
            return fault;
        }
        if (op == Op::ld) {
            regs[a] = read_unchecked(address);
            break;
        }
        write_unchecked(address, regs[a]);
        if constexpr (Mode == CacheMode::on) {
            invalidate<Count>(address, stats);
        }
        if (op == Op::stp) {
            write_unchecked(address + 4, regs[c]);
            if constexpr (Mode == CacheMode::on) {
                invalidate<Count>(address + 4, stats);
            }
        } else if (op == Op::st_pre) {
            regs[b] = address;
        }
        break;
    }
    case Op::bne:
    case Op::beq: {
        const bool equal = regs[a] == regs[b];
        const bool taken = op == Op::beq ? equal : !equal;
        if (taken) {
            next_pc = pc + displacement * 4U;
        }
        if constexpr (Count) {
            stats->branches_taken += taken;
            stats->branches_not_taken += !taken;
        }
        break;
    }
    case Op::selc:
        regs[a] = std::bit_cast<std::int32_t>(regs[b]) >= std::bit_cast<std::int32_t>(regs[c])
                      ? regs[b] : regs[c];
        break;
    case Op::j:
        next_pc = (pc & 0xF0000000U) | (displacement << 2);
        break;
    case Op::ssat: {
        if (immediate == 0) {
            regs[a] = 0;
            break;
        }
        const auto limit = static_cast<std::int32_t>(Word{1} << (immediate - 1));
        const auto source = std::bit_cast<std::int32_t>(regs[b]);
        regs[a] = static_cast<Word>(std::clamp(source, -limit, limit - 1));
        break;
    }
    case Op::sbit:
        regs[a] = Word{1} << immediate;
        break;
    case Op::add:
        regs[a] = regs[b] + regs[c];
        break;
    case Op::addi:
        regs[a] = regs[b] + displacement;
        break;
    }
    state_.pc = next_pc;
    return std::nullopt;
}

template<CacheMode Mode, bool Count>
std::expected<Word, Error> Machine::run_impl(RunStats* stats) noexcept {
    while (!state_.exit_status) {
        if (const auto fault = step_impl<Mode, Count>(stats)) {
            return std::unexpected(*fault);
        }
    }
    return *state_.exit_status;
}

std::expected<Word, Error> Machine::run(CacheMode mode) {
    select_mode(mode);
    return mode == CacheMode::on ? run_impl<CacheMode::on, false>(nullptr)
                                 : run_impl<CacheMode::off, false>(nullptr);
}

std::expected<Word, Error> Machine::run_counted(CacheMode mode, RunStats& stats) {
    select_mode(mode);
    stats = {};
    return mode == CacheMode::on ? run_impl<CacheMode::on, true>(&stats)
                                 : run_impl<CacheMode::off, true>(&stats);
}

std::expected<void, Error> Machine::step(CacheMode mode) {
    select_mode(mode);
    if (state_.exit_status) {
        return {};
    }
    const auto fault = mode == CacheMode::on ? step_impl<CacheMode::on, false>(nullptr)
                                            : step_impl<CacheMode::off, false>(nullptr);
    if (fault) {
        return std::unexpected(*fault);
    }
    return {};
}

} // namespace toyisa
