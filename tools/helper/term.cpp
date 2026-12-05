// term.cpp — revish-helper terminal …: one semantic, contrast-corrected ANSI palette for the terminals and the admin PTYs,
// and how foot, kitty and Alacritty come to read it (scripts/terminal_palette.py, terminal_include.py, alacritty_import.py).
//
//   revish-helper terminal palette toml|osc|json|fish|foot|kitty BG FG ACCENT CRITICAL AMBER
//   revish-helper terminal include foot|kitty CONFIG PALETTE     the generated file read last; the original kept once
//   revish-helper terminal alacritty-import CONFIG PALETTE      the palette as Alacritty's last import, colours taken out
#include "term.hpp"
#include "py.hpp"

#include <cmath>
#include <cstdio>
#include <stdexcept>

using namespace helper;

namespace term {

static double pymod(double x, double y) {            // Python's float %: the sign of the divisor
    double m = std::fmod(x, y);
    if (m != 0 && ((y < 0) != (m < 0))) m += y;
    return m;
}

RGB rgb(const std::string& value) {
    bool ok = (value.size() == 7 || value.size() == 9) && value[0] == '#';
    for (size_t i = 1; ok && i < value.size(); i++) ok = isxdigit((unsigned char)value[i]);
    if (!ok) throw std::invalid_argument("Invalid colour: '" + value + "'");
    std::string v = value.substr(value.size() - 6);
    RGB out;
    for (int i = 0; i < 3; i++) out[i] = strtol(v.substr(2 * i, 2).c_str(), nullptr, 16) / 255.0;
    return out;
}

std::string hexcolor(const RGB& c) {
    std::string out = "#";
    for (double v : c) {
        char b[8];
        snprintf(b, sizeof b, "%02llx", py::round(std::max(0.0, std::min(1.0, v)) * 255));
        out += b;
    }
    return out;
}

double luminance(const std::string& value) {
    RGB c = rgb(value);
    double w[3] = {.2126, .7152, .0722}, sum = 0;
    for (int i = 0; i < 3; i++) sum = sum + (c[i] <= .04045 ? c[i] / 12.92 : std::pow((c[i] + .055) / 1.055, 2.4)) * w[i];
    return sum;
}

double contrast(const std::string& a, const std::string& b) {
    double la = luminance(a), lb = luminance(b);
    if (la > lb) std::swap(la, lb);
    return (lb + .05) / (la + .05);
}

std::string readable(const std::string& color, const std::string& background, double minimum) {
    if (contrast(color, background) >= minimum) return color;
    std::string target = contrast("#ffffff", background) > contrast("#000000", background) ? "#ffffff" : "#000000";
    RGB start = rgb(color), end = rgb(target);
    for (int step = 1; step < 101; step++) {      // the quantized output is checked, not its floating point precursor
        RGB c;
        for (int i = 0; i < 3; i++) c[i] = start[i] + (end[i] - start[i]) * step / 100;
        std::string candidate = hexcolor(c);
        if (contrast(candidate, background) >= minimum) return candidate;
    }
    return target;
}

// colorsys
static void rgbToHls(const RGB& c, double& h, double& l, double& s) {
    double r = c[0], g = c[1], b = c[2];
    double maxc = std::max(r, std::max(g, b)), minc = std::min(r, std::min(g, b));
    double sumc = maxc + minc, rangec = maxc - minc;
    l = sumc / 2.0;
    if (minc == maxc) { h = 0.0; s = 0.0; return; }
    s = l <= 0.5 ? rangec / sumc : rangec / (2.0 - maxc - minc);
    double rc = (maxc - r) / rangec, gc = (maxc - g) / rangec, bc = (maxc - b) / rangec;
    if (r == maxc) h = bc - gc;
    else if (g == maxc) h = 2.0 + rc - bc;
    else h = 4.0 + gc - rc;
    h = pymod(h / 6.0, 1.0);
}
static double hv(double m1, double m2, double hue) {
    const double ONE_SIXTH = 1.0 / 6.0, TWO_THIRD = 2.0 / 3.0;
    hue = pymod(hue, 1.0);
    if (hue < ONE_SIXTH) return m1 + (m2 - m1) * hue * 6.0;
    if (hue < 0.5) return m2;
    if (hue < TWO_THIRD) return m1 + (m2 - m1) * (TWO_THIRD - hue) * 6.0;
    return m1;
}
static RGB hlsToRgb(double h, double l, double s) {
    if (s == 0.0) return {l, l, l};
    double m2 = l <= 0.5 ? l * (1.0 + s) : l + s - (l * s);
    double m1 = 2.0 * l - m2;
    const double ONE_THIRD = 1.0 / 3.0;
    return {hv(m1, m2, h + ONE_THIRD), hv(m1, m2, h), hv(m1, m2, h - ONE_THIRD)};
}

static std::string blend(const std::string& a, const std::string& b) {   // .65 of a, .35 of b
    RGB x = rgb(a), y = rgb(b), c;
    for (int i = 0; i < 3; i++) c[i] = x[i] * .65 + y[i] * .35;
    return hexcolor(c);
}

Palette palette(const std::string& bgIn, const std::string& fgIn, const std::string& accent, const std::string& critical, const std::string& amber) {
    Palette p;
    std::string bg = hexcolor(rgb(bgIn));
    std::string fg = readable(hexcolor(rgb(fgIn)), bg, 7);
    double hue, lightness, saturation;
    rgbToHls(rgb(accent), hue, lightness, saturation);
    bool light = luminance(bg) > .45;
    // Hue roles remain recognisable. The shell accent contributes temperature and saturation, but cannot turn green and
    // magenta into the same selection tint.
    double sat = .48 + std::min(saturation, .8) * .25, level = light ? .34 : .70, shift = (hue - .55) * .025;
    std::vector<std::string> semantic;
    for (double h : {0.0, .34, .12, .60, .81, .50}) semantic.push_back(readable(hexcolor(hlsToRgb(pymod(h + shift, 1), level, sat)), bg));
    double redHue, redL, redSat, amberHue, amberL, amberSat;
    rgbToHls(rgb(critical), redHue, redL, redSat);
    rgbToHls(rgb(amber), amberHue, amberL, amberSat);
    if (redSat > .2 && (redHue < .08 || redHue > .94)) semantic[0] = readable(hexcolor(rgb(critical)), bg);
    if (amberSat > .2 && .08 <= amberHue && amberHue <= .18) semantic[2] = readable(hexcolor(rgb(amber)), bg);
    p.normal = {readable(light ? "#555960" : "#666a72", bg)};
    for (auto& v : semantic) p.normal.push_back(v);
    p.normal.push_back(fg);
    p.bright = {readable("#747982", bg)};
    for (auto& v : semantic) {
        RGB c = rgb(v);
        for (auto& x : c) x = x + (light ? -.10 : .10);
        p.bright.push_back(readable(hexcolor(c), bg));
    }
    p.bright.push_back(fg);
    std::string selection = readable(hexcolor(rgb(accent)), bg, 3);
    p.background = bg, p.foreground = fg;
    p.dim = readable(blend(fg, bg), bg);
    p.cursor = readable(selection, bg);
    p.selection = selection;
    p.onSelection = readable(bg, selection);
    for (auto& c : p.normal) p.dimColors.push_back(readable(blend(c, bg), bg));
    return p;
}

static const char* NAMES[] = {"black", "red", "green", "yellow", "blue", "magenta", "cyan", "white"};
static const char* HEAD = "# Generated by ReviSH; semantic terminal palette.";

std::string toml(const Palette& p) {
    std::vector<std::string> out = {HEAD, "[colors.primary]", "background = \"" + p.background + "\"", "foreground = \"" + p.foreground + "\"",
                                    "dim_foreground = \"" + p.dim + "\"", "[colors.cursor]", "text = \"" + p.background + "\"",
                                    "cursor = \"" + p.cursor + "\"", "[colors.selection]", "text = \"" + p.onSelection + "\"",
                                    "background = \"" + p.selection + "\""};
    // Alacritty's UI colours follow the palette as well as the ANSI cells.
    const char* sections[][3] = {{"vi_mode_cursor", "text", "cursor"}, {"search.matches", "foreground", "background"},
                                 {"search.focused_match", "foreground", "background"}, {"hints.start", "foreground", "background"},
                                 {"hints.end", "foreground", "background"}, {"footer_bar", "foreground", "background"},
                                 {"line_indicator", "foreground", "background"}};
    for (auto& s : sections) {
        std::string sec = s[0];
        std::string bg = sec == "search.focused_match" || sec == "hints.start" || sec == "vi_mode_cursor" ? p.selection : p.foreground;
        std::string fg = readable(p.background, bg);
        out.push_back("[colors." + sec + "]");
        out.push_back(std::string(s[1]) + " = \"" + fg + "\"");
        out.push_back(std::string(s[2]) + " = \"" + bg + "\"");
    }
    for (auto group : {"normal", "bright", "dim"}) {
        out.push_back(std::string("[colors.") + group + "]");
        const auto& colors = std::string(group) == "dim" ? p.dimColors : std::string(group) == "bright" ? p.bright : p.normal;
        for (size_t i = 0; i < 8 && i < colors.size(); i++) out.push_back(std::string(NAMES[i]) + " = \"" + colors[i] + "\"");
    }
    std::string text;
    for (auto& l : out) text += l + "\n";
    return text;
}

std::string foot(const Palette& p) {
    // foot 1.24+ reads [colors-dark] / [colors-light] (one picked from the desktop's colour scheme): the same palette goes
    // into both, so the preset decides the look, not the system theme
    std::string text = std::string(HEAD) + "\n";
    for (auto name : {"colors-dark", "colors-light"}) {
        text += std::string("[") + name + "]\nbackground=" + p.background.substr(1) + "\nforeground=" + p.foreground.substr(1) + "\ncursor=" +
                p.background.substr(1) + " " + p.cursor.substr(1) + "\nselection-foreground=" + p.onSelection.substr(1) +
                "\nselection-background=" + p.selection.substr(1) + "\n";
        for (size_t i = 0; i < p.normal.size(); i++) text += "regular" + std::to_string(i) + "=" + p.normal[i].substr(1) + "\n";
        for (size_t i = 0; i < p.bright.size(); i++) text += "bright" + std::to_string(i) + "=" + p.bright[i].substr(1) + "\n";
    }
    return text;
}

std::string kitty(const Palette& p) {
    std::string text = std::string(HEAD) + "\nbackground " + p.background + "\nforeground " + p.foreground + "\ncursor " + p.cursor +
                       "\ncursor_text_color " + p.background + "\nselection_foreground " + p.onSelection + "\nselection_background " + p.selection + "\n";
    std::vector<std::string> all = p.normal;
    all.insert(all.end(), p.bright.begin(), p.bright.end());
    for (size_t i = 0; i < all.size(); i++) text += "color" + std::to_string(i) + " " + all[i] + "\n";
    return text;
}

std::string osc(const Palette& p) {
    std::vector<std::string> all = p.normal;
    all.insert(all.end(), p.bright.begin(), p.bright.end());
    std::string out;
    for (size_t i = 0; i < all.size(); i++) out += "\x1b]4;" + std::to_string(i) + ";" + all[i] + "\x07";
    out += "\x1b]10;" + p.foreground + "\x07\x1b]11;" + p.background + "\x07\x1b]12;" + p.cursor + "\x07";
    return out;
}

std::string fish(const Palette& p) {
    std::vector<std::pair<std::string, std::string>> roles = {
        {"fish_color_normal", p.foreground}, {"fish_color_command", p.normal[4]}, {"fish_color_keyword", p.normal[5]},
        {"fish_color_quote", p.normal[3]}, {"fish_color_redirection", p.normal[6]}, {"fish_color_end", p.dim},
        {"fish_color_error", p.normal[1]}, {"fish_color_param", p.foreground}, {"fish_color_comment", p.dim},
        {"fish_color_operator", p.normal[3]}, {"fish_color_escape", p.normal[1]}, {"fish_color_autosuggestion", p.dim},
        {"fish_pager_color_prefix", p.normal[4]}, {"fish_pager_color_completion", p.foreground}, {"fish_pager_color_description", p.dim}};
    std::string selected = p.onSelection.substr(1) + " --background=" + p.selection.substr(1);
    std::string text = "# Generated by ReviSH; semantic terminal colours.\n";
    for (auto& [k, c] : roles) text += "set -g " + k + " " + c.substr(1) + "\n";
    for (auto k : {"fish_color_selection", "fish_color_search_match", "fish_pager_color_selected_background", "fish_pager_color_selected_prefix",
                   "fish_pager_color_selected_completion", "fish_pager_color_selected_description"})
        text += std::string("set -g ") + k + " " + selected + "\n";
    return text;
}

std::string json(const Palette& p) {
    auto arr = [](const std::vector<std::string>& v) { js::Value a = js::Value::array(); for (auto& s : v) a.push(s); return a; };
    return py::dumps(js::Value::object().set("background", p.background).set("foreground", p.foreground).set("dim", p.dim)
                         .set("cursor", p.cursor).set("selection", p.selection).set("onSelection", p.onSelection)
                         .set("normal", arr(p.normal)).set("bright", arr(p.bright)).set("dimColors", arr(p.dimColors)));
}

// ---------------------------------------------------------------------------------------------- foot and kitty
static std::vector<std::string> splitLines(const std::string& text) {   // str.splitlines(): no empty last line
    std::vector<std::string> out;
    size_t i = 0;
    while (i < text.size()) {
        size_t j = text.find_first_of("\r\n", i);
        if (j == std::string::npos) { out.push_back(text.substr(i)); break; }
        out.push_back(text.substr(i, j - i));
        i = j + (text[j] == '\r' && j + 1 < text.size() && text[j + 1] == '\n' ? 2 : 1);
    }
    return out;
}

static bool isIncludeOf(const std::string& line, bool foot, const std::string& name) {
    size_t i = 0, n = line.size();
    auto ws = [&] { while (i < n && isspace((unsigned char)line[i])) i++; };
    ws();
    if (line.compare(i, 7, "include") != 0) return false;
    i += 7;
    size_t before = i;
    ws();
    if (foot) {
        if (i >= n || line[i] != '=') return false;
        i++;
        ws();
    } else if (i == before) {
        return false;                                  // kitty: at least one space after include
    }
    size_t t = i;
    while (i < n && !isspace((unsigned char)line[i])) i++;
    std::string token = line.substr(t, i - t);
    ws();
    return i == n && endsWith(token, name);
}

std::string includeUpdate(const std::string& kind, const std::string& text, const std::string& palette) {
    bool foot = kind == "foot";
    std::string name = foot ? "revish.ini" : "revish.conf";
    std::vector<std::string> lines;
    for (auto& l : splitLines(text)) if (!isIncludeOf(l, foot, name)) lines.push_back(l);
    std::vector<std::string> tail;
    if (foot) {                                         // include= is a [main] option: the trailing [main] header lets it follow
        while (!lines.empty() && lines.back() == "[main]") lines.pop_back();
        tail = {"[main]", "include=" + palette};
    } else {
        tail = {"include " + palette};
    }
    while (!lines.empty() && trim(lines.back()).empty()) lines.pop_back();
    if (!lines.empty()) lines.push_back("");
    lines.insert(lines.end(), tail.begin(), tail.end());
    std::string out;
    for (size_t i = 0; i < lines.size(); i++) out += (i ? "\n" : "") + lines[i];
    return out + "\n";
}

static void writeWithBackup(const std::string& path, const std::string& original, bool existed, const std::string& result) {
    if (existed && !exists(path + ".pre-revish")) writeFileAtomic(path + ".pre-revish", original);
    std::string tmp = path + ".revish.tmp";
    FILE* f = fopen(tmp.c_str(), "w");
    if (!f) throw std::runtime_error("cannot write " + tmp);
    fwrite(result.data(), 1, result.size(), f);
    fclose(f);
    if (rename(tmp.c_str(), path.c_str()) != 0) throw std::runtime_error("cannot replace " + path);
}

// ------------------------------------------------------------------------------------------------- Alacritty
// A TOML array of strings from `at` (just after "="): the strings, and where the array ends; throws when it is not one
static std::vector<std::string> stringArray(const std::string& t, size_t& at) {
    auto skip = [&] {
        for (;;) {
            while (at < t.size() && (t[at] == ' ' || t[at] == '\t' || t[at] == '\n' || t[at] == '\r')) at++;
            if (at < t.size() && t[at] == '#') { while (at < t.size() && t[at] != '\n') at++; continue; }
            break;
        }
    };
    skip();
    if (at >= t.size() || t[at] != '[') throw std::invalid_argument("import is not an array");
    at++;
    std::vector<std::string> out;
    for (;;) {
        skip();
        if (at >= t.size()) throw std::invalid_argument("Unterminated import array");
        if (t[at] == ']') { at++; return out; }
        std::string s;
        if (t[at] == '\'') {
            size_t e = t.find('\'', at + 1);
            if (e == std::string::npos || t.find('\n', at) < e) throw std::invalid_argument("Unterminated import array");
            s = t.substr(at + 1, e - at - 1);
            at = e + 1;
        } else if (t[at] == '"') {
            at++;
            for (;;) {
                if (at >= t.size() || t[at] == '\n') throw std::invalid_argument("Unterminated import array");
                char c = t[at++];
                if (c == '"') break;
                if (c != '\\') { s += c; continue; }
                if (at >= t.size()) throw std::invalid_argument("bad escape");
                char e = t[at++];
                switch (e) {
                case 'n': s += '\n'; break;
                case 't': s += '\t'; break;
                case 'r': s += '\r'; break;
                case 'b': s += '\b'; break;
                case 'f': s += '\f'; break;
                case '"': s += '"'; break;
                case '\\': s += '\\'; break;
                case 'u': case 'U': {
                    size_t len = e == 'u' ? 4 : 8;
                    uint32_t cp = uint32_t(strtoul(t.substr(at, len).c_str(), nullptr, 16));
                    at += len;
                    if (cp < 0x80) s += char(cp);
                    else if (cp < 0x800) { s += char(0xC0 | (cp >> 6)); s += char(0x80 | (cp & 0x3F)); }
                    else if (cp < 0x10000) { s += char(0xE0 | (cp >> 12)); s += char(0x80 | ((cp >> 6) & 0x3F)); s += char(0x80 | (cp & 0x3F)); }
                    else { s += char(0xF0 | (cp >> 18)); s += char(0x80 | ((cp >> 12) & 0x3F)); s += char(0x80 | ((cp >> 6) & 0x3F)); s += char(0x80 | (cp & 0x3F)); }
                    break;
                }
                default: throw std::invalid_argument("bad escape");
                }
            }
        } else {
            throw std::invalid_argument("import holds something other than strings");
        }
        out.push_back(s);
        skip();
        if (at < t.size() && t[at] == ',') at++;
    }
}

static bool headerOf(const std::string& line, std::string& section) {      // \s*\[([^\]]+)\]
    size_t i = 0;
    while (i < line.size() && isspace((unsigned char)line[i])) i++;
    if (i >= line.size() || line[i] != '[') return false;
    size_t close = line.find(']', i + 1);
    if (close == std::string::npos || close == i + 1) return false;
    section = trim(line.substr(i + 1, close - i - 1));
    return true;
}

static bool importLine(const std::string& line) {                           // \s*import\s*=
    size_t i = 0;
    while (i < line.size() && isspace((unsigned char)line[i])) i++;
    if (line.compare(i, 6, "import") != 0) return false;
    i += 6;
    while (i < line.size() && isspace((unsigned char)line[i])) i++;
    return i < line.size() && line[i] == '=';
}

std::string alacrittyUpdate(const std::string& text, const std::string& palettePath) {
    // the lines with their ends, as splitlines(keepends=True) gives them
    std::vector<std::string> lines;
    for (size_t i = 0; i < text.size();) {
        size_t j = text.find('\n', i);
        if (j == std::string::npos) { lines.push_back(text.substr(i)); break; }
        lines.push_back(text.substr(i, j - i + 1));
        i = j + 1;
    }
    // what the file holds: colours at the top level without a [colors…] table, and the imports (general's first)
    bool topColors = false, colorTable = false, haveGeneral = false;
    std::vector<std::string> topImports, generalImports;
    bool haveTop = false, haveGen = false;
    std::string section;
    size_t offset = 0;
    for (size_t i = 0; i < lines.size(); offset += lines[i].size(), i++) {
        const std::string& line = lines[i];
        std::string h;
        if (headerOf(line, h)) {
            section = h;
            if (h == "general" || startsWith(h, "general.")) haveGeneral = true;
            if (startsWith(trim(line), "[colors.") || startsWith(trim(line), "[colors]")) colorTable = true;
            continue;
        }
        std::string s = trim(line);
        if (section.empty() && (startsWith(s, "colors") || startsWith(s, "\"colors\""))) {
            size_t k = s[0] == '"' ? 8 : 6;
            while (k < s.size() && (s[k] == ' ' || s[k] == '\t')) k++;
            if (k < s.size() && (s[k] == '=' || s[k] == '.')) topColors = true;
        }
        if (section.empty() && startsWith(s, "general") && s.size() > 7 && (s[7] == '.' || s[7] == ' ' || s[7] == '=')) haveGeneral = true;
        if ((section.empty() || section == "general") && importLine(line)) {
            size_t at = offset + line.find('=') + 1;
            auto v = stringArray(text, at);
            if (section.empty()) { topImports = v; haveTop = true; } else { generalImports = v; haveGen = true; }
        }
    }
    if (topColors && !colorTable) throw std::invalid_argument("Inline colour tables require manual migration; original config preserved");
    std::vector<std::string> imports = haveGen ? generalImports : haveTop ? topImports : std::vector<std::string>{};
    std::vector<std::string> kept;
    for (auto& s : imports) if (!endsWith(s, "/revish.toml")) kept.push_back(s);
    kept.push_back(palettePath);
    js::Value arr = js::Value::array();
    for (auto& s : kept) arr.push(s);
    std::string importText = "import = " + py::dumps(arr) + "\n";

    std::string output;
    section.clear();
    offset = 0;
    for (size_t i = 0; i < lines.size();) {
        const std::string& line = lines[i];
        std::string h;
        bool header = headerOf(line, h);
        if (header) section = h;
        if (section == "colors" || startsWith(section, "colors.")) { offset += line.size(); i++; continue; }
        if ((section.empty() || section == "general") && importLine(line)) {
            size_t at = offset + line.find('=') + 1;
            stringArray(text, at);                     // past the array; the line it closes on goes with it
            while (i < lines.size() && offset + lines[i].size() <= at) { offset += lines[i].size(); i++; }
            if (i < lines.size() && offset < at) { offset += lines[i].size(); i++; }
            continue;
        }
        output += line;
        if (header && section == "general") output += importText;
        offset += line.size();
        i++;
    }
    if (!haveGeneral) output += "\n[general]\n" + importText;
    return output;
}

int main(const std::vector<std::string>& args) {
    try {
        if (args.size() == 7 && args[0] == "palette") {
            static const char* formats[] = {"toml", "osc", "json", "fish", "foot", "kitty"};
            const std::string& f = args[1];
            if (std::find(std::begin(formats), std::end(formats), f) == std::end(formats)) throw std::invalid_argument("no format " + f);
            Palette p = palette(args[2], args[3], args[4], args[5], args[6]);
            std::string out = f == "toml" ? toml(p) : f == "osc" ? osc(p) : f == "json" ? json(p) : f == "fish" ? fish(p) : f == "foot" ? foot(p) : kitty(p);
            fwrite(out.data(), 1, out.size(), stdout);
            return 0;
        }
        if (args.size() == 4 && args[0] == "include" && (args[1] == "foot" || args[1] == "kitty")) {
            std::string original;
            bool existed = readFile(args[2], original);
            writeWithBackup(args[2], original, existed, includeUpdate(args[1], original, args[3]));
            return 0;
        }
        if (args.size() == 3 && args[0] == "alacritty-import") {
            std::string original;
            bool existed = readFile(args[1], original);
            std::string result = alacrittyUpdate(original, args[2]);
            writeWithBackup(args[1], original, existed, result);
            return 0;
        }
    } catch (const std::exception& e) {
        fprintf(stderr, "revish-helper terminal: %s\n", e.what());
        return 1;
    }
    fprintf(stderr, "usage: revish-helper terminal palette FORMAT BG FG ACCENT CRITICAL AMBER | include foot|kitty CONFIG PALETTE"
                    " | alacritty-import CONFIG PALETTE\n");
    return 2;
}

}  // namespace term
