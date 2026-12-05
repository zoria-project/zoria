// testhooks.cpp — `revish-helper testcall NAME`: one of the helper's functions, called the way the test suite called the
// Python it replaced. The arguments come as a JSON array on stdin, the answer goes out as {"ok": value}; an exception
// as {"error": the Python exception it stands for, "message": …} and exit status 1. Hooks for functions that are
// private to a part sit at the end of that part's file.
#include "testhooks.hpp"

#include "adapters/adapters.hpp"
#include "adapters/apps.hpp"
#include "adapters/hyprland.hpp"
#include "adapters/keys.hpp"
#include "adapters/login.hpp"
#include "adapters/look.hpp"
#include "adapters/ly.hpp"
#include "adapters/wayfire.hpp"
#include "common.hpp"
#include "install.hpp"
#include "kde.hpp"
#include "labwc.hpp"
#include "profile.hpp"
#include "term.hpp"

#include <cstdio>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace hyprland { extern const char* LUA_BEGIN; }
namespace wayfire { extern const char* BEGIN; }

namespace testhooks {

std::map<std::string, Fn>& registry() {
    static std::map<std::string, Fn> r;
    return r;
}

int main(const std::vector<std::string>& args) {
    if (args.size() != 1) { fprintf(stderr, "usage: revish-helper testcall NAME < ARGS.json\n"); return 2; }
    auto it = registry().find(args[0]);
    if (it == registry().end()) { fprintf(stderr, "revish-helper testcall: no hook %s\n", args[0].c_str()); return 2; }
    std::string input((std::istreambuf_iterator<char>(std::cin)), std::istreambuf_iterator<char>());
    auto fail = [](const char* kind, const char* what) {
        printf("%s\n", js::dump(js::Value::object().set("error", kind).set("message", what)).c_str());
        return 1;
    };
    bool ok = true;
    js::Value a = input.empty() ? js::Value::array() : js::parse(input, &ok);
    if (!ok || !a.isArr()) return fail("ValueError", "the arguments are not a JSON array (a NaN is not JSON)");
    try {
        js::Value out = it->second(a);
        printf("%s\n", js::dump(js::Value::object().set("ok", out)).c_str());
        return 0;
    } catch (const std::out_of_range& e) { return fail("KeyError", e.what());
    } catch (const std::invalid_argument& e) { return fail("ValueError", e.what());
    } catch (const std::exception& e) { return fail("RuntimeError", e.what()); }
}

static js::Value pair(const std::string& a, const js::Value& b) { return js::Value::array().push(a).push(b); }
static js::Value result(const std::string& text, const std::vector<std::string>& log) { return js::Value::array().push(text).push(strs(log)); }

// ---------------------------------------------------------------------------------------------- tokens, presets
static Add t1("tokens.tokens", [](const js::Value& a) { return tokens::tokens(S(a[0])); });
static Add t2("tokens.key", [](const js::Value& a) { return js::Value(tokens::key(S(a[0]))); });
static Add t3("tokens.data", [](const js::Value&) { return tokens::data(); });
static Add t4("tokens.public_name", [](const js::Value& a) { return js::Value(tokens::publicName(S(a[0]))); });
static Add t5("tokens.public_slug", [](const js::Value& a) { return js::Value(tokens::publicSlug(S(a[0]))); });
static Add t6("tokens.with_variant", [](const js::Value& a) { return tokens::withVariant(a[0], S(a[1])); });
static Add t7("tokens.clean_palette", [](const js::Value& a) { return tokens::cleanPalette(a[0]); });
static Add t8("tokens.scheme", [](const js::Value& a) { auto [k, sc] = tokens::scheme(S(a[0]), a[1]); return pair(k, sc); });
static Add t9("tokens.with_phosphor", [](const js::Value& a) { return tokens::withPhosphor(a[0], S(a[1])); });
static Add t10("tokens.with_appearance", [](const js::Value& a) { return tokens::withAppearance(S(a[0]), a[1], S(a[2]), a[3]); });

static Add p1("presets.load", [](const js::Value&) { return presets::load(); });
static Add p2("presets.variants", [](const js::Value&) { return presets::variants(); });
static Add p3("presets.names", [](const js::Value&) { return strs(presets::names()); });
static Add p4("presets.public", [](const js::Value& a) { return js::Value(presets::publicName(S(a[0]))); });
static Add p5("presets.bundle", [](const js::Value& a) { return presets::bundle(S(a[0])); });

// ---------------------------------------------------------------------------------------------- the compositors
static std::vector<hyprland::Norm> taken(const js::Value& v) {
    std::vector<hyprland::Norm> out;
    if (v.isArr())
        for (auto& x : v.a) {
            hyprland::Norm n;
            n.valid = true;
            for (auto& m : x[0].a) n.mods.insert(m.s);
            n.key = x[1].s;
            out.push_back(n);
        }
    return out;
}
static Add h1("hyprland.render", [](const js::Value& a) {
    auto r = hyprland::render(a[0], a[1], S(a[2]), a[3].truthy());
    return result(r.text, r.log);
});
static Add h2("hyprland.render_lua", [](const js::Value& a) {
    auto r = hyprland::renderLua(a[0], a[1], S(a[2]), a[3].truthy(), taken(a[4]));
    return result(r.text, r.log);
});
static Add h3("hyprland.user_bound", [](const js::Value& a) {
    js::Value out = js::Value::array();
    for (auto& n : hyprland::userBound(S(a[0])))
        if (n.valid) out.push(js::Value::array().push(strs(std::vector<std::string>(n.mods.begin(), n.mods.end()))).push(n.key));
    return out;
});
static Add h4("hyprland.install_lua", [](const js::Value& a) { return js::Value(hyprland::installLua(S(a[0]), S(a[1]))); });
static Add h5("hyprland.install_session_lua", [](const js::Value& a) { return js::Value(hyprland::installSessionLua(S(a[0]), S(a[1]))); });
static Add h6("hyprland.lua_only", [](const js::Value&) { return js::Value(hyprland::luaOnly()); });
static Add h7("hyprland.LUA_BEGIN", [](const js::Value&) { return js::Value(std::string(hyprland::LUA_BEGIN)); });
static Add h8("hyprland.color", [](const js::Value& a) { return js::Value(hyprland::color(S(a[0]))); });

static Add w1("wayfire.render", [](const js::Value& a) {
    wayfire::Options o;
    o.tiledPlugin = a[3].isNull() ? true : a[3].truthy();
    o.extraPlugins = strv(a[4]);
    o.autostart = a[5].isNull() ? true : a[5].truthy();
    o.deco = S(a[6]);
    auto r = wayfire::render(a[0], a[1], S(a[2]), o);
    return result(r.text, r.log);
});
static Add w2("wayfire.install", [](const js::Value& a) { return strs(wayfire::install(S(a[0]), S(a[1]), a[2].truthy())); });
static Add w3("wayfire.title_colours", [](const js::Value& a) {
    auto c = wayfire::titleColours(a[0]);
    return js::Value::array().push(c.active).push(c.inactive).push(c.text);
});
static Add w4("wayfire.color", [](const js::Value& a) { return js::Value(wayfire::color(S(a[0]))); });
static Add w5("wayfire.deco_conf", [](const js::Value& a) { return js::Value(wayfire::decoConf(a[0])); });
static Add w6("wayfire.BEGIN", [](const js::Value&) { return js::Value(std::string(wayfire::BEGIN)); });

static js::Value action(const keys::Action& act) {
    js::Value v = js::Value::array();
    for (auto& x : act) v.push(x);
    return v;
}
static Add k1("keys.merged", [](const js::Value& a) {
    js::Value out = js::Value::array();
    for (auto& [k, act] : keys::merged(a[0])) out.push(js::Value::array().push(k).push(action(act)));
    return out;
});
static Add k2("keys.system_keyboard", [](const js::Value& a) { return keys::systemKeyboard(S(a[0])); });
static Add k3("keys.session_input", [](const js::Value& a) { return keys::sessionInput(a[0], a[1].isNull() ? nullptr : &a[1]); });

// ------------------------------------------------------------------------------------- toolkit, lock and prompts
static Add l1("toolkit.apply", [](const js::Value& a) {
    return strs(look::applyToolkit(S(a[0]), S(a[1]), S(a[2]), S(a[3]), S(a[4]), a[5].isNull() ? true : a[5].truthy(), a[6]));
});
static Add l2("toolkit.gtk_css", [](const js::Value& a) { return js::Value(look::gtkCss(S(a[0]), a[1])); });
static Add l3("toolkit.qt6ct_palette", [](const js::Value& a) { return js::Value(look::qt6ctPalette(a[0])); });
static Add l4("toolkit.kde_scheme", [](const js::Value& a) { return js::Value(look::kdeScheme(S(a[0]), a[1])); });
static Add l5("toolkit.resolve", [](const js::Value& a) { auto [k, sc] = look::resolve(S(a[0]), S(a[1]), S(a[2]), a[3]); return pair(k, sc); });
static Add l6("lock.render", [](const js::Value& a) { return js::Value(look::lockConf(S(a[0]), S(a[1]), a[2])); });
static Add l7("lock.apply", [](const js::Value& a) { return js::Value(look::applyLock(S(a[0]), S(a[1]), S(a[2]), a[3])); });
static Add l8("prompt.apply", [](const js::Value& a) { return orNull(look::applyFishPrompt(S(a[0]), S(a[1]), a[2])); });
static Add l9("bash.apply", [](const js::Value& a) { return js::Value(look::applyBash(S(a[0]), S(a[1]), a[2])); });
static Add l10("bash.prompt", [](const js::Value& a) { return js::Value(look::bashPrompt(S(a[0]), a[1])); });
static Add l11("zsh.apply", [](const js::Value& a) { return js::Value(look::applyZsh(S(a[0]), S(a[1]), a[2])); });
static Add l12("zsh.prompt", [](const js::Value& a) { return js::Value(look::zshPrompt(S(a[0]), a[1])); });

static Add y1("ly.keys", [](const js::Value& a) {
    js::Value out = js::Value::object();
    for (auto& [k, v] : ly::keys(S(a[0]))) out.set(k, v);
    return out;
});
static Add y2("ly.lang", [](const js::Value& a) {
    std::string base = S(a[1]);
    return js::Value(ly::lang(S(a[0]), a[1].isNull() ? nullptr : &base));
});
static Add y3("ly.full", [](const js::Value& a) { return js::Value(ly::full(S(a[0]), S(a[1]))); });

// ------------------------------------------------------------------------------------------- Zed and the login
static Add z1("apps.set_zed_theme", [](const js::Value& a) { return js::Value(apps::setZedTheme(S(a[0]))); });
static Add z2("apps.zed_apply", [](const js::Value& a) { return orNull(apps::zedApply(a[0], S(a[1]), S(a[2]))); });
static Add z3("apps.contrast", [](const js::Value& a) { return js::Value(apps::contrast(S(a[0]), S(a[1]))); });
static Add s1("sddm.conf", [](const js::Value& a) { return js::Value(login::conf(S(a[0]), S(a[1]), S(a[2]), S(a[3]), a[4])); });
static Add s2("sddm.stage", [](const js::Value& a) { return js::Value(login::stage(S(a[0]), S(a[1]))); });
static Add s3("sddm.sync", [](const js::Value& a) {
    return orNull(a[4].isNull() ? login::sync(S(a[0]), S(a[1]), S(a[2]), a[3]) : login::sync(S(a[0]), S(a[1]), S(a[2]), a[3], S(a[4])));
});
static Add s4("keysheet.sheet", [](const js::Value&) { return keysheet::sheet(); });

// ------------------------------------------------------------------------------------- applying a preset
static Add a1("apply.apply", [](const js::Value& a) {
    auto r = applier::apply(S(a[0]), S(a[1]), S(a[2]), a[3].truthy(), strv(a[4]), a[5]);
    return js::Value::array().push(r.text).push(strs(r.log)).push(strs(r.conflicts));
});
static Add a2("apply.live", [](const js::Value& a) { applier::live(S(a[0]), S(a[1]), S(a[2]), a[3]); return js::Value(); });

// ---------------------------------------------------------------------------------- profiles, labwc, terminals
static Add f1("session_profile.prepare", [](const js::Value& a) { return js::Value(profile::prepare(S(a[0]))); });
static Add f2("session_paths.appearance_config", [](const js::Value&) { return js::Value(profile::appearanceConfig()); });
static Add f3("session_paths.session_profile", [](const js::Value& a) { return orNull(profile::sessionProfile(S(a[0]))); });
static Add f4("session_paths.backend", [](const js::Value&) { return js::Value(profile::backend()); });

static Add b1("labwc.load", [](const js::Value&) { return labwc::load(); });
static Add b2("labwc.update", [](const js::Value& a) { return labwc::update(a[0]); });
static Add b3("labwc.defaults", [](const js::Value&) { return labwc::defaults(); });

static term::Palette paletteOf(const js::Value& p) {
    term::Palette out;
    out.background = S(p["background"]), out.foreground = S(p["foreground"]), out.dim = S(p["dim"]);
    out.cursor = S(p["cursor"]), out.selection = S(p["selection"]), out.onSelection = S(p["onSelection"]);
    out.normal = strv(p["normal"]), out.bright = strv(p["bright"]), out.dimColors = strv(p["dimColors"]);
    return out;
}
static Add r1("terminal.palette", [](const js::Value& a) { return js::parse(term::json(term::palette(S(a[0]), S(a[1]), S(a[2]), S(a[3]), S(a[4])))); });
static Add r2("terminal.contrast", [](const js::Value& a) { return js::Value(term::contrast(S(a[0]), S(a[1]))); });
static Add r3("terminal.format", [](const js::Value& a) {
    term::Palette p = paletteOf(a[1]);
    std::string f = S(a[0]);
    if (f == "toml") return js::Value(term::toml(p));
    if (f == "osc") return js::Value(term::osc(p));
    if (f == "fish") return js::Value(term::fish(p));
    if (f == "foot") return js::Value(term::foot(p));
    if (f == "kitty") return js::Value(term::kitty(p));
    throw std::invalid_argument("no format " + f);
});
static Add r4("terminal.include_update", [](const js::Value& a) { return js::Value(term::includeUpdate(S(a[0]), S(a[1]), S(a[2]))); });
static Add r5("terminal.alacritty_update", [](const js::Value& a) { return js::Value(term::alacrittyUpdate(S(a[0]), S(a[1]))); });

static Add c1("kde.clean", [](const js::Value& a) { return js::Value(kde::clean(S(a[0]), S(a[1]))); });

static Add e1("app_entries.install", [](const js::Value& a) { return strs(appentries::install(S(a[0]))); });
static Add e2("app_entries.remove", [](const js::Value&) { return strs(appentries::remove()); });

}  // namespace testhooks
