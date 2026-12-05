// login.hpp — login screens, preset bundles and the key sheet (login.cpp).
#pragma once
#include "adapters.hpp"
#include "keys.hpp"

#include <algorithm>
#include <cstring>

namespace presets {
js::Value load();                                         // [{name, about, values}, ...] in the shell's order
js::Value variants();                                     // the former sub-presets, kept in presets/variants
std::vector<std::string> names();
std::string table();                 // name, family, group, onlyOn, about: a tab-separated line a preset (install.sh's picker)
std::string publicName(const std::string& name);          // a public name or an adapters' key -> the public name (throws)
js::Value bundle(const std::string& name);                // the values of one preset (throws)
}  // namespace presets

namespace login {
std::string conf(const std::string& preset, const std::string& phosphor, const std::string& appearance, const std::string& background,
                 const js::Value& palette);
std::string wallpaper(const std::string& preset);         // "" when the preset's lock has no picture of its own
std::string stage(const std::string& preset, const std::string& dest);
std::string sync(const std::string& preset, const std::string& phosphor, const std::string& appearance, const js::Value& palette,
                 const std::string& installed = "/usr/share/sddm/themes/revish");
std::string greeterSync(const std::string& preset, const std::string& phosphor, const std::string& appearance, const js::Value& palette,
                        const std::string& target = "/etc/revish/greeter.conf");
}  // namespace login

namespace keysheet {
std::string label(const keys::Action& a);
js::Value sheet();                                        // [{key, label}] of the live default and user keys
}  // namespace keysheet
