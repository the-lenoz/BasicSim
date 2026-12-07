#include "toyisa/machine.hpp"

#include <fstream>
#include <iomanip>
#include <iostream>
#include <string_view>
#include <vector>

int main(int argc, char** argv) {
    using namespace toyisa;
    constexpr int error_status = 2;
    CacheMode mode = CacheMode::on;
    if (argc < 2 || argc > 3 || std::string_view{argv[1]} == "--help") {
        std::cerr << "Usage: toyisa <image.bin> [--cache=on|off]\n";
        return argc == 2 ? 0 : error_status;
    }
    if (argc == 3) {
        const std::string_view option{argv[2]};
        if (option == "--cache=off") {
            mode = CacheMode::off;
        } else if (option != "--cache=on") {
            std::cerr << "toyisa: unknown option " << option << '\n';
            return error_status;
        }
    }

    std::ifstream input{argv[1], std::ios::binary | std::ios::ate};
    if (!input) {
        std::cerr << "toyisa: could not open " << argv[1] << '\n';
        return error_status;
    }
    const auto size = static_cast<std::streamoff>(input.tellg());
    if (size <= 0 || size % 4 != 0 || size > Machine::ram_size) {
        std::cerr << "toyisa: " << describe(ErrorKind::invalid_image) << '\n';
        return error_status;
    }
    std::vector<std::byte> image(static_cast<std::size_t>(size));
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(image.data()), size)) {
        std::cerr << "toyisa: could not read " << argv[1] << '\n';
        return error_status;
    }

    Machine machine;
    if (const auto loaded = machine.load(image); !loaded) {
        std::cerr << "toyisa: " << describe(loaded.error().kind) << '\n';
        return error_status;
    }
    const auto result = machine.run(mode);
    if (!result) {
        const auto [kind, pc, detail] = result.error();
        std::cerr << "toyisa: pc=0x" << std::hex << std::setfill('0') << std::setw(8) << pc
                  << ": " << describe(kind) << " (0x" << std::setw(8) << detail << ")\n";
        return error_status;
    }
    return static_cast<int>(*result & 0xFFU);
}
