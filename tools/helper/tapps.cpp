// tapps.cpp — terminal programs as applications of their own (Settings → Apps → Terminal apps): a window with the
// program's own name and icon, in the preset's colours, and no sign of a terminal around it.
//   zoria-helper tapps list                  JSON: { terminal, apps: [{ id, name, comment, icon, on, own }] }
//   zoria-helper tapps on|off ID             an installed program (Terminal=true in its entry) as an application, or not
//   zoria-helper tapps add NAME COMMAND      one that has no entry; own ones are taken out with: remove ID
//   zoria-helper tapps look BG FG ACCENT CRITICAL AMBER FONT    the colours all of them share; open windows follow
// An installed program's entry is not touched: one of the same name in ~/.local/share/applications is read instead of
// it, so every launcher shows the program once. An entry of yours in that place is kept in zoria/terminal-apps beside it
// and put back by "off". Files made here carry X-Zoria-TUI=true (as Weles's and `zoria tapp`'s do); no other is changed.
#include "common.hpp"
#include "parts.hpp"
#include "term.hpp"

#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <map>
#include <stdexcept>

using namespace helper;

namespace tapps {

static const std::string MARK = "X-Zoria-TUI=true";

static std::string dataHome() { std::string d = env("XDG_DATA_HOME"); return d.empty() ? env("HOME") + "/.local/share" : d; }
static std::string mine() { return dataHome() + "/applications"; }
static std::string aside() { return dataHome() + "/zoria/terminal-apps"; }
static std::string lookFile() {        // the login's own state folder, the same one for every profile
    std::string base = env("ZORIA_BASE_STATE_HOME");
    return (base.empty() ? stateHome() : base) + "/zoria/terminal-apps.toml";
}
static std::string inPath(const std::string& program) {
    if (program.find('/') != std::string::npos) return program[0] == '/' && access(program.c_str(), X_OK) == 0 ? program : "";
    for (auto& d : split(env("PATH", "/usr/local/bin:/usr/bin"), ':'))
        if (!d.empty() && d[0] == '/' && access((d + "/" + program).c_str(), X_OK) == 0) return d + "/" + program;
    return "";
}

using Entry = std::map<std::string, std::string>;
static Entry entryOf(const std::string& text) {
    Entry e;
    bool in = false;
    for (auto& raw : split(text, '\n')) {
        std::string line = trim(raw);
        if (startsWith(line, "[")) { if (in) break; in = line == "[Desktop Entry]"; continue; }
        auto eq = line.find('=');
        if (in && eq != std::string::npos && line[0] != '#') e.emplace(trim(line.substr(0, eq)), trim(line.substr(eq + 1)));
    }
    return e;
}
static bool made(const std::string& text) { return entryOf(text).count("X-Zoria-TUI") > 0; }
static bool offers(const Entry& e) {
    auto is = [&](const char* k, const char* v) { auto it = e.find(k); return it != e.end() && it->second == v; };
    auto t = e.find("TryExec");
    return is("Type", "Application") && is("Terminal", "true") && !is("NoDisplay", "true") && !is("Hidden", "true") && e.count("Exec") && e.count("Name") &&
           (t == e.end() || !inPath(t->second).empty());
}

// an argument of an Exec line, as `zoria tapp` writes it
static std::string quoted(const std::string& arg) {
    std::string out;
    for (char c : arg) {
        if (c == '%') out += "%%";
        else if (c == '"' || c == '`' || c == '$') { out += "\\\\"; out += c; }
        else if (c == '\\') out += "\\\\\\\\";
        else out += c;
    }
    return "\"" + out + "\"";
}
static std::string windowed(const std::string& terminal, const std::string& id, const std::string& name) {
    std::string out;
    for (auto& a : std::vector<std::string>{terminal, "--config-file", lookFile(), "--class", id, "--title", name, "-o", "window.dynamic_title=false", "-e"})
        out += quoted(a) + " ";
    return out;
}
static std::string plainName(const std::string& s) {     // a value's own escapes taken out: it is written into another one
    std::string out;
    for (char c : s) if (c != '\\' && (unsigned char)c >= 32) out += c;
    return out;
}

static std::string asApp(const std::string& text, const std::string& terminal, const std::string& id) {
    const std::string head = windowed(terminal, id, plainName(entryOf(text)["Name"]));
    std::string out;
    auto lines = split(text, '\n');
    while (!lines.empty() && lines.back().empty()) lines.pop_back();
    bool main = false;
    for (auto& raw : lines) {
        std::string line = trim(raw);
        if (startsWith(line, "[")) {
            main = line == "[Desktop Entry]";
            out += line + "\n";
            if (main) out += MARK + "\nStartupWMClass=" + id + "\nTerminal=false\n";
            continue;
        }
        auto eq = line.find('=');
        std::string key = eq == std::string::npos ? "" : trim(line.substr(0, eq));
        if (main && (key == "Terminal" || key == "StartupWMClass" || key == "DBusActivatable" || key == "X-Zoria-TUI")) continue;
        if (key == "Exec") out += "Exec=" + head + trim(line.substr(eq + 1)) + "\n";
        else out += line + "\n";
    }
    return out;
}

static bool goodId(const std::string& id) {
    return !id.empty() && id.size() < 200 && id[0] != '.' &&
           std::all_of(id.begin(), id.end(), [](unsigned char c) { return isalnum(c) || c == '.' || c == '_' || c == '-' || c == '+'; });
}
// where the program's own entry is: yours (or the one kept aside), else the first of the system's
static std::string sourceOf(const std::string& id) {
    std::string text, own = mine() + "/" + id + ".desktop", kept = aside() + "/" + id + ".desktop";
    if (readFile(own, text) && !made(text)) return own;
    if (exists(kept)) return kept;
    for (auto& d : split(env("XDG_DATA_DIRS", "/usr/local/share:/usr/share"), ':'))
        if (!d.empty() && exists(d + "/applications/" + id + ".desktop")) return d + "/applications/" + id + ".desktop";
    return "";
}

static std::string stem(const std::string& file) { return file.substr(0, file.size() - 8); }

static int list() {
    std::map<std::string, bool> ids;
    std::vector<std::string> dirs = {mine(), aside()};
    for (auto& d : split(env("XDG_DATA_DIRS", "/usr/local/share:/usr/share"), ':')) if (!d.empty()) dirs.push_back(d + "/applications");
    for (auto& d : dirs) for (auto& f : listDir(d)) if (endsWith(f, ".desktop") && goodId(stem(f))) ids[stem(f)] = true;
    std::vector<std::pair<std::string, js::Value>> rows;
    for (auto& [id, _] : ids) {
        std::string text, now;
        const bool on = readFile(mine() + "/" + id + ".desktop", now) && made(now), own = startsWith(id, "zoria-tui-") && on;
        if (!own && !readFile(sourceOf(id), text)) continue;
        Entry e = entryOf(own ? now : text);
        if (!own && !offers(e)) continue;
        rows.push_back({lower(e["Name"]), js::Value::object().set("id", id).set("name", e["Name"])
            .set("comment", e.count("GenericName") ? e["GenericName"] : e["Comment"]).set("icon", e["Icon"]).set("on", on).set("own", own)});
    }
    std::sort(rows.begin(), rows.end(), [](auto& a, auto& b) { return a.first < b.first; });
    js::Value apps = js::Value::array();
    for (auto& r : rows) apps.push(r.second);
    printf("%s\n", js::dump(js::Value::object().set("terminal", !inPath("alacritty").empty()).set("apps", apps)).c_str());
    return 0;
}

static void need(bool ok, const char* why) { if (!ok) throw std::runtime_error(why); }
static std::string alacritty() {
    std::string t = inPath("alacritty");
    need(!t.empty(), "Install Alacritty: it draws these windows.");
    return t;
}

static void turnOn(const std::string& id) {
    const std::string to = mine() + "/" + id + ".desktop", from = sourceOf(id);
    std::string text;
    need(!from.empty() && readFile(from, text) && offers(entryOf(text)), "That is not an installed terminal program.");
    const std::string app = asApp(text, alacritty(), id);
    if (from == to) {
        need(makeDirs(aside()) && rename(to.c_str(), (aside() + "/" + id + ".desktop").c_str()) == 0, "Your own entry could not be kept aside.");
    }
    if (makeDirs(mine()) && writeFileAtomic(to, app)) return;
    if (from == to) rename((aside() + "/" + id + ".desktop").c_str(), to.c_str());
    need(false, "The entry could not be written.");
}
static void turnOff(const std::string& id) {
    const std::string at = mine() + "/" + id + ".desktop", kept = aside() + "/" + id + ".desktop";
    std::string text;
    need(readFile(at, text) && made(text), "That program is not an application of its own.");
    need((exists(kept) ? rename(kept.c_str(), at.c_str()) : unlink(at.c_str())) == 0, "The entry could not be taken out.");
}

// words, with "…" and '…' kept together; nothing is expanded
static std::vector<std::string> words(const std::string& line) {
    std::vector<std::string> out;
    std::string word;
    char in = 0;
    bool any = false;
    for (char c : line) {
        if (in) { if (c == in) in = 0; else word += c; }
        else if (c == '"' || c == '\'') { in = c; any = true; }
        else if (c == ' ' || c == '\t') { if (any || !word.empty()) out.push_back(word); word.clear(); any = false; }
        else word += c;
    }
    need(!in, "A quote is not closed.");
    if (any || !word.empty()) out.push_back(word);
    return out;
}
static bool printable(const std::string& s) { return std::none_of(s.begin(), s.end(), [](unsigned char c) { return c < 32 || c == 127; }); }

static void add(const std::string& rawName, const std::string& command) {
    const std::string name = trim(rawName);
    need(!name.empty() && name.size() <= 80 && printable(name) && name.find('\\') == std::string::npos, "Give it a name of one line, up to 80 characters.");
    need(printable(command), "The command has to be one line.");
    auto argv = words(command);
    need(!argv.empty(), "Say which program it starts.");
    const std::string program = inPath(argv[0]);
    if (program.empty()) throw std::runtime_error("There is no program called " + argv[0] + ".");
    // the same name for the file as Weles and `zoria tapp` give it, so they know it too
    const std::string id = "zoria-tui-" + run({"sh", "-c", "printf %s \"$1\" | sha256sum", "sh", name}).substr(0, 20), at = mine() + "/" + id + ".desktop";
    need(id.size() == 30, "The name could not be used.");
    need(!exists(at), "There is one with that name already.");
    std::string exec = windowed(alacritty(), id, name);
    argv[0] = program;
    for (size_t i = 0; i < argv.size(); i++) exec += (i ? " " : "") + quoted(argv[i]);
    need(makeDirs(mine()) && writeFileAtomic(at, "[Desktop Entry]\nType=Application\n" + MARK + "\nName=" + name + "\nIcon=utilities-terminal\nExec=" + exec +
                                             "\nTerminal=false\nStartupWMClass=" + id + "\nCategories=Utility;\nKeywords=TUI;Terminal;ZORIA;\n"),
         "The entry could not be written.");
}

static void look(const std::vector<std::string>& a) {
    std::string font;
    for (char c : a[6]) if (c != '"' && c != '\\' && (unsigned char)c >= 32) font += c;
    const std::string at = lookFile(), text = "# Terminal apps' windows (Settings, Terminal apps). Written again with every look; your alacritty.toml is not used by them.\n"
        "[general]\nlive_config_reload = true\n[window]\npadding = { x = 14, y = 12 }\ndynamic_padding = true\ndynamic_title = false\n[font]\nsize = 11.5\nnormal = { family = \"" + font +
        "\" }\n[cursor]\nstyle = { shape = \"Block\", blinking = \"Off\" }\n" + term::toml(term::palette(a[1], a[2], a[3], a[4], a[5]));
    if (readFile(at) != text) need(makeDirs(at.substr(0, at.rfind('/'))) && writeFileAtomic(at, text), "The look could not be written.");
    for (auto& f : listDir(mine())) {
        if (!endsWith(f, ".desktop")) continue;
        const std::string path = mine() + "/" + f;
        std::string t;
        if (!readFile(path, t) || !made(t)) continue;
        if (startsWith(f, "zoria-tui-")) {                                 // made by Weles or `zoria tapp`: the same look
            const std::string was = "alacritty\" \"--class\" ";
            auto p = t.find(was);
            if (p != std::string::npos) writeFileAtomic(path, t.substr(0, p) + "alacritty\" \"--config-file\" " + quoted(at) + " \"--class\" " + t.substr(p + was.size()));
        } else if (sourceOf(stem(f)).empty()) unlink(path.c_str());          // the program was taken off the machine
    }
}

int main(const std::vector<std::string>& args) {
    try {
        const std::string op = args.empty() ? "" : args[0];
        if (op == "list" && args.size() == 1) return list();
        if (op == "look" && args.size() == 7) { look(args); return 0; }
        if (op == "add" && args.size() == 3) { add(args[1], args[2]); return 0; }
        if ((op == "on" || op == "off" || op == "remove") && args.size() == 2) {
            need(goodId(args[1]) && startsWith(args[1], "zoria-tui-") == (op == "remove"), "Not a program shown here.");
            op == "on" ? turnOn(args[1]) : turnOff(args[1]);
            return 0;
        }
    } catch (const std::exception& e) {
        fprintf(stderr, "zoria-helper tapps: %s\n", e.what());
        return 1;
    }
    fprintf(stderr, "usage: zoria-helper tapps list | on ID | off ID | add NAME COMMAND | remove ID | look BG FG ACCENT CRITICAL AMBER FONT\n");
    return 2;
}

}  // namespace tapps
