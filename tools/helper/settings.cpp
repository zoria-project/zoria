// settings.cpp — two settings backends (scripts/native_input.py, system_settings.py, desktop_settings.py's contract):
//
//   zoria-helper input get                  the INPUT, cursor, icon and workspace settings of Hyprland and Wayfire, as strings
//   zoria-helper input set KEY VALUE        remember one (~/.config/zoria/input.json) and re-render the compositor's files
//   zoria-helper system read                the system settings the TUNER shows, with what can be set where
//   zoria-helper system set KEY JSON        one of them, validated, through the service that owns it; then a read
//
// Nothing in `input` reads or writes a KDE file. KConfig in `system` is a storage adapter for KDE sessions only; the time,
// power profiles and default applications keep their own authorities (timedated, power-profiles-daemon, xdg-mime).
#include "settings.hpp"
#include "adapters/keys.hpp"
#include "adapters/adapters.hpp"
#include "labwc.hpp"
#include "profile.hpp"

#include <cmath>
#include <filesystem>
#include <regex>
#include <stdexcept>

using namespace helper;
namespace fs = std::filesystem;

// ---------------------------------------------------------------------------------------------------- input
// localectl's and timedatectl's answers where there is no systemd: the files they would write
static std::string firstMatch(const std::string& path, const std::string& pattern) {
    std::string text;
    std::smatch m;
    if (!readFile(path, text)) return "";
    for (auto& line : split(text, '\n')) if (std::regex_search(line, m, std::regex(pattern))) return m[1].str();
    return "";
}
static std::string plainLayout() {
    std::string v = firstMatch("/etc/X11/xorg.conf.d/00-keyboard.conf", "\"XkbLayout\"\\s+\"([^\"]+)\"");
    if (v.empty()) v = firstMatch("/etc/default/keyboard", "^\\s*XKBLAYOUT=\"?([A-Za-z,_-]+)");
    if (v.empty()) v = firstMatch("/etc/conf.d/keymaps", "^\\s*keymap=\"?([A-Za-z]{2})(?![A-Za-z])");      // the console's: "pl", "de-latin1"
    return v.empty() ? "us" : v;
}
static std::string plainZone() {
    std::error_code ec;
    std::string at = fs::weakly_canonical("/etc/localtime", ec).string(), base = "/usr/share/zoneinfo/";
    if (startsWith(at, base)) return at.substr(base.size());
    std::string text;
    if (readFile("/etc/timezone", text) && !trim(text).empty()) return trim(text);
    return "UTC";
}
static std::string clockService() {                                 // the one that keeps the time, of those installed
    for (auto s : {"chronyd", "ntpd", "openntpd", "ntpsec", "ntp-client"}) if (exists(std::string("/etc/init.d/") + s)) return s;
    return "";
}

namespace nativeinput {

struct Field { std::string key; js::Value def; std::string kind; std::vector<std::string> options; long long lo = 0, hi = 0; };
static const std::vector<Field>& fields() {
    static const std::vector<Field> f = {
        {"layouts", "", "text", {}, 0, 0}, {"variants", "", "text", {}, 0, 0},
        {"switchKey", "none", "enum", {"none", "grp:alt_shift_toggle", "grp:ctrl_shift_toggle", "grp:win_space_toggle", "grp:caps_toggle", "grp:alt_caps_toggle"}, 0, 0},
        {"repeatDelay", 600, "int", {}, 150, 1200}, {"repeatRate", 25, "int", {}, 5, 100},
        {"numlock", "leave", "enum", {"on", "off", "leave"}, 0, 0}, {"doubleClick", 400, "int", {}, 150, 900},
        {"cursorTheme", "", "name", {}, 0, 0}, {"cursorSize", 24, "int", {}, 16, 96}, {"iconTheme", "", "name", {}, 0, 0},
        {"desktops", 0, "int", {}, 1, 12}, {"metaKey", "shell", "enum", {"shell", "none", "plasma"}, 0, 0},
        // the mouse: speed and scrolling in percent (speed -100..100 is libinput's -1..1; scrolling 100 is as the device sends it)
        {"pointerSpeed", 0, "int", {}, -100, 100}, {"mouseAccel", "flat", "enum", {"flat", "adaptive"}, 0, 0},
        {"scrollSpeed", 100, "int", {}, 25, 400}, {"naturalScroll", "off", "enum", {"off", "on"}, 0, 0},
        // touchpad gestures (ROADMAP 30): a swipe sideways changes desktop, up the overview, down the bare desktop, a pinch the grid
        {"workspaceWrap", "on", "enum", {"on", "off"}, 0, 0},
        {"gestures", "on", "enum", {"on", "off"}, 0, 0}, {"gestureFingers", 3, "int", {}, 3, 4},
        {"gestureUp", "overview", "enum", keys::gestureActions()},
        {"gestureDown", "desktop", "enum", keys::gestureActions()},
        {"gesturePinchIn", "grid", "enum", keys::gestureActions()},
        {"gesturePinchOut", "launcher", "enum", keys::gestureActions()}};
    return f;
}
static const Field* field(const std::string& k) { for (auto& f : fields()) if (f.key == k) return &f; return nullptr; }
static std::string stateFile() { return configHome() + "/zoria/input.json"; }

static js::Value load() {
    std::string text;
    js::Value out = js::Value::object();
    if (!readFile(stateFile(), text)) return out;
    try {
        js::Value d = js::parse(text);
        for (auto& [k, v] : d.o) if (field(k)) out.set(k, v);
    } catch (const std::exception&) {}
    return out;
}

static std::string systemLayout() {            // the layout the machine is set to, shown until one is chosen here
    if (!systemd()) return plainLayout();
    for (auto& line : split(run({"localectl", "status"}, 3000), '\n'))
        if (line.find("X11 Layout") != std::string::npos) {
            size_t colon = line.find(':');
            std::string v = colon == std::string::npos ? "" : trim(line.substr(colon + 1));
            return v.empty() ? "us" : v;
        }
    return "us";
}

static std::string bestInstalledIconTheme() {
    for (auto name : {"Papirus-Dark", "Papirus", "breeze-dark", "breeze", "Tela", "Qogir", "Colloid", "Suru++-Asprómauros", "Adwaita"})
        for (auto& root : iconRoots())
            if (exists(root + "/" + std::string(name) + "/index.theme")) return name;
    return "hicolor";
}

static std::string defaultIconTheme() {
    std::string prof = profile::sessionProfile();
    if (!prof.empty()) {
        auto ini = readIni(readFile(prof + "/qt6ct/qt6ct.conf"));
        for (auto& [sec, kvs] : ini)
            if (sec == "Appearance")
                for (auto& [k, v] : kvs) if (lower(k) == "icon_theme" && !v.empty() && v != "hicolor") return v;
    }
    return bestInstalledIconTheme();
}

js::Value get() {
    js::Value explicitValues = load(), out = js::Value::object();
    for (auto& f : fields()) {
        js::Value value = explicitValues.has(f.key) ? explicitValues[f.key] : f.def;
        if (f.key == "layouts" && !explicitValues.has(f.key)) value = systemLayout();
        if (f.key == "iconTheme" && !value.truthy()) value = defaultIconTheme();
        if (f.key == "cursorTheme" && !value.truthy()) value = env("XCURSOR_THEME", "default");
        if (f.key == "desktops" && !value.truthy()) {
            std::string t = trim(readFile(configHome() + "/zoria/places"));
            bool digits = !t.empty() && t.find_first_not_of("0123456789") == std::string::npos;
            value = digits ? js::Value(strtoll(t.c_str(), nullptr, 10)) : js::Value(4);
        }
        out.set(f.key, py::str(value));
    }
    out.set("iconMonochrome", icons::monochrome(out["iconTheme"].str()) ? "true" : "false");
    return out;
}

static js::Value coerce(const Field& f, const std::string& value) {
    if (f.kind == "int") {
        std::string t = trim(value);
        size_t i = !t.empty() && (t[0] == '-' || t[0] == '+') ? 1 : 0;
        if (i >= t.size() || t.find_first_not_of("0123456789", i) != std::string::npos)
            throw std::invalid_argument("invalid literal for int() with base 10: '" + value + "'");
        long long n = strtoll(t.c_str(), nullptr, 10);
        return std::max(f.lo, std::min(f.hi, n));
    }
    if (f.kind == "enum") {
        if (std::find(f.options.begin(), f.options.end(), value) == f.options.end()) {
            std::string list;
            for (size_t i = 0; i < f.options.size(); i++) list += (i ? ", " : "") + f.options[i];
            throw std::invalid_argument(f.key + ": not one of " + list);
        }
        return value;
    }
    std::string v = trim(value);
    if (v.size() > 120 || v.find_first_of(std::string("\n\r\0\"'\\;$`{}[]", 13)) != std::string::npos)
        throw std::invalid_argument(f.key + ": not a plain value");
    return v;
}

// Icon theme and double click are read by the applications, from the session's private profile
static void applyToolkit(const js::Value& state) {
    std::string prof = profile::sessionProfile();
    if (prof.empty()) return;
    if (state["iconTheme"].truthy()) {
        std::string conf = prof + "/qt6ct/qt6ct.conf";
        Ini ini = readIni(readFile(conf));
        iniSet(ini, "Appearance", "icon_theme", py::str(state["iconTheme"]));
        writeFileAtomic(conf, writeIni(ini));
    }
    for (auto gtk : {"gtk-3.0", "gtk-4.0"}) {
        std::string path = prof + "/" + gtk + "/settings.ini";
        Ini ini = readIni(readFile(path));
        bool changed = false;
        for (auto [key, name] : {std::pair<const char*, const char*>{"iconTheme", "gtk-icon-theme-name"}, {"doubleClick", "gtk-double-click-time"},
                                 {"cursorTheme", "gtk-cursor-theme-name"}, {"cursorSize", "gtk-cursor-theme-size"}}) {
            const js::Value& v = state[key];
            if (v.isNull() || (v.isStr() && v.s.empty())) continue;
            iniSet(ini, "Settings", name, py::str(v));
            changed = true;
        }
        if (!changed) continue;
        bool haveSettings = false;
        for (auto& [sec, kvs] : ini) if (sec == "Settings") haveSettings = true;
        if (!haveSettings) ini.push_back({"Settings", {}});
        writeFileAtomic(path, writeIni(ini, false));
    }
}

void set(const std::string& key, const std::string& value) {
    const Field* f = field(key);
    if (!f) throw std::invalid_argument("unknown setting " + key);
    js::Value state = load();
    state.set(key, coerce(*f, value));
    writeFileAtomic(stateFile(), py::dumpsIndent(state, 2) + "\n");
    applyToolkit(state);
    std::string comp = profile::backend();
    if (comp == "hyprland" || comp == "wayfire") applier::live(comp, "refresh", "", js::Value());
}

int main(const std::vector<std::string>& args) {
    std::string action = args.empty() ? "get" : args[0];
    if (action == "get") { printf("%s\n", py::dumps(get()).c_str()); return 0; }
    if (action == "set" && args.size() == 3) {
        try { set(args[1], args[2]); } catch (const std::exception& e) { fprintf(stderr, "%s\n", e.what()); return 1; }
        return 0;
    }
    fprintf(stderr, "usage: zoria-helper input get | set KEY VALUE\n");
    return 1;
}

}  // namespace nativeinput

// ---------------------------------------------------------------------------------------------------- system
namespace syssettings {

// key, group, label, type, default, bounds or options, where it applies (desktop_settings.py LABWC_FIELDS)
struct Native { std::string key, group, label, kind; js::Value def; std::vector<std::string> options; double lo = 0, hi = 0; std::string scope; };
static const std::vector<Native>& nativeFields() {
    static const std::vector<Native> f = {
        {"focusPolicy", "WINDOWS", "Focus policy", "enum", "ClickToFocus", {"ClickToFocus", "FocusFollowsMouse"}, 0, 0, "compositor"},
        {"placement", "WINDOWS", "New window placement", "enum", "center", {"center", "cascade", "automatic", "cursor"}, 0, 0, "compositor"},
        {"clickRaise", "WINDOWS", "Raise on focus", "bool", true, {}, 0, 0, "compositor"},
        {"borderSnap", "WINDOWS", "Snap distance from screen edges", "int", 10, {}, 0, 100, "compositor"},
        {"autoLock", "LOCK", "Lock automatically", "bool", true, {}, 0, 0, "idle"},
        {"lockTimeout", "LOCK", "Lock after inactivity (minutes)", "int", 10, {}, 1, 240, "idle"},
        {"lockOnResume", "LOCK", "Lock before sleep", "bool", true, {}, 0, 0, "idle"},
        {"screenOff", "POWER", "Turn the screens off after inactivity (minutes; 0 never)", "int", 15, {}, 0, 240, "idle"},
        {"acSuspend", "POWER", "Suspend on AC after (seconds; 0 disables)", "int", 0, {}, 0, 14400, "idle"},
        {"batterySuspend", "POWER", "Suspend on battery after (seconds; 0 disables)", "int", 900, {}, 0, 14400, "idle"},
        {"lowBatterySuspend", "POWER", "Suspend below 10% after (seconds; 0 disables)", "int", 300, {}, 0, 14400, "idle"},
        {"locale", "LANGUAGE", "Regional locale (next login)", "string", "", {}, 0, 0, "login"}};
    return f;
}

// key, group, label, file, groups, native key, type, default, bounds or options
struct KConf { std::string key, group, label, file; std::vector<std::string> groups; std::string nativeKey, kind; js::Value def; std::vector<std::string> options; double lo = 0, hi = 0; };
static const std::vector<KConf>& kconfig() {
    static const std::vector<KConf> k = {
        {"focusPolicy", "WINDOWS", "Focus policy", "kwinrc", {"Windows"}, "FocusPolicy", "enum", "ClickToFocus", {"ClickToFocus", "FocusFollowsMouse", "FocusUnderMouse", "FocusStrictlyUnderMouse"}},
        {"placement", "WINDOWS", "New window placement", "kwinrc", {"Windows"}, "Placement", "enum", "Smart", {"Smart", "Centered", "UnderMouse", "Maximizing", "Random"}},
        {"clickRaise", "WINDOWS", "Raise windows when clicked", "kwinrc", {"Windows"}, "ClickRaise", "bool", true, {}},
        {"borderSnap", "WINDOWS", "Snap distance from screen edges", "kwinrc", {"Windows"}, "BorderSnapZone", "int", 10, {}, 0, 100},
        {"windowSnap", "WINDOWS", "Snap distance between windows", "kwinrc", {"Windows"}, "WindowSnapZone", "int", 10, {}, 0, 100},
        {"desktopWrap", "WINDOWS", "Wrap around workspaces", "kwinrc", {"Windows"}, "RollOverDesktops", "bool", true, {}},
        {"animationSpeed", "WINDOWS", "System animation duration", "kdeglobals", {"KDE"}, "AnimationDurationFactor", "real", 1.0, {}, 0, 3},
        {"sessionRestore", "SESSION", "On login", "ksmserverrc", {"General"}, "loginMode", "enum", "restorePreviousLogout", {"restorePreviousLogout", "restoreSavedSession", "emptySession"}},
        {"autoLock", "LOCK", "Lock automatically", "kscreenlockerrc", {"Daemon"}, "Autolock", "bool", true, {}},
        {"lockTimeout", "LOCK", "Lock after inactivity (minutes)", "kscreenlockerrc", {"Daemon"}, "Timeout", "int", 5, {}, 1, 240},
        {"lockOnResume", "LOCK", "Lock after waking from sleep", "kscreenlockerrc", {"Daemon"}, "LockOnResume", "bool", true, {}},
        {"acSuspend", "POWER", "Suspend on AC after (seconds; 0 disables)", "powerdevilrc", {"AC", "SuspendAndShutdown"}, "AutoSuspendIdleTimeoutSec", "int", 0, {}, 0, 14400},
        {"batterySuspend", "POWER", "Suspend on battery after (seconds; 0 disables)", "powerdevilrc", {"Battery", "SuspendAndShutdown"}, "AutoSuspendIdleTimeoutSec", "int", 900, {}, 0, 14400},
        {"lowBatterySuspend", "POWER", "Suspend on low battery after (seconds)", "powerdevilrc", {"LowBattery", "SuspendAndShutdown"}, "AutoSuspendIdleTimeoutSec", "int", 300, {}, 0, 14400},
        {"stickyKeys", "ACCESSIBILITY", "Sticky modifier keys", "kaccessrc", {"Keyboard"}, "StickyKeys", "bool", false, {}},
        {"slowKeys", "ACCESSIBILITY", "Slow keys", "kaccessrc", {"Keyboard"}, "SlowKeys", "bool", false, {}},
        {"slowKeysDelay", "ACCESSIBILITY", "Slow keys delay (ms)", "kaccessrc", {"Keyboard"}, "SlowKeysDelay", "int", 500, {}, 50, 3000},
        {"bounceKeys", "ACCESSIBILITY", "Ignore repeated key presses", "kaccessrc", {"Keyboard"}, "BounceKeys", "bool", false, {}},
        {"visibleBell", "ACCESSIBILITY", "Visual bell", "kaccessrc", {"Bell"}, "VisibleBell", "bool", false, {}}};
    return k;
}
static const std::vector<std::array<std::string, 3>> DEFAULT_APPS = {
    {"browser", "Web browser", "x-scheme-handler/https"}, {"email", "Email", "x-scheme-handler/mailto"}, {"fileManager", "File manager", "inode/directory"},
    {"videoPlayer", "Video player", "video/mp4"}, {"imageViewer", "Image viewer", "image/png"}};

// desktop_settings.coerce: a JSON value checked against its kind
js::Value coerce(const std::string& kind, const js::Value& value, const std::vector<std::string>& options, double lo, double hi) {
    if (kind == "bool") {
        if (!value.isBool()) throw std::invalid_argument("Expected true or false");
        return value;
    }
    if (kind == "int" || kind == "real") {
        if (!value.isNum() || !std::isfinite(value.n)) throw std::invalid_argument("Expected a finite number");
        if (kind == "int" && std::trunc(value.n) != value.n) throw std::invalid_argument("Expected an integer");
        if (!(lo <= value.n && value.n <= hi)) throw std::invalid_argument("Value outside the supported range");
        return kind == "int" ? js::Value((long long)value.n) : js::Value(double(value.n));
    }
    if (kind == "enum" && !(value.isStr() && std::find(options.begin(), options.end(), value.s) != options.end()))
        throw std::invalid_argument("Unsupported selection");
    if (!value.isStr() || value.s.size() > 512 || value.s.find_first_of(std::string("\n\r\0", 3)) != std::string::npos)
        throw std::invalid_argument("Invalid text value");
    return value;
}

// a command's output; throws with what it said when it fails
static std::string must(const std::vector<std::string>& argv, int timeoutMs = 15000) {
    int status = 0;
    std::string out = trim(run(argv, timeoutMs, &status));
    if (status != 0) throw std::runtime_error(out.empty() ? argv[0] + " failed" : out);
    return out;
}

static std::vector<std::string> kargs(const std::string& file, const std::vector<std::string>& groups, const std::string& key) {
    std::vector<std::string> a = {"--file", file};
    for (auto& g : groups) a.insert(a.end(), {"--group", g});
    a.insert(a.end(), {"--key", key});
    return a;
}

static js::Value field(const std::string& key, const std::string& group, const std::string& label, const std::string& kind, const js::Value& value,
                       const std::vector<std::string>& options = {}, double lo = 0, double hi = 0, bool available = true) {
    js::Value item = js::Value::object().set("key", key).set("target", "system").set("group", group).set("label", label).set("type", kind)
                         .set("value", value).set("available", available);
    auto num = [](double v) { return v == std::trunc(v) ? js::Value((long long)v) : js::Value(v); };
    if (kind == "enum") {
        js::Value o = js::Value::array();
        for (auto& s : options) o.push(s);
        item.set("options", o);
    } else if (kind == "int" || kind == "real") {
        item.set("min", num(lo)).set("max", num(hi)).set("step", kind == "real" ? js::Value(.1) : js::Value(1));
    }
    return item;
}

static bool which(const std::string& name) {
    for (auto& d : split(env("PATH"), ':')) if (!d.empty() && access((d + "/" + name).c_str(), X_OK) == 0) return true;
    return false;
}

js::Value read() {
    std::string backend = profile::backend();
    bool labwcSession = backend == "labwc", kconf = backend == "kwin" && which("kreadconfig6");
    js::Value fields = js::Value::array(), errors = js::Value::array();
    if (labwcSession) {
        js::Value native = labwc::load();
        for (auto& f : nativeFields()) {
            js::Value value = native.has(f.key) ? native[f.key] : f.key == "locale" ? js::Value(env("LANG", "en_US.UTF-8")) : f.def;
            js::Value item = field(f.key, f.group, f.label, f.kind, value, f.options, f.lo, f.hi);
            item.set("backend", "labwc").set("applies", f.scope);
            fields.push(item);
        }
    } else if (backend != "kwin" && backend != "hyprland" && backend != "wayfire") {
        // Hyprland and Wayfire take their window behaviour from the frame tokens: nothing missing there
        errors.push("Unsupported compositor: " + backend);
    }
    if (backend == "kwin")
        for (auto& k : kconfig()) {
            js::Value value = k.def;
            bool available = kconf;
            if (available) {
                try {
                    std::string def = k.def.isBool() ? (k.def.b ? "true" : "false") : lower(py::str(k.def));
                    std::vector<std::string> argv = {"kreadconfig6"};
                    for (auto& a : kargs(k.file, k.groups, k.nativeKey)) argv.push_back(a);
                    argv.insert(argv.end(), {"--default", def});
                    std::string raw = must(argv);
                    if (k.kind == "bool") value = lower(raw) == "true";
                    else if (k.kind == "int") {
                        std::string t = trim(raw);
                        size_t i = !t.empty() && (t[0] == '-' || t[0] == '+') ? 1 : 0;
                        if (i >= t.size() || t.find_first_not_of("0123456789", i) != std::string::npos)
                            throw std::invalid_argument("invalid literal for int() with base 10: '" + raw + "'");
                        value = strtoll(t.c_str(), nullptr, 10);
                    } else if (k.kind == "real") {
                        char* end = nullptr;
                        double d = strtod(raw.c_str(), &end);
                        if (raw.empty() || *end) throw std::invalid_argument("could not convert string to float: '" + raw + "'");
                        value = d;
                    } else value = raw;
                } catch (const std::exception& e) {
                    available = false;
                    errors.push(k.label + ": " + e.what());
                }
            }
            fields.push(field(k.key, k.group, k.label, k.kind, value, k.options, k.lo, k.hi, available));
        }
    try {
        std::string profileName = must({"powerprofilesctl", "get"}), listing = must({"powerprofilesctl", "list"});
        std::vector<std::string> options;
        for (auto p : {"power-saver", "balanced", "performance"}) if (listing.find(std::string(p) + ":") != std::string::npos) options.push_back(p);
        fields.push(field("powerProfile", "POWER", "Power profile", "enum", profileName, options));
    } catch (const std::exception&) {
        errors.push("Power profiles are unavailable");
    }
    try {
        const bool sd = systemd();
        std::string zone = sd ? must({"timedatectl", "show", "--property=Timezone", "--value"}) : plainZone(), clock = sd ? "" : clockService();
        bool ntp = false;
        if (sd) ntp = must({"timedatectl", "show", "--property=NTP", "--value"}) == "yes";
        else if (!clock.empty()) for (auto& line : split(run({sbin("rc-update"), "show"}, 3000), '\n')) { auto w = splitWs(line); if (w.size() > 2 && w[0] == clock) ntp = true; }
        fields.push(field("timezone", "TIME", "Time zone (for example Europe/Warsaw)", "string", zone));
        if (sd || !clock.empty()) fields.push(field("ntp", "TIME", "Set time automatically", "bool", ntp));
    } catch (const std::exception&) {
        errors.push("Date and time service is unavailable");
    }
    if (kconf) {
        try {
            std::string language = must({"kreadconfig6", "--file", "plasma-localerc", "--group", "Formats", "--key", "LANG", "--default", "en_US.UTF-8"});
            fields.push(field("locale", "LANGUAGE", "Regional locale (takes effect next login)", "string", language));
        } catch (const std::exception&) {
            errors.push("Regional format settings are unavailable");
        }
    }
    // The default applications are no longer typed here as desktop IDs: Settings → Default apps picks them from what is
    // installed (apps.cpp). `system set browser ID.desktop` and its kin still work for scripts.
    return js::Value::object().set("version", 1).set("backend", backend).set("fields", fields).set("errors", errors);
}

void set(const std::string& key, const js::Value& value) {
    std::string backend = profile::backend();
    bool labwcSession = backend == "labwc";
    for (auto& f : nativeFields())
        if (labwcSession && f.key == key && key != "locale") {
            labwc::update(js::Value::object().set(key, coerce(f.kind, value, f.options, f.lo, f.hi)));
            return;
        }
    const KConf* spec = nullptr;
    for (auto& k : kconfig()) if (k.key == key) spec = &k;
    if (spec && backend != "kwin") throw std::invalid_argument("Setting unavailable on " + backend);
    if (spec) {
        js::Value v = coerce(spec->kind, value, spec->options, spec->lo, spec->hi);
        std::vector<std::string> argv = {"kwriteconfig6", "--notify"};
        for (auto& a : kargs(spec->file, spec->groups, spec->nativeKey)) argv.push_back(a);
        argv.push_back(v.isBool() ? (v.b ? "true" : "false") : py::str(v));
        must(argv);
        if (spec->file == "kwinrc") must({"qdbus6", "org.kde.KWin", "/KWin", "reconfigure"});
        else if (spec->file == "powerdevilrc")
            must({"qdbus6", "org.kde.Solid.PowerManagement", "/org/kde/Solid/PowerManagement", "org.kde.Solid.PowerManagement.reparseConfiguration"});
        return;
    }
    if (key == "powerProfile") {
        coerce("enum", value, {"power-saver", "balanced", "performance"}, 0, 0);
        must({"powerprofilesctl", "set", value.s});
    } else if (key == "timezone") {
        std::string zone = coerce("string", value, {}, 0, 0).s;
        std::error_code ec;
        fs::path path = fs::weakly_canonical(fs::path("/usr/share/zoneinfo") / zone, ec);
        std::string p = path.string();
        if (!startsWith(p, "/usr/share/zoneinfo/") || !fs::is_regular_file(path, ec) || startsWith(zone, "/"))
            throw std::invalid_argument("Unknown time zone");
        if (systemd()) must({"timedatectl", "set-timezone", zone}, 120000);
        else must({"pkexec", "sh", "-c", "ln -sfn \"/usr/share/zoneinfo/$1\" /etc/localtime && printf '%s\\n' \"$1\" > /etc/timezone", "sh", zone}, 120000);
    } else if (key == "ntp") {
        bool on = coerce("bool", value, {}, 0, 0).b;
        if (systemd()) must({"timedatectl", "set-ntp", on ? "true" : "false"}, 120000);
        else if (std::string clock = clockService(); clock.empty()) throw std::invalid_argument("No clock service is installed: chrony or ntp brings one");
        else must({"pkexec", "sh", "-c", on ? "rc-update add \"$1\" default && rc-service \"$1\" start" : "rc-update --all del \"$1\"; rc-service \"$1\" stop", "sh", clock}, 120000);
    } else if (key == "locale") {
        std::string locale = coerce("string", value, {}, 0, 0).s;
        auto normalize = [](std::string s) {
            s = lower(s);
            s.erase(std::remove(s.begin(), s.end(), '-'), s.end());
            return s;
        };
        bool installed = false;
        for (auto& l : split(must({"locale", "-a"}), '\n')) if (normalize(l) == normalize(locale)) installed = true;
        if (!installed) throw std::invalid_argument("This locale is not installed");
        if (labwcSession) labwc::update(js::Value::object().set("locale", locale));
        else if (backend == "kwin") must({"kwriteconfig6", "--notify", "--file", "plasma-localerc", "--group", "Formats", "--key", "LANG", locale});
        else throw std::invalid_argument("Setting unavailable on " + backend);
    } else {
        const std::array<std::string, 3>* app = nullptr;
        for (auto& a : DEFAULT_APPS) if (a[0] == key) app = &a;
        if (!app) throw std::invalid_argument("Unknown system setting");
        std::string id = coerce("string", value, {}, 0, 0).s;
        if (id.find('/') != std::string::npos || !endsWith(id, ".desktop") || startsWith(id, "-"))
            throw std::invalid_argument("Use an installed application's desktop ID");
        must({"xdg-mime", "default", id, (*app)[2]});
        if (key == "browser") must({"xdg-mime", "default", id, "x-scheme-handler/http"});
    }
}

int main(const std::vector<std::string>& args) {
    try {
        if (!args.empty() && args[0] == "set") {
            if (args.size() < 3) throw std::invalid_argument("the JSON object must be str, bytes or bytearray, not NoneType");
            set(args[1], js::parse(args[2]));
        } else if (args.empty() || args[0] != "read") {
            fprintf(stderr, "usage: zoria-helper system read | set KEY JSON\n");
            return 2;
        }
        printf("%s\n", py::dumps(read()).c_str());
        return 0;
    } catch (const std::exception& e) {
        fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}

}  // namespace syssettings
