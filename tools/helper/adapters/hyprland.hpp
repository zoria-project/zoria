// hyprland.hpp — the Hyprland adapter (hyprland.cpp).
#pragma once
#include "adapters.hpp"
#include "keys.hpp"

#include <set>

namespace hyprland {
struct Result { std::string text; std::vector<std::string> log; };
struct Norm { bool valid = false; std::set<std::string> mods; std::string key; };

std::string color(const std::string& c);
std::string luaString(const std::string& s);
std::string pluginFile(const std::string& name);            // "" when not built, or built for another Hyprland
bool luaOnly();                                             // 0.57 and later read only Lua
std::string bindLine(const std::string& key, const keys::Action& action, const std::string& root);
Result render(const js::Value& t, const js::Value& shortcuts, const std::string& root, bool autostart = true);
void install(const std::string& text, const std::string& path);
std::string luaKey(const std::string& key);
Norm norm(const std::string& expr);
std::vector<Norm> userBound(const std::string& luaText);
Result renderLua(const js::Value& t, const js::Value& shortcuts, const std::string& root, bool autostart = true, const std::vector<Norm>& taken = {});
std::string installSessionLua(const std::string& text, const std::string& folder);
std::string installLua(const std::string& text, const std::string& userConfig);
void installSource(const std::string& userConfig, const std::string& generated);
}  // namespace hyprland
