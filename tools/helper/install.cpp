// install.cpp — zoria-helper install …: the ZORIA installer for Hyprland and Wayfire (./install.sh runs it; labwc was dropped 2026-12-16, --labwc is kept unlisted for a later small version), and
// the menu entries of ZORIA's own apps (scripts/installer.py, app_entries.py).
//
//   install [--check] [--preset NAME] [--interface desktop|cart] [--pad-wake] [--no-stock] [--labwc] [--sddm] [--greeter] [--system] [--uninstall] [--deps-json]
//   app-entries install [ROOT] | remove | stage ROOT DESTDIR
//
// The user-level part, all under your home directory: the scripts made executable, the bundled cursor themes copied to
// ~/.local/share/icons (never over your own), the private profile of the Hyprland and Wayfire sessions prepared, the
// shell's first settings (the chosen preset) when it has none, the preset's frame and keys rendered for each installed
// compositor and, unless --no-stock, one marked ZORIA part in your own compositor configuration (your files are copied to
// ~/.config/zoria/migration-backups first). Nothing outside the marked parts is edited, no compositor is started, and
// sudo runs only with --system.
#include "install.hpp"
#include "adapters/adapters.hpp"
#include "adapters/apps.hpp"
#include "adapters/login.hpp"
#include "kde.hpp"
#include "profile.hpp"

#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <set>
#include <functional>
#include <algorithm>
#include <ctime>
#include <filesystem>
#include <stdexcept>
#include "testhooks.hpp"

using namespace helper;
namespace fs = std::filesystem;

// ------------------------------------------------------------------------------------------------- small helpers
static std::string config() { return configHome(); }
static std::string stateBase() {
    std::string s = env("ZORIA_BASE_STATE_HOME");
    if (s.empty()) s = env("XDG_STATE_HOME");
    return s.empty() ? env("HOME") + "/.local/state" : s;
}
static std::string dataHome() { std::string d = env("XDG_DATA_HOME"); return d.empty() ? env("HOME") + "/.local/share" : d; }
static std::string cacheHome() { std::string c = env("XDG_CACHE_HOME"); return c.empty() ? env("HOME") + "/.cache" : c; }
static bool rootWritable() { return access(g_root.c_str(), W_OK) == 0; }
static std::string stamp() {
    char b[32];
    time_t t = time(nullptr);
    strftime(b, sizeof b, "%Y%m%d-%H%M%S", localtime(&t));
    return b;
}
static void say(const std::string& text = "") { printf("%s\n", text.c_str()); fflush(stdout); }
static void row(const std::string& name, const std::string& value) {
    std::string n = name;
    if (n.size() < 34) n += std::string(34 - n.size(), ' ');
    printf("  %s %s\n", n.c_str(), value.c_str());
    fflush(stdout);
}
static bool which(const std::string& name) {
    if (name.find('/') != std::string::npos) return access(name.c_str(), X_OK) == 0;
    for (auto& d : split(env("PATH"), ':'))
        if (!d.empty()) {
            std::string p = d + "/" + name;
            struct stat st;
            if (stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode) && access(p.c_str(), X_OK) == 0) return true;
        }
    return false;
}
static std::string lastLine(const std::string& text, const std::string& def) {
    auto lines = split(trim(text), '\n');
    return trim(text).empty() ? def : lines.back();
}
// a program's exit status and what it printed on stdout and stderr together
static int runAll(const std::vector<std::string>& argv, std::string& out, int timeoutMs = 600000) {
    std::string cmd = shellJoin(argv) + " 2>&1";
    FILE* p = popen(cmd.c_str(), "r");
    if (!p) return -1;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, p)) > 0) out.append(buf, n);
    int st = pclose(p);
    (void)timeoutMs;
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}
static void copyFile2(const fs::path& from, const fs::path& to) {        // shutil.copy2: the data, the mode and the times
    std::error_code ec;
    fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
    fs::permissions(to, fs::status(from, ec).permissions(), ec);
    auto t = fs::last_write_time(from, ec);
    if (!ec) fs::last_write_time(to, t, ec);
}
static void copyTree(const fs::path& from, const fs::path& to) {          // shutil.copytree: links followed
    std::error_code ec;
    fs::create_directories(to, ec);
    for (auto& e : fs::directory_iterator(from, ec)) {
        fs::path dst = to / e.path().filename();
        if (fs::is_directory(e.path(), ec)) copyTree(e.path(), dst);
        else copyFile2(e.path(), dst);
    }
}

// ------------------------------------------------------------------------------------------------- dependencies
struct Dep { std::string what, package, why; };
static const std::vector<Dep> REQUIRED = {{"qs", "quickshell", "the shell itself"}};
static const std::vector<Dep> COMPOSITORS = {{"Hyprland", "hyprland", "compositor"}, {"wayfire", "wayfire", "compositor"}};
static const std::vector<Dep> RECOMMENDED = {
    {"alacritty", "alacritty", "the terminal the keys open"},
    {"grim", "grim", "screenshots"}, {"slurp", "slurp", "screenshot regions"}, {"wl-copy", "wl-clipboard", "clipboard"},
    {"hyprlock", "hyprlock", "the lock screen"}, {"swayidle", "swayidle", "locking when idle and before sleep"},
    {"wpctl", "wireplumber", "volume keys"}, {"brightnessctl", "brightnessctl", "brightness keys"},
    {"playerctl", "playerctl", "media keys"}, {"notify-send", "libnotify", "notices from scripts"},
    {"gnome-keyring-daemon", "gnome-keyring", "passwords and secrets"},
    {"/usr/share/xdg-desktop-portal/portals/wlr.portal", "xdg-desktop-portal-wlr", "screen sharing"},
    {"/usr/share/xdg-desktop-portal/portals/gtk.portal", "xdg-desktop-portal-gtk", "file dialogs"},
    {"qt6ct", "qt6ct", "Qt applications follow the preset"},
    {"font:Symbols Nerd Font", "ttf-nerd-fonts-symbols", "the shell's icons (Nerd Font glyphs)"},
    {"icons:color", "papirus-icon-theme", "application and settings icons (colour icon theme)"},
    {"wlr-randr", "wlr-randr", "screen resolution and scale (Displays page on Wayfire)"},
    {"nmcli", "networkmanager", "the network panel"}, {"powerprofilesctl", "power-profiles-daemon", "power profiles"},
    {"font:Inter", "inter-font", "CART's large thin type, and most presets"}};
static const std::vector<Dep> OPTIONAL = {
    {"cc", "gcc", "building ZORIA's own programs from a checkout and the Hyprland title bars"},
    {"gammastep", "gammastep", "night light"}, {"wf-recorder", "wf-recorder", "screen recording"},
    {"tesseract", "tesseract tesseract-data-eng", "text from a screen region (Ctrl+Meta+Print)"},
    {"snapper", "snapper", "system snapshots in the admin panel (btrfs)"},
    {"sddm", "sddm", "the ZORIA login screen (install.sh --sddm)"},
    {"cliphist", "cliphist", "clipboard history"}, {"fastfetch", "fastfetch", "the fetch screen"},
    {"cava", "cava", "the visualizer"}, {"bluetoothctl", "bluez-utils", "the bluetooth panel"},
    {"fish", "fish", "the themed shell prompt and zoria CLI"}, {"eza", "eza", "ls, ll and la in the fish profile"}, {"nemo", "nemo", "the file manager key"},
    {"fusermount3", "fuse3", "zoriafs desktop filesystem, STYX router and namespaces"},
    {"bwrap", "bubblewrap", "NOX sandbox and zoriafs Linux namespaces"},
    {"rsvg-convert", "librsvg", "the mono icon style's masks for SVG icons"},
    {"/usr/lib/qt6/qml/QMLTermWidget", "qmltermwidget", "the terminal inside the admin panel"},
    {"/usr/lib/libQt6WebEngineCore.so.6", "qt6-webengine", "the TRAWL browser"},
    {"/usr/lib/libmpv.so.2", "mpv", "the music player (it plays through libmpv)"},
    {"~/.local/share/zoria/hyprland-plugins/hyprbars.so", "(sh scripts/build-hyprland-plugins.sh)", "title bars on Hyprland; built as your user, no root"},
    {"~/.local/share/zoria/wayfire-plugins/zoria-deco.so", "(sh scripts/build-wayfire-deco.sh)", "ZORIA's own window frames on Wayfire; built as your user, no root"},
    {"font:IBM Plex Sans", "ttf-ibm-plex", "BLACK/RED and others"},
    {"font:BlexMono Nerd Font", "ttf-ibmplex-mono-nerd", "industrial monospace with icon glyphs"},
    {"font:Cormorant Garamond", "ttf-cormorant", "WONDERLAND and its variants"},
    {"font:Noto Sans", "noto-fonts", "fallback text"},
    {"font:JetBrainsMono Nerd Font", "ttf-jetbrains-mono-nerd", "terminal presets"},
    {"font:Terminus", "terminus-font", "REDLINE, DAWNWATCH and MIASMA"}};
static const char* POLKIT[] = {"/usr/lib/polkit-gnome/polkit-gnome-authentication-agent-1", "/usr/lib/polkit-kde-authentication-agent-1"};

static const std::string& fonts() {
    static std::string f;
    static bool read = false;
    if (!read) { read = true; f = lower(run({"fc-list", ":", "family"}, 10000)); }
    return f;
}

static bool present(const std::string& what) {
    if (startsWith(what, "/") || startsWith(what, "~")) {
        std::string p = startsWith(what, "~") ? env("HOME") + what.substr(1) : what;
        return exists(p);
    }
    if (startsWith(what, "font:")) return fonts().find(lower(what.substr(5))) != std::string::npos;
    if (what == "icons:color") {
        // Adwaita 46+ ships symbolic icons only (no colour desktop/settings icons), so it does not count as a colour theme.
        for (auto name : {"Papirus", "Papirus-Dark", "breeze", "breeze-dark", "Tela", "Qogir", "Colloid"})
            if (exists("/usr/share/icons/" + std::string(name) + "/index.theme") || exists(dataHome() + "/icons/" + std::string(name) + "/index.theme")) return true;
        return false;
    }
    return which(what);
}

static std::string stripAll(std::string s, const std::string& chars) {
    while (!s.empty() && chars.find(s.front()) != std::string::npos) s.erase(0, 1);
    while (!s.empty() && chars.find(s.back()) != std::string::npos) s.pop_back();
    return s;
}

js::Value deps() {                                          // for the first-run welcome: [{group, what, package, why, ok, fix}]
    js::Value out = js::Value::array();
    for (auto& [group, rows] : std::vector<std::pair<std::string, const std::vector<Dep>*>>{
             {"required", &REQUIRED}, {"compositor", &COMPOSITORS}, {"recommended", &RECOMMENDED}, {"optional", &OPTIONAL}})
        for (auto& d : *rows) {
            std::string fix;
            if (startsWith(d.package, "(")) {
                fix = stripAll(d.package, "()");
                for (size_t p = 0; (p = fix.find("scripts/", p)) != std::string::npos; p += g_root.size() + 9) fix.replace(p, 8, g_root + "/scripts/");
            } else {
                fix = "sudo pacman -S --needed " + d.package;
            }
            std::string what = d.what;
            if (startsWith(what, "font:")) what = what.substr(5);
            if (startsWith(what, "py:")) what = what.substr(3);
            if (what == "icons:color") what = "colour icon theme";
            out.push(js::Value::object().set("group", group).set("what", what).set("package", d.package).set("why", d.why)
                         .set("ok", present(d.what)).set("fix", fix));
        }
    return out;
}

struct Report { std::vector<std::string> missingRequired, missing, comps; };
static Report report() {
    Report r;
    say("== required");
    for (auto& d : REQUIRED) {
        bool ok = present(d.what);
        row(d.what, ok ? "yes" : "MISSING  (" + d.package + ": " + d.why + ")");
        if (!ok) r.missingRequired.push_back(d.package);
    }
    say("== compositors (one is enough)");
    for (auto& d : COMPOSITORS) {
        bool ok = present(d.what);
        row(d.what, ok ? "yes" : "no");
        if (ok) r.comps.push_back(lower(d.what));
    }
    say("== recommended");
    for (auto& d : RECOMMENDED) {
        bool ok = present(d.what);
        std::string label = d.what == "icons:color" ? "colour icon theme" : d.what.substr(d.what.rfind('/') == std::string::npos ? 0 : d.what.rfind('/') + 1);
        row(label, ok ? "yes" : "missing  (" + d.package + ": " + d.why + ")");
        if (!ok) r.missing.push_back(d.package);
    }
    bool ok = exists(POLKIT[0]) || exists(POLKIT[1]);
    row("polkit agent", ok ? "yes" : "missing  (polkit-gnome: password prompts)");
    if (!ok) r.missing.push_back("polkit-gnome");
    say("== optional");
    for (auto& d : OPTIONAL) {
        std::string name = d.what;
        for (size_t p; (p = name.find("font:")) != std::string::npos;) name.replace(p, 5, "font ");
        row(name, present(d.what) ? "yes" : "no  (" + d.package + ": " + d.why + ")");
    }
    return r;
}

// --------------------------------------------------------------------------------------------------- user install
static std::string backup(const std::vector<std::string>& paths, const std::string& label) {
    std::vector<std::string> files;
    std::error_code ec;
    for (auto& p : paths) if (fs::is_regular_file(p, ec)) files.push_back(p);
    if (files.empty()) return "";
    std::string dest = config() + "/zoria/migration-backups/" + label + "-" + stamp();
    for (auto& p : files) {
        fs::path target = fs::path(dest) / fs::path(p).lexically_relative(config());
        fs::create_directories(target.parent_path(), ec);
        copyFile2(p, target);
    }
    return dest;
}

static std::vector<std::string> userConfigs() { return {config() + "/hypr/hyprland.lua", config() + "/hypr/hyprland.conf", config() + "/wayfire.ini"}; }

// cursor themes shipped under names that were product names until 2026-12 (PRESETS 0.10); their copies go away
static const std::vector<std::string> FORMER_CURSORS = {"revish-aero", "revish-win31", "revish-amiga", "revish-ibm-3270", "revish-ms-dos", "revish-nextstep", "revish-bsd",
                                                        // the PROGMAN family, taken out 2026-12-09
                                                        "revish-progman", "revish-drawers", "revish-mainframe-green", "revish-vga-blue"};
// the bundled ones as they were named under the shell's earlier names (ROADMAP 75): zoria-aurora was revish-aurora, zaiac-aurora
static std::vector<std::string> formerCursors();

static bool ours(const std::string& theme) {                // a folder ZORIA put there, not one of yours with the same name
    std::string text;
    return readFile(theme + "/index.theme", text)
        && (text.find("ZORIA") != std::string::npos || text.find("ZAIAC") != std::string::npos || text.find("ReviSH") != std::string::npos);
}

static int removeCursors(const std::vector<std::string>& names) {
    int gone = 0;
    std::error_code ec;
    for (auto& name : names) {
        std::string target = dataHome() + "/icons/" + name;
        if (fs::is_directory(target, ec) && !fs::is_symlink(fs::symlink_status(target, ec)) && ours(target)) {
            fs::remove_all(target, ec);
            gone++;
        }
    }
    return gone;
}

static std::vector<std::string> bundledCursors() {
    std::vector<std::string> out;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(g_root + "/assets/cursors", ec)) if (fs::is_directory(e.path(), ec)) out.push_back(e.path().filename().string());
    std::sort(out.begin(), out.end());
    return out;
}
static std::vector<std::string> formerCursors() {
    std::vector<std::string> out = FORMER_CURSORS;
    for (auto& n : bundledCursors())
        if (startsWith(n, "zoria-")) for (const char* was : {"revish-", "zaiac-"}) out.push_back(was + n.substr(6));
    return out;
}

static int removeBundledIconThemes() {
    int gone = 0;
    std::error_code ec;
    std::string catalogPath = g_root + "/assets/icon-themes/catalog.json";
    if (!exists(catalogPath)) return 0;
    try {
        js::Value catalog = js::parse(readFile(catalogPath));
        for (auto& theme : catalog.a) {
            std::string id = theme["id"].str();
            if (id.empty()) continue;
            std::string target = dataHome() + "/icons/" + id;
            if (fs::is_directory(target, ec) && !fs::is_symlink(fs::symlink_status(target, ec)) 
                && (exists(target + "/ZORIA-PROVENANCE.json") || exists(target + "/ZAIAC-PROVENANCE.json") || exists(target + "/REVISH-PROVENANCE.json"))) {
                fs::remove_all(target, ec);
                gone++;
            }
        }
    } catch (const std::exception&) {}
    return gone;
}

static int copyCursors() {
    removeCursors(formerCursors());
    int copied = 0;
    std::error_code ec;
    for (auto& name : bundledCursors()) {
        std::string target = dataHome() + "/icons/" + name;
        if (fs::exists(target, ec) || fs::is_symlink(fs::symlink_status(target, ec))) continue;
        fs::create_directories(dataHome() + "/icons", ec);
        copyTree(g_root + "/assets/cursors/" + name, target);
        copied++;
    }
    return copied;
}

// shell.qml names its id (`//@ pragma ShellId zoria`): the settings stay where they are wherever the shell is (before
// 2026-12-18 the id was the md5 of the path, and a checkout moved or renamed started with no settings: ROADMAP 189)
static std::string shellId() { return "zoria"; }

// The shell's first settings: the chosen preset. An existing settings.json is the user's and is left alone, unless a preset
// was asked for by name (`force`): then the old file is kept next to it and the preset is written.
static std::string shellState(const std::string& profileName) {     // where the shell keeps settings.json
    if (env("ZORIA_BASE_STATE_HOME").empty()) setenv("ZORIA_BASE_STATE_HOME", stateBase().c_str(), 1);
    return profile::prepareState(profileName) + "/quickshell/by-shell/" + shellId();
}

static std::string seedSettings(const std::string& preset, bool force, const std::string& profileName = "hyprland") {
    std::string state = shellState(profileName);
    std::string target = state + "/settings.json";
    if (exists(target) && !force) return "";
    std::string name = presets::publicName(preset);
    js::Value values = presets::bundle(name);
    values.set("config.presetName", name);
    values.set("_version", 1);
    std::string text;
    if (readFile(target, text)) {
        js::Value old = js::Value::object();
        try { old = js::parse(text); } catch (const std::exception&) {}
        if (old["config.presetName"].isStr() && old["config.presetName"].s == name) return "";
        for (auto keep : {"config.enabledPlugins", "config.shellIconTheme", "config.desktopFiles", "config.desktopShortcuts", "config.desktopHare", "config.hareSide", "config.hareSize",
                          "config.cartAtStart", "config.cartPadGuide"}) if (old.has(keep)) values.set(keep, old[keep]);
        copyFile2(target, state + "/settings.json.before-install-" + stamp());
    }
    makeDirs(state);
    FILE* f = fopen(target.c_str(), "w");
    if (!f) throw std::runtime_error("cannot write " + target);
    std::string out = py::dumpsIndent(values, 2) + "\n";
    fwrite(out.data(), 1, out.size(), f);
    fclose(f);
    return target;
}

// How the session starts (install.sh's "Interface" page, ROADMAP Open work 7.7): "cart" opens CART, the couch screen, at
// the start (config.cartAtStart) and lets the pad's guide button open it from the desktop (config.cartPadGuide); "desktop"
// starts on the desktop. Only these two keys of settings.json change; Settings → Session changes them later.
static std::string setInterface(const std::string& iface, const std::string& profileName = "hyprland") {
    std::string state = shellState(profileName), target = state + "/settings.json", text;
    js::Value values = js::Value::object();
    if (readFile(target, text)) {
        try { values = js::parse(text); } catch (const std::exception&) { return "kept: " + target + " could not be read"; }
        if (!values.isObj()) return "kept: " + target + " could not be read";
    }
    bool cart = iface == "cart";
    values.set("config.cartAtStart", cart);
    if (cart) values.set("config.cartPadGuide", true);
    else if (!values.has("config.cartPadGuide")) values.set("config.cartPadGuide", false);
    makeDirs(state);
    FILE* f = fopen(target.c_str(), "w");
    if (!f) throw std::runtime_error("cannot write " + target);
    std::string out = py::dumpsIndent(values, 2) + "\n";
    fwrite(out.data(), 1, out.size(), f);
    fclose(f);
    return cart ? "CART first (the pad's guide button opens it from the desktop; Settings → Session changes it)" : "the desktop";
}

static std::string tokensKey(const std::string& name) {
    std::string k = lower(trim(name));
    for (auto& c : k) if (c == ' ') c = '-';
    const js::Value& aliases = tokens::data()["aliases"];
    return aliases.has(k) ? aliases[k].str() : k;
}

static void writeText(const std::string& path, const std::string& text) {
    FILE* f = fopen(path.c_str(), "w");
    if (!f) throw std::runtime_error("cannot write " + path);
    fwrite(text.data(), 1, text.size(), f);
    fclose(f);
}

namespace appentries {
// whose an entry or a Nemo action is: left out, it is not written, and one written before is taken away
static std::string partOf(const std::string& file) {
    if (file == "dragnet.desktop") return "trawl";
    if (file == "zoria-weles.desktop") return "weles";
    if (file == "zoria-files.desktop") return "index";
    if (file == "lacquer.desktop") return "lacquer";
    if (file == "locket.desktop") return "locket";
    if (startsWith(file, "zoria-nox")) return "nox";
    if (file == "zoria-siphon.desktop") return "siphon";
    if (file == "zoria-strata.desktop") return "strata";
    if (file == "zoria-scrim.desktop") return "scrim";
    if (file == "zoria-sysadmin.desktop") return "sysadmin";
    if (file == "zoria-raven.nemo_action") return "raven";
    return "";
}
static std::function<bool(const std::string&)> g_keep = [](const std::string&) { return true; };
static const char* ENTRIES[] = {"dragnet.desktop", "zoria-weles.desktop", "zoria-files.desktop", "lacquer.desktop", "locket.desktop", "zoria-nox.desktop", "zoria-siphon.desktop", "zoria-strata.desktop", "zoria-scrim.desktop", "zoria-sysadmin.desktop", "zoria-settings.desktop"};
static const char* ICONS[] = {"zoria-dragnet.svg", "zoria-files.svg", "zoria-weles.svg", "lacquer.svg", "locket.svg", "zoria-siphon.svg", "zoria-strata.svg", "zoria-scrim.svg", "zoria-sysadmin.svg", "zoria.svg"};   // zoria.svg: the shell's own mark (the session entries name it)
// GLOAM and GRINDER were set aside as projects of their own (2026-12-09): the entries and icons an earlier install
// wrote for them are taken away with the rest, so no menu entry is left pointing at a program that is gone. Only an
// entry that names this shell's launcher is ours to take (a GLOAM installed by itself keeps its own).
static const char* FORMER_ENTRIES[] = {"gloam.desktop", "revish-grinder.desktop", "revish-music.desktop", "revish-min.desktop", "shellac.desktop"};
static const char* FORMER_ICONS[] = {"revish-gloam.svg", "revish-grinder.svg", "revish-music.svg", "shellac.svg"};   // shellac: LACQUER's name until 2026-12-19
// The entries, icons and Nemo actions of today under the shell's earlier names (ROADMAP 75: revish-files.desktop,
// zaiac-files.svg …) go too: an entry or action only when it runs one of the shell's scripts or programs.
static const char* EARLIER[] = {"revish", "zaiac"};
static bool runsOurs(const std::string& path) {
    std::string text = readFile(path);
    return text.find("/scripts/") != std::string::npos || text.find("-helper") != std::string::npos || text.find("/bin/revish-") != std::string::npos
        || text.find("/bin/zaiac-") != std::string::npos || text.find("/lib/revish/") != std::string::npos || text.find("/lib/zaiac/") != std::string::npos;
}
static std::vector<std::string> earlierNames(const char* name) {        // zoria-files.desktop -> revish-files.desktop, zaiac-files.desktop
    std::vector<std::string> out;
    std::string n = name;
    if (startsWith(n, "zoria")) for (auto was : EARLIER) out.push_back(was + n.substr(5));
    return out;
}
static bool formerOurs(const std::string& path) {
    std::string text = readFile(path);
    return text.find("/scripts/app.sh gloam") != std::string::npos || text.find("ipc call panel open beat") != std::string::npos
        || text.find("StartupWMClass=revish-music") != std::string::npos || text.find("/scripts/app.sh min") != std::string::npos
        || (text.find("StartupWMClass=shellac") != std::string::npos && text.find("/scripts/app.sh music") != std::string::npos);
}
static std::vector<std::string> removeFormer() {
    std::vector<std::string> gone;
    bool any = false;
    for (auto n : FORMER_ENTRIES) {
        std::string p = dataHome() + "/applications/" + n;
        if (exists(p) && formerOurs(p)) { unlink(p.c_str()); gone.push_back(p); any = true; }
    }
    if (any)
        for (auto n : FORMER_ICONS) {
            std::string p = dataHome() + "/icons/hicolor/scalable/apps/" + n;
            if (exists(p)) { unlink(p.c_str()); gone.push_back(p); }
        }
    return gone;
}


// NOX in Nemo's right-click menu (PRESETS D40): send to it, summarise with it, rename by content; and NOX's icon, which
// those show; the icon is the user's own drawing (pixel art), not one of the cats on black above
static const char* NEMO_ACTIONS[] = {"zoria-nox.nemo_action", "zoria-nox-summary.nemo_action", "zoria-nox-rename.nemo_action",
                                     // LOCKET's files (ROADMAP 21): lock, unlock, sign, check a signature
                                     "zoria-locket-lock.nemo_action", "zoria-locket-unlock.nemo_action", "zoria-locket-sign.nemo_action",
                                     "zoria-locket-verify.nemo_action",
                                     "zoria-quicklook.nemo_action",
                                     "zoria-raven.nemo_action"};                       // Send with RAVEN… (ROADMAP 27)                   // the quick look (ROADMAP 29)
static const char* NOX_ICON = "zoria-nox.svg";
static std::vector<std::string> removeEarlier() {
    std::vector<std::string> gone;
    auto drop = [&](const std::string& p, bool check) {
        if (exists(p) && !fs::is_symlink(p) && (!check || runsOurs(p))) { unlink(p.c_str()); gone.push_back(p); }
    };
    for (auto n : ENTRIES) for (auto& was : earlierNames(n)) drop(dataHome() + "/applications/" + was, true);
    for (auto n : NEMO_ACTIONS) for (auto& was : earlierNames(n)) drop(dataHome() + "/nemo/actions/" + was, true);
    if (!gone.empty()) {                                   // an icon has nothing in it to say whose it is: only beside an entry of ours
        for (auto n : ICONS) for (auto& was : earlierNames(n)) drop(dataHome() + "/icons/hicolor/scalable/apps/" + was, false);
        for (auto& was : earlierNames(NOX_ICON)) drop(dataHome() + "/icons/hicolor/scalable/apps/" + was, false);
        for (auto& was : earlierNames("zoria-raven.svg")) drop(dataHome() + "/icons/hicolor/scalable/apps/" + was, false);
        for (auto& was : earlierNames("zoria-weles.png")) drop(dataHome() + "/icons/hicolor/32x32/apps/" + was, false);
    }
    return gone;
}

std::vector<std::string> write(const std::string& root, const std::string& appsDir, const std::string& iconsDir, mode_t mode = 0644,
                               const std::string& nemoDir = "") {
    makeDirs(appsDir);
    makeDirs(iconsDir);
    std::vector<std::string> done;
    if (!nemoDir.empty()) {
        makeDirs(nemoDir);
        for (auto name : NEMO_ACTIONS) {
            std::string path0 = nemoDir + "/" + name;
            if (!g_keep(partOf(name))) { if (exists(path0) && runsOurs(path0)) unlink(path0.c_str()); continue; }
            std::string text = readFile(g_root + "/integrations/nemo/" + name);
            for (size_t p = 0; (p = text.find("@SHELL@", p)) != std::string::npos; p += root.size()) text.replace(p, 7, root);
            std::string path = nemoDir + "/" + name;
            writeText(path, text);
            chmod(path.c_str(), mode);
            done.push_back(path);
        }
        std::string icon = iconsDir + "/" + NOX_ICON;
        writeText(icon, readFile(g_root + "/assets/app-icons/" + NOX_ICON));
        chmod(icon.c_str(), mode);
        done.push_back(icon);
    }
    for (auto name : ENTRIES) {
        std::string path0 = appsDir + "/" + name;
        if (!g_keep(partOf(name))) { if (exists(path0) && runsOurs(path0)) unlink(path0.c_str()); continue; }
        std::string text = readFile(g_root + "/integrations/applications/" + name);
        for (size_t p = 0; (p = text.find("@ROOT@", p)) != std::string::npos; p += root.size()) text.replace(p, 6, root);
        std::string path = appsDir + "/" + name;
        writeText(path, text);
        chmod(path.c_str(), mode);
        done.push_back(path);
    }
    // The small pixel-art drawing is separately hand-pixelled for 32 px.
    const auto smallDir = fs::path(iconsDir).parent_path().parent_path() / "32x32/apps";
    makeDirs(smallDir.string());
    const auto small = (smallDir / "zoria-weles.png").string();
    copyFile2(g_root + "/assets/app-icons/zoria-weles-32.png", small);
    chmod(small.c_str(), mode);
    done.push_back(small);
    for (auto name : ICONS) {
        std::string path = iconsDir + "/" + name;
        writeText(path, readFile(g_root + "/assets/app-icons/" + name));
        chmod(path.c_str(), mode);
        done.push_back(path);
    }
    return done;
}
std::vector<std::string> install(const std::string& root) {
    removeFormer();
    removeEarlier();
    return write(root, dataHome() + "/applications", dataHome() + "/icons/hicolor/scalable/apps", 0644, dataHome() + "/nemo/actions");
}
std::vector<std::string> remove() {
    std::vector<std::string> gone;
    std::vector<std::string> paths;
    for (auto n : ENTRIES) paths.push_back(dataHome() + "/applications/" + n);
    paths.push_back(dataHome() + "/icons/hicolor/32x32/apps/zoria-weles.png");
    for (auto n : ICONS) paths.push_back(dataHome() + "/icons/hicolor/scalable/apps/" + n);
    for (auto n : NEMO_ACTIONS) paths.push_back(dataHome() + "/nemo/actions/" + n);
    paths.push_back(dataHome() + "/icons/hicolor/scalable/apps/" + NOX_ICON);
    for (auto& p : paths) if (exists(p)) { unlink(p.c_str()); gone.push_back(p); }
    for (auto& p : removeFormer()) gone.push_back(p);
    for (auto& p : removeEarlier()) gone.push_back(p);
    return gone;
}
std::vector<std::string> stage(const std::string& root, const std::string& dest) {
    return write(root, dest + "/usr/share/applications", dest + "/usr/share/icons/hicolor/scalable/apps", 0644, dest + "/usr/share/nemo/actions");
}
int main(const std::vector<std::string>& args) {
    std::vector<std::string> done;
    if (!args.empty() && args[0] == "install") done = install(args.size() > 1 ? args[1] : g_root);
    else if (!args.empty() && args[0] == "remove") done = remove();
    else if (args.size() == 3 && args[0] == "stage") done = stage(args[1], args[2]);
    else { fprintf(stderr, "usage: zoria-helper app-entries install [ROOT] | remove | stage ROOT DESTDIR\n"); return 2; }
    for (auto& p : done) printf("%s\n", p.c_str());
    return 0;
}
}  // namespace appentries

// ZORIA's profile for interactive fish (integrations/fish/conf.d/zoria-profile.fish): a file of its own in conf.d,
// beside the user's config.fish, which is never touched. --no-fish-profile leaves it out and takes one away.
static bool g_fishProfile = true;
// The parts of ZORIA's own setup that can be left out (install.sh's "Parts" page; --without and --with). Every one is
// in unless left out, but for rc: it comes in only where an rc is installed, or when asked for with --with rc.
// ROADMAP 10: the programs that run as applications of their own are parts too. Minimal is the shell, the helper, the
// presets and their themes, the cursors, icons and frames: none of the parts in APP_PARTS. Full is all of them. What
// was left out is kept (~/.config/zoria/parts-out): the next run of the installer starts from it, the session builds
// only what is in (scripts/build-apps.sh --chosen), and a program left out says so when started (scripts/app.sh).
struct PartInfo { std::string name, what; std::vector<Dep> needs; };
static const std::vector<PartInfo> PARTS = {
    {"cursors", "ZORIA's cursor themes", {}}, {"icons", "two mono icon themes", {}},
    {"fs", "the desktop filesystem (zoriafs) and the zoria command's files", {{"fusermount3", "fuse3", ""}}},
    {"fish", "zoria in fish: commands and completions", {{"fish", "fish", ""}}}, {"rc", "zoria in rc: the same commands", {}},
    {"frames", "Wayfire window frames", {}}, {"menu", "ZORIA's programs in the application menu", {}},
    {"weles", "Weles (and MIN), the editor", {}}, {"index", "INDEX, the file manager", {}},
    {"lacquer", "LACQUER, the music player", {{"/usr/lib/libmpv.so.2", "mpv", ""}}},
    {"locket", "LOCKET, the password manager", {}},
    {"trawl", "TRAWL, the browser (Qt WebEngine, the heaviest)", {{"/usr/lib/libQt6WebEngineCore.so.6", "qt6-webengine", ""}}},
    {"nox", "NOX, the agent", {{"bwrap", "bubblewrap", ""}}}, {"siphon", "SIPHON, the downloader", {}}, {"strata", "STRATA, the day journal", {}},
    {"scrim", "SCRIM, wallpapers, still and living", {{"/usr/lib/libLayerShellQtInterface.so.6", "layer-shell-qt", ""}}},
    {"sysadmin", "SYSADMIN, the admin panel (left out, the one inside the shell stays)", {{"/usr/lib/libvterm.so.0", "libvterm", ""}}},
    {"wpenguins", "WPenguins, penguins on the windows (off until you let them out)", {{"/usr/lib/libLayerShellQtInterface.so.6", "layer-shell-qt", ""}}},
    {"raven", "RAVEN, files between computers", {}},
    {"cart", "CART's helper: Steam, files and the gamepad on the couch screen", {}}};
static const std::set<std::string> APP_PARTS = {"fs", "fish", "rc", "menu", "weles", "index", "lacquer", "locket", "trawl", "nox", "siphon", "strata", "scrim", "sysadmin", "wpenguins", "raven", "cart"};
static std::set<std::string> g_without, g_with;
static std::string partsOutFile() { return config() + "/zoria/parts-out"; }
static std::set<std::string> savedOut() {
    std::set<std::string> out;
    for (auto& l : split(readFile(partsOutFile()), '\n'))
        if (!trim(l).empty()) out.insert(trim(l));
    return out;
}
static bool rcInstalled() {
    for (const char* p : {"/opt/plan9/bin/rc", "/usr/lib/plan9/bin/rc", "/usr/local/plan9/bin/rc"}) if (access(p, X_OK) == 0) return true;
    return which("rc");
}
static bool part(const std::string& name) {
    if (g_without.count(name)) return false;
    if (name == "rc") return g_with.count(name) || rcInstalled();
    return true;
}
static void saveParts() {
    if (g_without.empty()) { unlink(partsOutFile().c_str()); return; }
    std::string text;
    for (auto& n : g_without) text += n + "\n";
    makeDirs(config() + "/zoria");
    writeText(partsOutFile(), text);
}
static const char* FISH_PROFILE = "/fish/conf.d/zoria-profile.fish";
static const char* EARLIER_FISH_PROFILES[] = {"/fish/conf.d/revish-profile.fish", "/fish/conf.d/zaiac-profile.fish"};   // never two
static const char* RC_PROFILE = "/zoria/rc/zoria.rc";      // under ~/.config (integrations/rc/zoria.rc)
static int removeFishProfile(const std::string& home) {
    int gone = 0;
    std::vector<std::string> bases = {home};
    for (const char* p : {"native", "labwc"}) bases.push_back(home + "/zoria/profiles/" + std::string(p));
    for (auto& b : bases) {
        if (exists(b + FISH_PROFILE) && unlink((b + FISH_PROFILE).c_str()) == 0) gone++;
        for (auto was : EARLIER_FISH_PROFILES) if (exists(b + was) && unlink((b + was).c_str()) == 0) gone++;
    }
    return gone;
}

// The parts the user picked (install.sh's Parts page, or --parts-only on its own): each one in is set up, each one
// left out is not, and what an earlier run set up for it goes (links and entries of ours only). The choice is kept.
static bool removeWelesLinks() {
    bool any = false;
    std::error_code ec;
    for (const auto& pair : std::initializer_list<std::pair<const char*, const char*>>{{"/weles", "/bin/zoria-weles"}, {"/min", "/bin/zoria-min"}}) {
        const auto editorLink = env("HOME") + "/.local/bin" + pair.first;
        const auto to = fs::read_symlink(editorLink, ec);
        const auto prog = to.filename().string();            // also a link made under the shell's earlier names
        if ((to == g_root + pair.second || to == g_root + "/bin/zoria-weles" || prog == "revish-weles" || prog == "revish-min" || prog == "zaiac-weles")
            && unlink(editorLink.c_str()) == 0) { row("removed", editorLink); any = true; }
        ec.clear();
    }
    return any;
}
static bool removeFishFiles(const std::string& home) {
    bool any = false;
    std::error_code ec;
    for (const auto& [path, mark] : {std::pair<std::string, std::string>{home + "/fish/conf.d/zoria.fish", "# conf.d/zoria.fish"},
                                    {home + "/fish/completions/zoria.fish", "# completions/zoria.fish"}}) {
        std::string text;
        if (!fs::is_symlink(path, ec) && readFile(path, text) && text.rfind(mark, 0) == 0 && unlink(path.c_str()) == 0) any = true;
        ec.clear();
    }
    return any;
}
static void installParts(const std::string& home, const std::vector<std::string>& comps) {
    std::error_code ec;
    if (part("cursors")) row("cursor themes copied", std::to_string(copyCursors()));
    else row("cursor themes", "left out");
    if (!part("icons")) row("mono icon themes", "left out");
    else if (exists(g_root + "/assets/icon-themes/catalog.json")) {
        int rc = kde::iconThemesMain({"--destination", dataHome() + "/icons"});
        row("mono icon themes", rc == 0 ? "installed into " + dataHome() + "/icons (upstream authors and licences preserved)" : "skipped (see above)");
    }
    if (rootWritable()) {                                   // ZORIA's own programs, built as you (a package ships them)
        std::string out;
        int st = runAll({"sh", g_root + "/scripts/build-helper.sh", "--if-stale"}, out);
        row("resident helper", st == 0 ? "built (bin/zoria-helper)" : "not built (needs c++): " + lastLine(out, "?"));
        out.clear();
        st = runAll({"sh", g_root + "/scripts/build-imaging.sh", "--if-stale"}, out);
        row("picture helper", st == 0 ? "built (bin/zoria-imaging)" : "not built (needs c++ and Qt 6): " + lastLine(out, "?"));
        out.clear();
        if (part("fs")) {
            st = runAll({"sh", g_root + "/scripts/build-fs.sh", "--if-stale"}, out);
            row("Desktop filesystem", st == 0 ? "built (bin/zoriafs)" : "not built (needs fuse3): " + lastLine(out, "?"));
        } else row("Desktop filesystem", "left out");
    }
    if (!part("weles")) row("Weles", "left out");
    if (part("weles") && rootWritable() && (exists(g_root + "/vendor/weles/src/weles.cpp") || exists(env("HOME") + "/Projects/weles/src/weles.cpp"))) {
        std::string out;
        int st = runAll({"sh", g_root + "/scripts/build-apps.sh", "--if-stale", "--only", "weles"}, out);
        if (st != 0) row("Weles", "build failed: " + lastLine(out, "needs Qt 6 and ncursesw"));
    }
    const auto editor = g_root + "/bin/zoria-weles";
    if (part("weles") && access(editor.c_str(), X_OK) == 0) {
        const auto localBin = env("HOME") + "/.local/bin";
        makeDirs(localBin);
        // `min` (its first name) stays a second name: a link to the old program is moved over to Weles
        const auto legacyLink = localBin + "/min";
        if (fs::read_symlink(legacyLink, ec).filename() == "revish-min") unlink(legacyLink.c_str());     // the shell's program under its earlier name
        ec.clear();
        for (auto name : {"weles", "min"}) {
            const auto link = localBin + "/" + name;
            if (fs::read_symlink(link, ec) == editor || symlink(editor.c_str(), link.c_str()) == 0)
                row("Weles", link + (std::string(name) == "weles" ? " (weles --tui)" : ""));
            else
                row("Weles", "keeping existing " + link);
            ec.clear();
        }
    }
    if (!part("fish")) row("fish CLI & completions", "left out");
    if (part("fish") && exists(g_root + "/integrations/fish/conf.d/zoria.fish")) {
        auto installFishInto = [&](const std::string& base) {
            std::string fishConf = base + "/fish/conf.d", fishComp = base + "/fish/completions";
            makeDirs(fishConf);
            makeDirs(fishComp);
            copyFile2(g_root + "/integrations/fish/conf.d/zoria.fish", fishConf + "/zoria.fish");
            copyFile2(g_root + "/integrations/fish/completions/zoria.fish", fishComp + "/zoria.fish");
            // ZORIA was ZAIAC until 2026-12-16: the copies made under that name go, if they are ours and unchanged in kind
            for (const auto& [old, mark] : {std::pair<std::string, std::string>{fishConf + "/zaiac.fish", "# conf.d/zaiac.fish"},
                                            {fishComp + "/zaiac.fish", "# completions/zaiac.fish"}}) {
                std::string text;
                if (!fs::is_symlink(old, ec) && readFile(old, text) && text.rfind(mark, 0) == 0) unlink(old.c_str());
                ec.clear();
            }
            if (g_fishProfile && exists(g_root + "/integrations" + FISH_PROFILE)) copyFile2(g_root + "/integrations" + FISH_PROFILE, base + FISH_PROFILE);
            for (auto was : EARLIER_FISH_PROFILES) if (exists(base + was)) unlink((base + was).c_str());
        };
        installFishInto(home);
        for (const char* p : {"native", "labwc"})
            if (exists(home + "/zoria/profiles/" + std::string(p))) installFishInto(home + "/zoria/profiles/" + std::string(p));
        row("fish CLI & completions", "installed (zoria, also as zaiac; styx)");
        if (!g_fishProfile) { if (removeFishProfile(home)) row("fish profile", "removed"); else row("fish profile", "left out"); }
        else row("fish profile", which("eza") ? "installed: ls, ll and la through eza in interactive shells (your config.fish is untouched)"
                                               : "installed; it does nothing until eza is there (ls, ll and la stay the system's)");
    }
    // rc (Plan 9's shell, or Byron Rakitzis's) beside fish: the same commands, in a file the user's profile reads,
    // since rc has no folder of drop-ins and the user's own profile is never touched
    if (part("rc") && exists(g_root + "/integrations/rc/zoria.rc")) {
        makeDirs(home + "/zoria/rc");
        copyFile2(g_root + "/integrations/rc/zoria.rc", home + RC_PROFILE);
        row("rc", std::string(rcInstalled() ? "" : "rc is not installed; ") + "zoria, zaiac and styx: add '. $HOME/.config" + RC_PROFILE
            + "' to ~/.rcrc or $home/lib/profile");
    } else row("rc", g_without.count("rc") ? "left out" : "no rc here (install 9base or plan9port, or ask for it: --with rc)");
    // the zoria command (scripts/zoria.fish, run by fish whatever your shell) for either shell
    if ((part("fish") || part("rc")) && exists(g_root + "/scripts/zoria.fish")) {
        std::string localBin = env("HOME") + "/.local/bin";
        makeDirs(localBin);
        for (const char* name : {"zoria", "zaiac"}) {   // zaiac: the command's name until 2026-12-16
            std::string link = localBin + "/" + name;
            unlink(link.c_str());
            (void)symlink((g_root + "/scripts/zoria.fish").c_str(), link.c_str());
        }
    }
    if (part("frames") && std::find(comps.begin(), comps.end(), "wayfire") != comps.end() && !exists("/usr/lib/zoria/zoria-deco.so")) {
        std::string out;
        int st = runAll({"sh", g_root + "/scripts/build-wayfire-deco.sh", "--if-stale"}, out);
        row("Wayfire window frames", st == 0 ? "built (zoria-deco)" : "not built, the stock ones are used: " + lastLine(out, "needs wayfire's headers and c++"));
    }
    if (rootWritable() && part("menu")) {                   // a package brings these in /usr/share
        appentries::g_keep = [](const std::string& p) { return p.empty() || part(p); };
        appentries::install(g_root);
        std::string in;
        for (auto [p, name] : {std::pair{"trawl", "TRAWL"}, {"index", "INDEX"}, {"weles", "Weles"}, {"lacquer", "LACQUER"}, {"locket", "LOCKET"}, {"siphon", "SIPHON"}, {"strata", "STRATA"}, {"scrim", "SCRIM"}, {"sysadmin", "SYSADMIN"}})
            if (part(p)) in += (in.empty() ? "" : ", ") + std::string(name);
        row(in.empty() ? "application menu" : in, in.empty() ? "ZORIA's settings only (its programs are left out)"
                                                : "in the application menu (Settings → Default apps makes them the defaults, if you like)"
                                                  + std::string(part("nox") ? "; Send to NOX in Nemo" : ""));
    } else if (rootWritable() && !appentries::remove().empty()) row("application menu", "ZORIA's entries taken away (left out)");
    if (!part("weles") && removeWelesLinks()) row("Weles", "its links in ~/.local/bin taken away");
    if (!part("fish") && removeFishFiles(home)) row("fish CLI & completions", "taken away (left out)");
    if (!part("rc") && g_without.count("rc") && fs::is_regular_file(home + RC_PROFILE, ec) && unlink((home + RC_PROFILE).c_str()) == 0)
        row("rc", "taken away (left out)");
    if (!part("fish") && !part("rc")) for (const char* name : {"zoria", "zaiac"}) {
        const std::string link = env("HOME") + "/.local/bin/" + name;
        if (fs::read_symlink(link, ec) == fs::path(g_root + "/scripts/zoria.fish") && unlink(link.c_str()) == 0) row("zoria command", link + " taken away");
        ec.clear();
    }
    for (auto [p, name] : {std::pair{"index", "INDEX"}, {"lacquer", "LACQUER"}, {"locket", "LOCKET"}, {"trawl", "TRAWL"}, {"nox", "NOX"}, {"siphon", "SIPHON"}, {"strata", "STRATA"}, {"scrim", "SCRIM"}, {"sysadmin", "SYSADMIN"}, {"wpenguins", "WPenguins"}, {"raven", "RAVEN"}, {"cart", "CART's helper"}})
        if (!part(p)) row(name, "left out (./install.sh --parts adds it)");
    saveParts();
}

static void installUser(const std::string& preset, const std::vector<std::string>& comps, bool stock, bool chosen) {
    std::string key = !preset.empty() ? tokensKey(presets::publicName(preset)) : "";
    std::string home = config();
    setenv("ZORIA_BASE_CONFIG_HOME", home.c_str(), 1);    // the adapters write the real configuration, never a profile
    {                                                       // what the shell left under its earlier names takes the name ZORIA first (ROADMAP 75)
        std::string out;
        if (runAll({"sh", g_root + "/scripts/rename-to-zoria.sh"}, out) == 0 && !trim(out).empty()) say(trim(out));
    }
    makeDirs(home + "/zoria");
    std::error_code ec;
    if (rootWritable()) {                                   // a packaged ZORIA (/usr/share/zoria) is root's and ready
        std::vector<std::string> scripts = {g_root + "/install.sh"};
        for (auto& e : fs::directory_iterator(g_root + "/scripts", ec))
            if (e.path().extension() == ".sh" || e.path().extension() == ".fish") scripts.push_back(e.path().string());
        for (auto& s : scripts) {
            struct stat st;
            if (stat(s.c_str(), &st) == 0) chmod(s.c_str(), st.st_mode | 0111);
        }
    }
    say("== user-level setup");
    installParts(home, comps);
    row("private profile", profile::prepare("hyprland"));
    std::string seeded = seedSettings(preset.empty() ? "standard" : preset, chosen);
    row("shell settings", !seeded.empty() ? "started on " + presets::publicName(preset.empty() ? "standard" : preset) : "kept (already there)");
    try {
        tokens::tokens(key);
        writeText(home + "/zoria/preset", key + "\n");
    } catch (const std::out_of_range&) {
        key = "standard";                                   // a preset without a native frame keeps the plain one
        if (!exists(home + "/zoria/preset")) writeText(home + "/zoria/preset", key + "\n");
    }
    std::string stockOff = home + "/zoria/stock-off";
    if (stock) {
        unlink(stockOff.c_str());
        std::string saved = backup(userConfigs(), "install");
        if (!saved.empty()) row("your configs backed up", saved);
    } else {
        writeText(stockOff, "");
    }
    for (auto& comp : comps) {
        try {
            auto a = applier::apply(comp, key, "", false, {}, js::Value());
            std::string kept;
            for (auto& l : a.log) if (startsWith(l, "kept your own")) { kept = l; break; }
            row(comp + ": frame and keys", "written" + (kept.empty() ? "" : "  (" + kept + ")"));
        } catch (const std::exception& e) {                 // one compositor failing must not stop the other
            row(comp + ": frame and keys", std::string("FAILED: ") + e.what());
        }
    }
    if (stock) {
        for (auto& path : userConfigs()) {
            std::string text;
            if (fs::is_regular_file(path, ec) && readFile(path, text) && text.find("zoria") != std::string::npos) row("ZORIA part in", path);
        }
    } else {
        row("your compositor configs", "not touched (--no-stock); use the ZORIA login entries");
    }
}

// ------------------------------------------------------------------------------------------------- root commands
static std::vector<std::string> stageSessions(const std::vector<std::string>& comps) {
    std::string tmp = cacheHome() + "/zoria/sessions";
    makeDirs(tmp);
    std::vector<std::string> files;
    for (auto& comp : comps) {
        std::string src = g_root + "/integrations/sessions/zoria-" + comp + ".desktop", out;
        for (auto& line : split(readFile(src), '\n'))
            out += (startsWith(line, "Exec=") ? "Exec=" + g_root + "/scripts/start-session.sh " + comp : line) + "\n";
        out.pop_back();
        std::string dst = tmp + "/" + baseName(src);
        writeText(dst, out);
        files.push_back(dst);
    }
    return files;
}

static const char* HOOK = "/etc/pacman.d/hooks/zoria-hyprland-plugins.hook";

static std::string userName() {                             // getpass.getuser()
    for (auto v : {"LOGNAME", "USER", "LNAME", "USERNAME"}) if (!env(v).empty()) return env(v);
    struct passwd* pw = getpwuid(getuid());
    return pw ? pw->pw_name : std::to_string(getuid());
}

static std::string stageHook() {
    std::string tmp = cacheHome() + "/zoria";
    makeDirs(tmp);
    std::string text = readFile(g_root + "/integrations/pacman/zoria-hyprland-plugins.hook"), user = userName();
    for (size_t p = 0; (p = text.find("@USER@", p)) != std::string::npos; p += user.size()) text.replace(p, 6, user);
    for (size_t p = 0; (p = text.find("@ROOT@", p)) != std::string::npos; p += g_root.size()) text.replace(p, 6, g_root);
    std::string out = tmp + "/zoria-hyprland-plugins.hook";
    writeText(out, text);
    return out;
}

// Waking from a gamepad (ROADMAP 187): a udev rule that lets a USB gamepad's port wake the computer (power/wakeup of
// the USB device above a joystick input device; never a mouse or a keyboard). CART first brings it, --pad-wake asks
// for it on the desktop. Installed into /etc like the hook above; a package may ship it in /usr/lib/udev/rules.d.
static const char* PAD_WAKE_RULE = "/etc/udev/rules.d/70-zoria-pad-wake.rules";
static const char* PAD_WAKE_PACKAGED = "/usr/lib/udev/rules.d/70-zoria-pad-wake.rules";
static std::string padWakeSource() { return g_root + "/integrations/udev/70-zoria-pad-wake.rules"; }

using Cmd = std::vector<std::string>;
static std::vector<Cmd> padWakeCommands() {
    if (exists(PAD_WAKE_PACKAGED)) return {};
    return {{"sudo", "install", "-Dm644", padWakeSource(), PAD_WAKE_RULE},
            {"sudo", "udevadm", "control", "--reload"},
            {"sudo", "udevadm", "trigger", "--action=change", "--subsystem-match=input", "--property-match=ID_INPUT_JOYSTICK=1"}};
}

static std::pair<std::vector<Cmd>, std::vector<std::string>> rootCommands(const std::vector<std::string>& missingRequired, const std::vector<std::string>& missing,
                                                                         const std::vector<std::string>& comps, bool padWake = false) {
    std::vector<Cmd> cmds;
    std::vector<std::string> pkgs;
    for (auto& v : {missingRequired, missing}) for (auto& p : v) if (p.find(' ') == std::string::npos) pkgs.push_back(p);
    bool pacman = which("pacman");
    if (!pkgs.empty() && pacman) {
        Cmd c = {"sudo", "pacman", "-S", "--needed"};
        c.insert(c.end(), pkgs.begin(), pkgs.end());
        cmds.push_back(c);
    }
    bool packaged = !rootWritable();                        // the package brought the login entries
    if (!comps.empty() && !packaged) {
        Cmd c = {"sudo", "install", "-Dm644"};
        for (auto& f : stageSessions(comps)) c.push_back(f);
        c.insert(c.end(), {"-t", "/usr/share/wayland-sessions/"});
        cmds.push_back(c);
    }
    if (std::find(comps.begin(), comps.end(), "hyprland") != comps.end() && pacman && !packaged) cmds.push_back({"sudo", "install", "-Dm644", stageHook(), HOOK});
    if (padWake) for (auto& c : padWakeCommands()) cmds.push_back(c);
    return {cmds, pacman ? std::vector<std::string>{} : pkgs};
}

// run this program again with a changed environment (labwc's own writer reads ZORIA_BASE_CONFIG_HOME and friends)
static int runSelf(const std::vector<std::string>& args, std::string& out, const std::vector<std::pair<std::string, std::string>>& setEnv,
                   const std::vector<std::string>& unsetEnv) {
    std::vector<std::pair<std::string, std::string>> saved;
    std::vector<std::string> wasUnset;
    for (auto& [k, v] : setEnv) { if (getenv(k.c_str())) saved.push_back({k, getenv(k.c_str())}); else wasUnset.push_back(k); setenv(k.c_str(), v.c_str(), 1); }
    for (auto& k : unsetEnv) { if (getenv(k.c_str())) saved.push_back({k, getenv(k.c_str())}); unsetenv(k.c_str()); }
    std::vector<std::string> argv = {g_root + "/bin/zoria-helper"};
    argv.insert(argv.end(), args.begin(), args.end());
    int st = runAll(argv, out);
    for (auto& k : wasUnset) unsetenv(k.c_str());
    for (auto& [k, v] : saved) setenv(k.c_str(), v.c_str(), 1);
    return st;
}

static void installLabwc(const std::string& preset, bool chosen) {   // labwc has no include: its folder is ZORIA's
    if (!which("labwc")) { row("labwc", "not installed; skipped"); return; }
    if (!seedSettings(preset.empty() ? "standard" : preset, chosen, "labwc").empty())
        row("labwc shell settings", "started on " + presets::publicName(preset.empty() ? "standard" : preset));
    if (!rootWritable()) {
        row("labwc workspace helper", exists(g_root + "/bin/zoria-workspaces") ? "packaged" : "MISSING from the package");
    } else {
        std::string out;
        int st = runAll({"sh", g_root + "/scripts/build-labwc-tools.sh"}, out);
        row("labwc workspace helper", st == 0 ? "built (bin/zoria-workspaces)" : "NOT BUILT: " + lastLine(out, "needs wayland-scanner and cc"));
    }
    std::string out, ignored;
    std::vector<std::pair<std::string, std::string>> e = {{"ZORIA_BASE_CONFIG_HOME", config()}, {"XDG_CONFIG_HOME", config()}};
    int st = runSelf({"labwc", "install"}, out, e, {"ZORIA_COMPOSITOR"});
    if (st == 0) runSelf({"labwc", "theme", presets::publicName(preset), "{}"}, ignored, e, {"ZORIA_COMPOSITOR"});
    row("labwc configuration", st == 0 ? "written (pick labwc at the login screen)" : "FAILED: " + lastLine(out, "?"));
    for (auto& line : split(out, '\n'))
        if (startsWith(line, "Backup:")) row("your labwc config", trim(line.substr(line.find(':') + 1)));
}

static std::vector<Cmd> sddmCommands(const std::string& preset) {
    // Keep the dedicated installer and --system on the same path. It prepares
    // the files as the user and asks sudo only for the system destinations.
    return {{"sh", g_root + "/scripts/install-sddm.sh", "--apply", preset}};
}

// ------------------------------------------------------------------------------------------------------ uninstall
// every marked part (a line starting with BEGIN to a line starting with END), with the line break before it, becomes one
static std::string withoutParts(const std::string& text, const std::string& begin, const std::string& end) {
    std::string out;
    size_t at = 0;
    for (;;) {
        size_t b = std::string::npos;
        for (size_t p = at; (p = text.find(begin, p)) != std::string::npos; p++) if (p == 0 || text[p - 1] == '\n') { b = p; break; }
        if (b == std::string::npos) break;
        size_t e = std::string::npos;
        for (size_t p = b + begin.size(); (p = text.find(end, p)) != std::string::npos; p++) if (text[p - 1] == '\n') { e = p; break; }
        if (e == std::string::npos) break;
        size_t start = b > at && text[b - 1] == '\n' ? b - 1 : b;
        size_t nl = text.find('\n', e);
        size_t stop = nl == std::string::npos ? text.size() : nl + 1;
        out += text.substr(at, start - at) + "\n";
        at = stop;
    }
    return out + text.substr(at);
}

static void uninstall() {
    std::string home = config();
    say("== removing the ZORIA parts");
    std::string saved = backup(userConfigs(), "uninstall");
    if (!saved.empty()) row("your configs backed up", saved);
    std::vector<std::array<std::string, 3>> blocks = {{home + "/hypr/hyprland.lua", "-- >>> zoria", "-- <<< zoria"},
                                                      {home + "/hypr/hyprland.conf", "# >>> zoria", "# <<< zoria"},
                                                      {home + "/wayfire.ini", "# >>> zoria", "# <<< zoria"}};
    std::error_code ec;
    for (auto& [path, begin, end] : blocks) {
        std::string text;
        if (!fs::is_regular_file(path, ec) || !readFile(path, text)) continue;
        std::string out = withoutParts(text, begin, end);
        if (out != text) {
            writeText(path, trim(out).empty() ? "" : out);
            row("part removed from", path);
        }
    }
    for (auto p : {"/hypr/zoria.lua", "/hypr/zoria.conf", "/hypr/zoria-session.conf", "/zoria/wayfire.ini"}) {
        std::string path = home + p;
        if (fs::is_regular_file(path, ec)) { unlink(path.c_str()); row("removed", path); }
    }
    bool had = false;
    for (auto& prof : apps::firefoxProfiles()) if (exists(prof + "/chrome/zoria-colors.css")) had = true;
    apps::firefoxRemove();                                  // what the former Firefox theming left, and its Plasma start guard
    if (had) row("Firefox colours", "removed (restart Firefox)");
    apps::removeGuard(home);
    if (removeFishProfile(home)) row("fish profile", "removed");
    if (fs::is_regular_file(home + RC_PROFILE, ec) && unlink((home + RC_PROFILE).c_str()) == 0) row("removed", home + RC_PROFILE);
    ec.clear();
    for (const auto& pair : std::initializer_list<std::pair<const char*, const char*>>{{"/weles", "/bin/zoria-weles"}, {"/min", "/bin/zoria-min"}}) {
        const auto editorLink = env("HOME") + "/.local/bin" + pair.first;
        const auto to = fs::read_symlink(editorLink, ec);
        const auto prog = to.filename().string();            // also a link made under the shell's earlier names
        if ((to == g_root + pair.second || prog == "revish-weles" || prog == "revish-min" || prog == "zaiac-weles")
            && unlink(editorLink.c_str()) == 0)
            row("removed", editorLink);
        ec.clear();
    }
    if (!appentries::remove().empty()) row("menu entries removed", "TRAWL, INDEX, Weles, LACQUER, LOCKET");
    std::vector<std::string> names = formerCursors();
    for (auto& n : bundledCursors()) names.push_back(n);
    int gone = removeCursors(names);
    if (gone) row("cursor themes removed", std::to_string(gone));
    int iconsGone = removeBundledIconThemes();
    if (iconsGone) row("mono icon themes removed", std::to_string(iconsGone));
    makeDirs(home + "/zoria");
    writeText(home + "/zoria/stock-off", "");
    say();
    say("Kept: your settings and the private profile (~/.config/zoria, ~/.local/state/zoria). Delete them by hand if you want.");
    std::vector<std::string> backups;
    for (auto& e : fs::directory_iterator(home, ec)) if (startsWith(e.path().filename().string(), "labwc.before-zoria-")) backups.push_back(e.path().string());
    std::sort(backups.begin(), backups.end());
    if (!backups.empty()) say("labwc: ~/.config/labwc is ZORIA's; your own is in " + backups[0] + " (move it back by hand).");
    say("The login-screen entries need root:");
    say(std::string("  sudo rm -f /usr/share/wayland-sessions/zoria-hyprland.desktop /usr/share/wayland-sessions/zoria-wayfire.desktop ") + HOOK);
    if (exists(PAD_WAKE_RULE)) {                            // CART's gamepad wake rule (ROADMAP 187), when it was installed
        say("The gamepad wake rule needs root too (a pad's port it switched on stays so until it is plugged in again):");
        say(std::string("  sudo rm -f ") + PAD_WAKE_RULE + " && sudo udevadm control --reload");
    }
}

// ----------------------------------------------------------------------------------------------------------- main
static const char* HELP =
    "usage: install.sh [-h] [--check] [--preset PRESET] [--interface desktop|cart] [--pad-wake] [--no-stock] [--sddm] [--greeter] [--system] [--no-fish-profile] [--uninstall] [--deps-json]\n\n"
    "Install ZORIA for Hyprland and Wayfire.\n\n"
    "options:\n"
    "  --check          only report; write nothing\n"
    "  --preset PRESET  the preset to start on\n"
    "  --interface desktop|cart  how the session starts: the desktop, or CART first (the couch screen, for a gamepad)\n"
    "  --pad-wake       let a USB gamepad wake the computer: a udev rule in /etc/udev/rules.d (root; --interface cart adds it)\n"
    "  --no-stock       leave your own compositor configuration alone\n"
    "  --sddm           print the SDDM setup command (apply it with --system)\n"
    "  --greeter        also stage the ZORIA greeter for greetd and print its root commands\n"
    "  --system         run the root commands with sudo\n"
    "  --no-packages    leave the packages alone (install.sh asked about them itself); the login entries are still set up\n"
    "  --no-fish-profile  leave out (and take away) the profile for interactive fish: ls, ll and la through eza\n"
    "  --without PARTS  leave these parts of ZORIA's own setup out, comma-separated (--parts lists them)\n"
    "  --with PARTS     ask for parts that are not in by default (rc, where no rc is installed)\n"
    "  --parts          the parts: name, what, in now, packages it needs, in full, in minimal (tab-separated)\n"
    "  --parts-only     set up only the parts (with --without and --with): install.sh --parts\n"
    "  --uninstall      remove the ZORIA parts from your compositor configuration\n"
    "  --deps-json      print every dependency and whether it is installed, as JSON\n"
    "\nFor install.sh's own questions (it reads these; you need not):\n"
    "  --deps-tsv         the same as lines: group, program, package, what it is for, 1 when installed\n"
    "  --github-repos     a GitHub \"list repositories\" answer on stdin -> name and description a line (no forks, no archives)\n"
    "  --github-packages  a GitHub \"latest release\" answer on stdin -> tag, file and address of each Arch package in it\n";

namespace installer {
int main(const std::vector<std::string>& args) {
    bool check = false, noStock = false, labwc = false, sddm = false, greeter = false, system = false, uninst = false, depsJson = false, noPackages = false, partsOnly = false;
    bool padWake = false;
    std::string preset, iface;
    for (size_t i = 0; i < args.size(); i++) {
        const std::string& a = args[i];
        if (a == "-h" || a == "--help") { fputs(HELP, stdout); return 0; }
        else if (a == "--check") check = true;
        else if (a == "--no-stock") noStock = true;
        else if (a == "--labwc") labwc = true;
        else if (a == "--sddm") sddm = true;
        else if (a == "--greeter") greeter = true;
        else if (a == "--system") system = true;
        else if (a == "--pad-wake") padWake = true;
        else if (a == "--no-packages") noPackages = true;
        else if (a == "--no-fish-profile") g_fishProfile = false;
        else if ((a == "--without" || a == "--with") && i + 1 < args.size()) {
            auto& into = a == "--without" ? g_without : g_with;
            for (auto& name : split(args[++i], ',')) {
                if (std::none_of(PARTS.begin(), PARTS.end(), [&](auto& p) { return p.name == name; })) { fprintf(stderr, "no part called %s (--parts lists them)\n", name.c_str()); return 2; }
                into.insert(name);
            }
        }
        else if (a == "--parts") {
            // name, what it is, 1 when it is in now (as last picked; at first: as full), the packages it needs (install.sh
            // asks for those not installed), 1 when full takes it, 1 when minimal takes it
            const auto out = savedOut();
            for (auto& p : PARTS) {
                std::string missing;
                for (auto& d : p.needs) missing += (missing.empty() ? "" : " ") + d.package;
                const bool full = p.name == "rc" ? rcInstalled() : true;
                printf("%s\t%s\t%d\t%s\t%d\t%d\n", p.name.c_str(), p.what.c_str(), out.count(p.name) ? 0 : full ? 1 : 0, missing.c_str(), full ? 1 : 0,
                       APP_PARTS.count(p.name) ? 0 : 1);
            }
            return 0;
        }
        else if (a == "--uninstall") uninst = true;
        else if (a == "--parts-only") partsOnly = true;
        else if (a == "--deps-json") depsJson = true;
        else if (a == "--deps-tsv") {
            auto cell = [](std::string s) { for (auto& c : s) if (c == '\t' || c == '\n') c = ' '; return s; };
            for (auto& d : deps().a)
                printf("%s\t%s\t%s\t%s\t%d\n", cell(d["group"].str()).c_str(), cell(d["what"].str()).c_str(), cell(d["package"].str()).c_str(), cell(d["why"].str()).c_str(), d["ok"].truthy() ? 1 : 0);
            return 0;
        }
        else if (a == "--github-repos" || a == "--github-packages") {
            // install.sh asks GitHub with curl; what comes back is read here, so the script needs no JSON tool of its own
            std::string in, line;
            char buf[65536];
            size_t n;
            while ((n = fread(buf, 1, sizeof buf, stdin)) > 0) in.append(buf, n);
            auto cell = [](std::string s) { for (auto& c : s) if (c == '\t' || c == '\n' || c == '\r') c = ' '; return s; };
            try {
                js::Value v = js::parse(in);
                if (a == "--github-repos") {
                    for (auto& r : v.a)
                        if (!r["fork"].truthy() && !r["archived"].truthy() && r["name"].isStr())
                            printf("%s\t%s\n", cell(r["name"].str()).c_str(), cell(r["description"].isStr() ? r["description"].str() : "").c_str());
                } else {
                    for (auto& as : v["assets"].a) {
                        const std::string name = as["name"].str(), url = as["browser_download_url"].str();
                        // only what pacman installs, and only from GitHub's own release addresses
                        if (endsWith(name, ".pkg.tar.zst") && name[0] != '.' && name[0] != '-' && name.find_first_of("/|\\'\"$`") == std::string::npos && startsWith(url, "https://github.com/") && url.find_first_of(" \t\n'\"\\$`;|&<>") == std::string::npos)
                            printf("%s\t%s\t%s\n", cell(v["tag_name"].str()).c_str(), cell(name).c_str(), url.c_str());
                    }
                }
            } catch (const std::exception&) { return 1; }
            return 0;
        }
        else if ((a == "--interface" && i + 1 < args.size()) || startsWith(a, "--interface=")) {
            iface = a == "--interface" ? args[++i] : a.substr(12);
            if (iface != "desktop" && iface != "cart") { fprintf(stderr, "--interface is desktop or cart, not %s\n", iface.c_str()); return 2; }
        }
        else if (a == "--preset" && i + 1 < args.size()) preset = args[++i];
        else if (startsWith(a, "--preset=")) preset = a.substr(9);
        else { fprintf(stderr, "install.sh: unrecognized argument %s\n%s", a.c_str(), HELP); return 2; }
    }
    try {
        if (depsJson) { printf("%s\n", py::dumps(deps()).c_str()); return 0; }
        if (geteuid() == 0) { fprintf(stderr, "Run this as your own user, not as root: it sets up your home directory.\n"); return 1; }
        if (uninst) { uninstall(); return 0; }
        if (partsOnly) {                                   // install.sh --parts: the parts alone, nothing else of the setup
            say("== the parts of ZORIA");
            std::vector<std::string> comps;                 // as report() finds them, without its table
            for (auto& d : COMPOSITORS) if (present(d.what)) comps.push_back(lower(d.what));
            installParts(config(), comps);
            return 0;
        }
        if (!preset.empty()) {
            try { presets::publicName(preset); } catch (const std::out_of_range& e) { fprintf(stderr, "%s\n", e.what()); return 1; }
        }
        Report r = report();
        if (check) return !r.missingRequired.empty() || (r.comps.empty() && !which("labwc")) ? 1 : 0;
        if (!r.missingRequired.empty()) {
            std::string list;
            for (auto& p : r.missingRequired) list += (list.empty() ? "" : " ") + p;
            say();
            say("Install the required packages first:  sudo pacman -S --needed " + list);
            return 1;
        }
        if (r.comps.empty() && !(labwc && which("labwc"))) {
            say();
            say("No compositor found. Install Hyprland or Wayfire first:  sudo pacman -S --needed hyprland   (or wayfire)");
            return 1;
        }
        std::string chosen = preset;
        if (preset.empty()) {
            std::string saved = config() + "/zoria/preset";
            preset = exists(saved) ? trim(readFile(saved)) : "standard";
        }
        say();
        installUser(preset, r.comps, !noStock, !chosen.empty());
        if (!iface.empty()) row("interface", setInterface(iface));
        if (labwc) installLabwc(preset, !chosen.empty());
        if (iface == "cart") padWake = true;              // CART first: the pad may wake the computer it starts on
        if (padWake) row("pad wake", exists(PAD_WAKE_PACKAGED) ? std::string("the package's rule is in place (") + PAD_WAKE_PACKAGED + ")"
                                     : exists(PAD_WAKE_RULE) ? std::string("the rule is in place, installed again from here (") + PAD_WAKE_RULE + ")"
                                     : std::string("a USB gamepad may wake the computer once the rule is installed (needs root, below)"));
        auto [cmds, unknown] = rootCommands({}, noPackages ? std::vector<std::string>{} : r.missing, r.comps, padWake);
        if (sddm) for (auto& c : sddmCommands(preset)) cmds.push_back(c);
        if (greeter) {                    // the greeter's steps are printed by its own script (switching the login manager is yours)
            say();
            say("== the ZORIA greeter");
            std::string out;
            runAll({"sh", g_root + "/scripts/install-greeter.sh", !preset.empty() ? presets::publicName(preset) : "STANDARD"}, out);
            fputs(out.c_str(), stdout);
        }
        say();
        say("== needs root");
        bool failedRoot = false;
        if (system) {
            for (auto& c : cmds) {
                say("  running: " + shellJoin(c));
                std::string cmd = shellJoin(c);
                if (::system(cmd.c_str()) != 0) { say("  that command failed: " + cmd); failedRoot = true; }
            }
        } else {
            for (auto& c : cmds) say("  " + shellJoin(c));
            say("  (run these yourself, or run install.sh --system)");
        }
        if (!unknown.empty()) {
            std::string list;
            for (auto& p : unknown) list += (list.empty() ? "" : " ") + p;
            say("  no pacman here: install these with your package manager: " + list);
        }
        say();
        say("== next");
        say("  Log out and pick a session at the login screen:");
        say("    ZORIA (Hyprland) / ZORIA (Wayfire)   after the login-screen entries above are installed");
        if (!noStock) say("    or your usual Hyprland / Wayfire entry: it now starts the shell too");
        if (labwc && which("labwc")) say("    labwc: its own entry (labwc starts the shell from ~/.config/labwc/autostart)");
        say("  After logging in, a report of what runs and what is missing:  sh " + g_root + "/scripts/selfcheck.sh");
        say("  Window title bars on Hyprland (optional):  sh " + g_root + "/scripts/build-hyprland-plugins.sh");
        say("  Take it out again:  ./install.sh --uninstall");
        if (failedRoot) { say(); say("A step that needs root did not finish (above): the login-screen entries may be missing. Run install.sh again."); return 1; }
        return 0;
    } catch (const std::exception& e) {
        fprintf(stderr, "install.sh: %s\n", e.what());
        return 1;
    }
}
}  // namespace installer

// ------------------------------------------------------------------------------------------- tests (testhooks.hpp)
namespace {
using testhooks::Add;
Add ih1("installer.stage_hook", [](const js::Value&) { return js::Value(stageHook()); });
Add ih2("installer.HOOK", [](const js::Value&) { return js::Value(std::string(HOOK)); });
Add ih6("installer.PAD_WAKE_RULE", [](const js::Value&) { return js::Value(std::string(PAD_WAKE_RULE)); });
Add ih3("installer.root_commands", [](const js::Value& a) {
    auto [cmds, left] = rootCommands(testhooks::strv(a[0]), testhooks::strv(a[1]), testhooks::strv(a[2]), a[3].truthy());
    js::Value c = js::Value::array();
    for (auto& cmd : cmds) c.push(testhooks::strs(cmd));
    return js::Value::array().push(c).push(testhooks::strs(left));
});
Add ih4("app_entries.ENTRIES", [](const js::Value&) { return testhooks::strs(std::vector<std::string>(std::begin(appentries::ENTRIES), std::end(appentries::ENTRIES))); });
Add ih5("app_entries.ICONS", [](const js::Value&) { return testhooks::strs(std::vector<std::string>(std::begin(appentries::ICONS), std::end(appentries::ICONS))); });
}  // namespace
