// grinder.hpp — GRINDER, the drum machine's language and panel data (grinder.cpp).
#pragma once
#include "common.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace grinder {
std::vector<double> loadWav(const std::string& path);      // mono, at 44.1 kHz, as the Python one read it
int main(const std::vector<std::string>& args);
}  // namespace grinder
