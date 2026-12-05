// wayfire.hpp — the Wayfire adapter (wayfire.cpp).
#pragma once
#include "adapters.hpp"
#include "keys.hpp"

namespace wayfire {
struct Result { std::string text; std::vector<std::string> log; };
struct Options { bool tiledPlugin = true; std::vector<std::string> extraPlugins; bool autostart = true; std::string deco; };
struct TitleColours { std::string active, inactive, text; };

std::string color(const std::string& c);                    // "r g b a" in 0..1 with four places
TitleColours titleColours(const js::Value& t);
std::string decoConf(const js::Value& t);                   // revish-deco's look file
std::string decoPlugin(const std::string& home = "");        // "" when none is built for this Wayfire
std::string activator(const std::string& key);
std::pair<long long, long long> workspaceGrid(long long n);
Result render(const js::Value& t, const js::Value& shortcuts, const std::string& root, const Options& opt = {});
std::string merge(const std::string& existing, const std::string& block);
std::vector<std::string> userConflicts(const std::string& existing, const std::string& block);
std::vector<std::string> userPlugins(const std::string& existing);
std::string silenceUserKeys(const std::string& existing, const std::string& text);
std::vector<std::string> install(const std::string& text, const std::string& path, bool keepUserPlugins = false);
}  // namespace wayfire
