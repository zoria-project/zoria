// login.cpp — the login screens a preset paints (SDDM's integrations/sddm/zoria theme and the ZORIA greeter), the built-in
// presets' bundles (presets/<key>.json, which the shell reads too) and the key sheet (Meta+/).
#include "login.hpp"
#include "keys.hpp"
#include "look.hpp"

#include <unistd.h>

#include <cstdlib>
#include <filesystem>
#include <regex>

using namespace helper;
namespace fs = std::filesystem;

namespace presets {

js::Value load() {
    js::Value out = js::Value::array();
    js::Value index = js::parse(readFile(g_root + "/presets/index.json"));
    for (auto& k : index.a) out.push(js::parse(readFile(g_root + "/presets/" + k.str() + ".json")));
    return out;
}

// the former sub-presets (PRESETS D33): no longer offered, their values kept in presets/variants
js::Value variants() {
    js::Value out = js::Value::array();
    std::vector<std::string> files;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(g_root + "/presets/variants", ec)) if (e.path().extension() == ".json") files.push_back(e.path().string());
    std::sort(files.begin(), files.end());
    for (auto& f : files) out.push(js::parse(readFile(f)));
    return out;
}

std::vector<std::string> names() {
    std::vector<std::string> out;
    for (auto& p : load().a) out.push_back(p["name"].str());
    return out;
}

std::string table() {
    std::string out;
    auto cell = [](std::string s) { for (auto& c : s) if (c == '\t' || c == '\n') c = ' '; return s; };
    for (auto& p : load().a)
        out += cell(p["name"].str()) + "\t" + cell(p["variantOf"].str()) + "\t" + cell(p["group"].str()) + "\t" + cell(p["onlyOn"].str()) + "\t" + cell(p["about"].str()) + "\n";
    return out;
}

std::string publicName(const std::string& name) {
    auto offered = names(), known = offered;
    for (auto& v : variants().a) known.push_back(v["name"].str());
    std::string wanted = trim(name), upper = wanted;
    for (auto& c : upper) c = char(toupper((unsigned char)c));
    auto has = [&](const std::string& n) { return std::find(known.begin(), known.end(), n) != known.end(); };
    if (has(upper)) return upper;
    std::string key = lower(wanted);
    for (auto& c : key) if (c == ' ' || c == '_') c = '-';
    const js::Value& aliases = tokens::data()["aliases"];
    if (aliases.has(key)) key = aliases[key].str();
    std::string guess = tokens::publicName(key);
    if (has(guess)) return guess;
    std::string list;
    for (size_t i = 0; i < offered.size(); i++) list += (i ? ", " : "") + offered[i];
    throw std::out_of_range("no preset named '" + name + "'; known: " + list);
}

js::Value bundle(const std::string& name) {
    std::string wanted = publicName(name);
    for (auto& p : load().a)
        if (p["name"].str() == wanted) return p["values"];
    for (auto& p : variants().a)
        if (p["name"].str() == wanted) return p["values"];
    throw std::out_of_range("no preset named '" + name + "'");
}

}  // namespace presets

namespace login {

static const char* CONSOLE[] = {"terminal"};

static std::pair<std::string, std::string> fonts(const std::string& key) {
    js::Value b;
    try { b = presets::bundle(key); } catch (const std::exception&) {}
    std::string face = b["theme.font"].truthy() ? py::str(b["theme.font"]) : "Inter";
    std::string mono = b["theme.terminalFont"].truthy() ? py::str(b["theme.terminalFont"]) : "JetBrains Mono";
    return {face, mono};
}

std::string conf(const std::string& preset, const std::string& appearance, const std::string& background,
                 const js::Value& palette) {
    auto resolved = look::resolve(preset, appearance, palette);
    const std::string& key = resolved.first;
    const js::Value& sc = resolved.second;
    auto [face, mono] = fonts(key);
    bool console = std::find(std::begin(CONSOLE), std::end(CONSOLE), key) != std::end(CONSOLE);
    auto c7 = [&](const char* k) { return sc[k].str().substr(0, 7); };
    std::string desktop = c7("base");
    std::vector<std::pair<std::string, std::string>> values = {
        {"background", background}, {"desktop", desktop}, {"panel", c7("window")}, {"field", !console ? c7("alt_base") : c7("base")},
        {"text", c7("text")}, {"dim", c7("dim")}, {"border", !console ? c7("border") : c7("text")}, {"accent", !console ? c7("highlight") : c7("text")},
        {"onAccent", !console ? c7("highlight_text") : desktop}, {"danger", sc["dark"].truthy() ? "#ff6b5e" : "#b3261e"},
        {"font", !console ? face : mono}, {"monoFont", !console ? mono : face}, {"radius", py::str(sc["radius"])},
        {"borderWidth", console || sc["bevel"].truthy() ? "2" : "1"}, {"layout", console ? "console" : "card"},
        {"title", "ZORIA"}, {"greeting", ""}, {"clockFormat", "HH:mm"}, {"dateFormat", "dddd d MMMM"},
        // the clock and date drawn straight on the picture: white with a shadow on a dark preset's, the preset's own ink
        // with a light halo on a light one's (white could not be read on the tea house's paper or the morning sky)
        {"overPicture", sc["dark"].truthy() ? "#ffffff" : c7("text")}, {"overShadow", sc["dark"].truthy() ? "#80000000" : "#b3ffffff"}};
    // a bevelled look's fields: light on a light one, sunk into the dark on a dark one (SLAB WORKSPACE): a light
    // field under light text could not be read (seen on the login screen, 2026-12-05)
    if (sc["bevel"].truthy()) values[3].second = sc["dark"].truthy() ? desktop : look::mixLower(c7("window"), "#ffffff", 0.55);
    std::string out = "# Generated by ZORIA from the active preset (zoria-helper adapter sddm).\n[General]\n";
    for (auto& [k, v] : values) out += k + "=" + v + "\n";
    return out;
}

// the login screen's picture: the preset's pixel-art scene ("greeter", ROADMAP 20), else the lock screen's background
std::string wallpaper(const std::string& preset) {
    auto [key, sc] = look::resolve(preset, "", js::Value());
    const js::Value& lk = look::lockOf(key);
    std::string name = lk["greeter"].str();
    if (name.empty()) name = lk["background"].str();
    if (name.empty() || name == "screenshot") return "";
    std::string path = g_root + "/assets/wallpapers/" + name;
    std::error_code ec;
    return fs::is_regular_file(path, ec) ? path : "";
}

std::string stage(const std::string& preset, const std::string& dest) {
    const std::string picture = wallpaper(preset);
    const auto settings = conf(preset, "", picture.empty() ? "" : "background.png", js::Value());
    std::error_code ec;
    fs::create_directories(dest, ec);
    if (ec) throw std::runtime_error("cannot create " + dest + ": " + ec.message());
    // Refresh only the theme files. Never recursively delete a caller-supplied directory.
    for (const auto* name : {"Main.qml", "metadata.desktop", "theme.conf"}) {
        const auto src = g_root + "/integrations/sddm/zoria/" + name;
        std::string data;
        if (!readFile(src, data) || data.empty() || !writeFileAtomic(dest + "/" + name, data))
            throw std::runtime_error("cannot stage " + src);
    }
    std::string data;
    if ((!picture.empty() && !readFile(picture, data)) || !writeFileAtomic(dest + "/background.png", data)
        || !writeFileAtomic(dest + "/theme.conf.user", settings))
        throw std::runtime_error("cannot stage the login picture and colours in " + dest);
    return dest;
}

static bool writable(const std::string& path) {
    std::error_code ec;
    return fs::is_regular_file(path, ec) && access(path.c_str(), W_OK) == 0;
}
// a test session (ZORIA_TEST=1) never repaints the machine's own login screens: once their files are the user's, every
// preset a test applied landed on the real SDDM theme (seen 2026-12-05); tests pass a directory of their own instead
static bool systemWide(const std::string& path) {
    const char* test = getenv("ZORIA_TEST");
    return test && std::string(test) == "1" && (path.rfind("/usr/", 0) == 0 || path.rfind("/etc/", 0) == 0);
}

// write in place: the file belongs to the user, its directory (root's) may not take a new one
static bool overwrite(const std::string& path, const std::string& text) {
    FILE* f = fopen(path.c_str(), "w");
    if (!f) return false;
    bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
    return fclose(f) == 0 && ok;
}
static bool copyInto(const std::string& from, const std::string& to) {
    std::string data;
    return readFile(from, data) && overwrite(to, data);
}

std::string sync(const std::string& preset, const std::string& appearance, const js::Value& palette,
                 const std::string& installed) {
    std::string target = installed + "/theme.conf.user", back = installed + "/background.png";
    if (systemWide(installed) || !writable(target)) return "";
    std::string picture = wallpaper(preset);
    bool use = !picture.empty() && writable(back);
    if (use && !copyInto(picture, back)) return "";
    if (!overwrite(target, conf(preset, appearance, use ? "background.png" : "", palette))) return "";
    return target;
}

std::string greeterSync(const std::string& preset, const std::string& appearance, const js::Value& palette,
                        const std::string& target) {
    if (systemWide(target) || !writable(target)) return "";
    std::string back = target.substr(0, target.rfind('/') + 1) + "greeter-background.png";
    std::string picture = wallpaper(preset);
    bool use = !picture.empty() && writable(back);
    if (use) copyInto(picture, back);
    overwrite(target, conf(preset, appearance, use ? back : "", palette));
    return target;
}

}  // namespace login

namespace keysheet {

static const std::vector<std::pair<std::string, std::string>> LABELS = {
    {"ui:launcher", "launcher"}, {"ui:control", "CONTROL — system menu and quick settings"}, {"ui:admin", "settings (TUNER)"},
    {"ui:help", "this key sheet"}, {"ui:workspaces", "window switcher"}, {"ui:clipboard", "clipboard history"},
    {"shot:region-clip", "screenshot region → clipboard"}, {"shot:full", "screenshot full screen"}, {"bug:report", "bug report → ~/zoria-bugs"},
    {"shot:ocr", "text in a region → clipboard"}, {"switch:next", "window list: next"}, {"switch:prev", "window list: previous"},
    {"rec:screen", "screen recording on/off"}};
static const std::vector<std::pair<std::string, std::string>> WM = {
    {"close", "close window"}, {"fullscreen", "toggle fullscreen"}, {"float", "toggle floating / tiling"}, {"focus", "move focus {0}"},
    {"move", "move window {0}"}, {"workspace", "go to workspace {0}"}, {"sendto", "send window to workspace {0}"}, {"cycle", "switch windows ({0})"}};
static const std::vector<std::pair<std::string, std::string>> MEDIA = {
    {"SOURCE", "microphone mute"}, {"set-volume", "volume"}, {"set-mute", "mute"}, {" s ", "brightness"}, {"play-pause", "play / pause"},
    {"next", "next track"}, {"previous", "previous track"}};

static const std::string* find(const std::vector<std::pair<std::string, std::string>>& table, const std::string& k) {
    for (auto& [a, b] : table) if (a == k) return &b;
    return nullptr;
}

// the names the shell gives its own actions and panels (services/Shortcuts.qml, services/Panels.qml)
static const std::vector<std::pair<std::string, std::string>>& shellLabels() {
    static std::vector<std::pair<std::string, std::string>> out;
    static bool read = false;
    if (read) return out;
    read = true;
    auto add = [&](const std::string& k, const std::string& v) {
        for (auto& p : out) if (p.first == k) { p.second = v; return; }
        out.push_back({k, v});
    };
    std::string text = readFile(g_root + "/services/Shortcuts.qml");
    std::regex action(R"re(id: "([^"]+)", *label: "([^"]+)")re");
    for (std::sregex_iterator it(text.begin(), text.end(), action), end; it != end; ++it) add((*it)[1], (*it)[2]);
    text = readFile(g_root + "/services/Panels.qml");
    std::regex panel(R"re(\{ key: "([^"]+)", *label: "([^"]+)")re");
    for (std::sregex_iterator it(text.begin(), text.end(), panel), end; it != end; ++it) add("panel:" + (*it)[1].str(), (*it)[2].str() + " panel");
    return out;
}

static std::string firstWord(const std::string& s) { auto w = splitWs(s); return w.empty() ? "" : w[0]; }

std::string label(const keys::Action& a) {
    std::string kind = a.size() > 0 ? a[0].str() : "", what = a.size() > 1 ? py::str(a[1]) : "";
    if (kind == "qs" || kind == "hold") {
        if (startsWith(what, "fkey:")) return "function key " + what.substr(5) + " (text-mode presets)";
        if (auto l = find(LABELS, what); l && !l->empty()) return *l;
        if (auto l = find(shellLabels(), what); l && !l->empty()) return *l;
        return what;
    }
    if (kind == "exec") {
        if (what.find("lock.sh") != std::string::npos) return "lock the screen";
        std::string w = firstWord(what);
        return "run " + w.substr(w.rfind('/') == std::string::npos ? 0 : w.rfind('/') + 1);
    }
    if (kind == "media") {
        std::string word;
        bool found = false;
        for (auto& [k, v] : MEDIA) if (what.find(k) != std::string::npos) { word = v; found = true; break; }
        if (!found) word = firstWord(what);
        return word + (endsWith(what, "+") ? " up" : endsWith(what, "-") ? " down" : "");
    }
    std::string to = a.size() > 2 ? py::str(a[2]) : "";
    static const std::map<std::string, std::string> SIDE = {{"prev", "on the left"}, {"next", "on the right"}, {"left", "on the left"}, {"right", "on the right"}, {"up", "above"}, {"down", "below"}};
    if (kind == "wm" && SIDE.count(to)) {
        if (what == "workspace") return "go to the workspace " + SIDE.at(to);
        if (what == "sendto") return "take the window to the workspace " + SIDE.at(to);
    }
    const std::string* f = find(WM, what);
    std::string text = f ? *f : what;
    size_t p = text.find("{0}");
    if (p != std::string::npos) text.replace(p, 3, a.size() > 2 ? py::str(a[2]) : "");
    return text;
}

// Wayfire: where windows stack, Super and an arrow alone move the window (tools/helper/adapters/wayfire.cpp)
static std::string wayfireArrow(const std::string& key, const keys::Action& a) {
    if (!getenv("WAYFIRE_SOCKET") || a.size() < 3 || a[0].str() != "wm" || py::str(a[1]) != "focus") return "";
    std::string d = py::str(a[2]);
    if (key != "Meta+Left" && key != "Meta+Right" && key != "Meta+Up" && key != "Meta+Down") return "";
    std::string does = d == "up" ? "the window fills the screen" : d == "down" ? "the window gets its own size back" : "the window to the " + d + " half";
    return does + " (where windows tile: move focus " + d + ")";
}

js::Value sheet() {
    js::Value user = js::Value::array();
    std::string text;
    if (readFile(configHome() + "/zoria/shortcuts.json", text)) {
        try { user = js::parse(text); } catch (const std::exception&) {}
    }
    js::Value out = js::Value::array();
    for (auto& [k, a] : keys::merged(user)) {
        std::string key = k;
        for (auto [from, to] : {std::pair<const char*, const char*>{"comma", ","}, std::pair<const char*, const char*>{"slash", "/"}})
            for (size_t p = 0; (p = key.find(from, p)) != std::string::npos; p += strlen(to)) key.replace(p, strlen(from), to);
        std::string arrow = wayfireArrow(k, a);
        out.push(js::Value::object().set("key", key).set("label", arrow.empty() ? label(a) : arrow));
    }
    return out;
}

}  // namespace keysheet
