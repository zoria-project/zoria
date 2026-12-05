// labwc.hpp — the labwc session's configuration and runtime operations (labwc.cpp).
#pragma once
#include "common.hpp"
#include "parts.hpp"

namespace labwc {
js::Value defaults();                       // every setting with its default, in the order labwc.json keeps them
js::Value load();                           // the defaults with ~/.config/revish/labwc.json over them
void render(const js::Value& s);            // rc.xml, menu.xml, themerc-override, environment and the qt6ct palette
js::Value update(const js::Value& changes); // locked: merge, render (unless only idle values changed), save, reconfigure
int main(const std::vector<std::string>& args);
}  // namespace labwc
