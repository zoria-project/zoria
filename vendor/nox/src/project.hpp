// project.hpp — a few lines about the project before a coding job's first message: its branch, what is changed, how it is
// built and tested, its own rules. A small model spends its first calls on finding that out. The tools are in code.hpp. Nothing of the project is run: git is asked inside the sandbox, without
// a network, and only when commands are not switched off.
#pragma once
#include "sandbox.hpp"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>

namespace nox::project {

inline QString head(const QString& path, int most) {
    QFile f(path);
    if (QFileInfo(path).isSymLink() || !f.open(QIODevice::ReadOnly)) return {};
    const QByteArray d = f.read(most + 1);
    if (d.contains('\0')) return {};
    QString t = QString::fromUtf8(d.left(most));
    if (d.size() > most) t = t.section('\n', 0, -2) + "\n[...]";
    return t.trimmed();
}
inline QString git(Sandbox& sb, const QString& what) {
    if (!sb.problem().isEmpty()) return {};
    QProcess p;
    p.setWorkingDirectory(sb.root());
    p.setStandardInputFile(QProcess::nullDevice());
    p.start(Sandbox::bwrap(), sb.argv("git --no-optional-locks -c core.fsmonitor=false " + what + " 2>/dev/null"));
    if (!p.waitForFinished(4000)) { p.kill(); p.waitForFinished(500); return {}; }
    return p.exitCode() ? QString() : QString::fromUtf8(p.readAllStandardOutput()).trimmed();
}
// how it is built and tested, as the files in it say
inline QStringList hints(const QString& root) {
    const QDir d(root);
    QStringList out;
    auto is = [&](const char* f) { return d.exists(f); };
    if (is("build.sh")) out << "build: sh build.sh";
    if (is("Cargo.toml")) out << "build: cargo build" << "test: cargo test";
    if (is("CMakeLists.txt")) out << "build: cmake -B build && cmake --build build" << "test: ctest --test-dir build";
    if (is("meson.build")) out << "build: meson setup build && meson compile -C build" << "test: meson test -C build";
    if (is("go.mod")) out << "build: go build ./..." << "test: go test ./...";
    if (is("package.json")) {
        const QJsonObject s = QJsonDocument::fromJson(head(d.filePath("package.json"), 60000).toUtf8()).object().value("scripts").toObject();
        for (const char* k : {"build", "test", "lint", "check"}) if (s.contains(k)) out << QString("%1: npm run %1  (%2)").arg(k, s.value(k).toString().left(80));
    }
    for (const char* m : {"Makefile", "makefile", "GNUmakefile"}) if (is(m)) {
        QStringList t;
        static const QRegularExpression rule("^([A-Za-z][\\w-]*):(?!=)", QRegularExpression::MultilineOption);
        const QString text = head(d.filePath(m), 60000);
        for (auto it = rule.globalMatch(text); it.hasNext() && t.size() < 12;) t << it.next().captured(1);
        out << "make: " + t.join(", ");
        break;
    }
    if (is("pytest.ini") || is("pyproject.toml") || is("setup.cfg") || is("setup.py")) out << "python project; test: python3 -m pytest, or python3 -m unittest discover";
    for (const char* t : {"tests", "test"}) if (is(t) && !d.exists("Cargo.toml") && !d.exists("go.mod")) {
        QStringList f = QDir(d.filePath(t)).entryList({"*.sh", "test*.py", "run*.py"}, QDir::Files, QDir::Name);
        if (!f.isEmpty()) out << QString("%1/: ").arg(t) + f.mid(0, 14).join(", ") + (f.size() > 14 ? QString(" and %1 more").arg(f.size() - 14) : QString());
    }
    return out;
}
inline QString page(Sandbox& sb, bool commands) {
    const QDir d(sb.root());
    if (d == QDir::home() || d.isRoot()) return {};                 // no project: a home folder is not told to a model
    const auto all = d.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::DirsFirst | QDir::Name);
    if (all.isEmpty()) return "name: " + d.dirName() + "\nthe folder is empty";
    QStringList out{"name: " + d.dirName()}, names;
    for (const QFileInfo& e : all.mid(0, 50)) names << e.fileName() + (e.isDir() ? "/" : "");
    if (d.exists(".git")) {
        if (const QString b = commands ? git(sb, "branch --show-current") : head(d.filePath(".git/HEAD"), 200).section('/', 2); !b.isEmpty()) out << "branch: " + b;
        if (commands) {
            const QStringList changed = git(sb, "status --porcelain").split('\n', Qt::SkipEmptyParts);
            out << (changed.isEmpty() ? "changed, not committed: nothing" : "changed, not committed (the user's, before you began):\n  " + changed.mid(0, 20).join("\n  ") + (changed.size() > 20 ? QString("\n  and %1 more").arg(changed.size() - 20) : QString()));
        }
    }
    out << "in it: " + names.join("  ") + (all.size() > 50 ? QString("  and %1 more").arg(all.size() - 50) : QString());
    if (const QStringList h = hints(sb.root()); !h.isEmpty()) out << h;
    bool rules = false;
    for (const char* f : {"AGENTS.md", "CLAUDE.md", "CONTRIBUTING.md"})
        if (const QString t = head(d.filePath(f), 3000); !rules && !t.isEmpty()) out << QString("the project's own rules (%1):\n").arg(f) + t, rules = true;
    return out.join('\n');
}

}  // namespace nox::project
