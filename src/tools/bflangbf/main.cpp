/// @file main.cpp
/// `bflangbf` — load a `.bf` file and run it on stdin/stdout.

#include "bflang/bf/interpreter.hpp"
#include "bflang/version.hpp"

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>

namespace {

void print_usage(std::ostream& out) {
    out << "usage: bflangbf <file.bf>\n"
        << "       bflangbf -v | --version\n";
}

[[nodiscard]] int run_file(std::string_view path) {
    std::ifstream file{std::string{path}};
    if (!file) {
        std::cerr << "bflangbf: cannot open '" << path << "'\n";
        return 1;
    }

    std::ostringstream buffer;
    buffer << file.rdbuf();
    if (!file && !file.eof()) {
        std::cerr << "bflangbf: failed reading '" << path << "'\n";
        return 1;
    }

    bflang::Interpreter interpreter;
    if (!interpreter.run(buffer.str(), std::cin, std::cout)) {
        std::cerr << "bflangbf: runtime error (unbalanced brackets or "
                     "pointer underflow)\n";
        return 1;
    }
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
        std::cout << "bflangbf " << bflang::version_string << '\n';
        return 0;
    }
    if (arg == "-h" || arg == "--help") {
        print_usage(std::cout);
        return 0;
    }

    return run_file(arg);
}
