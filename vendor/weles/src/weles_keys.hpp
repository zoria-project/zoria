// SPDX-License-Identifier: MPL-2.0
// weles_keys.hpp — Weles's scriptable shortcuts: $XDG_CONFIG_HOME/zoria/weles/keys.json, read again on every save.
//
// { "bindings": [
//     { "key": "Ctrl+Alt+T", "command": "Toggle Terminal" },              a key for any command, by its palette name
//     { "key": "", "command": "Duplicate Line" },                         "" takes the command's own key away
//     { "key": "Ctrl+K, Ctrl+S", "name": "Save and close", "commands": ["Save", "Close Tab"] },
//     { "key": "Ctrl+Alt+S", "name": "Unique lines", "run": ["sort", "-u"], "input": "selection", "output": "replace" },
//     { "key": "F9", "name": "Make", "run": "make -C {root}", "output": "message" }
// ] }
//
// "run" is a program and its arguments: a list, or one string split like a command line (no shell: use
// ["sh", "-c", "…"] for one). {file} {dir} {root} {line} {column} {selection} {language} in the arguments, and
// WELES_FILE, WELES_DIR, WELES_ROOT, WELES_LINE, WELES_COLUMN, WELES_SELECTION, WELES_LANGUAGE in its environment.
// "input": none (default) · selection (the selection, or the whole document without one) · file (the document)
// "output": message (default, the last line in the status bar) · replace (what went in, or the selection) · insert
// (at the cursor) · new (a new tab) · commands (each line a Weles command, as in the palette) · none
// "cwd": the folder it runs in ({root} by default, else the file's folder). "timeout": seconds, 60 by default.
#pragma once
#include "weles_home.hpp"
#include <QtCore>
#include <QKeySequence>

namespace weleskeys {
struct Binding {
    QList<QKeySequence> keys;   // empty with unbind = true: the command loses its own key
    bool unbind = false;
    QString name;               // the palette name of a script or a sequence
    QString command;            // a rebinding: the command's palette name
    QStringList commands;       // a sequence of commands
    QStringList run;            // a program and its arguments
    QString input = "none", output = "message", cwd;
    int timeout = 60;
};

inline QString path() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/" WELES_DIR "/keys.json";
}

inline QByteArray example() {
    return R"json({
  "about": "Weles shortcuts. Saved changes apply at once. See README → Weles → Scriptable shortcuts.",
  "bindings": [
    { "key": "Ctrl+Alt+S", "name": "Unique Lines", "run": ["sort", "-u"], "input": "selection", "output": "replace" },
    { "key": "Ctrl+Alt+W", "name": "Word Count", "run": ["wc", "-w"], "input": "selection", "output": "message" },
    { "key": "Ctrl+Alt+D", "name": "Insert Date", "run": ["date", "+%Y-%m-%d"], "output": "insert" }
  ]
}
)json";
}

// the bindings in the file, and what in it could not be used
inline QList<Binding> parse(const QByteArray &data, QStringList *problems) {
    QList<Binding> out;
    QJsonParseError err;
    const auto doc = QJsonDocument::fromJson(data, &err);
    if (err.error != QJsonParseError::NoError) {
        if (problems) *problems << QString("keys.json: %1 at byte %2").arg(err.errorString()).arg(err.offset);
        return out;
    }
    const auto list = doc.isArray() ? doc.array() : doc.object().value("bindings").toArray();
    static const QStringList inputs{"none", "selection", "file"};
    static const QStringList outputs{"message", "replace", "insert", "new", "commands", "none"};
    int n = 0;
    for (const auto &v : list) {
        ++n;
        const auto o = v.toObject();
        const auto where = QString("binding %1").arg(n);
        if (o.isEmpty()) {
            if (problems) *problems << where + ": not an object";
            continue;
        }
        Binding b;
        QStringList keys;
        if (o.value("key").isString()) keys << o.value("key").toString();
        for (const auto &k : o.value("keys").toArray()) keys << k.toString();
        bool bad = false;
        for (const auto &k : keys) {
            if (k.trimmed().isEmpty()) continue;
            QKeySequence seq(k, QKeySequence::PortableText);
            bool known = !seq.isEmpty() && !seq.toString(QKeySequence::PortableText).isEmpty();   // Qt names nothing it did not read
            for (int i = 0; known && i < seq.count(); ++i) known = seq[i].key() != Qt::Key_unknown;
            if (!known) {
                if (problems) *problems << where + ": unknown key " + k;
                bad = true;
                continue;
            }
            b.keys << seq;
        }
        if (bad && b.keys.isEmpty()) continue;   // never read a mistyped key as "take the key away"
        b.name = o.value("name").toString().trimmed();
        b.command = o.value("command").toString().trimmed();
        for (const auto &c : o.value("commands").toArray()) b.commands << c.toString().trimmed();
        if (o.value("run").isArray())
            for (const auto &a : o.value("run").toArray()) b.run << a.toString();
        else if (o.value("run").isString())
            b.run = QProcess::splitCommand(o.value("run").toString());
        b.input = o.value("input").toString(b.input);
        b.output = o.value("output").toString(b.output);
        b.cwd = o.value("cwd").toString();
        b.timeout = qBound(1, o.value("timeout").toInt(b.timeout), 3600);
        const int kinds = !b.command.isEmpty() + !b.commands.isEmpty() + !b.run.isEmpty();
        if (kinds != 1) {
            if (problems) *problems << where + ": give one of command, commands or run";
            continue;
        }
        if (!inputs.contains(b.input) || !outputs.contains(b.output)) {
            if (problems) *problems << where + ": input is none, selection or file; output is "
                                               "message, replace, insert, new, commands or none";
            continue;
        }
        if (!b.command.isEmpty()) {
            b.unbind = b.keys.isEmpty();   // "key": "" takes the command's own key away
        } else {
            if (b.name.isEmpty()) b.name = !b.run.isEmpty() ? b.run.first() : b.commands.join(" · ");
            if (b.keys.isEmpty() && problems) *problems << where + ": " + b.name + " has no key (it is in the palette)";
        }
        out << b;
    }
    return out;
}

// {name} placeholders in the arguments, from the same values as the environment
inline QStringList expand(const QStringList &args, const QHash<QString, QString> &values) {
    QStringList out;
    for (auto a : args) {
        for (auto it = values.cbegin(); it != values.cend(); ++it) a.replace("{" + it.key() + "}", it.value());
        out << a;
    }
    return out;
}
} // namespace weleskeys
