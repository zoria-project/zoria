// ly.cpp — the Ly login screen (assets/ly.json): one plain look per preset with a big clock, written as a COMPLETE config.ini
// (it replaces the whole file) plus a language file with the two prompts renamed. Ly's files live in /etc/ly, so this only
// renders them; scripts/install-ly.sh stages them and prints the root commands. What is yours and not look (battery id,
// power commands and keys, numlock, auth_fails, ...) is carried over from the current config.ini. Colours are 0xSSRRGGBB.
#include "ly.hpp"

#include <map>
#include <set>
#include "../testhooks.hpp"

using namespace helper;

namespace ly {

static const js::Value& data() {
    static js::Value d = js::parse(readFile(g_root + "/assets/ly.json"));
    return d;
}

static std::string c(const std::string& hex) {
    std::string h = hex;
    while (!h.empty() && h[0] == '#') h.erase(0, 1);
    for (auto& ch : h) ch = char(toupper((unsigned char)ch));
    return "0x00" + h;
}

static std::string keyOf(const std::string& preset) {
    std::string k = lower(trim(preset));
    for (auto& ch : k) if (ch == ' ') ch = '-';
    const js::Value& aliases = tokens::data()["aliases"];
    return aliases.has(k) ? aliases[k].str() : k;
}

static const js::Value& lookOf(const std::string& preset) { return data()["looks"][keyOf(preset)]; }

std::vector<std::pair<std::string, std::string>> keys(const std::string& preset) {
    const js::Value& look = lookOf(preset);
    if (!look.isObj()) return {};
    auto l = [&](const char* k) { return look[k].str(); };
    return {{"animation", "none"}, {"bg", c(l("bg"))}, {"fg", c(l("fg"))}, {"border_fg", c(l("border"))}, {"error_fg", c(l("error"))},
            {"error_bg", c(l("bg"))}, {"hide_borders", "false"}, {"blank_box", "true"}, {"text_in_center", "true"}, {"box_title", l("title")},
            {"initial_info_text", l("info")}, {"clock", l("clock")}, {"asterisk", l("asterisk")}, {"lang", l("lang")},
            {"hide_key_hints", "false"}, {"hide_version_string", "true"}};
}

std::string langName(const std::string& preset) {
    const js::Value& look = lookOf(preset);
    return look.isObj() ? look["lang"].str() : "en";
}

// the lines of a text, each with where it starts; a last line without "\n" counts too
static std::vector<std::pair<size_t, std::string>> lines(const std::string& text) {
    std::vector<std::pair<size_t, std::string>> out;
    size_t start = 0;
    while (start <= text.size()) {
        size_t nl = text.find('\n', start);
        if (nl == std::string::npos) { out.push_back({start, text.substr(start)}); break; }
        out.push_back({start, text.substr(start, nl - start)});
        start = nl + 1;
    }
    return out;
}

std::string lang(const std::string& preset, const std::string* base) {
    const js::Value& look = lookOf(preset);
    if (!look.isObj()) return "";
    std::string text = base ? *base : readFile("/etc/ly/lang/en.ini");
    for (auto name : {"login", "password"}) {
        std::string prefix = std::string(name) + " = ", value = look[name].str();
        std::string out;
        bool found = false;
        auto ls = lines(text);
        for (size_t i = 0; i < ls.size(); i++) {
            const std::string& line = ls[i].second;
            bool last = i + 1 == ls.size();
            if (startsWith(line, prefix)) { found = true; out += prefix + value; }
            else out += line;
            if (!last) out += "\n";
        }
        text = found ? out : text + prefix + value + "\n";
    }
    return text;
}

static std::map<std::string, std::string> parse(const std::string& text) {
    std::map<std::string, std::string> out;
    for (auto& [at, line] : lines(text)) {
        size_t eq = line.find(" = ");
        if (eq == std::string::npos || eq == 0) continue;
        std::string k = line.substr(0, eq);
        bool ok = true;
        for (char ch : k) if (!(islower((unsigned char)ch) || isdigit((unsigned char)ch) || ch == '_')) ok = false;
        if (ok) out[k] = line.substr(eq + 3);
    }
    return out;
}

static std::string rstrip(std::string s) {
    while (!s.empty() && isspace((unsigned char)s.back())) s.pop_back();
    return s;
}

static std::string sections(const std::string& text) {
    for (auto& [at, line] : lines(text))
        if (startsWith(line, "[cmd:") || startsWith(line, "[lbl:")) return rstrip(text.substr(at)) + "\n";
    return "";
}

std::string full(const std::string& preset, const std::string& current) {
    auto look = keys(preset);
    if (look.empty()) return "";
    auto have = parse(current);
    std::set<std::string> carried;
    for (auto& k : data()["carried"].a) carried.insert(k.str());
    std::map<std::string, std::string> values;
    for (auto& g : data()["groups"].a)
        for (auto& item : g[1].a) {
            std::string k = item[0].str();
            values[k] = carried.count(k) && have.count(k) ? have[k] : item[1].str();
        }
    for (auto& [k, v] : data()["simple"].o) values[k] = v.str();
    for (auto& [k, v] : look) values[k] = v;
    std::vector<std::string> out = {"# ReviSH login: " + preset + ". Written from scratch by revish-helper (adapter ly); it replaces the whole file.",
                                    "# Colours are 0xSSRRGGBB (style byte, red, green, blue). Everything outside \"Look\" and \"Animation\" is yours,",
                                    "# carried over from the config that was installed when this was made."};
    for (auto& g : data()["groups"].a) {
        out.push_back("\n# --- " + g[0].str());
        for (auto& item : g[1].a) out.push_back(item[0].str() + " = " + values[item[0].str()]);
    }
    std::string extra = sections(current);
    if (!extra.empty()) out.push_back("\n# --- your custom commands and labels, kept as they were\n" + rstrip(extra));
    std::string text;
    for (size_t i = 0; i < out.size(); i++) text += (i ? "\n" : "") + out[i];
    return text + "\n";
}

}  // namespace ly

// ------------------------------------------------------------------------------------------- tests (testhooks.hpp)
namespace {
testhooks::Add yh1("ly.parse", [](const js::Value& a) {
    js::Value out = js::Value::object();
    for (auto& [k, v] : ly::parse(testhooks::S(a[0]))) out.set(k, v);
    return out;
});
}  // namespace
