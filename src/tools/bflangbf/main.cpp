/// @file main.cpp
/// `bflangbf` driver: run `.bf` via Interpreter (later). Version print for now.

#include "bflang/version.hpp"

#include <iostream>

int main() {
    std::cout << "bflangbf " << bflang::version_string << '\n';
    return 0;
}
