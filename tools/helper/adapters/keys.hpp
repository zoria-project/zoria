// keys.hpp — the key table and the INPUT page's keyboard (keys.cpp).
#pragma once
#include "adapters.hpp"

#include <map>

namespace keys {
using Action = std::vector<js::Value>;                      // ["qs", id] · ["exec", cmd] · ["wm", name, arg?] · ["media", cmd]
struct Button { std::string button; Action press, release; };

std::vector<std::pair<std::string, Action>> merged(const js::Value& user);    // the defaults, the user's keys over them
std::vector<Button> buttons();
std::string qsCommand(const std::string& action, const std::string& root);
std::string execCommand(const std::string& cmd, const std::string& root);
js::Value systemKeyboard(const std::string& path = "/etc/X11/xorg.conf.d/00-keyboard.conf");
js::Value sessionInput(const js::Value& user, const js::Value* system = nullptr);
std::vector<std::pair<std::string, js::Value>> keyboard(const js::Value& user);   // xkb values the user set, in order
}  // namespace keys
