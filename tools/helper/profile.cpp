// profile.cpp — revish-helper profile …: which desktop runs, and the private configuration a non-KDE session gets
// (scripts/desktop_settings.py backend, session_paths.py, session_profile.py).
//
//   revish-helper profile backend               labwc, hyprland, wayfire or kwin
//   revish-helper profile path                  where the running session's appearance lives (its profile, or ~/.config)
//   revish-helper profile prepare [SESSION]     the session's private profile, made ready; prints its path
//   revish-helper profile state [SESSION]       the session's private state directory, made ready; prints its path
//
// Every session that is not KDE gets a private profile: labwc its own, Hyprland and Wayfire one shared "native" profile,
// so a preset chosen in either is the same and nothing they write reaches KDE's files. Unrelated applications' entries
// are linked into it; desktop-owned ones are copied once and never linked back. Global configuration is never changed.
#include "profile.hpp"
#include "adapters/look.hpp"

#include <filesystem>
#include <sstream>
#include <unistd.h>
#include <set>
#include <stdexcept>

using namespace helper;
namespace fs = std::filesystem;

namespace profile {

std::string backend() {
    std::string explicitName = lower(trim(env("REVISH_COMPOSITOR")));
    if (!explicitName.empty()) return explicitName;
    std::string desktop = lower(env("XDG_CURRENT_DESKTOP"));
    for (auto name : {"labwc", "hyprland", "wayfire"})          // the same order as services/Compositor.qml
        if (desktop.find(name) != std::string::npos) return name;
    return "kwin";
}

std::string profileName(const std::string& nameIn) {
    std::string name = nameIn.empty() ? backend() : nameIn;
    return name == "labwc" ? "labwc" : name == "hyprland" || name == "wayfire" ? "native" : "";
}

std::string sessionProfile(const std::string& name) {
    std::string p = profileName(name);
    return p.empty() ? "" : configHome() + "/revish/profiles/" + p;
}

std::string appearanceConfig() {
    std::string p = sessionProfile();
    return p.empty() ? configHome() : p;
}

// Session policy and appearance are never shared through a symlink.
static const std::set<std::string> PRIVATE = {"fish", "alacritty", "qt6ct", "qt5ct", "gtk-3.0", "gtk-4.0", "kdeglobals", "kwinrc", "kcminputrc",
                                              "kxkbrc", "kscreenlockerrc", "powerdevilrc", "ksmserverrc", "kaccessrc", "plasma-localerc",
                                              "mimeapps.list", "Trolltech.conf", "Kvantum", "fontconfig"};
static const std::set<std::string> SKIP = {"revish", "labwc", "zsh"};   // zsh: generated below, never your own ~/.config/zsh

static bool isLink(const fs::path& p) { std::error_code ec; return fs::is_symlink(fs::symlink_status(p, ec)); }

// a copy that follows links and leaves out the ones that lead nowhere (shutil.copytree, ignore_dangling_symlinks)
static void copyTree(const fs::path& from, const fs::path& to) {
    std::error_code ec;
    fs::create_directories(to, ec);
    for (auto& entry : fs::directory_iterator(from, ec)) {
        fs::path src = entry.path(), dst = to / src.filename();
        fs::file_status st = fs::status(src, ec);
        if (ec || !fs::exists(st)) { ec.clear(); continue; }
        if (fs::is_directory(st)) copyTree(src, dst);
        else if (fs::is_regular_file(st)) {
            fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
            fs::permissions(dst, st.permissions(), ec);
            auto t = fs::last_write_time(src, ec);
            if (!ec) fs::last_write_time(dst, t, ec);
            ec.clear();
        }
    }
}

static std::string chosenPreset(const std::string& base) {
    std::string p = base + "/revish/preset";
    return exists(p) ? trim(readFile(p)) : "standard";
}

// A shared katerc can pin a dark editor inside a light desktop (or vice versa).
// Seed a session copy once. Preserve all unrelated keys, comments and later edits.
static void prepareKate(const std::string& base, const std::string& prof) {
    const std::string src = base + "/katerc", dst = prof + "/katerc";
    if (isLink(dst)) {
        if (fs::read_symlink(dst) != fs::path(src)) return;
    } else if (exists(dst)) return;
    std::string original;
    if (exists(src) && !readFile(src, original)) return;
    std::istringstream input(original);
    std::string line, result;
    bool renderer = false, found = false;
    for (; std::getline(input, line); ) {
        const auto key = trim(line);
        if (startsWith(key, "[")) renderer = key == "[KTextEditor Renderer]";
        if (renderer && trim(key.substr(0, key.find('='))) == "Auto Color Theme Selection") continue;
        result += line + "\n";
        if (renderer && key == "[KTextEditor Renderer]") {
            result += "Auto Color Theme Selection=true\n";
            found = true;
        }
    }
    if (!found) result += "\n[KTextEditor Renderer]\nAuto Color Theme Selection=true\n";
    std::string tmp = prof + "/.katerc-XXXXXX";
    int fd = mkstemp(tmp.data());
    if (fd < 0) return;
    bool ok = sendAll(fd, result);
    if (close(fd) || !ok || rename(tmp.c_str(), dst.c_str())) unlink(tmp.c_str());
}

std::string prepare(const std::string& name) {
    std::string base = configHome(), prof = sessionProfile(name);
    if (prof.empty()) prof = sessionProfile("labwc");
    std::error_code ec;
    fs::create_directories(prof, ec);
    prepareKate(base, prof);
    for (auto& n : PRIVATE)
        if (isLink(prof + "/" + n)) throw std::invalid_argument("Private configuration must not be a symlink: " + prof + "/" + n);
    // fastfetch used to be themed into a private copy; it is the user's own again: an old generated copy is set aside
    fs::path old = prof + "/fastfetch";
    if (fs::is_directory(old, ec) && !isLink(old)) {
        fs::path aside = base + "/revish/migration-backups/fastfetch-profile-" + fs::path(prof).filename().string();
        if (!fs::exists(aside, ec)) {
            fs::create_directories(aside.parent_path(), ec);
            fs::rename(old, aside, ec);
        } else {
            fs::remove_all(old, ec);
        }
    }
    // fastfetch: yours when you have one; otherwise ReviSH's own (the hare, integrations/fastfetch). A link to ours made
    // before you had one gives way to yours.
    fs::path fetch = fs::path(prof) / "fastfetch", ours = fs::path(g_root) / "integrations/fastfetch";
    if (isLink(fetch) && fs::read_symlink(fetch, ec) == ours && fs::exists(base + "/fastfetch", ec)) fs::remove(fetch, ec);
    ec.clear();
    for (auto& entry : fs::directory_iterator(base, ec)) {
        fs::path source = entry.path();
        std::string n = source.filename().string();
        if (SKIP.count(n)) continue;
        fs::path target = fs::path(prof) / n;
        if (fs::exists(target, ec) || isLink(target)) continue;     // a Qt-only render may already have made qt6ct: kept
        if (PRIVATE.count(n)) {
            if (fs::is_directory(source, ec)) {
                // a complete snapshot first, then published, so an interrupted copy can retry
                fs::path tmp = fs::path(prof) / (".profile-copy-" + std::to_string(getpid()));
                fs::remove_all(tmp, ec);
                copyTree(source, tmp / "entry");
                fs::rename(tmp / "entry", target, ec);
                fs::remove_all(tmp, ec);
            } else if (fs::is_regular_file(source, ec)) {
                fs::copy_file(source, target, ec);
            }
        } else if (fs::is_directory(source, ec)) {
            fs::create_directory_symlink(source, target, ec);
        } else {
            fs::create_symlink(source, target, ec);
        }
    }
    if (!g_root.empty() && !fs::exists(fetch, ec) && !isLink(fetch) && fs::is_directory(ours, ec)) fs::create_directory_symlink(ours, fetch, ec);
    for (auto n : {"fish", "alacritty", "qt6ct"}) fs::create_directory(prof + "/" + n, ec);
    js::Value none;
    if (!exists(prof + "/zsh/.zshrc")) {                          // a profile from before zsh was themed: the current preset's
        try { look::applyZsh(chosenPreset(base), prof, none); } catch (const std::exception&) { look::applyZsh("standard", prof, none); }
    }
    if (!exists(prof + "/revish/bash-prompt.bash")) {
        try { look::applyBash(chosenPreset(base), prof, none); } catch (const std::exception&) { look::applyBash("standard", prof, none); }
    }
    // never carry a global ReviSH palette import into the session copy
    std::string alacritty = prof + "/alacritty/alacritty.toml", palette = prof + "/alacritty/revish.toml";
    if (exists(alacritty) && exists(palette)) {
        std::string updated = term::alacrittyUpdate(readFile(alacritty), palette);
        FILE* f = fopen(alacritty.c_str(), "w");
        if (f) { fwrite(updated.data(), 1, updated.size(), f); fclose(f); }
    }
    return prof;
}

std::string prepareState(const std::string& name) {
    std::string p = profileName(name);
    if (p.empty()) p = "labwc";
    std::string base = env("REVISH_BASE_STATE_HOME");
    if (base.empty()) base = env("XDG_STATE_HOME");
    if (base.empty()) base = env("HOME") + "/.local/state";
    std::string target = base + "/revish/" + p;
    makeDirs(target);
    std::error_code ec;
    if (fs::exists(base + "/quickshell", ec) && !fs::exists(target + "/quickshell", ec)) copyTree(base + "/quickshell", target + "/quickshell");
    return target;
}

int main(const std::vector<std::string>& args) {
    try {
        std::string cmd = args.empty() ? "" : args[0], session = args.size() > 1 ? args[1] : "";
        if (cmd == "backend") { printf("%s\n", backend().c_str()); return 0; }
        if (cmd == "path") { printf("%s\n", appearanceConfig().c_str()); return 0; }
        if (cmd == "prepare") { printf("%s\n", prepare(session).c_str()); return 0; }
        if (cmd == "state") { printf("%s\n", prepareState(session).c_str()); return 0; }
    } catch (const std::exception& e) {
        fprintf(stderr, "revish-helper profile: %s\n", e.what());
        return 1;
    }
    fprintf(stderr, "usage: revish-helper profile backend | path | prepare [SESSION] | state [SESSION]\n");
    return 2;
}

}  // namespace profile
