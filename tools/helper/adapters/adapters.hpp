// adapters.hpp — the compositor adapters: a preset's tokens (assets/frames.json) into Hyprland, Wayfire and labwc
// configuration and the toolkit's colours. The C++ form of scripts/adapters/*.py, written to give the same files.
#pragma once
#include "../common.hpp"
#include "../json.hpp"
#include "../py.hpp"

#include <string>
#include <utility>
#include <vector>

namespace tokens {
const js::Value& data();                                   // assets/frames.json, read once
std::string key(const std::string& preset);                 // "SLAB WORKSPACE" -> "nextstep"
js::Value tokens(const std::string& preset);                // throws std::out_of_range when there is no such preset
std::pair<std::string, std::string> rgba(const std::string& color, const std::string& defaultAlpha = "FF");   // throws
std::string shade(const std::string& color, double factor);
std::string mix(const std::string& a, const std::string& b, double t);
bool dark(const std::string& hex);
js::Value withVariant(const js::Value& t, const std::string& name);
js::Value cleanPalette(const js::Value& pal);               // null unless bg, fg and accent are there
js::Value withPalette(const js::Value& sc, const js::Value& p);
js::Value framePalette(const js::Value& t, const js::Value& p);
std::pair<std::string, js::Value> scheme(const std::string& preset, const js::Value& palette);   // throws
js::Value withPhosphor(const js::Value& sc, const std::string& name);
js::Value withAppearance(const std::string& key, const js::Value& sc, const std::string& appearance, const js::Value& palette);
std::string publicName(const std::string& key);
std::string publicSlug(const std::string& key);
}  // namespace tokens

namespace adapter {
int main(const std::vector<std::string>& args);
}
namespace applier {
int main(const std::vector<std::string>& args);       // revish-helper apply … (apply.cpp)
struct Applied { std::string text; std::vector<std::string> log, conflicts; };
// a preset's frame tokens rendered for one compositor and installed (out "" = its own file and the stock part too)
Applied apply(const std::string& compositor, const std::string& preset, const std::string& out, bool dryRun,
              const std::vector<std::string>& plugins, const js::Value& palette);
// the shell's live entry: remember a preset (theme) or the keys (shortcuts), or just re-render (refresh), and reload
void live(const std::string& compositor, const std::string& action, const std::string& value, const js::Value& palette);
}
