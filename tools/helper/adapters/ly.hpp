// ly.hpp — the Ly login screen's config.ini and language file (ly.cpp).
#pragma once
#include "adapters.hpp"

namespace ly {
std::vector<std::pair<std::string, std::string>> keys(const std::string& preset);   // empty: no login look for this preset
std::string langName(const std::string& preset);                                      // "en" when there is none
std::string lang(const std::string& preset, const std::string* base = nullptr);       // base: /etc/ly/lang/en.ini when null
std::string full(const std::string& preset, const std::string& current);              // the whole config.ini, "" without a look
}  // namespace ly
