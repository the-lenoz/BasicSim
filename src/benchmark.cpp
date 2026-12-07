#include "programs.hpp"
#include "toyisa/machine.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

using namespace toyisa;
using namespace toyisa::images;
using Clock = std::chrono::steady_clock;

struct Workload {
    std::vector<std::byte> image;
    Word expected;
};

constexpr std::array<std::string_view, 3> names{"fib", "crc", "conflict"};

Workload make_workload(std::string_view name) {
    constexpr Word iterations = 1'000'000;
    if (name == "fib") {
        return {fib_program(iterations), fib_reference(iterations)};
    }
    if (name == "crc") {
        const auto input = crc_benchmark_input();
        return {crc_program(input), crc_reference(input)};
    }
    return {conflict_program(iterations), iterations};
}

void load_image(Machine& machine, const Workload& workload) {
    if (!machine.load(workload.image)) {
        throw std::runtime_error("could not load guest benchmark image");
    }
}

void check_status(const std::expected<Word, Error>& status, Word expected) {
    if (!status) {
        const auto& error = status.error();
        throw std::runtime_error(std::string{describe(error.kind)} + " at guest PC " +
                                 std::to_string(error.pc));
    }
    if (*status != expected) {
        throw std::runtime_error("guest result differs from the reference result");
    }
}

struct Runner {
    CacheMode mode;
    Machine machine;
    RunStats stats{};
    std::vector<double> samples;

    explicit Runner(CacheMode cache_mode) : mode(cache_mode) {}

    void diagnose(const Workload& workload) {
        load_image(machine, workload);
        check_status(machine.run_counted(mode, stats), workload.expected);
    }

    void warm_up(const Workload& workload, std::size_t sample_count) {
        samples.reserve(sample_count);
        load_image(machine, workload);
        check_status(machine.run(mode), workload.expected);
    }

    void measure(const Workload& workload) {
        load_image(machine, workload);
        const auto start = Clock::now();
        const auto status = machine.run(mode);
        const auto stop = Clock::now();
        check_status(status, workload.expected);
        const double ns = std::chrono::duration<double, std::nano>(stop - start).count();
        samples.push_back(ns / static_cast<double>(stats.instructions));
    }

    double report() {
        std::ranges::sort(samples);
        const auto middle = samples.size() / 2;
        const double median = samples.size() % 2 == 0
                                  ? std::midpoint(samples[middle - 1], samples[middle])
                                  : samples[middle];
        std::cout << "  cache=" << (mode == CacheMode::on ? "on " : "off")
                  << "  median " << median << " ns/guest instruction [" << samples.front()
                  << ", " << samples.back() << "]"
                  << "  decodes=" << stats.decodes << " hits=" << stats.hits
                  << " misses=" << stats.misses << " evictions=" << stats.evictions;
        if (mode == CacheMode::on) {
            const double hit_percent = 100.0 * static_cast<double>(stats.hits) /
                                       static_cast<double>(stats.instructions);
            std::cout << "  hit rate=" << hit_percent << '%';
        }
        std::cout << '\n';
        return median;
    }
};

struct Options {
    std::string_view workload;
    std::string_view cache = "both";
    std::size_t samples = 11;
};

void benchmark(std::string_view name, const Options& options) {
    const auto workload = make_workload(name);
    Runner on{CacheMode::on};
    Runner off{CacheMode::off};
    on.diagnose(workload);
    off.diagnose(workload);
    if (on.machine.state() != off.machine.state() ||
        !std::ranges::equal(on.machine.ram(), off.machine.ram()) ||
        on.stats.instructions != off.stats.instructions ||
        on.stats.branches_taken != off.stats.branches_taken ||
        on.stats.branches_not_taken != off.stats.branches_not_taken ||
        on.stats.hits + on.stats.misses != on.stats.instructions ||
        on.stats.decodes != on.stats.misses || off.stats.decodes != off.stats.instructions) {
        throw std::runtime_error("cache-on and cache-off diagnostics disagree");
    }

    const bool measure_on = options.cache != "off";
    const bool measure_off = options.cache != "on";
    if (measure_on) {
        on.warm_up(workload, options.samples);
    }
    if (measure_off) {
        off.warm_up(workload, options.samples);
    }
    for (std::size_t i = 0; i < options.samples; ++i) {
        if (measure_on && i % 2 == 0) {
            on.measure(workload);
        }
        if (measure_off) {
            off.measure(workload);
        }
        if (measure_on && i % 2 != 0) {
            on.measure(workload);
        }
    }

    std::cout << name << "  result=" << workload.expected << "  samples=" << options.samples
              << "  guest instructions=" << on.stats.instructions
              << "  conditional branches taken=" << on.stats.branches_taken
              << " not taken=" << on.stats.branches_not_taken << '\n';
    const double on_median = measure_on ? on.report() : 0;
    const double off_median = measure_off ? off.report() : 0;
    if (measure_on && measure_off) {
        std::cout << "  off/on time ratio " << off_median / on_median << "x\n";
    }
}

void usage(std::ostream& output) {
  output <<
    "Usage: toyisa-bench [--workload=fib|crc|conflict] [--cache=on|off|both] [--samples=N]\n";
}

bool parse_option(std::string_view arg, Options& options) {
    if (arg.starts_with("--workload=")) {
        options.workload = arg.substr(std::string_view{"--workload="}.size());
        return std::ranges::find(names, options.workload) != names.end();
    }
    if (arg.starts_with("--cache=")) {
        options.cache = arg.substr(std::string_view{"--cache="}.size());
        return options.cache == "on" || options.cache == "off" || options.cache == "both";
    }
    if (arg.starts_with("--samples=")) {
        const auto value = arg.substr(std::string_view{"--samples="}.size());
        const auto end = value.data() + value.size();
        const auto [ptr, ec] = std::from_chars(value.data(), end, options.samples);
        return ec == std::errc{} && ptr == end && options.samples > 0;
    }
    return false;
}

} // namespace

int main(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg{argv[i]};
        if (arg == "--help") {
            usage(std::cout);
            return 0;
        }
        if (!parse_option(arg, options)) {
            std::cerr << "toyisa-bench: invalid option " << arg << '\n';
            usage(std::cerr);
            return 2;
        }
    }
    std::cout << std::fixed << std::setprecision(2);
    for (const auto name : names) {
        if (options.workload.empty() || options.workload == name) {
            try {
                benchmark(name, options);
            } catch (const std::exception& error) {
                std::cerr << "toyisa-bench: " << name << ": " << error.what() << '\n';
                return 2;
            }
        }
    }
}
