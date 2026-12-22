// keys.hpp — the key table and the INPUT page's keyboard (keys.cpp).
#pragma once
#include "adapters.hpp"

#include <map>

namespace keys {
using Action = std::vector<js::Value>;                      // ["qs", id] · ["exec", cmd] · ["wm", name, arg?] · ["media", cmd]
struct Button { std::string button; Action press, release; };

std::vector<std::pair<std::string, Action>> merged(const js::Value& user);    // the defaults, the user's keys over them
std::vector<Button> buttons(const std::string& ring = "");     // `ring` (Config.ringButton): "super" puts Super before the button, "off" binds none
std::string qsCommand(const std::string& action, const std::string& root);
std::string withRoot(const std::string& cmd, const std::string& root);
std::string execCommand(const std::string& cmd, const std::string& root);
js::Value systemKeyboard(const std::string& path = "/etc/X11/xorg.conf.d/00-keyboard.conf");
js::Value sessionInput(const js::Value& user, const js::Value* system = nullptr);
std::vector<std::pair<std::string, js::Value>> keyboard(const js::Value& user);   // xkb values the user set, in order
// the mouse as the INPUT page has it: speed -1..1, scrolling as a factor; `accel` is what applies when nothing was chosen
struct Pointer { std::string accel; double speed = 0, scroll = 1; bool natural = false; };
Pointer pointer(const js::Value& user, const std::string& accel = "flat");
struct GestureBinding { std::string direction, wayfire, action; };
struct Gestures {
    bool on = true;
    int fingers = 3;
    std::vector<GestureBinding> bindings;
};
const std::vector<std::string>& gestureActions();
Gestures gestures(const js::Value& user);
bool wrapsAround(const js::Value& user);                                          // past the last workspace comes the first, unless switched off
bool metaOpensLauncher(const js::Value& user);                                    // Meta alone: the launcher, unless switched off
std::string decimal(double v);                                                    // 0.5, 1, -0.25: no trailing zeros
}  // namespace keys
