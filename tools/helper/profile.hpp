// profile.hpp — the running desktop and the sessions' private profiles (profile.cpp).
#pragma once
#include "common.hpp"
#include "term.hpp"

#include <unistd.h>

namespace profile {
std::string backend();                                     // labwc, hyprland, wayfire or kwin
std::string profileName(const std::string& name = "");    // labwc, native, or "" (KDE)
std::string sessionProfile(const std::string& name = "");  // the private configuration root, or "" under KDE
std::string appearanceConfig();                             // the profile, else the global configuration
std::string prepare(const std::string& name = "");
std::string prepareState(const std::string& name = "");
int main(const std::vector<std::string>& args);
}  // namespace profile
