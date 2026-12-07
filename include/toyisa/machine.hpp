#pragma once

#include "toyisa/decoder.hpp"

#include <array>
#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace toyisa {

enum class CacheMode { off, on };

enum class ErrorKind {
    invalid_image, misaligned_access, out_of_bounds, illegal_instruction, unsupported_syscall,
};

struct Error {
    ErrorKind kind;
    Word pc;
    Word detail = 0; // faulting address, instruction word, or syscall number
};

[[nodiscard]] std::string_view describe(ErrorKind kind) noexcept;

struct CpuState {
    std::array<Word, 32> registers{};
    Word pc = 0;
    std::optional<Word> exit_status;

    bool operator==(const CpuState&) const = default;
};

struct RunStats {
    std::uint64_t instructions = 0;
    std::uint64_t decodes = 0;
    std::uint64_t hits = 0;
    std::uint64_t misses = 0;
    std::uint64_t evictions = 0;
    std::uint64_t invalidations = 0;
    std::uint64_t branches_taken = 0;
    std::uint64_t branches_not_taken = 0;

    bool operator==(const RunStats&) const = default;
};

class Machine {
public:
    static constexpr Word ram_size = 1U << 20;
    static constexpr std::size_t cache_slots = 1024;

    Machine();
    [[nodiscard]] std::expected<void, Error> load(std::span<const std::byte> image);
    [[nodiscard]] std::expected<Word, Error> run(CacheMode mode = CacheMode::on);
    [[nodiscard]] std::expected<Word, Error> run_counted(CacheMode mode, RunStats& stats);
    [[nodiscard]] std::expected<void, Error> step(CacheMode mode = CacheMode::on);

    [[nodiscard]] const CpuState& state() const noexcept { return state_; }
    [[nodiscard]] std::span<const std::byte> ram() const noexcept { return ram_; }
    [[nodiscard]] std::expected<Word, Error> read_word(Word address) const noexcept;

    Machine(const Machine&) = delete;
    Machine& operator=(const Machine&) = delete;

private:
    struct CacheEntry {
        Word tag{};
        Instruction instruction{};
        bool valid = false;
    };

    [[nodiscard]] CacheEntry& cache_entry(Word address) noexcept {
        return cache_[(address >> 2) & (cache_slots - 1)];
    }

    void clear_cache() noexcept;
    void select_mode(CacheMode mode) noexcept;
    [[nodiscard]] std::optional<Error> check_access(Word address, Word size = 4) const noexcept;
    [[nodiscard]] Word read_unchecked(Word address) const noexcept;
    void write_unchecked(Word address, Word value) noexcept;

    template<bool Count>
    void invalidate(Word address, RunStats* stats) noexcept;

    template<CacheMode Mode, bool Count>
    [[nodiscard]] std::optional<Error> step_impl(RunStats* stats) noexcept;

    template<CacheMode Mode, bool Count>
    [[nodiscard]] std::expected<Word, Error> run_impl(RunStats* stats) noexcept;

    std::vector<std::byte> ram_;
    CpuState state_;
    std::array<CacheEntry, cache_slots> cache_{};
    CacheMode mode_ = CacheMode::on;
};

} // namespace toyisa
