// term.hpp — the terminal palette and its includes (term.cpp).
#pragma once
#include "common.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace term {
using RGB = std::array<double, 3>;
struct Palette {
    std::string background, foreground, dim, cursor, selection, onSelection;
    std::vector<std::string> normal, bright, dimColors;
};
RGB rgb(const std::string& value);                            // #RRGGBB or #AARRGGBB in 0..1; throws otherwise
std::string hexcolor(const RGB& c);
double luminance(const std::string& value);
double contrast(const std::string& a, const std::string& b);
std::string readable(const std::string& color, const std::string& background, double minimum = 4.5);
Palette palette(const std::string& bg, const std::string& fg, const std::string& accent, const std::string& critical, const std::string& amber);
std::string toml(const Palette& p);
std::string foot(const Palette& p);
std::string kitty(const Palette& p);
std::string osc(const Palette& p);
std::string fish(const Palette& p);
std::string json(const Palette& p);
std::string includeUpdate(const std::string& kind, const std::string& text, const std::string& palette);
std::string alacrittyUpdate(const std::string& text, const std::string& palettePath);   // throws on inline colour tables
int main(const std::vector<std::string>& args);
}  // namespace term
