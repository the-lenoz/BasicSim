#pragma once

#include "toyisa/word_io.hpp"

#include <span>
#include <stdexcept>
#include <vector>

namespace toyisa::images {

constexpr Word li(Word rd, std::int32_t imm) {
    return (0b111101U << 26) | (rd << 16) | (static_cast<Word>(imm) & 0xFFFF);
}

constexpr Word addi(Word rd, Word rs, std::int32_t imm) {
    return (0b011100U << 26) | (rs << 21) | (rd << 16) | (static_cast<Word>(imm) & 0xFFFF);
}

constexpr Word add(Word rd, Word rs, Word rt) {
    return (rs << 21) | (rt << 16) | (rd << 11) | 0b000011U;
}

constexpr Word selc(Word rd, Word rs, Word rt) {
    return (rd << 21) | (rs << 16) | (rt << 11) | 0b001111U;
}

constexpr Word mem_instruction(Word prefix, Word rt, Word base, std::int32_t offset) {
    return prefix | (base << 21) | (rt << 16) | (static_cast<Word>(offset) & 0x3FFF);
}

constexpr Word ld(Word rt, Word base, std::int32_t offset) {
    return mem_instruction(0b001001U << 26, rt, base, offset);
}

constexpr Word st(Word rt, Word base, std::int32_t offset) {
    return mem_instruction(0b001010U << 26, rt, base, offset);
}

constexpr Word st_pre(Word rt, Word base, std::int32_t offset) {
    return mem_instruction((0b101001U << 26) | 0x4000, rt, base, offset);
}

constexpr Word stp(Word rt1, Word rt2, Word base, std::int32_t offset) {
    return (0b011110U << 26) | (base << 21) | (rt1 << 16) | (rt2 << 11) |
           (static_cast<Word>(offset) & 0x07FF);
}

constexpr Word branch(Word opcode, Word rs, Word rt, Word pc, Word target) {
    const auto offset = (static_cast<std::int64_t>(target) - pc) / 4;
    return (opcode << 26) | (rs << 21) | (rt << 16) | (static_cast<Word>(offset) & 0xFFFF);
}

constexpr Word beq(Word rs, Word rt, Word pc, Word target) {
    return branch(0b110110, rs, rt, pc, target);
}

constexpr Word bne(Word rs, Word rt, Word pc, Word target) {
    return branch(0b001011, rs, rt, pc, target);
}

constexpr Word jump(Word target) {
    return (0b000110U << 26) | ((target >> 2) & 0x03FFFFFF);
}

constexpr Word syscall = 0b000111U;

inline std::vector<std::byte> as_image(std::span<const Word> words) {
    std::vector<std::byte> image(words.size() * 4);
    for (std::size_t i = 0; i < words.size(); ++i) {
        store_le_word(image.data() + 4 * i, words[i]);
    }
    return image;
}

class Builder {
public:
    [[nodiscard]] Word pc() const { return static_cast<Word>(words_.size() * 4); }

    Word emit(Word word = 0) {
        const Word address = pc();
        words_.push_back(word);
        return address;
    }

    void patch(Word address, Word word) { words_.at(address / 4) = word; }

    void pad_to(Word address) {
        if (address < pc() || address % 4 != 0) {
            throw std::logic_error("invalid image padding address");
        }
        words_.resize(address / 4);
    }

    [[nodiscard]] std::vector<std::byte> image() const { return as_image(words_); }

private:
    std::vector<Word> words_;
};

} // namespace toyisa::images
