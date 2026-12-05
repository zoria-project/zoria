// nox_tools.hpp — NOX's tools, carried over from Hermeticus's tools.py: read, ls, grep, edit, write and bash, the rules
// that decide which of them wait for the user's approval, and the forgiving reading of what a small local model calls
// them with (near-miss names, numbers as strings). Each result says what it touched, for the panel's tree of files.
#pragma once
#include "nox_sandbox.hpp"

#include <QDirIterator>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QTimer>

#include <atomic>
#include <functional>

namespace nox {

struct ToolResult {
    QString text;
    bool ok = true;
    QString file;          // the path it touched (relative), for the tree of files
    QString op;            // read | ls | grep | edit | write
    int added = 0, removed = 0;
    ToolResult(QString t = {}, bool o = true, QString f = {}, QString w = {}, int a = 0, int r = 0)
        : text(std::move(t)), ok(o), file(std::move(f)), op(std::move(w)), added(a), removed(r) {}
};

// a glob relative to the workspace as a regular expression: ** any directories, * and ? within one name
inline QRegularExpression globRegex(const QString& glob) {
    QString rx;
    for (int i = 0; i < glob.size(); i++) {
        const QChar c = glob[i];
        if (c == '*' && i + 1 < glob.size() && glob[i + 1] == '*') {
            const bool slash = i + 2 < glob.size() && glob[i + 2] == '/';
            rx += slash ? "(?:.*/)?" : ".*";
            i += slash ? 2 : 1;
        } else if (c == '*') rx += "[^/]*";
        else if (c == '?') rx += "[^/]";
        else rx += QRegularExpression::escape(QString(c));
    }
    return QRegularExpression(QRegularExpression::anchoredPattern(rx));
}

inline QJsonObject fn(const char* name, const char* desc, const QJsonObject& props, const QStringList& required) {
    QJsonObject params{{"type", "object"}, {"properties", props}, {"required", QJsonArray::fromStringList(required)}};
    return QJsonObject{{"type", "function"}, {"function", QJsonObject{{"name", name}, {"description", desc}, {"parameters", params}}}};
}
inline QJsonArray schemas() {
    const QJsonObject S{{"type", "string"}}, I{{"type", "integer"}}, B{{"type", "boolean"}};
    const QJsonObject edits{{"type", "array"}, {"items", QJsonObject{{"type", "object"}, {"properties", QJsonObject{{"old", S}, {"new", S}}}}}};
    return QJsonArray{
        fn("read", "Read a text file with line numbers.", {{"path", S}, {"offset", I}, {"limit", I}}, {"path"}),
        fn("ls", "List a directory, or a glob like src/**/*.cpp.", {{"path", S}}, {}),
        fn("grep", "Regex search in files. Returns file:line:text.", {{"pattern", S}, {"path", S}, {"glob", S}}, {"pattern"}),
        fn("edit", "Replace exact text in a file (old must be unique). Several changes to one file: edits=[{old,new}] in one call.",
           {{"path", S}, {"old", S}, {"new", S}, {"all", B}, {"edits", edits}}, {"path"}),
        fn("write", "Create or overwrite a file. append=true adds to its end: write long files in parts.",
           {{"path", S}, {"content", S}, {"append", B}}, {"path", "content"}),
        fn("bash", "Run a shell command in the workspace.", {{"cmd", S}, {"timeout", I}}, {"cmd"}),
        fn("ask", "Ask the user a question.", {{"question", S}, {"options", QJsonObject{{"type", "array"}, {"items", S}}}}, {"question"}),
        fn("tasks", "Set the task list. One task per line: [ ] todo, [>] doing, [x] done, [-] dropped. "
                    "A task that needs others first ends with <- and their line numbers, e.g. '[ ] run the tests <- 2, 3'.",
           {{"items", S}}, {"items"}),
        fn("desktop", "Do something on the user's desktop: one of the actions listed in desktop.md (the user confirms it).",
           {{"action", S}}, {"action"}),
    };
}

// names small models use instead of ours (Hermeticus's ARG_ALIASES / TOOL_ALIASES)
inline QString toolAlias(const QString& n) {
    static const QHash<QString, QString> m{{"read_file", "read"}, {"cat", "read"}, {"view", "read"}, {"list", "ls"},
        {"list_dir", "ls"}, {"glob", "ls"}, {"search", "grep"}, {"write_file", "write"}, {"create", "write"},
        {"edit_file", "edit"}, {"replace", "edit"}, {"shell", "bash"}, {"run", "bash"}, {"todo", "tasks"},
        {"plan", "tasks"}, {"question", "ask"}};
    return m.value(n, n);
}
inline QJsonObject normalize(const QJsonObject& in) {
    static const QHash<QString, QString> a{{"file", "path"}, {"filepath", "path"}, {"file_path", "path"},
        {"filename", "path"}, {"dir", "path"}, {"directory", "path"}, {"command", "cmd"}, {"script", "cmd"},
        {"query", "pattern"}, {"regex", "pattern"}, {"old_string", "old"}, {"old_text", "old"}, {"search", "old"},
        {"new_string", "new"}, {"new_text", "new"}, {"replace", "new"}, {"text", "content"}, {"data", "content"},
        {"replace_all", "all"}, {"start", "offset"}, {"lines", "limit"}, {"choices", "options"}, {"tasks", "items"},
        {"todos", "items"}, {"changes", "edits"}, {"replacements", "edits"}};
    QJsonObject out;
    for (auto it = in.begin(); it != in.end(); ++it) {
        QString k = a.value(it.key(), it.key());
        QJsonValue v = it.value();
        if (k == "offset" || k == "limit" || k == "timeout") {
            bool ok = false;
            int n = v.isDouble() ? int(v.toDouble()) : v.toString().toDouble(&ok);
            if (!v.isDouble() && !ok) continue;
            if (k == "timeout" && n <= 0) continue;
            v = n;
        }
        if ((k == "all" || k == "append") && v.isString()) v = v.toString().toLower() == "true";
        if (k == "options" && v.isString()) {
            QJsonArray opts;
            for (const QString& o : v.toString().split(',', Qt::SkipEmptyParts)) opts.append(o.trimmed());
            v = opts;
        }
        if (k == "edits" && v.isString()) v = QJsonDocument::fromJson(v.toString().toUtf8()).array();
        if (k == "items" && v.isArray()) {
            QStringList lines;
            for (const auto& x : v.toArray()) lines << (x.isString() ? x.toString() : x.toObject().value("title").toString());
            v = lines.join('\n');
        }
        out.insert(k, v);
    }
    return out;
}

inline QString clip(const QString& t, int limit) {
    if (t.size() <= limit) return t;
    const int head = limit / 3, tail = limit - head;
    return t.left(head) + QString("\n…[%1 chars cut]…\n").arg(t.size() - limit) + t.right(tail);
}

// ------------------------------------------------------------------------------------------------- approvals
inline QStringList shellWords(const QString& seg, bool* ok) {
    QStringList w;
    QString cur;
    QChar q;
    bool any = false;
    for (QChar c : seg) {
        if (!q.isNull()) { if (c == q) q = QChar(); else cur += c; continue; }
        if (c == '\'' || c == '"') { q = c; any = true; continue; }
        if (c.isSpace()) { if (!cur.isEmpty() || any) w << cur; cur.clear(); any = false; continue; }
        cur += c;
    }
    *ok = q.isNull();
    if (!cur.isEmpty() || any) w << cur;
    return w;
}
inline bool safeWords(const QStringList& w) {
    static const QSet<QString> safe{"ls", "cat", "head", "tail", "wc", "pwd", "rg", "grep", "file", "stat", "tree", "du",
        "echo", "which", "uname", "diff", "sort", "uniq", "cut", "nl", "basename", "dirname", "realpath"};
    static const QSet<QString> safeGit{"status", "diff", "log", "show", "blame"};
    if (w.isEmpty()) return true;
    const QString cmd = w[0];
    if (cmd == "git") return w.size() > 1 && safeGit.contains(w[1]) &&
                             !w.mid(2).filter(QRegularExpression("^--(o|ou|out|outp|outpu|output|ext-diff)")).size();
    if (cmd == "find") {
        for (const QString& x : w) if (x.startsWith("-exec") || x.startsWith("-ok") || x == "-delete" || x.startsWith("-fprint") || x == "-fls") return false;
        return true;
    }
    if (!safe.contains(cmd)) return false;
    if (cmd == "sort") for (const QString& x : w) if (x.startsWith("-o") || x.startsWith("--o") || x.startsWith("--compress")) return false;
    if (cmd == "tree") for (const QString& x : w) if (x == "-o" || x.startsWith("--o") || x == "-R") return false;
    if (cmd == "file") for (const QString& x : w) if (x == "-C" || x.startsWith("--comp")) return false;
    if (cmd == "rg") for (const QString& x : w) if (x.startsWith("--pre")) return false;
    if (cmd == "uniq") { int plain = 0; for (const QString& x : w.mid(1)) if (!x.startsWith("-") || x == "-") plain++; if (plain > 1) return false; }
    return true;
}
// does this call wait for the user? (Hermeticus's needs_approval with approve=ask)
inline bool needsApproval(const QString& name, const QJsonObject& args, const QSet<QString>& allowed) {
    if (name == "read" || name == "ls" || name == "grep" || name == "ask" || name == "tasks") return false;
    if (name == "write" || name == "edit") return !allowed.contains("edit");
    if (name == "desktop") return true;                                     // every desktop action is the user's
    if (name != "bash") return true;
    QString cmd = args.value("cmd").toString().trimmed();
    cmd.replace("2>&1", "").replace("2>/dev/null", "");
    if (cmd.isEmpty()) return false;
    if (cmd.contains(QRegularExpression(R"([<>`]|\$\(|(?<!&)&(?!&)|\n)"))) return true;
    const QStringList segs = cmd.split(QRegularExpression(R"(\|\||&&|;|\|)"));
    bool allSafe = true;
    QStringList first;
    for (int i = 0; i < segs.size(); i++) {
        bool ok = true;
        QStringList w = shellWords(segs[i], &ok);
        if (!ok) return true;
        if (i == 0) first = w;
        if (!safeWords(w)) allSafe = false;
    }
    if (allSafe) return false;
    if (segs.size() > 1 || first.isEmpty()) return true;
    return !allowed.contains("bash:" + first[0]);
}
inline QString approvalKey(const QString& name, const QJsonObject& args) {
    if (name == "bash") return "bash:" + args.value("cmd").toString().trimmed().section(' ', 0, 0);
    return name == "desktop" ? "desktop:" + args.value("action").toString() : "edit";
}

// ------------------------------------------------------------------------------------------------- the tools
class Tools {
public:
    Sandbox& sb;
    int maxChars = 12000, bashTimeout = 120;
    std::atomic<bool>* cancel = nullptr;
    explicit Tools(Sandbox& s) : sb(s) {}

    ToolResult run(const QString& name, const QJsonObject& a) {
        try {
            if (name == "read") return read(a.value("path").toString(), a.value("offset").toInt(1), a.value("limit").toInt(200));
            if (name == "ls") return ls(a.value("path").toString("."));
            if (name == "grep") return grep(a.value("pattern").toString(), a.value("path").toString("."), a.value("glob").toString());
            if (name == "write") return write(a.value("path").toString(), a.value("content").toString(), a.value("append").toBool());
            if (name == "edit") return edit(a);
            if (name == "bash") return bash(a.value("cmd").toString(), a.value("timeout").toInt(bashTimeout));
            return {"error: unknown tool " + name + ". Tools: read, ls, grep, edit, write, bash, ask, tasks, desktop.", false};
        } catch (const std::exception& e) {
            return {QString("error: ") + e.what(), false};
        }
    }

    ToolResult read(const QString& path, int offset, int limit) {
        const QString p = sb.path(path);
        if (QFileInfo(p).isDir()) return ls(path);
        QFile f(p);
        if (!f.open(QIODevice::ReadOnly)) throw SandboxError(("cannot read " + path).toStdString());
        const QByteArray data = f.readAll();
        if (data.left(4096).contains('\0')) return {QString("%1: binary file, %2 bytes").arg(sb.rel(p)).arg(data.size()), true, sb.rel(p), "read"};
        const QStringList lines = QString::fromUtf8(data).split('\n');
        const int total = lines.size() - (data.endsWith('\n') ? 1 : 0);
        offset = std::max(1, offset);
        limit = std::max(1, limit);
        QStringList out;
        for (int i = offset; i < offset + limit && i <= total; i++) {
            QString l = lines[i - 1];
            if (l.size() > 400) l = l.left(400) + "…";
            out << QString::number(i) + "\t" + l;
        }
        const int end = offset + out.size() - 1;
        QString body = out.join('\n');
        if (end < total) body += QString("\n[lines %1-%2 of %3; read again with offset=%4 for more]").arg(offset).arg(end).arg(total).arg(end + 1);
        ToolResult r{body.isEmpty() ? "(empty file)" : body, true, sb.rel(p), "read"};
        return r;
    }

    ToolResult ls(const QString& path) {
        static const QSet<QString> skip{".git", "node_modules", "__pycache__", ".venv", "venv", "target", "build", "dist", ".cache"};
        if (path.contains(QRegularExpression("[*?\\[]"))) {
            if (path.startsWith('/') || path.startsWith('~') || path.split('/').contains("..")) throw SandboxError("glob must be relative to the workspace");
            const QRegularExpression rx = globRegex(path);
            QStringList items;
            QDirIterator it(sb.root(), QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden, QDirIterator::Subdirectories);
            int seen = 0;
            while (it.hasNext() && seen < 20000) {
                const QString f = it.next();
                seen++;
                const QString rel = sb.rel(f);
                bool skipped = false;
                for (const QString& part : rel.split('/')) if (skip.contains(part)) { skipped = true; break; }
                if (!skipped && rx.match(rel).hasMatch()) items << rel + (QFileInfo(f).isDir() ? "/" : "");
            }
            items.sort();
            QString out = items.mid(0, 200).join('\n');
            if (items.size() > 200) out += QString("\n[+%1 more]").arg(items.size() - 200);
            return {out.isEmpty() ? "(no matches)" : out, true, ".", "ls"};
        }
        const QString p = sb.path(path);
        QDir d(p);
        const QFileInfoList entries = d.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden, QDir::DirsFirst | QDir::Name);
        QStringList out;
        for (const QFileInfo& e : entries.mid(0, 200)) {
            if (e.isSymLink()) {
                const QString t = e.canonicalFilePath();
                if (!(t == sb.root() || t.startsWith(sb.root() + "/"))) { out << e.fileName() + " -> (outside workspace, inaccessible)"; continue; }
            }
            out << (e.isDir() ? e.fileName() + "/" : e.fileName() + "  " + QString::number(e.size()));
        }
        QString text = out.join('\n');
        if (entries.size() > 200) text += QString("\n[+%1 more]").arg(entries.size() - 200);
        return {text.isEmpty() ? "(empty)" : text, true, sb.rel(p), "ls"};
    }

    ToolResult grep(const QString& pattern, const QString& path, const QString& glob) {
        const QString p = sb.path(path);
        QString out;
        const QString rg = QStandardPaths::findExecutable("rg");
        if (!rg.isEmpty()) {
            QStringList args{"-n", "--no-heading", "--color=never", "-M", "200", "--max-count", "30"};
            if (!glob.isEmpty()) args << "-g" << glob;
            args << "-e" << pattern << p;
            QProcess pr;
            pr.setWorkingDirectory(sb.root());
            pr.setProcessChannelMode(QProcess::MergedChannels);
            pr.start(rg, args);
            pr.waitForFinished(30000);
            QStringList lines = QString::fromUtf8(pr.readAll()).replace(sb.root() + "/", "").split('\n', Qt::SkipEmptyParts);
            out = lines.mid(0, 150).join('\n');
            if (lines.size() > 150) out += QString("\n[+%1 more matches; narrow the pattern or path]").arg(lines.size() - 150);
        } else {
            QRegularExpression rx(pattern);
            if (!rx.isValid()) return {"error: bad regex: " + rx.errorString(), false};
            QStringList hits;
            QDirIterator it(p, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext() && hits.size() < 150) {
                const QString f = it.next();
                if (f.contains("/.git/")) continue;
                QFile file(f);
                if (!file.open(QIODevice::ReadOnly)) continue;
                int n = 0;
                for (const QString& l : QString::fromUtf8(file.readAll()).split('\n'))
                    if (++n && rx.match(l).hasMatch()) hits << QString("%1:%2:%3").arg(sb.rel(f)).arg(n).arg(l.left(200));
            }
            out = hits.join('\n');
        }
        return {out.isEmpty() ? "(no matches)" : out, true, sb.rel(p), "grep"};
    }

    ToolResult write(const QString& path, const QString& content, bool append) {
        const QString p = sb.writable(path);
        QDir().mkpath(QFileInfo(p).absolutePath());
        QFile f(p);
        const bool existed = f.exists();
        QString before;
        if (existed && f.open(QIODevice::ReadOnly)) { before = QString::fromUtf8(f.readAll()); f.close(); }
        const QString after = append ? before + content : content;
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) throw SandboxError(("cannot write " + path).toStdString());
        f.write(after.toUtf8());
        const int n = content.count('\n') + 1;
        ToolResult r;
        r.text = append && existed ? QString("appended %1 lines to %2").arg(n).arg(sb.rel(p))
                                   : QString("%1 %2 (%3 lines)").arg(existed ? "overwrote" : "created", sb.rel(p)).arg(n);
        r.file = sb.rel(p), r.op = "write", r.added = n, r.removed = append ? 0 : (existed ? before.count('\n') + 1 : 0);
        return r;
    }

    ToolResult edit(const QJsonObject& a) {
        struct Change { QString o, n; bool all; };
        QList<Change> changes;
        if (a.contains("old") || a.contains("new")) changes << Change{a.value("old").toString(), a.value("new").toString(), a.value("all").toBool()};
        for (const auto& e : a.value("edits").toArray()) {
            const QJsonObject o = e.toObject();
            changes << Change{o.value("old").toString(), o.value("new").toString(), o.value("all").toBool()};
        }
        if (changes.isEmpty()) return {"error: give old and new, or edits=[{old, new}, ...]", false};
        for (const auto& c : changes) if (c.o.isEmpty()) return {"error: old text is empty: copy the exact text to replace", false};
        const QString p = sb.writable(a.value("path").toString());
        QFile f(p);
        if (!f.open(QIODevice::ReadOnly)) return {"error: cannot read " + a.value("path").toString(), false};
        const QString text = QString::fromUtf8(f.readAll());
        f.close();
        QString after = text;
        int count = 0, added = 0, removed = 0;
        for (int i = 0; i < changes.size(); i++) {
            const auto& c = changes[i];
            const QString where = changes.size() > 1 ? QString("edit %1 of %2: ").arg(i + 1).arg(changes.size()) : QString();
            const int n = after.count(c.o);
            if (n == 0) {
                const QString first = c.o.trimmed().section('\n', 0, 0).trimmed();
                QString near;
                for (const QString& l : after.split('\n'))
                    if (!first.isEmpty() && l.trimmed().contains(first.left(std::max(8, int(first.size() * 0.6))))) { near = l.trimmed(); break; }
                return {"error: " + where + "old text not found." + (near.isEmpty() ? QString(" Read the file and copy the text exactly.")
                        : " Closest line: '" + near + "'. Read the file and copy text exactly.") + (changes.size() > 1 ? " Nothing was changed." : ""), false};
            }
            if (n > 1 && !c.all)
                return {QString("error: %1old text occurs %2 times; include more surrounding lines or set all=true").arg(where).arg(n), false};
            const int times = c.all ? n : 1;
            for (int k = 0; k < times; k++) after.replace(after.indexOf(c.o), c.o.size(), c.n);
            count += times;
            added += times * (c.n.count('\n') + 1), removed += times * (c.o.count('\n') + 1);
        }
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return {"error: cannot write " + a.value("path").toString(), false};
        f.write(after.toUtf8());
        ToolResult r{QString("edited %1 (%2 replacement%3)").arg(sb.rel(p)).arg(count).arg(count == 1 ? "" : "s"), true, sb.rel(p), "edit", added, removed};
        return r;
    }

    ToolResult bash(const QString& cmd, int timeout) {
        if (const QString why = sb.problem(); !why.isEmpty()) return {"error: the shell is disabled: " + why, false};
        QProcess pr;
        pr.setProcessChannelMode(QProcess::MergedChannels);
        pr.setWorkingDirectory(sb.root());
        pr.setStandardInputFile(QProcess::nullDevice());
        pr.start(Sandbox::bwrap(), sb.argv(cmd));
        QByteArray out;
        QEventLoop loop;
        QTimer tick;
        QElapsedTimer clock;
        clock.start();
        bool killed = false;
        QObject::connect(&pr, &QProcess::readyRead, [&] { if (out.size() < 2'000'000) out += pr.readAll(); else pr.readAll(); });
        QObject::connect(&pr, &QProcess::finished, &loop, &QEventLoop::quit);
        QObject::connect(&tick, &QTimer::timeout, [&] {
            if ((cancel && *cancel) || clock.elapsed() > timeout * 1000LL) { killed = !(cancel && *cancel); pr.kill(); }
        });
        tick.start(100);
        if (pr.state() != QProcess::NotRunning) loop.exec();
        out += pr.readAll();
        QString text = QString::fromUtf8(out).trimmed();
        if (killed) text += QString("\n[killed: timeout after %1s]").arg(timeout);
        if (cancel && *cancel) text += "\n[stopped by the user]";
        text = clip(text, maxChars);
        return {text.isEmpty() ? QString("[exit %1, no output]").arg(pr.exitCode()) : text + QString("\n[exit %1]").arg(pr.exitCode()),
                pr.exitCode() == 0};
    }
};

}  // namespace nox
