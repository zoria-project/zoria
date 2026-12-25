// code.hpp — the workbench of a coding job (the user, 2026-12-25: "code powinien dostawać narzędzia ogólne do kodowania
// basha, fisha, clanga, gcc"): what is installed here, asked once inside the sandbox, and tools for it. fish, python and
// compile become one bash command, shown to the user as it will run and confined like every other; check only reads, runs
// nothing of the project's and writes nothing, so it needs no yes.
#pragma once
#include "sandbox.hpp"

#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QProcess>
#include <QRegularExpression>
#include <QStringList>

namespace nox {

struct Workbench {
    QMap<QString, QString> have;                // program -> its version, "" when it was not asked for
    bool looked = false;
    bool is(const QString& p) const { return have.contains(p); }
    static QString quote(QString s) { return "'" + s.replace("'", "'\\''") + "'"; }

    static const QList<QPair<QString, QStringList>>& groups() {
        static const QList<QPair<QString, QStringList>> g{
            {"shells", {"bash", "fish", "zsh", "dash"}},
            {"C and C++", {"gcc", "g++", "clang", "clang++", "make", "cmake", "ninja", "meson", "gdb", "lldb", "valgrind", "clang-tidy", "clang-format", "cppcheck", "pkg-config", "ccache"}},
            {"Rust", {"cargo", "rustc", "rustfmt"}}, {"Go", {"go", "gofmt"}}, {"Python", {"python3", "pytest", "ruff", "mypy"}},
            {"JavaScript", {"node", "npm", "deno", "bun", "tsc"}}, {"other languages", {"lua", "perl", "ruby", "java", "javac", "dotnet", "zig", "ghc", "php"}},
            {"Qt and QML", {"qmake6", "qmllint", "qmlformat"}}, {"checks and text", {"shellcheck", "shfmt", "rg", "fd", "jq", "sed", "awk", "diff", "patch"}},
            {"the rest", {"git", "strace", "objdump", "readelf", "makepkg", "sqlite3", "bc"}}};
        return g;
    }
    // Asked where the commands will run: what lies in your home (~/.cargo/bin) is not there for them.
    void look(Sandbox& sb) {
        looked = true, have.clear();
        if (!sb.problem().isEmpty()) return;
        QStringList all;
        for (const auto& g : groups()) all << g.second;
        QProcess p;
        p.setWorkingDirectory(sb.root());
        p.setStandardInputFile(QProcess::nullDevice());
        p.start(Sandbox::bwrap(), sb.argv("for t in " + all.join(' ') + "; do command -v \"$t\" >/dev/null 2>&1 || continue; v=; case $t in "
            "gcc|clang|fish|bash|python3|cmake|cargo|node) v=$(timeout 2 \"$t\" --version 2>/dev/null | head -n1 | grep -oE '[0-9]+(\\.[0-9]+)+' | head -n1);; esac; echo \"$t $v\"; done"));
        if (!p.waitForFinished(8000)) { p.kill(); p.waitForFinished(500); }
        for (const QString& l : QString::fromUtf8(p.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts)) have.insert(l.section(' ', 0, 0), l.section(' ', 1).trimmed());
    }
    QString words() const {
        QStringList out;
        for (const auto& [name, of] : groups()) {
            QStringList l;
            for (const QString& p : of) if (is(p)) l << (have[p].isEmpty() ? p : p + " " + have[p]);
            if (!l.isEmpty()) out << "- " + name + ": " + l.join(", ");
        }
        return out.isEmpty() ? QString() : "\nInstalled here, for bash (it runs confined: the project is writable, the network is off, your home is empty):\n" + out.join('\n');
    }
    QStringList compilers() const { QStringList l; for (const char* c : {"gcc", "g++", "clang", "clang++"}) if (is(c)) l << c; return l; }

    static bool has(const QString& tool) { return QStringList{"fish", "python", "compile", "check"}.contains(tool); }
    QJsonArray schemas(bool commands) const {
        QJsonArray out;
        const QJsonObject S{{"type", "string"}}, B{{"type", "boolean"}};
        auto text = [](const char* what) { return QJsonObject{{"type", "string"}, {"description", what}}; };
        auto fn = [&](const char* name, const QString& what, QJsonObject props, QStringList need) {
            out.append(QJsonObject{{"type", "function"}, {"function", QJsonObject{{"name", name}, {"description", what},
                {"parameters", QJsonObject{{"type", "object"}, {"properties", props}, {"required", QJsonArray::fromStringList(need)}}}}}});
        };
        if (!commands || have.isEmpty()) return out;
        fn("check", "Check one source file for mistakes without running it: C, C++, shell, fish, Python, JavaScript, QML, Go, JSON, TOML. Call it after every edit; it needs no approval.",
           {{"path", S}, {"flags", text("for C and C++: -I, -D, -std=, -W only")}, {"packages", text("for C and C++: pkg-config names, e.g. Qt6Widgets")}}, {"path"});
        if (const QStringList c = compilers(); !c.isEmpty())
            fn("compile", "Compile C or C++ files with gcc or clang, warnings on, and run the program if run=true. For a project with a build system use bash and its own build instead.",
               {{"files", text("one or more paths, separated by spaces")}, {"compiler", QJsonObject{{"type", "string"}, {"enum", QJsonArray::fromStringList(c)}}},
                {"flags", text("e.g. -std=c++20 -O2 -fsanitize=address,undefined")}, {"packages", text("pkg-config names, e.g. Qt6Widgets")},
                {"output", text("where to keep the program; thrown away when not given")}, {"run", B}, {"args", text("what the program gets when run")}}, {"files"});
        if (is("fish")) fn("fish", "Run fish code (fish syntax, not bash). For fish functions, completions and config.", {{"cmd", S}}, {"cmd"});
        if (is("python3")) fn("python", "Run Python code: a calculation, a quick test of an idea, a look at data.", {{"code", S}}, {"code"});
        return out;
    }

    struct Call { QString cmd, wrong; bool reads = false; };        // a command for bash, or why there is none
    Call command(const QString& tool, const QJsonObject& a, const Sandbox& sb) const {
        auto s = [&](std::initializer_list<const char*> keys) {
            for (const char* k : keys) {
                const QJsonValue v = a.value(k);
                QStringList l;
                for (const auto& x : v.toArray()) l << x.toString();
                if (const QString t = v.isArray() ? l.join(' ') : v.toVariant().toString(); !t.trimmed().isEmpty()) return t.trimmed();
            }
            return QString();
        };
        if (tool == "fish") return !is("fish") ? Call{{}, "fish is not installed"} : s({"cmd", "code", "content"}).isEmpty() ? Call{{}, "give the code"} : Call{"fish --no-config -c " + quote(s({"cmd", "code", "content"})), {}};
        if (tool == "python") return !is("python3") ? Call{{}, "python3 is not installed"} : s({"code", "cmd", "content"}).isEmpty() ? Call{{}, "give the code"} : Call{"python3 -c " + quote(s({"code", "cmd", "content"})), {}};
        // C and C++: the packages by name, the flags as single words
        QString packages, flags;
        for (const QString& p : s({"packages"}).split(QRegularExpression("[\\s,]+"), Qt::SkipEmptyParts)) {
            static const QRegularExpression name("^[A-Za-z0-9][A-Za-z0-9_.+-]*$");
            if (!name.match(p).hasMatch()) return {{}, "packages are pkg-config names, e.g. Qt6Widgets"};
            packages += " " + p;
        }
        const QStringList given = s({"flags"}).split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        auto file = [&](const QString& given) { return "./" + sb.rel(sb.resolve(given)); };
        auto inside = [&](const QString& given) { return sb.reaches(given, false) && sb.rel(sb.resolve(given)) != sb.resolve(given); };
        if (tool == "compile") {
            const QStringList files = s({"files", "path"}).split(QRegularExpression("[\\s,]+"), Qt::SkipEmptyParts);
            if (files.isEmpty()) return {{}, "say which files"};
            QString list;
            bool plain = true;
            for (const QString& f : files) {
                if (!inside(f)) return {{}, f + " is not in the workspace"};
                list += " " + quote(file(f));
                if (!f.endsWith(".c") && !f.endsWith(".o")) plain = false;
            }
            const QStringList c = compilers();
            QString with = s({"compiler"});
            if (!with.isEmpty() && !c.contains(with)) return {{}, "compiler is one of: " + c.join(", ")};
            if (!plain && (with == "gcc" || with == "clang")) with = with == "gcc" ? "g++" : "clang++";
            if (with.isEmpty()) for (const char* w : plain ? std::initializer_list<const char*>{"gcc", "clang"} : std::initializer_list<const char*>{"g++", "clang++"}) if (with.isEmpty() && is(w)) with = w;
            if (with.isEmpty() || !is(with)) return {{}, "no compiler for this is installed"};
            for (const QString& f : given) flags += " " + quote(f);
            QString to = s({"output"});
            if (!to.isEmpty() && !inside(to)) return {{}, to + " is not in the workspace"};
            to = to.isEmpty() ? "/tmp/program" : quote(file(to));
            QString cmd = with + " -Wall -Wextra -g" + flags + (packages.isEmpty() ? QString() : " $(pkg-config --cflags" + packages + ")") + list + " -o " + to + (packages.isEmpty() ? QString() : " $(pkg-config --libs" + packages + ")");
            if (a.value("run").toVariant().toBool()) {
                cmd += " && " + to;
                for (const QString& x : s({"args"}).split(QRegularExpression("\\s+"), Qt::SkipEmptyParts)) cmd += " " + quote(x);
            }
            return {cmd, {}};
        }
        // check: a file is read by a parser, nothing of it is run
        const QString path = s({"path", "files"});
        if (path.isEmpty()) return {{}, "say which file"};
        if (!inside(path) || !QFileInfo(sb.resolve(path)).isFile()) return {{}, path + " is no file in the workspace"};
        const QString f = quote(file(path));
        QString ext = QFileInfo(path).suffix().toLower();
        if (ext.isEmpty() || ext == "in") {                         // a script says it in its first line
            QFile q(sb.resolve(path));
            const QString first = q.open(QIODevice::ReadOnly) ? QString::fromUtf8(q.readLine(200)) : QString();
            for (const char* l : {"python", "fish", "zsh", "node"}) if (first.startsWith("#!") && first.contains(l)) ext = QString(l) == "python" ? "py" : QString(l) == "node" ? "js" : l;
            if (ext.isEmpty() && first.startsWith("#!") && first.contains("sh")) ext = "sh";
        }
        auto run = [&](const char* need, const QString& cmd) { return is(need) ? Call{cmd, {}, true} : Call{{}, QString(need) + " is not installed, and it is what checks this kind of file"}; };
        static const QStringList cpp{"cpp", "cc", "cxx", "c++", "hpp", "hh", "hxx", "h++", "ipp"};
        if (ext == "c" || ext == "h" || cpp.contains(ext)) {
            static const QRegularExpression harmless("^-(I.+|D\\w.*|std=[\\w+:]+|W(?![pal],)[\\w=+-]*|isystem.+|pthread|f(PIC|exceptions|no-exceptions|rtti|no-rtti))$");
            for (const QString& x : given) {
                if (!harmless.match(x).hasMatch()) return {{}, "check takes -I, -D, -std= and -W flags only; for " + x + " use compile"};
                flags += " " + quote(x);
            }
            const bool plus = cpp.contains(ext);
            const QString with = plus ? (is("clang++") ? "clang++" : "g++") : (is("clang") ? "clang" : "gcc");
            return run(with.toLatin1().constData(), with + " -fsyntax-only -Wall -Wextra" + flags + (packages.isEmpty() ? QString() : " $(pkg-config --cflags" + packages + ")") + (plus ? " -x c++ " : " -x c ") + f);
        }
        if (ext == "sh" || ext == "bash" || ext == "pkgbuild" || QFileInfo(path).fileName() == "PKGBUILD") return run("bash", "bash -n " + f + (is("shellcheck") ? " && shellcheck -f gcc " + f : QString()));
        if (ext == "fish") return run("fish", "fish --no-config -n " + f);
        if (ext == "zsh") return run("zsh", "zsh -f -n " + f);
        if (ext == "py") return run("python3", "python3 -I -c 'import ast,sys; ast.parse(open(sys.argv[1], encoding=\"utf-8\").read(), sys.argv[1])' " + f + (is("ruff") ? " && ruff check --no-cache --isolated " + f : QString()));
        if (ext == "js" || ext == "mjs" || ext == "cjs") return run("node", "node --check " + f);
        if (ext == "qml") return run("qmllint", "qmllint " + f);
        if (ext == "go") return run("gofmt", "gofmt -e " + f + " >/dev/null");
        if (ext == "json") return run("python3", "python3 -I -m json.tool " + f + " >/dev/null");
        if (ext == "toml") return run("python3", "python3 -I -c 'import sys,tomllib; tomllib.load(open(sys.argv[1], \"rb\"))' " + f);
        return {{}, "no check for this kind of file; use bash" + QString(ext == "rs" ? ": cargo check" : "")};
    }
};

}  // namespace nox
