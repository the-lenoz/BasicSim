#include "encoding.hpp"
#include "programs.hpp"

#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {

void write_image(const std::filesystem::path& path, std::span<const std::byte> image) {
    std::ofstream output{path, std::ios::binary};
    output.exceptions(std::ios::failbit | std::ios::badbit);
    output.write(reinterpret_cast<const char*>(image.data()),
                 static_cast<std::streamsize>(image.size()));
    output.close();
}

} // namespace

int main(int argc, char** argv) {
    using namespace toyisa::images;
    if (argc != 2) {
        std::cerr << "Usage: toyisa-fixtures <directory>\n";
        return 2;
    }
    try {
        const std::filesystem::path directory{argv[1]};
        std::filesystem::create_directories(directory);
        const std::array<std::uint8_t, 9> crc_input{'1', '2', '3', '4', '5', '6', '7', '8', '9'};
        write_image(directory / "fib_10.bin", fib_program(10));
        write_image(directory / "crc_check.bin", crc_program(crc_input));
        write_image(directory / "conflict.bin", conflict_program(64));
        write_image(directory / "illegal.bin", as_image(std::array<toyisa::Word, 1>{0}));
    } catch (const std::exception& error) {
        std::cerr << "toyisa-fixtures: " << error.what() << '\n';
        return 2;
    }
}
