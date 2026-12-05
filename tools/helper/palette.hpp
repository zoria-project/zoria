// palette.hpp — the shell's colours from KDE's schemes and Plasma's wallpaper (palette.cpp).
#pragma once
#include "common.hpp"
#include "py.hpp"

#include <array>

namespace palette {
js::Value listSchemes();                                   // every installed KDE colour scheme, with a preview
js::Value fromKde(const std::string& path = "");           // one scheme file's Theme keys ("" = the active kdeglobals)
std::string activePlugin();
std::pair<std::string, std::string> activeWallpaper();     // (picture, plugin) Plasma's desktop shows
int main(const std::vector<std::string>& args);
}  // namespace palette
