// kde.cpp — two tools for the machine around ZORIA (PRESETS D35; scripts/remove-kde-integration.py and
// install-icon-themes.py before them):
//
//   zoria-helper kde-cleanup [--apply]          what ZORIA (and, under its earlier names, RE-V1 and GITS) left in KDE:
//                                                without --apply the plan, as JSON; with it, everything identifiable is
//                                                moved into a backup with a manifest, the project's keys taken out of
//                                                kwinrc and kglobalshortcutsrc, Plasma's own launcher key and a panel
//                                                brought back. Whole KConfig files are never replaced; other themes stay.
//   zoria-helper icon-themes [--destination DIR]   the bundled upstream icon themes (assets/icon-themes) into
//                                                ~/.local/share/icons, each with its provenance; a theme already there
//                                                is kept
#include "kde.hpp"
#include "py.hpp"

#include <fcntl.h>
#include <fnmatch.h>
#include <poll.h>
#include <sys/wait.h>
#include <unistd.h>

#include <ctime>
#include <filesystem>
#include <regex>
#include <stdexcept>

using namespace helper;
namespace fs = std::filesystem;

namespace kde {

static std::string home() { return env("HOME"); }
static std::string config() { std::string c = env("XDG_CONFIG_HOME"); return c.empty() ? home() + "/.config" : c; }
static std::string data() { std::string d = env("XDG_DATA_HOME"); return d.empty() ? home() + "/.local/share" : d; }

// a program's exit status, stdout and stderr (subprocess.run, capture_output); -1 when it cannot be started
static int capture(const std::vector<std::string>& argv, std::string& out, std::string& err) {
    int po[2], pe[2], pc[2];
    if (pipe(po) || pipe(pe) || pipe2(pc, O_CLOEXEC)) return -1;
    pid_t pid = fork();
    if (pid < 0) { for (int* p : {po, pe, pc}) { close(p[0]); close(p[1]); } return -1; }
    if (pid == 0) {
        dup2(po[1], 1);
        dup2(pe[1], 2);
        close(po[0]); close(pe[0]); close(po[1]); close(pe[1]); close(pc[0]);
        int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0) dup2(devnull, 0);
        std::vector<char*> a;
        for (auto& s : argv) a.push_back(const_cast<char*>(s.c_str()));
        a.push_back(nullptr);
        execvp(a[0], a.data());
        char e = 1;
        if (write(pc[1], &e, 1)) {}
        _exit(127);
    }
    close(po[1]); close(pe[1]); close(pc[1]);
    char buf[4096];
    bool failed = read(pc[0], buf, 1) == 1;                   // the exec did not happen
    close(pc[0]);
    pollfd fds[2] = {{po[0], POLLIN, 0}, {pe[0], POLLIN, 0}};
    int open_ = 2;
    while (open_ > 0) {
        if (poll(fds, 2, -1) < 0) { if (errno == EINTR) continue; break; }
        for (int i = 0; i < 2; i++) {
            if (fds[i].fd < 0 || !(fds[i].revents & (POLLIN | POLLHUP))) continue;
            ssize_t n = read(fds[i].fd, buf, sizeof buf);
            if (n > 0) (i ? err : out).append(buf, size_t(n));
            else { close(fds[i].fd); fds[i].fd = -1; open_--; }
        }
    }
    int status = 0;
    waitpid(pid, &status, 0);
    if (failed) return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

struct Failed : std::runtime_error { using std::runtime_error::runtime_error; };

// subprocess.run(..., check=True) / an unstartable program: both stop everything
static std::string must(const std::vector<std::string>& argv, bool check, int* rcOut = nullptr, std::string* errOut = nullptr) {
    std::string out, err;
    int rc = capture(argv, out, err);
    if (rc == -1 && !exists(argv[0]) && !which(argv[0])) throw Failed("[Errno 2] No such file or directory: '" + argv[0] + "'");
    if (check && rc != 0) throw Failed("Command '" + argv[0] + "' returned non-zero exit status " + std::to_string(rc) + ".");
    if (rcOut) *rcOut = rc;
    if (errOut) *errOut = err;
    return out;
}

bool which(const std::string& name) {
    for (auto& d : split(env("PATH"), ':'))
        if (!d.empty() && access((d + "/" + name).c_str(), X_OK) == 0) return true;
    return false;
}

static std::string pyStrip(const std::string& s) {
    size_t b = s.find_first_not_of(" \t\n\r\v\f"), e = s.find_last_not_of(" \t\n\r\v\f");
    return b == std::string::npos ? "" : s.substr(b, e - b + 1);
}

// --------------------------------------------------------------------------------------------- kde-cleanup
// pathlib's order: component by component
static bool pathLess(const std::string& a, const std::string& b) {
    std::vector<std::string> pa, pb;
    for (auto& p : fs::path(a)) pa.push_back(p.string());
    for (auto& p : fs::path(b)) pb.push_back(p.string());
    return pa < pb;
}

static std::vector<std::string> ownedPaths() {
    std::vector<std::pair<std::string, std::vector<std::string>>> where = {
        {config() + "/autostart", {"gits-unix-quickshell.desktop", "re-v1-quickshell.desktop", "revish-quickshell.desktop", "zaiac-quickshell.desktop", "zoria-quickshell.desktop"}},
        {data() + "/kwin/scripts", {"gits-shortcuts", "gits-user", "re-v1-shortcuts", "re-v1-user", "revish-shortcuts", "revish-user", "zaiac-shortcuts", "zaiac-user", "zoria-shortcuts", "zoria-user"}},
        {data() + "/kwin/decorations", {"re-v1-aero", "re-v1-cde", "revish-aero", "revish-cde", "zaiac-aero", "zaiac-cde", "zoria-aero", "zoria-cde"}},
        {data() + "/color-schemes", {"ZORIA*.colors", "ZAIAC*.colors", "ReviSH*.colors", "RE-V1*.colors", "GITS*.colors"}},
        {data() + "/applications", {"net.local.gits-*.desktop", "net.local.re-v1-*.desktop", "net.local.revish-*.desktop", "net.local.zaiac-*.desktop", "net.local.zoria-*.desktop"}}};
    std::vector<std::string> out;
    std::error_code ec;
    for (auto& [folder, patterns] : where) {
        if (!fs::is_directory(folder, ec)) continue;
        std::vector<std::string> names;
        for (auto& e : fs::directory_iterator(folder, ec)) names.push_back(e.path().filename().string());
        for (auto& pat : patterns)
            for (auto& n : names)
                if (fnmatch(pat.c_str(), n.c_str(), 0) == 0) out.push_back(folder + "/" + n);
    }
    std::string shadow = data() + "/plasma/shells/org.kde.plasma.desktop";
    for (auto marker : {"/.zoria", "/.zaiac", "/.revish", "/.re-v1", "/.gits-unix"})
        if (fs::exists(shadow + marker, ec)) { out.push_back(shadow); break; }
    std::sort(out.begin(), out.end(), pathLess);
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

static std::vector<std::string> pyLines(const std::string& text) {      // str.splitlines()
    std::vector<std::string> out;
    size_t i = 0;
    while (i < text.size()) {
        size_t j = text.find_first_of("\r\n\v\f\x1c\x1d\x1e", i);
        if (j == std::string::npos) { out.push_back(text.substr(i)); break; }
        out.push_back(text.substr(i, j - i));
        i = j + (text[j] == '\r' && j + 1 < text.size() && text[j + 1] == '\n' ? 2 : 1);
    }
    return out;
}

static const std::regex OWN_KEY(R"(^(?:zoria|zaiac|revish|gits)[-A-Za-z0-9]*=)");

std::string clean(const std::string& text, const std::string& kind) {
    static const std::regex OWN_GROUP(R"(net[._]local[._](gits|zoria|zaiac|revish))");
    std::string out, group;
    bool skip = false, first = true;
    for (auto& line : pyLines(text)) {
        if (startsWith(line, "[")) { group = line; skip = std::regex_search(group, OWN_GROUP); }
        if (skip) continue;
        if (std::regex_search(line, OWN_KEY)) continue;
        if (kind == "kwinrc" && group == "[ModifierOnlyShortcuts]" && startsWith(line, "Meta=")) continue;   // Plasma's launcher again
        out += (first ? "" : "\n") + line;
        first = false;
    }
    return out + "\n";
}

static std::string stamp() {
    char b[32];
    time_t t = time(nullptr);
    strftime(b, sizeof b, "%Y%m%d-%H%M%S", localtime(&t));
    return b;
}

static void copy2(const fs::path& from, const fs::path& to) {
    std::error_code ec;
    fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
    if (ec) throw Failed("cannot copy " + from.string() + ": " + ec.message());
    fs::permissions(to, fs::status(from, ec).permissions(), ec);
    auto t = fs::last_write_time(from, ec);
    if (!ec) fs::last_write_time(to, t, ec);
}

static void moveTo(const fs::path& from, const fs::path& to) {        // shutil.move: a rename, or a copy and a removal
    std::error_code ec;
    fs::rename(from, to, ec);
    if (!ec) return;
    fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::copy_symlinks, ec);
    if (ec) throw Failed("cannot move " + from.string() + ": " + ec.message());
    fs::remove_all(from, ec);
}

static void writeText(const std::string& path, const std::string& text) {
    FILE* f = fopen(path.c_str(), "w");
    if (!f) throw Failed("cannot write " + path);
    fwrite(text.data(), 1, text.size(), f);
    fclose(f);
}

static int cleanup(bool apply) {
    std::vector<std::string> paths = ownedPaths(), files;
    for (auto n : {"kwinrc", "kglobalshortcutsrc", "kdeglobals", "plasma-org.kde.plasma.desktop-appletsrc", "plasmashellrc"}) files.push_back(config() + "/" + n);
    std::error_code ec;
    js::Value remove = js::Value::array(), edit = js::Value::array();
    for (auto& p : paths) remove.push(p);
    for (auto& f : files) if (fs::exists(f, ec)) edit.push(f);
    js::Value plan = js::Value::object()
        .set("remove", remove).set("edit", edit)
        .set("fallbacks", js::Value::array().push("Generated ZORIA colour scheme -> BreezeDark (original palette backup unavailable)")
                               .push("Missing Plasma panel -> standard Plasma panel (original panel backup unavailable)"))
        .set("preserved", "Other user themes, wallpaper, cursor/input choices and unrelated KConfig keys are not attributable to this project without a baseline.");
    if (!apply) { printf("%s\n", py::dumpsIndent(plan, 2).c_str()); return 0; }

    std::string backup = config() + "/zoria/migration-backups/" + stamp();
    fs::create_directories(fs::path(backup).parent_path(), ec);
    if (!fs::create_directory(backup, ec) || ec) throw Failed("[Errno 17] File exists: '" + backup + "'");
    auto destination = [&](const std::string& p) {
        fs::path rel = fs::path(p).lexically_relative(home());
        if (rel.empty() || *rel.begin() == "..") throw Failed("'" + p + "' is not in the subpath of '" + home() + "'");
        return fs::path(backup) / rel;
    };
    for (auto& p : files)
        if (fs::exists(p, ec)) {
            fs::path dst = destination(p);
            fs::create_directories(dst.parent_path(), ec);
            copy2(p, dst);
        }
    // a usable ordinary Plasma desktop comes back before the old shell stops
    int rc = 0;
    std::string err;
    std::string out = must({"qdbus6", "org.kde.plasmashell", "/PlasmaShell", "org.kde.PlasmaShell.evaluateScript",
                            "if (panels().length === 0) { loadTemplate(\"org.kde.plasma.desktop.defaultPanel\"); }"}, false, &rc, &err);
    plan.set("panelRestore", rc == 0 ? pyStrip(out) : "Will need standard panel restoration in a Plasma session: " + pyStrip(err));
    std::string kdeglobals;
    readFile(config() + "/kdeglobals", kdeglobals);
    static const std::regex OUR_SCHEME(R"((^|\n)ColorScheme=(?:ZORIA|ZAIAC|ReviSH|RE-V1|GITS))");
    if (std::regex_search(kdeglobals, OUR_SCHEME)) {
        std::string e;
        must({"plasma-apply-colorscheme", "BreezeDark"}, false, &rc, &e);
        if (rc) throw Failed("Could not restore standard KDE colours; backup: " + backup + " " + e);
    }
    for (auto script : {"gits-shortcuts", "gits-user", "revish-shortcuts", "revish-user", "zaiac-shortcuts", "zaiac-user", "zoria-shortcuts", "zoria-user"})
        must({"qdbus6", "org.kde.KWin", "/Scripting", "org.kde.kwin.Scripting.unloadScript", script}, false);
    // KGlobalAccel keeps the shortcuts in memory and would write them back
    std::string shortcuts, group;
    readFile(config() + "/kglobalshortcutsrc", shortcuts);
    for (auto& line : pyLines(shortcuts)) {
        if (startsWith(line, "[")) {
            group = line;
            while (!group.empty() && (group.front() == '[' || group.front() == ']')) group.erase(0, 1);
            while (!group.empty() && (group.back() == '[' || group.back() == ']')) group.pop_back();
        } else if (std::regex_search(line, OWN_KEY)) {
            must({"qdbus6", "org.kde.kglobalaccel", "/kglobalaccel", "org.kde.KGlobalAccel.unregister", group, line.substr(0, line.find('='))}, true);
        }
    }
    for (auto name : {"kwinrc", "kglobalshortcutsrc"}) {
        std::string p = config() + "/" + name, text;
        if (readFile(p, text)) writeText(p, clean(text, name));
    }
    for (auto& p : paths) {
        fs::path dst = destination(p);
        fs::create_directories(dst.parent_path(), ec);
        moveTo(p, dst);
    }
    // the ordinary launcher key the project took
    must({"kwriteconfig6", "--file", "kglobalshortcutsrc", "--group", "plasmashell", "--key", "activate application launcher",
          "Meta,Meta,Activate Application Launcher"}, true);
    must({"qdbus6", "org.kde.KWin", "/KWin", "reconfigure"}, false);
    plan.set("backup", backup);
    writeText(backup + "/manifest.json", py::dumpsIndent(plan, 2) + "\n");
    writeText(config() + "/zoria/labwc-migrated", backup + "\n");
    printf("%s\n", py::dumpsIndent(js::Value::object().set("backup", backup).set("removed", (long long)paths.size())
                                       .set("panelRestore", plan["panelRestore"]), 2).c_str());
    return 0;
}

// --------------------------------------------------------------------------------------------- icon-themes
// json.dumps(v, indent=2, ensure_ascii=False): the text as it is, only quotes, backslashes and controls escaped
static std::string unicodeString(const std::string& s) {
    std::string out = "\"";
    for (unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        default:
            if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); out += b; }
            else out += char(c);
        }
    }
    return out + "\"";
}
static void unicodeDump(const js::Value& v, int level, std::string& out) {
    std::string pad(size_t(2 * (level + 1)), ' '), close(size_t(2 * level), ' ');
    if (v.isObj()) {
        if (v.o.empty()) { out += "{}"; return; }
        out += "{\n";
        for (size_t i = 0; i < v.o.size(); i++) {
            out += pad + unicodeString(v.o[i].first) + ": ";
            unicodeDump(v.o[i].second, level + 1, out);
            out += i + 1 < v.o.size() ? ",\n" : "\n";
        }
        out += close + "}";
    } else if (v.isArr()) {
        if (v.a.empty()) { out += "[]"; return; }
        out += "[\n";
        for (size_t i = 0; i < v.a.size(); i++) {
            out += pad;
            unicodeDump(v.a[i], level + 1, out);
            out += i + 1 < v.a.size() ? ",\n" : "\n";
        }
        out += close + "]";
    } else if (v.isStr()) out += unicodeString(v.s);
    else if (v.isBool()) out += v.b ? "true" : "false";
    else if (v.isNull()) out += "null";
    else out += js::dump(v);
}

static bool brokenLink(const fs::path& p) {
    std::error_code ec;
    return fs::is_symlink(fs::symlink_status(p, ec)) && !fs::exists(p, ec);
}

static int iconThemes(std::string dest) {
    if (dest.empty()) dest = data() + "/icons";
    std::string assets = g_root + "/assets/icon-themes";
    std::error_code ec;
    fs::create_directories(dest, ec);
    js::Value catalog = js::parse(readFile(assets + "/catalog.json"));
    for (auto& theme : catalog.a) {
        std::string id = theme["id"].str(), name = theme["name"].str();
        fs::path target = fs::path(dest) / id;
        if (fs::exists(target, ec) || fs::is_symlink(fs::symlink_status(target, ec))) { printf("Already present (kept): %s\n", name.c_str()); continue; }
        std::string pattern = dest + "/.zoria-icons-XXXXXX";
        std::vector<char> tmpl(pattern.begin(), pattern.end());
        tmpl.push_back(0);
        if (!mkdtemp(tmpl.data())) throw Failed("cannot make a folder in " + dest);
        std::string tmp = tmpl.data();
        try {
            std::string out, err;
            int rc = capture({"tar", "-xzf", assets + "/" + theme["archive"].str(), "-C", tmp, "--no-same-owner", "--no-same-permissions"}, out, err);
            if (rc != 0) throw Failed("cannot unpack " + theme["archive"].str() + ": " + pyStrip(err));
            fs::path source = fs::path(tmp) / id;
            if (!fs::is_regular_file(source / "index.theme", ec)) throw Failed("Archive has no icon theme index");
            // documented packaging repairs; the original artwork stays untouched
            const js::Value& repairs = theme["packaging"];
            for (auto& [rel, to] : repairs["symlinkFixes"].o) {
                fs::path link = source / rel;
                if (brokenLink(link)) { fs::remove(link, ec); fs::create_symlink(to.str(), link, ec); }
            }
            for (auto& rel : repairs["removeBrokenSymlinks"].a) {
                fs::path link = source / rel.str();
                if (brokenLink(link)) fs::remove(link, ec);      // an inherited theme supplies the icon
            }
            std::vector<std::string> broken;
            for (auto it = fs::recursive_directory_iterator(source, ec); it != fs::recursive_directory_iterator(); it.increment(ec))
                if (brokenLink(it->path())) broken.push_back(it->path().lexically_relative(source).string());
            if (!broken.empty()) {
                std::string list;
                for (auto& b : broken) list += (list.empty() ? "'" : ", '") + b + "'";
                throw Failed("Broken icon links: [" + list + "]");
            }
            std::string prov;
            unicodeDump(theme, 0, prov);
            writeText((source / "ZORIA-PROVENANCE.json").string(), prov + "\n");
            fs::rename(source, target, ec);
            if (ec) throw Failed("cannot move the theme into place: " + ec.message());
        } catch (...) {
            fs::remove_all(tmp, ec);
            throw;
        }
        fs::remove_all(tmp, ec);
        printf("Installed: %s — %s\n", name.c_str(), theme["authors"].str().c_str());
    }
    return 0;
}

int cleanupMain(const std::vector<std::string>& args) {
    try {
        bool apply = false;
        for (auto& a : args) {
            if (a == "--apply") apply = true;
            else { fprintf(stderr, "usage: zoria-helper kde-cleanup [--apply]\n"); return 2; }
        }
        return cleanup(apply);
    } catch (const std::exception& e) {
        fprintf(stderr, "zoria-helper kde-cleanup: %s\n", e.what());
        return 1;
    }
}

int iconThemesMain(const std::vector<std::string>& args) {
    try {
        std::string dest;
        for (size_t i = 0; i < args.size(); i++) {
            if (args[i] == "--destination" && i + 1 < args.size()) dest = args[++i];
            else if (startsWith(args[i], "--destination=")) dest = args[i].substr(14);
            else { fprintf(stderr, "usage: zoria-helper icon-themes [--destination DIR]\n"); return 2; }
        }
        return iconThemes(dest);
    } catch (const std::exception& e) {
        fprintf(stderr, "zoria-helper icon-themes: %s\n", e.what());
        return 1;
    }
}

}  // namespace kde
