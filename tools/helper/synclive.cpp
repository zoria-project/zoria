// synclive.cpp — zoria-helper sync-live: bring a running ZORIA checkout up to this one (a sibling checkout at the same
// commit with work not yet committed), keeping the session's settings. The successor of scripts/sync-live.py
// (ROADMAP 199); scripts/sync-live.sh runs it.
//
//   zoria-helper sync-live [DEST] [--list|--check] [--plain] [--sddm] [--preset-fonts] [SCOPE]
//     DEST          default: the one ZORIA shell running on this display (qs list --all)
//     --list        the files that would change, nothing copied, no IPC;  --check  the same, without the list
//     --plain       no colour or progress;  --sddm  the preset's login theme after the reload (sudo, scripts/install-sddm.sh)
//     --preset-fonts  the active preset's fonts and sizes, nothing else of it, after the reload
//   SCOPE (one at most; the default is every file that differs, then apply and reload):
//     --fish-only   the zoria CLI and the installed fish files, no reload
//     --fs-only [--sonar]  zoriafs (built), the shell's bridge, the clipboard and fish; --sonar adds FATHOM
//     --weles-only  Weles (built) and its ~/.local/bin links
//     --panel-update  INDEX (built), the panels, the bar and the launcher
//     --roadmap-update  Weles, NOX, zoriafs (built), presets, downloads and the launcher, no reload
//     --desktop-update  the desktop, components, services and helpers (built), then reload without apply
//     --desktop-menu (--terminals-only)  the desktop menu, its editor and the workspace terminals
//     --repair-qml  the sound types the shell needs even when silent, no IPC
//     --repair-login DEST  the login scripts of an installed checkout (checked with sh -n), no IPC
//
// Never copied over: a file changed in DEST that this tool did not put there (its record: DEST/.git/zoria-synced,
// "sha256 path" lines). A program is built here first and the plan is checked again after the build.
#include "common.hpp"
#include "json.hpp"

#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>
#include <thread>

namespace fs = std::filesystem;
using namespace helper;

namespace synclive {
namespace {

struct Stop : std::runtime_error { using std::runtime_error::runtime_error; };

// ---- what each scope takes: path prefixes (a name ending in / is a folder) -------------------------------------
const std::vector<std::string> FISH = {"scripts/zoria.fish", "integrations/fish/"};
const std::vector<std::string> FS = {"scripts/zoria.fish", "integrations/fish/", "scripts/clip-keeper.sh", "scripts/clipboard.sh",
                                     "services/Clipboard.qml", "tools/fs/", "services/ZoriaFs.qml"};
const std::vector<std::string> SONAR = {"services/Sonar.qml", "modules/settings/settingsPages.js", "modules/panels/NetPanel.qml"};
const std::vector<std::string> WELES = {"vendor/weles/", "tools/apps/apptheme.hpp", "tools/apps/appdialogs.hpp", "assets/app-icons/zoria-weles",
                                        "scripts/build-apps.sh", "tools/helper/install.cpp", "integrations/applications/zoria-weles.desktop"};
const std::vector<std::string> NOX = {"vendor/nox/", "scripts/build-apps.sh", "services/Nox.qml", "config/Config.qml", "services/Settings.qml"};
const std::vector<std::string> SIPHON = {"vendor/siphon/", "scripts/build-apps.sh", "services/Downloads.qml"};
const std::vector<std::string> STRATA = {"vendor/strata/", "scripts/build-apps.sh", "services/Journal.qml", "services/Duties.qml"};
const std::vector<std::string> PANEL = {"vendor/index/", "tools/apps/apptheme.hpp", "tools/apps/appdialogs.hpp", "modules/panels/", "modules/bar/",
                                        "modules/launcher/", "modules/settings/", "services/Downloads.qml", "services/Download", "services/Settings.qml",
                                        "services/PresetMemory.js", "modules/desktop/DesktopIcons.qml", "scripts/build-apps.sh", "shell.qml"};
const std::vector<std::string> ROADMAP = {"presets/", "modules/desktop/Hare", "modules/launcher/", "services/Download",
                                          "services/PresetMemory.js", "modules/settings/ChangesPage.qml"};
const std::vector<std::string> DESKTOP = {"modules/desktop/", "components/", "services/", "config/", "tools/helper/", "tools/imaging/", "tools/fs/",
                                          "integrations/fastfetch/", "assets/", "scripts/zoria.fish", "integrations/fish/", "shell.qml"};
const std::vector<std::string> MENU = {"services/WorkspaceTerms.qml", "modules/desktop/", "config/Config.qml", "services/Settings.qml", "services/Menus.qml",
                                       "modules/settings/DesktopMenuEditor.qml", "modules/settings/settingsPages.js", "modules/panels/SettingsPanel.qml",
                                       "tools/helper/", "shell.qml"};
const std::vector<std::string> SOUNDS = {"components/TypingSounds.qml", "services/Sounds.qml", "services/sound/SoundBank.qml"};
const std::vector<std::string> LOGIN = {"scripts/start-session.sh", "scripts/session.sh", "scripts/session-common.sh", "scripts/labwc-session.sh",
                                        "scripts/rename-to-zoria.sh"};
// never copied: the source's own builds, scratch, tests and pictures it keeps out of git
const std::vector<std::string> NEVER = {"bin/", ".work/", "tests/", "generated_images/", ".git/", ".claude/"};

bool under(const std::string& name, const std::vector<std::string>& prefixes) {
    for (const auto& p : prefixes)
        if (p.back() == '/' ? startsWith(name, p) : (name == p || (startsWith(name, p) && name.find('/', p.size()) == std::string::npos)))
            return true;
    return false;
}

// ---- small things ---------------------------------------------------------------------------------------------
std::string git(const std::string& dir, std::vector<std::string> args, int* status = nullptr) {
    args.insert(args.begin(), {"git", "-C", dir});
    int st = 0;
    std::string out = run(args, 30000, &st);
    if (status) *status = st;
    return out;
}
std::string sha256(const std::string& path) {
    int st = 0;
    std::string out = run({"sha256sum", "--", path}, 30000, &st);
    return st == 0 ? out.substr(0, out.find(' ')) : "";
}
bool sameContent(const std::string& a, const std::string& b) {
    std::string x, y;
    return readFile(a, x) && readFile(b, y) && x == y;
}
bool isLink(const std::string& p) { std::error_code ec; return fs::is_symlink(p, ec); }
bool inside(const std::string& p, const std::string& dir) {
    std::error_code ec;
    const auto real = fs::weakly_canonical(p, ec).string(), base = fs::weakly_canonical(dir, ec).string();
    return real == base || startsWith(real, base + "/");
}
int sh(const std::vector<std::string>& argv) {                     // a build or an apply: its output goes to ours
    const int pid = spawn(argv);
    if (pid < 0) return 127;
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFEXITED(st) ? WEXITSTATUS(st) : 1;
}

// ---- the record of what this tool put into DEST ----------------------------------------------------------------
std::string recordPath(const std::string& dest) { return dest + "/.git/zoria-synced"; }
std::set<std::string> loadRecord(const std::string& dest) {
    std::set<std::string> out;
    for (const auto& line : split(readFile(recordPath(dest)), '\n'))
        if (!line.empty()) out.insert(line);
    return out;
}
void noteSynced(const std::string& dest, const std::string& name) {
    if (!exists(dest + "/.git") || !fs::is_directory(dest + "/.git")) return;
    std::vector<std::string> lines;
    for (const auto& line : split(readFile(recordPath(dest)), '\n'))
        if (!line.empty()) lines.push_back(line);
    lines.push_back(sha256(dest + "/" + name) + " " + name);
    if (lines.size() > 4000) lines.erase(lines.begin(), lines.end() - 2000);
    std::string text;
    for (const auto& l : lines) text += l + "\n";
    writeFileAtomic(recordPath(dest), text);
}

// a copy that is whole or not there: a temporary file beside the target, then rename; C++ sources keep their time, so
// a freshly synced source never looks newer than its own build
void copyFile(const std::string& source, const std::string& target, const std::string& dest) {
    makeDirs(fs::path(target).parent_path().string());
    std::string data;
    if (!readFile(source, data)) throw Stop("cannot read " + source);
    const std::string tmp = target + ".sync-" + std::to_string(getpid());
    if (!writeFileAtomic(tmp, data)) throw Stop("cannot write " + target);
    struct stat st{};
    if (stat(source.c_str(), &st) == 0) {
        chmod(tmp.c_str(), st.st_mode & 07777);
        if (endsWith(source, ".cpp") || endsWith(source, ".hpp")) {
            std::error_code ec;
            fs::last_write_time(tmp, fs::last_write_time(source, ec), ec);
        }
    }
    if (rename(tmp.c_str(), target.c_str()) != 0) { unlink(tmp.c_str()); throw Stop("cannot replace " + target); }
    if (!dest.empty() && inside(target, dest)) noteSynced(dest, fs::relative(target, dest).string());
}

// ---- the plan: the files of the scope that differ, in an order Quickshell can load ------------------------------
int rank(const std::string& name) {     // a component arrives before what instantiates it; shell.qml last
    if (name == "shell.qml") return 9;
    if (!endsWith(name, ".qml") && !endsWith(name, ".js")) return 0;
    for (auto [prefix, r] : std::vector<std::pair<std::string, int>>{{"components/", 1}, {"config/", 2}, {"services/", 3}, {"modules/", 4}})
        if (startsWith(name, prefix)) return r;
    return 5;
}
std::vector<std::string> plan(const std::string& root, const std::string& dest, const std::vector<std::string>* scope) {
    if (!exists(dest + "/shell.qml") || fs::weakly_canonical(dest) == fs::weakly_canonical(root))
        throw Stop("Expected a second ZORIA checkout with shell.qml");
    if (trim(git(dest, {"rev-parse", "HEAD"})) != trim(git(root, {"rev-parse", "HEAD"})))
        throw Stop("The checkouts have different base commits");
    std::vector<std::string> names;
    for (const auto& n : split(git(root, {"ls-files", "-z", "--cached", "--others", "--exclude-standard"}), '\0'))
        if (!n.empty() && !under(n, NEVER) && (!scope || under(n, *scope)) && exists(root + "/" + n) && !isLink(root + "/" + n)) names.push_back(n);
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    std::set<std::string> dirty;
    std::vector<std::string> args{"status", "--porcelain", "--no-renames", "--untracked-files=all", "-z", "--"};
    for (const auto& n : names) args.push_back(n);
    for (const auto& line : split(git(dest, args), '\0'))
        if (line.size() > 3) dirty.insert(line.substr(3));
    const auto record = loadRecord(dest);
    std::vector<std::string> changes;
    for (const auto& n : names) {
        const std::string target = dest + "/" + n;
        if (isLink(target) || !inside(target, dest)) throw Stop("Unexpected link at " + target);
        if (exists(target) && sameContent(target, root + "/" + n)) continue;
        if (dirty.count(n) && exists(target) && !record.count(sha256(target) + " " + n))
            throw Stop("Local changes at " + target + ", stopping before copying");
        changes.push_back(n);
    }
    std::stable_sort(changes.begin(), changes.end(), [](const std::string& a, const std::string& b) { return rank(a) < rank(b); });
    return changes;
}

// the installer's copies of the fish files (conf.d and completions, in your config and the private profiles): only
// those still as the installer left them (this commit's file, or one this tool wrote), never a link
std::map<std::string, std::string> fishCopies(const std::string& root, const std::string& config) {
    std::map<std::string, std::string> out;
    for (const char* name : {"integrations/fish/conf.d/zoria.fish", "integrations/fish/completions/zoria.fish"}) {
        const std::string source = root + "/" + name, rel = std::string(name).substr(strlen("integrations/"));
        int st = 0;
        const std::string original = git(root, {"show", std::string("HEAD:") + name}, &st);
        for (const auto& base : {config, config + "/zoria/profiles/native", config + "/zoria/profiles/labwc"}) {
            const std::string target = base + "/" + rel;
            std::string data;
            if (isLink(target) || !readFile(target, data) || !inside(target, config) || sameContent(target, source)) continue;
            if (st != 0 || data != original) throw Stop("Local changes at " + target + ", stopping before copying");
            out[target] = source;
        }
    }
    return out;
}

// ---- builds: what changed decides which program is built here and copied over ----------------------------------
struct Build { std::string script, only, program; };
std::vector<Build> buildsFor(const std::vector<std::string>& changes, const std::string& dest, bool fs) {
    std::vector<Build> out;
    auto add = [&](const Build& b) { for (const auto& o : out) if (o.program == b.program) return; out.push_back(b); };
    const bool shared = std::any_of(changes.begin(), changes.end(), [](const std::string& n) {
        return n == "tools/apps/apptheme.hpp" || n == "tools/apps/appdialogs.hpp"; });
    for (const auto& n : changes) {
        if (startsWith(n, "tools/helper/")) add({"build-helper.sh", "", "zoria-helper"});
        if (startsWith(n, "tools/fs/")) add({"build-fs.sh", "", "zoriafs"});
        if (startsWith(n, "tools/imaging/")) add({"build-imaging.sh", "", "zoria-imaging"});
        // the apps that are projects of their own, kept in vendor/ (scripts/vendor-*.sh): their program keeps its name here
        if (startsWith(n, "vendor/weles/")) add({"build-apps.sh", "weles", "zoria-weles"});
        if (startsWith(n, "vendor/trawl/")) add({"build-apps.sh", "dragnet", "zoria-dragnet"});
        if (startsWith(n, "vendor/locket/")) add({"build-apps.sh", "locket", "zoria-locket"});
        if (startsWith(n, "vendor/index/")) add({"build-apps.sh", "files", "zoria-files"});
        if (startsWith(n, "vendor/lacquer/")) add({"build-apps.sh", "music", "zoria-music"});
        for (const char* app : {"nox", "siphon", "strata", "scrim", "sysadmin", "wpenguins"})
            if (startsWith(n, "vendor/" + std::string(app) + "/")) add({"build-apps.sh", app, "zoria-" + std::string(app)});
        if (startsWith(n, "tools/apps/")) {
            std::string app = baseName(n);
            app = app.substr(0, app.find_first_of("_."));
            if (app == "apptheme" || app == "appdialogs") continue;
            add({"build-apps.sh", app, "zoria-" + app});
        }
    }
    if (shared)   // the look and dialogs every app shares: the apps DEST has
        for (const char* app : {"weles", "files", "dragnet", "music", "locket", "nox", "siphon", "strata", "scrim", "sysadmin", "wpenguins", "raven", "cart"})
            if (exists(dest + "/bin/zoria-" + std::string(app))) add({"build-apps.sh", app, "zoria-" + std::string(app)});
    if (fs) add({"build-fs.sh", "", "zoriafs"});
    return out;
}
void buildAndCopy(const std::string& root, const std::string& dest, const std::vector<Build>& builds,
                  const std::function<void()>& recheck) {
    for (const auto& b : builds) {
        const std::string target = dest + "/bin/" + b.program;
        if (isLink(target) || !inside(target, dest)) throw Stop("Unexpected link at " + target);
        std::vector<std::string> argv{"sh", root + "/scripts/" + b.script, "--if-stale"};
        if (!b.only.empty()) { argv.push_back("--only"); argv.push_back(b.only); }
        if (sh(argv) != 0) throw Stop("The build failed: " + b.program + " (nothing of it copied)");
    }
    recheck();
    for (const auto& b : builds) {
        const std::string built = root + "/bin/" + b.program, target = dest + "/bin/" + b.program;
        if (!exists(built)) continue;
        if (!exists(target) || !sameContent(built, target)) copyFile(built, target, "");
        if (b.program == "zoria-weles" && exists(root + "/bin/weles-plain") && !sameContent(root + "/bin/weles-plain", dest + "/bin/weles-plain"))
            copyFile(root + "/bin/weles-plain", dest + "/bin/weles-plain", "");
    }
}

// Weles: `weles` and `min` (its first name) in ~/.local/bin lead to DEST's program; another entry is left alone
void welesLinks(const std::string& dest) {
    const std::string editor = dest + "/bin/zoria-weles";
    if (access(editor.c_str(), X_OK) != 0) return;
    const std::string bin = env("HOME") + "/.local/bin";
    makeDirs(bin);
    for (const char* name : {"weles", "min"}) {
        const std::string link = bin + "/" + name;
        std::error_code ec;
        if (!fs::exists(fs::symlink_status(link, ec))) { fs::create_symlink(editor, link, ec); continue; }
        if (!isLink(link) || fs::weakly_canonical(link, ec) != fs::weakly_canonical(editor, ec))
            printf("Keeping existing %s. Run %s --tui instead.\n", link.c_str(), editor.c_str());
    }
}

// ---- the running shell -----------------------------------------------------------------------------------------
// the one ZORIA checkout whose shell runs on this display (never another Quickshell app)
std::string runningCheckout() {
    const std::string display = env("WAYLAND_DISPLAY");
    std::set<std::string> found;
    const std::string list = run({"qs", "list", "--all"}, 10000);
    size_t at = 0;
    while ((at = list.find("Instance ", at)) != std::string::npos) {
        const size_t next = list.find("Instance ", at + 9);
        const std::string block = list.substr(at, next == std::string::npos ? std::string::npos : next - at);
        at = next == std::string::npos ? list.size() : next;
        std::map<std::string, std::string> fields;
        for (const auto& line : split(block, '\n')) {
            const std::string t = trim(line);
            const size_t sep = t.find(": ");
            if (sep != std::string::npos) fields[t.substr(0, sep)] = t.substr(sep + 2);
        }
        const std::string shell = fields["Config path"];
        if (baseName(shell) != "shell.qml" || shell.empty() || shell[0] != '/') continue;
        if (!display.empty() && fields["Display connection"] != "wayland/" + display) continue;
        std::error_code ec;
        const std::string dir = fs::weakly_canonical(shell, ec).parent_path().string();
        if (exists(dir + "/scripts/session-common.sh") && exists(dir + "/presets/index.json")) found.insert(dir);
    }
    if (found.size() != 1) throw Stop("Found " + std::to_string(found.size()) + " running ZORIA checkouts. Specify the destination explicitly.");
    return *found.begin();
}
js::Value inspect(const std::vector<std::string>& ipc, bool* ok) {
    auto argv = ipc;
    argv.push_back("inspect");
    int st = 0;
    const std::string out = run(argv, 10000, &st);
    bool parsed = false;
    js::Value v = js::parse(out, &parsed);
    *ok = st == 0 && parsed && v.isObj();
    return v;
}
std::string ipcCall(std::vector<std::string> ipc, const std::vector<std::string>& more) {
    ipc.insert(ipc.end(), more.begin(), more.end());
    return trim(run(ipc, 10000));
}
// the active preset's typography only (switching the preset would reset other edits)
void presetFonts(const std::string& root, const std::vector<std::string>& ipc) {
    bool ok = false;
    const std::string name = js::parse(ipcCall(ipc, {"get", "config.presetName"}), &ok).str();
    for (const auto& file : listDir(root + "/presets")) {
        if (!endsWith(file, ".json") || file == "index.json") continue;
        const js::Value preset = js::parse(readFile(root + "/presets/" + file), &ok);
        if (!ok || !preset.isObj() || preset["name"].str() != name) continue;
        for (const auto& [key, value] : preset["values"].o) {
            if (!startsWith(key, "theme.font") && key != "theme.terminalFont") continue;
            const std::string want = js::dump(value);
            if (ipcCall(ipc, {"setting", key, want}) != "true" || js::dump(js::parse(ipcCall(ipc, {"get", key}), &ok)) != want)
                throw Stop("Could not apply " + key);
        }
        printf("Applied typography from %s\n", name.c_str());
        return;
    }
    printf("Keeping the current fonts for %s\n", name.c_str());
}

// ---- what it says ----------------------------------------------------------------------------------------------
struct Ui {
    bool tty = false, color = false;
    explicit Ui(bool plain) {
        tty = !plain && isatty(1) && env("TERM") != "dumb";
        color = tty && env("NO_COLOR").empty();
    }
    std::string paint(const std::string& code, const std::string& text) const { return color ? "\033[" + code + "m" + text + "\033[0m" : text; }
    void header(const std::string& root, const std::string& dest, bool preview) const {
        if (!tty) return;
        printf("\n%s  %s\n%s\n  Source    %s\n  Target    %s\n", paint("1;48;2;242;140;40;38;2;20;16;10", " ZORIA ").c_str(),
               preview ? "PREVIEW" : "LIVE SYNC", paint("2", "────────────────────────────────────────────────────────────────────────").c_str(),
               root.c_str(), dest.c_str());
        fflush(stdout);
    }
    void stage(int n, const std::string& title) const {
        if (!tty) return;
        char num[16];
        snprintf(num, sizeof num, "  %02d/05  ", n);
        printf("%s%s\n", paint("1;38;2;242;140;40", num).c_str(), title.c_str());
        fflush(stdout);
    }
    void summary(const std::vector<std::string>& changes, const std::string& dest) const {
        if (!tty) { printf("%zu files to update in %s\n", changes.size(), dest.c_str()); fflush(stdout); return; }
        printf("  Changes   %zu %s\n", changes.size(), changes.size() == 1 ? "file" : "files");
        std::map<std::string, int> groups;
        for (const auto& n : changes) groups[n.find('/') == std::string::npos ? "root" : n.substr(0, n.find('/'))]++;
        std::string line;
        int col = 0;
        for (const auto& [k, n] : groups) {
            char item[64];
            snprintf(item, sizeof item, "%-10s %3d", k.c_str(), n);
            line += (col ? "   " : "  ") + std::string(item);
            if (++col == 4) { printf("%s\n", paint("2", line).c_str()); line.clear(); col = 0; }
        }
        if (!line.empty()) printf("%s\n", paint("2", line).c_str());
        printf("\n");
        fflush(stdout);
    }
    void done(const std::string& msg) const {
        printf("%s\n", tty ? paint("1;32", "  ✓  " + msg).c_str() : msg.c_str());
        fflush(stdout);
    }
};

int usage() {
    fputs("usage: zoria-helper sync-live [DEST] [--list|--check] [--plain] [--sddm] [--preset-fonts]\n"
          "       [--fish-only | --fs-only [--sonar] | --weles-only | --panel-update | --roadmap-update |\n"
          "        --desktop-update | --desktop-menu | --repair-qml | --repair-login DEST]\n", stderr);
    return 2;
}

int sync(const std::vector<std::string>& args) {
    std::string destArg, scope;
    bool plain = false, list = false, check = false, sddm = false, fonts = false, sonar = false;
    for (const auto& a : args) {
        if (a == "--plain") plain = true;
        else if (a == "--list") list = true;
        else if (a == "--check") check = true;
        else if (a == "--sddm") sddm = true;
        else if (a == "--preset-fonts") fonts = true;
        else if (a == "--sonar") sonar = true;
        else if (a == "--terminals-only" || a == "--desktop-menu") { if (!scope.empty()) return usage(); scope = "--desktop-menu"; }
        else if (a == "--fish-only" || a == "--fs-only" || a == "--weles-only" || a == "--panel-update" || a == "--roadmap-update" ||
                 a == "--desktop-update" || a == "--repair-qml" || a == "--repair-login") {
            if (!scope.empty()) return usage();
            scope = a;
        } else if (a == "-h" || a == "--help") { usage(); return 0; }
        else if (!a.empty() && a[0] == '-') return usage();
        else if (destArg.empty()) destArg = a;
        else return usage();
    }
    if (sonar && scope != "--fs-only") { fputs("sync-live: --sonar requires --fs-only\n", stderr); return 2; }
    if (!scope.empty() && (sddm || fonts)) { fputs("sync-live: a scoped sync cannot change fonts or SDDM\n", stderr); return 2; }
    if (scope == "--repair-login" && destArg.empty()) { fputs("sync-live: --repair-login requires the installed checkout path\n", stderr); return 2; }

    const std::string root = g_root;
    std::error_code ec;
    const std::string dest = destArg.empty() ? runningCheckout() : fs::weakly_canonical(destArg, ec).string();
    const Ui ui(plain);
    const bool preview = list || check;
    ui.header(root, dest, preview);
    const std::string config = configHome();

    std::vector<std::string> files;
    const std::vector<std::string>* sc = nullptr;
    auto join = [&](std::initializer_list<const std::vector<std::string>*> parts) {
        for (auto* p : parts) files.insert(files.end(), p->begin(), p->end());
        sc = &files;
    };
    if (scope == "--fish-only") join({&FISH});
    else if (scope == "--fs-only") { join({&FS}); if (sonar) join({&SONAR}); }
    else if (scope == "--weles-only") join({&WELES});
    else if (scope == "--panel-update") join({&PANEL});
    else if (scope == "--roadmap-update") join({&WELES, &NOX, &FS, &ROADMAP});
    else if (scope == "--desktop-update") join({&DESKTOP});
    else if (scope == "--desktop-menu") join({&MENU});
    else if (scope == "--repair-qml") join({&SOUNDS});
    else if (scope == "--repair-login") join({&LOGIN});

    auto changes = plan(root, dest, sc);
    const bool noFish = scope == "--weles-only" || scope == "--panel-update" || scope == "--repair-qml" || scope == "--desktop-menu" || scope == "--repair-login";
    const auto installed = noFish ? std::map<std::string, std::string>{} : fishCopies(root, config);
    const bool fsBuild = scope == "--fs-only" || scope == "--desktop-update" || scope == "--roadmap-update" || (scope.empty() && exists(dest + "/bin/zoriafs"));
    const bool offline = scope == "--repair-qml" || scope == "--repair-login";
    const auto builds = offline ? std::vector<Build>{} : buildsFor(changes, dest, fsBuild);
    ui.summary(changes, dest);
    for (const auto& b : builds) printf("  Build and compare bin/%s before copying\n", b.program.c_str());
    if (!installed.empty()) printf("  %zu installed fish files to update\n", installed.size());
    if (sddm) printf("  SDDM      ZORIA login theme after sync (sudo)\n");
    if (preview) {
        if (list) {
            for (const auto& n : changes) printf("  %s\n", n.c_str());
            for (const auto& [t, s] : installed) printf("  %s\n", t.c_str());
        }
        if (ui.tty) ui.done("Preview complete. No files copied.");
        return 0;
    }
    auto recheck = [&] {
        if (plan(root, dest, sc) != changes || (!noFish && fishCopies(root, config) != installed))
            throw Stop("Destination changed during the build");
    };
    auto copyAll = [&] {
        for (const auto& n : changes) copyFile(root + "/" + n, dest + "/" + n, dest);
        for (const auto& [t, s] : installed) copyFile(s, t, "");
    };

    if (scope == "--repair-qml") {
        copyAll();
        if (!plan(root, dest, sc).empty()) throw Stop("QML repair verification failed");
        if (!changes.empty() && !isLink(dest + "/shell.qml")) {      // a file missing at load time may have no watcher of its own
            fs::last_write_time(dest + "/shell.qml", fs::file_time_type::clock::now(), ec);
        }
        ui.done("Silent QML types verified. Reload requested through the shell file watcher.");
        return 0;
    }
    if (scope == "--repair-login") {
        if (access((dest + "/bin/zoria-helper").c_str(), X_OK) != 0) throw Stop("Missing zoria-helper. Build it in the installed checkout first.");
        if (access((dest + "/scripts").c_str(), W_OK) != 0) throw Stop("Cannot write " + dest + "/scripts. No files copied.");
        for (const auto& n : changes)
            if (sh({"sh", "-n", root + "/" + n}) != 0) throw Stop(n + " does not parse. No files copied.");
        copyAll();
        ui.done("Login scripts verified. Changes take effect at next login.");
        return 0;
    }
    if (scope == "--fish-only" || scope == "--fs-only" || scope == "--weles-only" || scope == "--roadmap-update" ||
        scope == "--panel-update" || scope == "--desktop-menu") {
        buildAndCopy(root, dest, builds, recheck);
        copyAll();
        if (std::any_of(changes.begin(), changes.end(), [](const std::string& n) { return startsWith(n, "vendor/weles/"); }) || scope == "--weles-only")
            welesLinks(dest);
        if (scope == "--fish-only" || scope == "--fs-only") ui.done("Sync complete. Open a new fish shell to refresh loaded functions and completions.");
        else if (scope == "--weles-only" || scope == "--roadmap-update") ui.done("Update synced. Reopen Weles after saving any edits.");
        else ui.done("Synced. Use Reload Shell if file watching is disabled.");
        return 0;
    }

    // the whole checkout, or the desktop: through the running shell
    ui.stage(1, "Connect to Quickshell");
    const std::vector<std::string> ipc{"qs", "-p", dest, "ipc", "call", "action"};
    bool ok = false;
    const js::Value before = inspect(ipc, &ok);
    if (!ok) throw Stop("Cannot reach Quickshell. No files copied.");
    const std::string backend = before["backend"].str();
    std::string preset;
    if (scope.empty()) {
        if (backend != "wayfire" && backend != "hyprland") throw Stop("Unsupported session: " + backend);
        preset = trim(readFile(config + "/zoria/preset"));
        ui.stage(2, "Build   ·   " + backend + " / " + preset);
    } else {
        ui.stage(2, "Build helpers and sync desktop components");
    }
    std::vector<Build> all = builds;
    if (scope.empty() && std::none_of(all.begin(), all.end(), [](const Build& b) { return b.program == "zoria-helper"; }))
        all.push_back({"build-helper.sh", "", "zoria-helper"});
    if (scope.empty()) ui.stage(3, "Copy " + std::to_string(changes.size()) + " files and programs");
    buildAndCopy(root, dest, all, recheck);
    copyAll();
    if (std::any_of(changes.begin(), changes.end(), [](const std::string& n) { return startsWith(n, "integrations/wayfire/zoria-deco/"); }) && backend == "wayfire") {
        sh({"sh", root + "/scripts/build-wayfire-deco.sh"});
        printf("Log back into Wayfire to load the updated window controls.\n");
    }
    if (scope.empty()) {
        ui.stage(4, "Apply configuration and reload");
        if (sh({dest + "/bin/zoria-helper", "apply", backend, preset}) != 0) throw Stop("The apply failed");
        if (backend == "hyprland" && sh({"hyprctl", "reload"}) != 0) throw Stop("hyprctl reload failed");
    }
    ipcCall({"qs", "-p", dest, "ipc", "call", "action"}, {"run", "ui:reload"});   // file watching may be reloading already
    ui.stage(5, "Verify shell and settings");
    for (int i = 0; i < 40; i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
        const js::Value after = inspect(ipc, &ok);
        if (!ok) continue;
        if (after["loadedAt"].num() > before["loadedAt"].num() && after["backend"].str() == backend && after["settingsReady"].b) {
            if (!after["settingsError"].str().empty()) throw Stop("Shell reloaded with read-only settings. " + after["settingsError"].str());
            if (fonts) presetFonts(root, ipc);
            if (sddm && sh({"sh", dest + "/scripts/install-sddm.sh", "--apply", preset}) != 0) throw Stop("The login theme was not applied");
            ui.done("Reloaded " + dest + " on " + backend);
            for (const char* s : {"scripts/session.sh", "scripts/labwc-session.sh", "scripts/session-common.sh"})
                if (std::find(changes.begin(), changes.end(), s) != changes.end()) {
                    printf("  Session supervisor changes take effect at next login.\n");
                    break;
                }
            return 0;
        }
    }
    throw Stop("Files updated, shell reload not confirmed");
}

}  // namespace

int main(const std::vector<std::string>& args) {
    try {
        return sync(args);
    } catch (const Stop& e) {
        fprintf(stderr, "%s\n", e.what());
        return 1;
    } catch (const std::exception& e) {
        fprintf(stderr, "Sync stopped. %s\n", e.what());
        return 1;
    }
}

}  // namespace synclive
