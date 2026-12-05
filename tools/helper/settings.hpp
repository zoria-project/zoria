// settings.hpp — the INPUT settings of Hyprland and Wayfire, and the system settings (settings.cpp).
#pragma once
#include "common.hpp"
#include "parts.hpp"

#include <unistd.h>

#include <algorithm>
#include <array>

namespace nativeinput {
js::Value get();
void set(const std::string& key, const std::string& value);    // throws std::invalid_argument with the reason
int main(const std::vector<std::string>& args);
}  // namespace nativeinput

namespace syssettings {
js::Value coerce(const std::string& kind, const js::Value& value, const std::vector<std::string>& options, double lo, double hi);
js::Value read();
void set(const std::string& key, const js::Value& value);
int main(const std::vector<std::string>& args);
}  // namespace syssettings
