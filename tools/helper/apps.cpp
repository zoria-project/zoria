// apps.cpp — the default applications, chosen from what is installed (Settings → Default apps), the freedesktop.org way:
// an application offers itself for a kind of file through MimeType= in its desktop entry (Desktop Entry Specification),
// and the choice is kept in mimeapps.list (MIME Applications Specification) by xdg-mime, where every other program
// looks it up too. The terminal has no MIME type: the choices are the entries in the TerminalEmulator category and the
// choice goes first in xdg-terminals.list (the xdg-terminal-exec proposal); the shell keeps its command as well.
//
//   revish-helper apps choices          {"browser": {"label", "current", "choices": [{"id", "name", "icon", "exec"}]}, …}
//   revish-helper apps set KEY ID       makes ID.desktop the default for KEY; prints {"key", "id", "exec"}
#include "apps.hpp"
#include "common.hpp"
#include "json.hpp"

#include <algorithm>
#include <cstdio>
#include <map>
#include <set>

using namespace helper;

namespace defaultapps {

// mimes[0] is the type that makes an application a choice; `family` is the prefix of everything else that goes with it:
// the picture viewer chosen opens every kind of picture it says it can, not only PNG
struct Kind { std::string key, label; std::vector<std::string> mimes; std::string category; std::string family; };
static const std::vector<Kind> KINDS = {
    {"browser", "Web browser", {"x-scheme-handler/https", "x-scheme-handler/http", "text/html", "application/xhtml+xml"}, "", ""},
    {"email", "Email", {"x-scheme-handler/mailto"}, "", ""},
    {"fileManager", "File manager", {"inode/directory"}, "", ""},
    {"terminal", "Terminal", {}, "TerminalEmulator", ""},
    {"textEditor", "Text editor", {"text/plain"}, "", "text/"},
    {"imageViewer", "Image viewer", {"image/png"}, "", "image/"},
    {"videoPlayer", "Video player", {"video/mp4"}, "", "video/"},
    {"musicPlayer", "Music player", {"audio/mpeg"}, "", "audio/"},
    {"pdfViewer", "PDF viewer", {"application/pdf"}, "", ""},
};

struct Entry { std::string id, name, icon, exec; std::set<std::string> mimes, categories; };

static std::vector<std::string> appDirs() {
    std::vector<std::string> out;
    std::string home = env("XDG_DATA_HOME", env("HOME") + "/.local/share");
    out.push_back(home + "/applications");
    for (auto& d : split(env("XDG_DATA_DIRS", "/usr/local/share:/usr/share"), ':')) if (!d.empty()) out.push_back(d + "/applications");
    return out;
}

// Exec= without its field codes (%u, %F …): the command the shell can start by itself
static std::string plainExec(const std::string& exec) {
    std::string out;
    for (size_t i = 0; i < exec.size(); i++) {
        if (exec[i] == '%' && i + 1 < exec.size()) { if (exec[i + 1] == '%') out += '%'; i++; continue; }
        out += exec[i];
    }
    return trim(out);
}

// every application entry that may be shown, the first directory winning (as the specification says)
static std::vector<Entry> entries() {
    std::vector<Entry> out;
    std::set<std::string> seen;
    for (auto& dir : appDirs()) {
        auto names = listDir(dir);
        std::sort(names.begin(), names.end());
        for (auto& f : names) {
            if (!endsWith(f, ".desktop") || seen.count(f)) continue;
            seen.insert(f);
            auto ini = readIni(readFile(dir + "/" + f));
            auto get = [&](const char* k) { return trim(iniGet(ini, "Desktop Entry", k)); };
            if (get("Type") != "Application" || lower(get("NoDisplay")) == "true" || lower(get("Hidden")) == "true" || get("Exec").empty()) continue;
            Entry e;
            e.id = f, e.name = get("Name").empty() ? f.substr(0, f.size() - 8) : get("Name"), e.icon = get("Icon"), e.exec = plainExec(get("Exec"));
            for (auto& m : split(get("MimeType"), ';')) if (!trim(m).empty()) e.mimes.insert(trim(m));
            for (auto& c : split(get("Categories"), ';')) if (!trim(c).empty()) e.categories.insert(trim(c));
            out.push_back(e);
        }
    }
    std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) { return lower(a.name) < lower(b.name); });
    return out;
}

static std::string terminalsList() { return env("XDG_CONFIG_HOME", env("HOME") + "/.config") + "/xdg-terminals.list"; }

static std::string current(const Kind& k) {
    if (k.mimes.empty()) {                                   // the terminal: the first entry of xdg-terminals.list
        for (auto& l : split(readFile(terminalsList()), '\n')) { std::string t = trim(l); if (!t.empty() && t[0] != '#') return t; }
        return "";
    }
    return trim(run({"xdg-mime", "query", "default", k.mimes[0]}));
}

static bool offers(const Entry& e, const Kind& k) {
    if (k.mimes.empty()) return e.categories.count(k.category) > 0;
    return e.mimes.count(k.mimes[0]) > 0;
}

static js::Value row(const Entry& e) {
    return js::Value::object().set("id", e.id).set("name", e.name).set("icon", e.icon).set("exec", e.exec);
}

static int choices() {
    auto all = entries();
    js::Value out = js::Value::object();
    for (auto& k : KINDS) {
        js::Value list = js::Value::array();
        for (auto& e : all) if (offers(e, k)) list.push(row(e));
        out.set(k.key, js::Value::object().set("label", k.label).set("current", current(k)).set("choices", list));
    }
    printf("%s\n", js::dump(out).c_str());
    return 0;
}

static int set(const std::string& key, const std::string& id) {
    const Kind* k = nullptr;
    for (auto& x : KINDS) if (x.key == key) k = &x;
    if (!k) { fprintf(stderr, "revish-helper apps: no kind called %s\n", key.c_str()); return 2; }
    const Entry* e = nullptr;
    auto all = entries();
    for (auto& x : all) if (x.id == id) e = &x;
    if (!e || id.find('/') != std::string::npos) { fprintf(stderr, "revish-helper apps: %s is not an installed application\n", id.c_str()); return 1; }
    if (!offers(*e, *k)) { fprintf(stderr, "revish-helper apps: %s does not offer itself as a %s\n", id.c_str(), lower(k->label).c_str()); return 1; }
    if (k->mimes.empty()) {
        std::string text = id + "\n";
        for (auto& l : split(readFile(terminalsList()), '\n')) if (!trim(l).empty() && trim(l) != id) text += trim(l) + "\n";
        if (!writeFileAtomic(terminalsList(), text)) { fprintf(stderr, "revish-helper apps: cannot write %s\n", terminalsList().c_str()); return 1; }
    } else {
        // every type of the kind that the application says it opens: the named ones, and the whole family (every
        // picture, every sound, every film); never one it did not offer itself for. text/html stays the browser's.
        std::vector<std::string> types;
        for (auto& m : k->mimes) if (m == k->mimes[0] || e->mimes.count(m)) types.push_back(m);
        if (!k->family.empty())
            for (auto& m : e->mimes)
                if (startsWith(m, k->family) && m != "text/html" && std::find(types.begin(), types.end(), m) == types.end()) types.push_back(m);
        int status = 0;
        std::vector<std::string> argv = {"xdg-mime", "default", id};
        argv.insert(argv.end(), types.begin(), types.end());
        run(argv, 15000, &status);
        if (status != 0) { fprintf(stderr, "revish-helper apps: xdg-mime refused %s\n", id.c_str()); return 1; }
    }
    printf("%s\n", js::dump(js::Value::object().set("key", key).set("id", id).set("exec", e->exec)).c_str());
    return 0;
}

int main(const std::vector<std::string>& args) {
    if (args.size() == 1 && args[0] == "choices") return choices();
    if (args.size() == 3 && args[0] == "set") return set(args[1], args[2]);
    fprintf(stderr, "usage: revish-helper apps choices | set KEY ID.desktop\n");
    return 2;
}

}  // namespace defaultapps
