// adapter.cpp — revish-helper adapter …: the adapters' commands (scripts/adapters/apply.py's successor).
//   revish-helper adapter tokens PRESET            the preset's frame tokens as JSON
//   revish-helper adapter scheme PRESET [PALETTE]  its toolkit colour roles (with the shell's palette, a JSON object)
//   revish-helper adapter sddm PRESET              the login theme's theme.conf.user (SDDM and the ReviSH greeter)
//   revish-helper adapter sddm stage PRESET DIR    the whole SDDM theme into DIR (scripts/install-sddm.sh)
//   revish-helper adapter sddm wallpaper PRESET    the picture its login look uses, "" for none
//   revish-helper adapter sddm sync PRESET         recolour the installed SDDM theme now (once its two files are yours)
//   revish-helper adapter presets                  the built-in presets' public names, one per line
//   revish-helper adapter presets bundle NAME      the values of one as JSON (what settings.json holds after applying it)
//   revish-helper adapter ly PRESET [--lang] [--current FILE] [--base FILE]   Ly's whole config.ini (or the language file)
//   revish-helper adapter ly stage PRESET DIR      both into DIR, printing the language's name (scripts/install-ly.sh)
//   revish-helper adapter keysheet                 the live keys as JSON [{key, label}] (the key sheet, Meta+/)
#include "adapters.hpp"
#include "apps.hpp"
#include "hyprland.hpp"
#include "login.hpp"
#include "look.hpp"
#include "ly.hpp"
#include "wayfire.hpp"

#include <cstdio>
#include <stdexcept>

using namespace helper;

namespace adapter {

int main(const std::vector<std::string>& args) {
    try {
        if (args.size() == 2 && args[0] == "tokens") { printf("%s\n", js::dump(tokens::tokens(args[1])).c_str()); return 0; }
        // test hooks: one renderer on given tokens (a JSON file), as the Python one is called
        //   render hyprland|hyprland-lua TOKENS [--shortcuts FILE] [--root DIR] [--no-autostart] [--user-lua FILE]
        if (args.size() >= 3 && args[0] == "render") {
            js::Value t = js::parse(readFile(args[2])), shortcuts = js::Value::array();
            std::string root = g_root, userLua;
            bool autostart = true;
            wayfire::Options wo;
            for (size_t i = 3; i < args.size(); i++) {
                if (args[i] == "--shortcuts" && i + 1 < args.size()) shortcuts = js::parse(readFile(args[++i]));
                else if (args[i] == "--root" && i + 1 < args.size()) root = args[++i];
                else if (args[i] == "--no-autostart") autostart = false;
                else if (args[i] == "--user-lua" && i + 1 < args.size()) userLua = readFile(args[++i]);
                else if (args[i] == "--no-tiled-plugin") wo.tiledPlugin = false;
                else if (args[i] == "--extra-plugins" && i + 1 < args.size()) for (auto& p : split(args[++i], ',')) { if (!p.empty()) wo.extraPlugins.push_back(p); }
                else if (args[i] == "--deco" && i + 1 < args.size()) wo.deco = args[++i];
            }
            wo.autostart = autostart;
            std::string text;
            std::vector<std::string> lines;
            if (args[1] == "hyprland") { auto r = hyprland::render(t, shortcuts, root, autostart); text = r.text; lines = r.log; }
            else if (args[1] == "hyprland-lua") { auto r = hyprland::renderLua(t, shortcuts, root, autostart, hyprland::userBound(userLua)); text = r.text; lines = r.log; }
            else if (args[1] == "wayfire") { auto r = wayfire::render(t, shortcuts, root, wo); text = r.text; lines = r.log; }
            else if (args[1] == "wayfire-deco") text = wayfire::decoConf(t);
            else throw std::invalid_argument("no renderer " + args[1]);
            js::Value log = js::Value::array();
            for (auto& l : lines) log.push(l);
            printf("%s\n", js::dump(js::Value::object().set("text", text).set("log", log)).c_str());
            return 0;
        }
        //   look PRESET LOOK_HOME CONFIG_HOME DATA_HOME [--palette JSON] [--phosphor P] [--appearance A] [--root D] [--private]
        //     the toolkit colours, the lock screen and the prompts, written as apply.py's live() writes them
        if (args.size() >= 5 && args[0] == "look") {
            js::Value pal;
            std::string phosphor, appearance, root = g_root;
            bool priv = false;
            for (size_t i = 5; i < args.size(); i++) {
                if (args[i] == "--palette" && i + 1 < args.size()) pal = tokens::cleanPalette(js::parse(args[++i]));
                else if (args[i] == "--phosphor" && i + 1 < args.size()) phosphor = args[++i];
                else if (args[i] == "--appearance" && i + 1 < args.size()) appearance = args[++i];
                else if (args[i] == "--root" && i + 1 < args.size()) root = args[++i];
                else if (args[i] == "--private") priv = true;
            }
            const std::string &tool = args[1], &look = args[2];
            look::applyToolkit(tool, look, args[4], phosphor, appearance, !priv, pal);
            look::applyLock(tool, args[3], root, pal);
            look::applyFishPrompt(tool, look, pal);
            if (priv) { look::applyZsh(tool, look, pal); look::applyBash(tool, look, pal); }
            return 0;
        }
        auto rest = [&](size_t from) {
            std::string out;
            for (size_t i = from; i < args.size(); i++) out += (i > from ? " " : "") + args[i];
            return out;
        };
        //   login-sync PRESET INSTALLED GREETER [--palette JSON] [--phosphor P] [--appearance A]   (test hook: sync + greeterSync)
        if (args.size() >= 4 && args[0] == "login-sync") {
            js::Value pal;
            std::string phosphor, appearance;
            for (size_t i = 4; i < args.size(); i++) {
                if (args[i] == "--palette" && i + 1 < args.size()) pal = tokens::cleanPalette(js::parse(args[++i]));
                else if (args[i] == "--phosphor" && i + 1 < args.size()) phosphor = args[++i];
                else if (args[i] == "--appearance" && i + 1 < args.size()) appearance = args[++i];
            }
            login::sync(args[1], phosphor, appearance, pal, args[2]);
            login::greeterSync(args[1], phosphor, appearance, pal, args[3]);
            return 0;
        }
        //   sddm sync PRESET: recolour the installed theme now (only once its two files are yours: install-sddm.sh)
        if (args.size() >= 3 && args[0] == "sddm" && args[1] == "sync") {
            std::string done = login::sync(rest(2), "", "", js::Value(), "/usr/share/sddm/themes/revish");
            if (done.empty()) { fprintf(stderr, "the login theme's colours are not yours to write (install-sddm.sh prints the two commands)\n"); return 1; }
            printf("%s\n", done.c_str());
            return 0;
        }
        if (args.size() >= 3 && args[0] == "sddm" && args[1] == "wallpaper") { printf("%s\n", login::wallpaper(rest(2)).c_str()); return 0; }
        if (args.size() >= 4 && args[0] == "sddm" && args[1] == "stage") { printf("%s\n", login::stage(args[2], args[3]).c_str()); return 0; }
        if (args.size() >= 2 && args[0] == "sddm") { fputs(login::conf(rest(1), "", "", "", js::Value()).c_str(), stdout); return 0; }
        if (args.size() >= 3 && args[0] == "presets" && args[1] == "bundle") { printf("%s\n", py::dumpsIndent(presets::bundle(rest(2)), 2).c_str()); return 0; }
        if (args.size() == 2 && args[0] == "presets" && args[1] == "table") { fputs(presets::table().c_str(), stdout); return 0; }
        if (args.size() == 1 && args[0] == "presets") { for (auto& n : presets::names()) printf("%s\n", n.c_str()); return 0; }
        if (args.size() >= 1 && args[0] == "ly") {
            std::vector<std::string> pos;
            std::string current = "/etc/ly/config.ini", base;
            bool lang = false, haveBase = false;
            for (size_t i = 1; i < args.size(); i++) {
                if (args[i] == "--lang") lang = true;
                else if (args[i] == "--current" && i + 1 < args.size()) current = args[++i];
                else if (args[i] == "--base" && i + 1 < args.size()) { base = readFile(args[++i]); haveBase = true; }
                else if (!startsWith(args[i], "--")) pos.push_back(args[i]);
            }
            if (pos.size() >= 3 && pos[0] == "stage") {
                if (ly::keys(pos[1]).empty()) { fprintf(stderr, "no login look for '%s'\n", pos[1].c_str()); return 1; }
                writeFileAtomic(pos[2] + "/config.ini", ly::full(pos[1], readFile(current)));
                std::string name = ly::langName(pos[1]);
                if (name != "en") writeFileAtomic(pos[2] + "/" + name + ".ini", ly::lang(pos[1], haveBase ? &base : nullptr));
                printf("%s\n", name.c_str());
                return 0;
            }
            std::string preset = pos.empty() ? "mainframe-green" : pos[0];
            fputs((lang ? ly::lang(preset, haveBase ? &base : nullptr) : ly::full(preset, readFile(current))).c_str(), stdout);
            return 0;
        }
        if (args.size() == 1 && args[0] == "zed-settings") { fputs(apps::setZedTheme(readStdin()).c_str(), stdout); return 0; }   // test hook
        // test hooks: zed PRESET LOOK_HOME REAL_HOME [OPTS] · firefox remove - HOME
        //   OPTS: --palette JSON --phosphor P --appearance A
        if (args.size() >= 4 && (args[0] == "zed" || args[0] == "firefox")) {
            js::Value pal;
            std::string phosphor, appearance;
            for (size_t i = 4; i < args.size(); i++) {
                if (args[i] == "--palette" && i + 1 < args.size()) pal = tokens::cleanPalette(js::parse(args[++i]));
                else if (args[i] == "--phosphor" && i + 1 < args.size()) phosphor = args[++i];
                else if (args[i] == "--appearance" && i + 1 < args.size()) appearance = args[++i];
            }
            if (args[0] == "zed") { apps::zedApply(look::resolve(args[1], phosphor, appearance, pal).second, args[2], args[3]); return 0; }
            if (args[1] == "remove") apps::firefoxRemove(args[3]);
            return 0;
        }
        if (args.size() == 1 && args[0] == "keysheet") { printf("%s\n", js::dump(keysheet::sheet()).c_str()); return 0; }
        if (args.size() >= 2 && args[0] == "scheme") {
            js::Value pal = args.size() > 2 ? tokens::cleanPalette(js::parse(args[2])) : js::Value();
            auto [k, sc] = tokens::scheme(args[1], pal);
            printf("%s\n", js::dump(js::Value::object().set("key", k).set("scheme", sc)).c_str());
            return 0;
        }
    } catch (const std::exception& e) {
        fprintf(stderr, "%s\n", e.what());
        return 1;
    }
    fprintf(stderr, "usage: revish-helper adapter tokens PRESET | scheme PRESET [PALETTE] | sddm [stage] PRESET [DIR] | presets [bundle NAME] | keysheet\n");
    return 2;
}

}  // namespace adapter
