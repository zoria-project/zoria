// look.hpp — toolkit colours, lock screen and prompts (look.cpp).
#pragma once
#include "adapters.hpp"

#include <cstring>

namespace look {
std::string mixLower(const std::string& a, const std::string& b, double t);
std::string gtkCss(const std::string& name, const js::Value& sc);
std::string mergeBlock(const std::string& existing, const std::string& block);
std::string qt6ctPalette(const js::Value& sc);
std::string kdeScheme(const std::string& name, const js::Value& sc);
std::string picture(const std::string& root, const std::string& name);
std::pair<std::string, js::Value> resolve(const std::string& preset, const std::string& appearance, const js::Value& palette);
std::vector<std::string> applyToolkit(const std::string& preset, const std::string& configHome, const std::string& dataHome, const std::string& appearance, bool kde, const js::Value& palette, const js::Value& sources = {});
const js::Value& lockOf(const std::string& key);
std::string lockConf(const std::string& preset, const std::string& root, const js::Value& palette, const std::string& face = "");
std::string applyLock(const std::string& preset, const std::string& configHome, const std::string& root, const js::Value& palette);
std::string applyFishPrompt(const std::string& preset, const std::string& configHome, const js::Value& palette);
std::string zshPrompt(const std::string& preset, const js::Value& palette);
std::string applyZsh(const std::string& preset, const std::string& configHome, const js::Value& palette);
std::string bashPrompt(const std::string& preset, const js::Value& palette);
std::string applyBash(const std::string& preset, const std::string& configHome, const js::Value& palette);
}  // namespace look
