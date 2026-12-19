// SPDX-License-Identifier: MPL-2.0
#pragma once
#include "weles_home.hpp"
#include <QtCore>

// One user-owned desktop entry per application. No shell is involved in launching it.
namespace tapp {
inline QDir directory() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/applications");
}
inline QString id(const QString &name) {
    return "zoria-tui-" + QCryptographicHash::hash(name.toUtf8(), QCryptographicHash::Sha256).toHex().left(20);
}
inline QString quote(QString arg) {
    // Desktop Entry string escaping is applied before Exec argument quoting.
    arg.replace("%", "%%");
    for (QChar c : QString("\\\"`$"))
        arg.replace(c, QString("\\") + c);
    return "\"" + arg.replace("\\", "\\\\") + "\"";
}
inline QString install(QString name, QStringList args, QString icon = "utilities-terminal") {
    name = name.trimmed();
    static const QRegularExpression controls("[\\x00-\\x1f\\x7f]");
    if (name.isEmpty() || name.size() > 80 || name.contains(controls) || name.contains('\\'))
        return "Choose a single-line name of up to 80 characters without backslashes.";
    if (!QRegularExpression("^[a-zA-Z0-9._-]+$").match(icon).hasMatch())
        return "Invalid icon name.";
    if (args.isEmpty() || args.first().isEmpty())
        return "Enter a program.";
    const auto terminal = QStandardPaths::findExecutable("alacritty");
    if (terminal.isEmpty())
        return "Install Alacritty to launch TUI apps.";
    QString program = QStandardPaths::findExecutable(args.first());
    if (program.isEmpty())
        return "Program not found: " + args.first();
    args.first() = QFileInfo(program).absoluteFilePath();
    auto key = id(name);
    QStringList launch{terminal, "--class", key, "--title", name, "-o", "window.dynamic_title=false", "-e"};
    launch += args;
    for (auto &arg : launch) {
        if (arg.contains(controls))
            return "Control characters are not supported.";
        arg = quote(arg);
    }
    auto dir = directory();
    if (!dir.mkpath("."))
        return "Cannot create " + dir.path();
    QFile out(dir.filePath(key + ".desktop"));
    if (!out.open(QIODevice::NewOnly | QIODevice::WriteOnly))
        return out.errorString() + " · " + name;
    auto bytes = ("[Desktop Entry]\nType=Application\nX-Zoria-TUI=true\nName=" + name + "\nIcon=" + icon +
                  "\nExec=" + launch.join(' ') + "\nTerminal=false\nStartupWMClass=" + key +
                  "\nCategories=Utility;\nKeywords=TUI;Terminal;ZORIA;\n")
                     .toUtf8();
    if (out.write(bytes) != bytes.size() || !out.flush()) {
        out.remove();
        return "Could not write desktop entry.";
    }
    return {};
}
// Entries made before ZAIAC was renamed ZORIA (2026-12-16) move to their new names once, untouched otherwise.
inline void migrate() {
    for (const auto &info : directory().entryInfoList({"zaiac-tui-*.desktop"}, QDir::Files | QDir::NoSymLinks)) {
        QFile f(info.absoluteFilePath());
        if (!f.open(QIODevice::ReadOnly)) continue;
        auto text = f.readAll();
        f.close();
        if (!text.startsWith("[Desktop Entry]\nType=Application\nX-Zaiac-TUI=true\n")) continue;
        text.replace("X-Zaiac-TUI=true\n", "X-Zoria-TUI=true\n");
        text.replace("Keywords=TUI;Terminal;ZAIAC;", "Keywords=TUI;Terminal;ZORIA;");
        const auto target = directory().filePath("zoria-tui-" + info.completeBaseName().mid(10) + ".desktop");
        if (QFileInfo::exists(target)) continue;
        QSaveFile out(target);
        if (out.open(QIODevice::WriteOnly) && out.write(text) == text.size() && out.commit()) QFile::remove(info.absoluteFilePath());
    }
}
inline QStringList names() {
    migrate();
    QStringList list;
    for (const auto &info : directory().entryInfoList({"zoria-tui-*.desktop"}, QDir::Files | QDir::NoSymLinks)) {
        QFile f(info.absoluteFilePath());
        if (!f.open(QIODevice::ReadOnly) || f.readLine() != "[Desktop Entry]\n" ||
            f.readLine() != "Type=Application\n" || f.readLine() != "X-Zoria-TUI=true\n")
            continue;
        auto name = QString::fromUtf8(f.readLine()).trimmed();
        if (name.startsWith("Name=") && id(name.mid(5)) == info.completeBaseName())
            list << name.mid(5);
    }
    list.sort(Qt::CaseInsensitive);
    return list;
}
inline QString remove(const QString &name) {
    if (!names().contains(name))
        return "No such TUI app.";
    QFile f(directory().filePath(id(name) + ".desktop"));
    return f.remove() ? QString() : f.errorString();
}
inline int cli(QStringList args) {
    QTextStream out(stdout), err(stderr);
    if (args.isEmpty() || args == QStringList{"list"}) {
        for (auto name : names())
            out << name << '\n';
        return 0;
    }
    auto op = args.takeFirst();
    QString error;
    if ((op == "weles" || op == "min") && args.isEmpty())
        error = install("Weles TUI", {QCoreApplication::applicationFilePath(), "--tui"}, "zoria-weles");
    else if (op == "remove" && args.size() == 1)
        error = remove(args.first());
    else if (op == "add" && args.size() >= 2) {
        auto name = args.takeFirst();
        QString icon = "utilities-terminal";
        if (args.first() == "--icon" && args.size() >= 3) {
            args.removeFirst();
            icon = args.takeFirst();
        }
        error = install(name, args, icon);
    } else {
        err << "Usage: " << (welesZoriaHome ? "zoria tapp" : "weles --tui-app") << " weles | list | add NAME [--icon ICON] PROGRAM [ARG ...] | remove NAME\n";
        return 2;
    }
    if (!error.isEmpty())
        err << error << '\n';
    return error.isEmpty() ? 0 : 1;
}
} // namespace tapp
