/// @file main.cpp
/// `bflangc` driver: `.bfl` → BF (later). Version print proves the link today.

#include "bflang/version.hpp"

#include <iostream>

int main() {
    std::cout << "bflangc " << bflang::version_string << '\n';
    return 0;
}
