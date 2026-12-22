// styx.cpp — what can be done with a thing: its kind and, by STYX's rules, what each verb would do (services/Things.qml
// makes the right-click menus of it). The same rules and the same code as zoriafs (tools/fs/plumber.hpp), but nothing is
// mounted, sent or logged, so it answers without the desktop filesystem too. The thing comes on stdin: it may be private,
// and arguments can be read by every program.
//   zoria-helper styx [--mount DIR]     < THING     one JSON object: kind, path, line, dir, items (verb, action, port, readers)
// A name without a folder (src/main.cpp:42) is looked up in the folders last opened in WELES.
#include "../fs/plumber.hpp"
#include "common.hpp"
#include "parts.hpp"

#include <cstdio>
#include <set>

namespace styx {
namespace fs = std::filesystem;

// WELES's recentFolders (its settings file, as Qt writes a list: a, "b, c", d)
static std::vector<std::string> recentFolders() {
    std::vector<std::string> out;
    const std::string cfg = helper::env("XDG_CONFIG_HOME", helper::env("HOME") + "/.config");
    for (const auto& line : helper::split(helper::readFile(cfg + "/zoria/weles.conf"), '\n')) {
        if (!helper::startsWith(line, "recentFolders=")) continue;
        std::string item;
        bool quoted = false;
        const std::string v = line.substr(14) + ",";
        for (char c : v) {
            if (c == '"') quoted = !quoted;
            else if (c == ',' && !quoted) {
                item = helper::trim(item);
                if (!item.empty() && item[0] == '/' && item.find('\\') == std::string::npos) out.push_back(item);
                item.clear();
            } else item += c;
        }
        break;
    }
    return out;
}

// a bare name that could be a file's: one word with a dot or a slash in it
static bool nameLike(const std::string& s) {
    return !s.empty() && s.size() <= 512 && s[0] != '/' && s[0] != '~' && s[0] != '-' && s.find_first_of(" \t\r\n") == std::string::npos &&
           s.find("://") == std::string::npos && s.find_first_of("./") != std::string::npos;
}

static bool isText(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    char buf[4096];
    in.read(buf, sizeof buf);
    return in.gcount() >= 0 && std::string(buf, size_t(in.gcount())).find('\0') == std::string::npos;
}

int main(const std::vector<std::string>& args) {
    std::string mount = helper::env("ZORIA_FS_MOUNT");
    for (size_t i = 0; i + 1 < args.size(); i++) if (args[i] == "--mount") mount = args[++i];
    const std::string raw = helper::readStdin();
    const std::string word = zoria::pTrim(raw);
    if (word.empty()) { puts("{}"); return 1; }

    std::error_code ec;
    zoria::PlumbRequest req = zoria::literalSelection(raw);
    if (req.kind.empty()) { req.kind = "text"; req.target = raw; }           // longer than STYX routes: text all the same
    std::string path, loc;
    // a file is one that is there; its name relative to this process's own folder means nothing
    if (req.kind == "file" && word[0] != '/' && word[0] != '~' && !helper::startsWith(word, "file://")) req.kind = "text";
    if (req.kind == "text" && nameLike(word)) {
        for (const auto& dir : recentFolders()) {
            const std::string full = dir + "/" + word;
            path = full;
            if (!fs::exists(full, ec) && !(zoria::splitFileLocation(full, path, loc) && fs::is_regular_file(path, ec))) continue;
            req.kind = "file";
            req.target = full;
            break;
        }
    }
    loc.clear();
    if (req.kind == "file") {
        path = req.target;
        if (!fs::exists(path, ec)) {
            if (!zoria::splitFileLocation(req.target, path, loc) || !fs::is_regular_file(path, ec)) { req.kind = "text"; path.clear(); loc.clear(); }
        }
    } else path.clear();
    const bool dir = !path.empty() && fs::is_directory(path, ec);
    const bool text = !path.empty() && !dir && isText(path);
    if (req.kind == "text") req.target = word.substr(0, 1024);               // the rules look at its beginning

    const auto rules = zoria::rulesInForce(helper::readFile(zoria::styxRulesPath()));
    std::vector<std::string> verbs = {"default", "edit", "open", "preview", "show", "download", "task", "note", "remind", "search",
                                      "send", "unlock", "lock", "sign", "verify", "notify", "block", "close", "minimize"};
    for (const auto& r : rules)                                              // the words only your rules have, after ZORIA's
        if (r.verb != "any" && r.verb != "clip" && r.verb != "nox" && std::find(verbs.begin(), verbs.end(), r.verb) == verbs.end())
            verbs.push_back(r.verb);
    verbs.push_back("clip");
    verbs.push_back("nox");

    // the programs reading a port now: "name<TAB>readers<TAB>delivered"
    std::map<std::string, long long> readers;
    if (!mount.empty())
        for (const auto& row : helper::split(helper::readFile(mount + "/styx/index"), '\n')) {
            const auto f = helper::split(row, '\t');
            if (f.size() >= 2) readers[f[0]] = atoll(f[1].c_str());
        }

    auto items = js::Value::array();
    std::set<std::string> seen;
    for (const auto& verb : verbs) {
        req.verb = verb;
        const auto m = zoria::matchPlumb(rules, req);
        if (!m.matched) continue;
        if (verb == "default" && m.action == "clip:set") continue;           // copying is offered once, at the end
        if (verb == "edit" && !text) continue;                               // a picture is not opened as text
        if (verb == "notify" && req.kind == "text") continue;                // for scripts: a notice of what is on screen says nothing
        if (dir && (m.action == "weles:open" || verb == "send" || verb == "lock" || verb == "unlock" || verb == "sign" || verb == "verify")) continue;
        if (!seen.insert(m.action).second) continue;
        items.push(js::Value::object().set("verb", verb).set("action", m.action).set("port", m.port)
                       .set("readers", m.port.empty() ? 0LL : readers[m.port]));
    }
    long long line = loc.size() > 1 ? atoll(loc.c_str() + 1) : 0;
    printf("%s\n", js::dump(js::Value::object().set("kind", req.kind).set("path", path).set("line", line)
                                .set("loc", loc).set("dir", dir).set("items", items)).c_str());
    return 0;
}

}  // namespace styx
