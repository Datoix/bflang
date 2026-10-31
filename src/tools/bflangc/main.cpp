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
    out << "usage: bflangc <file.bfl>\n"
        << "       bflangc -v | --version\n";
}

[[nodiscard]] int compile_file(std::string_view path) {
    std::ifstream file{std::string{path}};
    if (!file) {
        std::cerr << "bflangc: cannot open '" << path << "'\n";
        return 1;
    }

    std::ostringstream buffer;
    buffer << file.rdbuf();

    bflang::Diagnostics diagnostics;
    const auto bf =
        bflang::compile_to_brainfuck(buffer.str(), path, diagnostics);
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
    if (argc != 2) {
        print_usage(std::cerr);
        return 1;
    }

    const std::string_view arg = argv[1];
    if (arg == "-v" || arg == "--version") {
        std::cout << "bflangc " << bflang::version_string << '\n';
        return 0;
    }
    if (arg == "-h" || arg == "--help") {
        print_usage(std::cout);
        return 0;
    }

    return compile_file(arg);
}
