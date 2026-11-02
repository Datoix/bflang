/// @file main.cpp
/// `bflangc` — compile a `.bfl` file to Brainfuck on stdout.

#include "bflang/compile.hpp"
#include "bflang/version.hpp"

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>

namespace {

void print_usage(std::ostream& out) {
    out << "usage: bflangc [options] <file.bfl>\n"
        << "       bflangc -v | --version\n"
        << "\n"
        << "options:\n"
        << "  --no-bounds-check  omit the out-of-range guard on array accesses\n"
        << "                     (only when the source has bounded the index)\n";
}

[[nodiscard]] int compile_file(std::string_view path,
                               const bflang::CompileOptions& options) {
    std::ifstream file{std::string{path}};
    if (!file) {
        std::cerr << "bflangc: cannot open '" << path << "'\n";
        return 1;
    }

    std::ostringstream buffer;
    buffer << file.rdbuf();

    bflang::Diagnostics diagnostics;
    const auto bf =
        bflang::compile_to_brainfuck(buffer.str(), path, diagnostics, options);
    if (!bf) {
        for (const auto& item : diagnostics.items()) {
            // Print the diagnostic's own position when it has one; fall back to
            // the CLI argument for messages raised before/without a location.
            if (item.location.file.empty()) {
                std::cerr << path << ": " << item.message << '\n';
                continue;
            }
            std::cerr << item.location.file << ':' << item.location.line << ':'
                      << item.location.column << ": " << item.message << '\n';
        }
        return 1;
    }

    std::cout << *bf;
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    bflang::CompileOptions options;
    std::string_view path;
    for (int index = 1; index < argc; ++index) {
        const std::string_view arg = argv[index];
        if (arg == "-v" || arg == "--version") {
            std::cout << "bflangc " << bflang::version_string << '\n';
            return 0;
        }
        if (arg == "-h" || arg == "--help") {
            print_usage(std::cout);
            return 0;
        }
        if (arg == "--no-bounds-check") {
            // Opt-in: without the guard an out-of-range index walks past the
            // array and corrupts neighbouring cells. Only use it when the
            // source has already bounded every index.
            options.bounds_check = false;
            continue;
        }
        if (!arg.empty() && arg.front() == '-') {
            std::cerr << "bflangc: unknown option '" << arg << "'\n";
            print_usage(std::cerr);
            return 1;
        }
        if (!path.empty()) {
            std::cerr << "bflangc: expected one input file\n";
            print_usage(std::cerr);
            return 1;
        }
        path = arg;
    }
    if (path.empty()) {
        print_usage(std::cerr);
        return 1;
    }
    return compile_file(path, options);
}
