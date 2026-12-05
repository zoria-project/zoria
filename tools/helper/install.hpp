// install.hpp — the installer and the apps' menu entries (install.cpp).
#pragma once
#include "common.hpp"
#include "py.hpp"

#include <algorithm>
#include <array>

namespace installer {
int main(const std::vector<std::string>& args);
}
namespace appentries {
std::vector<std::string> install(const std::string& root);
std::vector<std::string> remove();
std::vector<std::string> stage(const std::string& root, const std::string& dest);
int main(const std::vector<std::string>& args);
}
