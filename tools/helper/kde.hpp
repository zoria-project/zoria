// kde.hpp — the KDE cleanup and the bundled icon themes (kde.cpp).
#pragma once
#include "common.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace kde {
bool which(const std::string& name);
std::string clean(const std::string& text, const std::string& kind);    // kwinrc / kglobalshortcutsrc without the project's keys
int cleanupMain(const std::vector<std::string>& args);
int iconThemesMain(const std::vector<std::string>& args);
}  // namespace kde
