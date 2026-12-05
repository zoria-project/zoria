// apps.hpp — Zed in the preset's colours, and what Firefox's former theming left behind (apps.cpp).
#pragma once
#include "adapters.hpp"

#include <cstring>

namespace apps {
double contrast(const std::string& a, const std::string& b);
std::string readable(const std::string& colour, const std::string& background, double want = 4.5);
js::Value zedTheme(const js::Value& sc);
std::string setZedTheme(const std::string& text, const std::string& name = "ReviSH");
void zedFarm(const std::string& profileZed, const std::string& realZed);
std::string zedApply(const js::Value& sc, const std::string& lookHome, const std::string& realHome);   // "" when nothing was done
std::vector<std::string> firefoxProfiles(const std::string& home = "");
std::vector<std::string> firefoxRemove(const std::string& home = "");
void removeGuard(const std::string& configHome);        // the old Plasma-start guard, gone
}  // namespace apps
