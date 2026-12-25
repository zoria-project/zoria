// desktop.hpp — the desktop's abilities as tools a small model can hold. The page the desktop sends (desktop.md) ends with
// a list of actions as text ("workspace:2", "window:close:N", "theme:NAME"). A model that has to spell such an id into one
// free field guesses, or walks past what is there (the user, 2026-12-25: asked for a new colour theme, it stepped to the
// next one). So the list is read here and offered as tools of their own, with the values the desktop itself named; a call
// becomes one action id again, and the desktop still decides whether it is allowed and the user whether it is done.
#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStringList>

namespace nox {

struct Desktop {
    QStringList actions, colours, presets, parts;      // ids that are whole as they stand; the names some of the tools choose from
    int windows = 0;
    bool there = false, window = false, launch = false, palette = false, task = false, timer = false, volume = false, download = false;

    void read(const QString& page) {
        *this = {};
        there = !page.trimmed().isEmpty();
        static const QRegularExpression block("```zoria\\n(.*?)\\n```", QRegularExpression::DotMatchesEverythingOption), win("^\\d+\\. \\[", QRegularExpression::MultilineOption);
        const auto m = block.match(page);
        for (auto it = win.globalMatch(page); it.hasNext(); it.next()) ++windows;
        for (const QString& line : m.captured(1).split('\n', Qt::SkipEmptyParts)) {
            const QString id = line.section("  #", 0, 0).trimmed(), said = line.section("  #", 1);
            auto names = [&] { QStringList out; for (const QString& n : said.section("one of:", 1).split(',', Qt::SkipEmptyParts)) out << n.trimmed(); return out; };
            if (id.startsWith("window:focus:N")) window = true;
            else if (id == "launch:ID") launch = true;
            else if (id == "task:WORDS") task = true;
            else if (id == "theme:NAME") colours = names();
            else if (id == "preset:NAME") presets = names();
            else if (id.startsWith("palette:NAME")) palette = true;
            else if (id.startsWith("timer:TIME")) timer = true;
            else if (id == "volume:N") volume = true;
            else if (id == "download:URL") download = true;
            else if (id == "tell:PART") parts = names();
            else if (!id.isEmpty() && !id.contains(' ')) actions << id;
        }
    }

    // the tools this desktop has, in the order they are most asked for
    QJsonArray schemas() const {
        QJsonArray out;
        const QJsonObject S{{"type", "string"}}, I{{"type", "integer"}}, B{{"type", "boolean"}};
        auto of = [](const QStringList& v) { return QJsonObject{{"type", "string"}, {"enum", QJsonArray::fromStringList(v)}}; };
        auto text = [](const char* what) { return QJsonObject{{"type", "string"}, {"description", what}}; };
        auto fn = [&](const char* name, const QString& what, QJsonObject props, QStringList need) {
            out.append(QJsonObject{{"type", "function"}, {"function", QJsonObject{{"name", name}, {"description", what},
                {"parameters", QJsonObject{{"type", "object"}, {"properties", props}, {"required", QJsonArray::fromStringList(need)}}}}}});
        };
        if (palette) fn("new_theme", "Make a NEW colour theme for the desktop and wear it. For any wish for new, own, other or described colours ('a new theme', 'something dark violet'): "
                        "choose colours that fit the wish and a short name yourself. The user sees them before anything changes.",
                        {{"name", text("a short name of your own, one or two words")}, {"background", text("#RRGGBB, windows and panels")}, {"foreground", text("#RRGGBB, text")},
                         {"accent", text("#RRGGBB, what is picked, frames")}, {"error", text("#RRGGBB, optional")}, {"warning", text("#RRGGBB, optional")}}, {"name", "background", "foreground", "accent"});
        if (!colours.isEmpty()) fn("theme", "Wear a colour theme that exists already, by its name. Shapes and icons stay.", {{"name", of(colours)}}, {"name"});
        if (!presets.isEmpty()) fn("preset", "Change the desktop's whole look to a preset: shapes, icons and colours.", {{"name", of(presets)}}, {"name"});
        if (window) fn("window", "Focus, minimize or close a window, by its number in desktop.md.", {{"op", of({"focus", "minimize", "close"})}, {"number", I}}, {"op", "number"});
        if (launch) fn("open_app", "Start an installed application, by its name or id, e.g. firefox.", {{"app", S}}, {"app"});
        if (task) fn("remember", "Put a task on the user's checklist, only when they ask to be reminded or to note something. A time at the end reminds: 'call the bank 14:30'.", {{"what", S}, {"tomorrow", B}}, {"what"});
        if (!parts.isEmpty()) fn("look_up", "Read more about the desktop, without asking: system (processor, memory, disk, heat, battery), sound, timers, downloads, today (which programs were in front and how long), calendar, network (which program talks to whom).",
                                 {{"part", of(parts)}}, {"part"});
        if (timer) fn("timer", "Start or stop a timer.", {{"time", text("how long: 25m, 1h30m, 90s")}, {"name", text("what it is for, e.g. tea")}, {"stop", B}}, {});
        if (volume) fn("volume", "The computer's sound: 0 to 100, a step such as +10 or -10, mute or unmute.", {{"to", S}}, {"to"});
        if (download) fn("download", "Fetch a film, a file or a torrent from an address the user gave.", {{"url", S}}, {"url"});
        fn("desktop", actions.isEmpty() ? "Do something on the user's desktop: one of the actions listed in desktop.md."
                                        : "Do one of the desktop's other actions: panels, workspaces, screenshots, music, night light and the rest. What each does stands beside its id in desktop.md.",
           {{"action", actions.isEmpty() ? S : of(actions)}}, {"action"});
        return out;
    }
    static bool has(const QString& tool) { return QStringList{"new_theme", "theme", "preset", "window", "open_app", "remember", "timer", "volume", "download", "look_up", "desktop"}.contains(tool); }

    // one call as the desktop's action id, or why it is none: said before the user is asked, so a card never offers what cannot be
    struct Call { QString action, wrong; };
    Call action(const QString& tool, const QJsonObject& a) const {
        auto s = [&](std::initializer_list<const char*> keys) { for (const char* k : keys) if (const QString v = a.value(k).toVariant().toString().trimmed(); !v.isEmpty()) return v; return QString(); };
        auto pick = [](const QStringList& from, const QString& want) {
            auto plain = [](QString x) { return x.toLower().remove(QRegularExpression("[\\s_-]")); };
            for (const QString& x : from) if (plain(x) == plain(want)) return x;
            return QString();
        };
        if (tool == "new_theme") {
            QString id = "palette:" + s({"name"}).simplified();
            const struct { const char *to, *from, *also; bool needed; } given[] = {{"bg", "background", "bg", true}, {"fg", "foreground", "fg", true}, {"accent", "accent", "accent", true}, {"critical", "error", "critical", false}, {"amber", "warning", "amber", false}};
            for (const auto& g : given) {
                const QString v = s({g.from, g.also});
                static const QRegularExpression hex("^#?([0-9a-fA-F]{3}|[0-9a-fA-F]{6})$");
                if (hex.match(v).hasMatch()) id += QString(" %1=#%2").arg(g.to, QString(v).remove('#').toLower());
                else if (!v.isEmpty() || g.needed) return {{}, "give background, foreground and accent as #RRGGBB, e.g. #120a1c"};
            }
            static const QRegularExpression name("^[\\p{L}\\p{N}][\\p{L}\\p{N} '-]{0,23}$");
            if (!name.match(s({"name"}).simplified()).hasMatch()) return {{}, "give the theme a short name: letters, digits and spaces, 24 at most"};
            return {id, {}};
        }
        if (tool == "theme" || tool == "preset") {
            const QStringList& from = tool == "theme" ? colours : presets;
            const QString n = pick(from, s({"name"}));
            if (n.isEmpty()) return {{}, "there is no " + QString(tool == "theme" ? "colour theme" : "preset") + " called '" + s({"name"}) + "'. There are: " + from.join(", ") + (tool == "theme" && palette ? ". For new colours call new_theme." : "")};
            return {tool + ":" + n, {}};
        }
        if (tool == "window") {
            const int n = a.value("number").toVariant().toInt();
            const QString op = s({"op"}).toLower();
            if (!QStringList{"focus", "minimize", "close"}.contains(op)) return {{}, "op is focus, minimize or close"};
            if (n < 1 || n > windows) return {{}, windows ? QString("number is the window's number in desktop.md, 1 to %1").arg(windows) : QString("no window is open")};
            return {QString("window:%1:%2").arg(op).arg(n), {}};
        }
        if (tool == "open_app") return s({"app", "name"}).isEmpty() ? Call{{}, "say which application"} : Call{"launch:" + s({"app", "name"}), {}};
        if (tool == "remember") return s({"what", "content"}).isEmpty() ? Call{{}, "say what to remember"} : Call{QString("task:") + (a.value("tomorrow").toVariant().toBool() ? "tomorrow " : "") + s({"what", "content"}), {}};
        if (tool == "timer") {
            const QString name = s({"name", "label"}).simplified(), time = s({"time", "duration"}).remove(' ');
            if (a.value("stop").toVariant().toBool()) return name.isEmpty() ? Call{{}, "say which timer to stop, by its name"} : Call{"timer:stop " + name, {}};
            static const QRegularExpression span("^\\d[\\dhms:.]*$", QRegularExpression::CaseInsensitiveOption);
            return span.match(time).hasMatch() ? Call{("timer:" + time + " " + name).trimmed(), {}} : Call{{}, "time is a length such as 25m, 1h30m or 90s"};
        }
        if (tool == "volume") return s({"to", "value"}).isEmpty() ? Call{{}, "say how loud: 0 to 100, +10, -10, mute or unmute"} : Call{"volume:" + s({"to", "value"}).toLower(), {}};
        if (tool == "download") return s({"url"}).isEmpty() ? Call{{}, "give the address"} : Call{"download:" + s({"url"}), {}};
        if (tool == "look_up") { const QString p = pick(parts, s({"part", "what"})); return p.isEmpty() ? Call{{}, "part is one of: " + parts.join(", ")} : Call{"tell:" + p, {}}; }
        const QString id = s({"action"});
        if (id.isEmpty()) return {{}, "say which action"};
        static const QRegularExpression made("^(window:(focus|minimize|close):\\d+|(launch|task|theme|preset|palette|timer|volume|download|tell):.+)$");
        if (actions.isEmpty() || actions.contains(id) || made.match(id).hasMatch()) return {id, {}};
        QStringList near;
        for (const QString& x : actions) if (x.section(':', 0, 0) == id.section(':', 0, 0)) near << x;
        return {{}, "not an action this desktop offers: " + id + (near.isEmpty() ? QString() : ". Near it: " + near.join(", "))};
    }
};

}  // namespace nox
