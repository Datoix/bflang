/// @file main.cpp
/// `bflangbf` — load a `.bf` file and run it on stdin/stdout.

#include "bflang/bf/interpreter.hpp"
#include "bflang/version.hpp"

#include <charconv>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>

namespace {

/// Parsed command line.
struct Options {
    std::string_view path;
    /// 0 = unlimited.
    std::size_t max_steps = 0;
    /// Report the step count on stderr (stdout stays the program's output).
    bool stats = false;
};

void print_usage(std::ostream& out) {
    out << "usage: bflangbf [options] <file.bf>\n"
        << "       bflangbf -v | --version\n"
        << "\n"
        << "options:\n"
        << "  --max-steps <n>  stop after n bytecode instructions "
           "(0 = unlimited)\n"
        << "  --stats          report the step count on stderr\n"
        << "  -h, --help       show this message\n";
}

/// Strict unsigned parse: rejects empty, signed and trailing garbage.
[[nodiscard]] bool parse_count(std::string_view text, std::size_t& out) {
    if (text.empty()) {
        return false;
    }
    unsigned long long value = 0;
    const char* const begin = text.data();
    const char* const end = begin + text.size();
    const auto result = std::from_chars(begin, end, value);
    if (result.ec != std::errc{} || result.ptr != end) {
        return false;
    }
    out = static_cast<std::size_t>(value);
    return true;
}

[[nodiscard]] int run_file(const Options& options) {
    std::ifstream file{std::string{options.path}};
    if (!file) {
        std::cerr << "bflangbf: cannot open '" << options.path << "'\n";
        return 1;
    }

    std::ostringstream buffer;
    buffer << file.rdbuf();
    if (!file && !file.eof()) {
        std::cerr << "bflangbf: failed reading '" << options.path << "'\n";
        return 1;
    }

    bflang::Interpreter interpreter;
    bflang::RunOptions run_options;
    run_options.max_steps = options.max_steps;
    const bflang::RunReport report =
        interpreter.run(buffer.str(), std::cin, std::cout, run_options);

    if (options.stats) {
        std::cerr << "bflangbf: steps=" << report.steps << '\n';
    }

    switch (report.stop) {
        case bflang::RunStop::Completed:
            return 0;
        case bflang::RunStop::BadProgram:
            std::cerr << "bflangbf: unbalanced brackets in '" << options.path
                      << "'\n";
            return 1;
        case bflang::RunStop::PointerUnderflow:
            std::cerr << "bflangbf: pointer moved left of cell 0 (step "
                      << report.steps << ")\n";
            return 1;
        case bflang::RunStop::StepLimit:
            std::cerr << "bflangbf: step limit reached after " << report.steps
                      << " steps\n";
            return 1;
    }
    return 1;
}

}  // namespace

int main(int argc, char** argv) {
    Options options;
    for (int index = 1; index < argc; ++index) {
        const std::string_view arg = argv[index];
        if (arg == "-v" || arg == "--version") {
            std::cout << "bflangbf " << bflang::version_string << '\n';
            return 0;
        }
        if (arg == "-h" || arg == "--help") {
            print_usage(std::cout);
            return 0;
        }
        if (arg == "--stats") {
            options.stats = true;
            continue;
        }
        if (arg == "--max-steps") {
            if (index + 1 >= argc) {
                std::cerr << "bflangbf: --max-steps needs a value\n";
                print_usage(std::cerr);
                return 1;
            }
            if (!parse_count(argv[++index], options.max_steps)) {
                std::cerr << "bflangbf: invalid --max-steps value\n";
                return 1;
            }
            continue;
        }
        if (!arg.empty() && arg.front() == '-') {
            std::cerr << "bflangbf: unknown option '" << arg << "'\n";
            print_usage(std::cerr);
            return 1;
        }
        if (!options.path.empty()) {
            std::cerr << "bflangbf: expected one input file\n";
            print_usage(std::cerr);
            return 1;
        }
        options.path = arg;
    }

    if (options.path.empty()) {
        print_usage(std::cerr);
        return 1;
    }
    return run_file(options);
}
