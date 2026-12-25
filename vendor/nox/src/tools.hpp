// tools.hpp — NOX's tools, carried over from Hermeticus's tools.py: read, ls, grep, edit, write and bash, the rules
// that decide which of them wait for the user's approval, and the forgiving reading of what a small local model calls
// them with (near-miss names, numbers as strings). Each result says what it touched, for the panel's tree of files.
#pragma once
#include "sandbox.hpp"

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
#include <algorithm>
#include <fcntl.h>
#include <functional>
#include <unistd.h>

namespace nox {

struct ToolResult {
    QString text;
    bool ok = true;
    QString file;          // the path it touched (relative), for the tree of files
    QString op;            // read | ls | grep | edit | write
    int added = 0, removed = 0;
    QString was;           // before an edit or a write: the text it had, for the view of its changes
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
        fn("zoria", "Read or control the live ZORIAFS desktop filesystem (/zoria). "
                    "op='read'|'ls' inspects safe paths (win/index, panels/index, tasks/index, media/now, sonar/hosts, strata/today, events) without approval. "
                    "op='write'|'touch'|'rm' acts on desktop controls (workspace, preset, media/ctl, panels/<key>/ctl, win/<id>/ctl, tasks/new, tasks/<file>, pins/<app>, strata/note, plumb) after user confirmation.",
           {{"path", S}, {"op", S}, {"value", S}}, {"path"}),
    };
}

// names small models use instead of ours (Hermeticus's ARG_ALIASES / TOOL_ALIASES)
inline QString toolAlias(const QString& n) {
    static const QHash<QString, QString> m{{"read_file", "read"}, {"cat", "read"}, {"view", "read"}, {"list", "ls"},
        {"list_dir", "ls"}, {"glob", "ls"}, {"search", "grep"}, {"write_file", "write"}, {"create", "write"},
        {"edit_file", "edit"}, {"replace", "edit"}, {"shell", "bash"}, {"run", "bash"}, {"todo", "tasks"},
        {"plan", "tasks"}, {"question", "ask"}, {"zoriafs", "zoria"},
        {"create_theme", "new_theme"}, {"make_theme", "new_theme"}, {"new_palette", "new_theme"}, {"palette", "new_theme"}, {"set_theme", "theme"},
        {"set_preset", "preset"}, {"launch", "open_app"}, {"launch_app", "open_app"}, {"remind", "remember"}};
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
inline QString cleanZoriaRel(QString p) {
    p = p.trimmed();
    if (p == "/zoria") return QString();
    if (p.startsWith("/zoria/")) p = p.mid(7);
    while (p.startsWith('/')) p.remove(0, 1);
    while (p.endsWith('/')) p.chop(1);
    return p;
}
inline QString zoriaOp(const QJsonObject& args) {
    QString op = args.value("op").toString().trimmed().toLower();
    const bool hasVal = args.contains("value") || args.contains("content");
    if (op.isEmpty()) op = hasVal ? "write" : "read";
    if (op == "cat" || op == "get") op = "read";
    else if (op == "list") op = "ls";
    else if (op == "set") op = "write";
    else if (op == "pin" || op == "add") op = "touch";
    else if (op == "unpin" || op == "remove" || op == "delete" || op == "done" || op == "tick") op = "rm";
    return op;
}
inline bool zoriaMutates(const QJsonObject& args) {
    const QString op = zoriaOp(args);
    return op != "read" && op != "ls";
}
inline bool validZoriaSeg(const QString& s) {
    return !s.isEmpty() && s != "." && s != ".." && !s.contains('/') && !s.contains('\0');
}
// Validates safe ZORIAFS control mutations; returns an empty string when permitted or an error explaining why not.
inline QString validateZoriaControl(const QJsonObject& args) {
    const QString op = zoriaOp(args);
    const QString rel = cleanZoriaRel(args.value("path").toString());
    const QString val = (args.contains("value") ? args.value("value").toString() : args.value("content").toString()).trimmed();
    if (rel.isEmpty() || rel.split('/').contains("..")) return "invalid ZORIAFS control path";
    const QStringList parts = rel.split('/');
    if (op == "touch") {
        if (parts.size() == 2 && parts[0] == "pins" && validZoriaSeg(parts[1]) && parts[1] != "index" && parts[1] != "ctl")
            return QString();
        return "touch is only supported on pins/<app-id>";
    }
    if (op == "rm") {
        if (parts.size() == 2 && parts[0] == "pins" && validZoriaSeg(parts[1]) && parts[1] != "index" && parts[1] != "ctl")
            return QString();
        if (parts.size() == 2 && parts[0] == "tasks" && validZoriaSeg(parts[1]) && parts[1] != "index" && parts[1] != "new")
            return QString();
        if (parts.size() == 2 && parts[0] == "timers" && validZoriaSeg(parts[1]) && parts[1] != "index" && parts[1] != "new" && parts[1] != "ctl" && parts[1] != "stopwatch")
            return QString();
        if (parts.size() == 2 && parts[0] == "downloads" && validZoriaSeg(parts[1]) && parts[1] != "index" && parts[1] != "new" && parts[1] != "ctl")
            return QString();
        return "rm is only supported on pins/<app-id>, tasks/<task-file>, timers/<id> or downloads/<id>";
    }
    if (op != "write") return "unknown zoria op '" + op + "' (expected read, ls, write, touch or rm)";
    if (val.isEmpty()) return "zoria write requires a non-empty value";
    if (rel == "workspace") {
        bool ok = false;
        const int n = val.toInt(&ok);
        return (ok && n >= 1 && n <= 999) ? QString() : "workspace must be an integer 1..999";
    }
    if (rel == "preset" || rel == "tasks/new" || rel == "timers/new" || rel == "timers/ctl" ||
        rel == "downloads/new" || rel == "downloads/ctl" || rel == "audio/volume" || rel == "audio/mute" || rel == "audio/ctl" ||
        rel == "strata/note" || rel == "styx/send" || rel == "plumb" || rel == "alerts/ctl" || rel == "sonar/ctl" || rel == "pins/ctl")
        return QString();
    if (rel == "media/ctl") {
        static const QSet<QString> verbs{"play", "pause", "toggle", "next", "prev", "previous"};
        return verbs.contains(val.toLower()) ? QString() : "media/ctl expects play, pause, toggle, next or prev";
    }
    if (parts.size() == 3 && parts[0] == "panels" && validZoriaSeg(parts[1]) && parts[2] == "ctl") {
        static const QSet<QString> verbs{"open", "close", "toggle"};
        return verbs.contains(val.toLower()) ? QString() : "panels/<key>/ctl expects open, close or toggle";
    }
    if (parts.size() == 3 && parts[0] == "win" && validZoriaSeg(parts[1]) && parts[2] == "ctl") {
        static const QSet<QString> verbs{"focus", "minimize", "maximize", "close"};
        return verbs.contains(val.toLower()) ? QString() : "win/<id>/ctl expects focus, minimize, maximize or close";
    }
    return "path '/zoria/" + rel + "' is not an agent-allowed ZORIAFS control";
}

// does this call wait for the user? (Hermeticus's needs_approval with approve=ask)
inline bool needsApproval(const QString& name, const QJsonObject& args, const QSet<QString>& allowed) {
    if (name == "read" || name == "ls" || name == "grep" || name == "ask" || name == "tasks") return false;
    if (name == "zoria") return zoriaMutates(args) && !allowed.contains("zoria:" + zoriaOp(args) + ":" + cleanZoriaRel(args.value("path").toString()));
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
    if (name == "zoria") return "zoria:" + zoriaOp(args) + ":" + cleanZoriaRel(args.value("path").toString());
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
            if (name == "zoria") return zoria(a);
            return {"error: unknown tool " + name + ". Tools: read, ls, grep, edit, write, bash, ask, tasks, desktop"
                    + (sb.hasZoriafs() ? ", zoria." : "."), false};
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
        const bool zoriaRoot = sb.hasZoriafs() && p == sb.zoriafs();
        QDir d(p);
        const QFileInfoList entries = d.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden, QDir::DirsFirst | QDir::Name);
        QStringList out;
        for (const QFileInfo& e : entries.mid(0, 200)) {
            if (zoriaRoot && !Sandbox::zoriaSafeEntries().contains(e.fileName())) continue;
            if (e.isSymLink()) {
                const QString t = e.canonicalFilePath();
                if (t.isEmpty() || !sb.within(t, false)) { out << e.fileName() + " -> (outside workspace, inaccessible)"; continue; }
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
        QStringList targets{p};
        if (sb.hasZoriafs() && p == sb.zoriafs()) {
            targets.clear();
            for (const QString& entry : Sandbox::zoriaSafeEntries())
                if (QFileInfo::exists(p + "/" + entry)) targets << (p + "/" + entry);
            if (targets.isEmpty()) return {"(no matches)", true, "/zoria", "grep"};
        }
        if (!rg.isEmpty()) {
            QStringList args{"-n", "--no-heading", "--color=never", "-M", "200", "--max-count", "30"};
            if (!glob.isEmpty()) args << "-g" << glob;
            args << "-e" << pattern << targets;
            QProcess pr;
            pr.setWorkingDirectory(sb.root());
            pr.setProcessChannelMode(QProcess::MergedChannels);
            pr.start(rg, args);
            pr.waitForFinished(30000);
            QString raw = QString::fromUtf8(pr.readAll()).replace(sb.root() + "/", "");
            if (sb.hasZoriafs()) raw.replace(sb.zoriafs() + "/", "/zoria/");
            QStringList lines = raw.split('\n', Qt::SkipEmptyParts);
            out = lines.mid(0, 150).join('\n');
            if (lines.size() > 150) out += QString("\n[+%1 more matches; narrow the pattern or path]").arg(lines.size() - 150);
        } else {
            QRegularExpression rx(pattern);
            if (!rx.isValid()) return {"error: bad regex: " + rx.errorString(), false};
            QStringList hits;
            for (const QString& tgt : targets) {
                if (QFileInfo(tgt).isFile()) {
                    QFile file(tgt);
                    if (file.open(QIODevice::ReadOnly)) {
                        int n = 0;
                        for (const QString& l : QString::fromUtf8(file.readAll()).split('\n'))
                            if (++n && rx.match(l).hasMatch() && hits.size() < 150)
                                hits << QString("%1:%2:%3").arg(sb.rel(tgt)).arg(n).arg(l.left(200));
                    }
                    continue;
                }
                QDirIterator it(tgt, QDir::Files, QDirIterator::Subdirectories);
                while (it.hasNext() && hits.size() < 150) {
                    const QString f = it.next();
                    if (f.contains("/.git/") || (sb.inZoriaMount(f) && !sb.zoriaAllowsRead(f))) continue;
                    QFile file(f);
                    if (!file.open(QIODevice::ReadOnly)) continue;
                    int n = 0;
                    for (const QString& l : QString::fromUtf8(file.readAll()).split('\n'))
                        if (++n && rx.match(l).hasMatch()) hits << QString("%1:%2:%3").arg(sb.rel(f)).arg(n).arg(l.left(200));
                }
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
        r.file = sb.rel(p), r.op = "write", r.added = n, r.removed = append ? 0 : (existed ? before.count('\n') + 1 : 0), r.was = before;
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
        r.was = text;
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

    ToolResult zoria(const QJsonObject& a) {
        if (!sb.hasZoriafs()) return {"error: ZORIAFS is not mounted or is disabled", false};
        const QString op = zoriaOp(a);
        const QString rel = cleanZoriaRel(a.value("path").toString());
        const QString virt = rel.isEmpty() ? QString("/zoria") : ("/zoria/" + rel);
        if (op == "ls") return ls(virt);
        if (op == "read") return read(virt, a.value("offset").toInt(1), a.value("limit").toInt(200));
        if (const QString why = validateZoriaControl(a); !why.isEmpty())
            return {"error: " + why, false};
        const QString target = sb.zoriafs() + "/" + rel;
        const QString canonParent = Sandbox::canonical(QFileInfo(target).absolutePath());
        if (canonParent.isEmpty() || !sb.inZoriaMount(canonParent))
            return {"error: target parent resolves outside ZORIAFS", false};
        const QString fullTarget = canonParent + "/" + QFileInfo(target).fileName();
        if (op == "touch") {
            const int fd = ::open(fullTarget.toUtf8().constData(), O_WRONLY | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0644);
            if (fd < 0) return {QString("error: cannot touch %1: %2").arg(virt, QString::fromLocal8Bit(strerror(errno))), false};
            ::close(fd);
            return {"pinned " + virt, true, virt, "write"};
        }
        if (op == "rm") {
            if (QFileInfo(fullTarget).isSymLink() || ::unlink(fullTarget.toUtf8().constData()) != 0)
                return {QString("error: cannot remove %1: %2").arg(virt, QString::fromLocal8Bit(strerror(errno))), false};
            return {"removed " + virt, true, virt, "edit"};
        }
        const QString val = (a.contains("value") ? a.value("value").toString() : a.value("content").toString()).trimmed();
        const QByteArray payload = (val + "\n").toUtf8();
        const int fd = ::open(fullTarget.toUtf8().constData(), O_WRONLY | O_TRUNC | O_NOFOLLOW | O_CLOEXEC);
        if (fd < 0) return {QString("error: cannot write %1: %2").arg(virt, QString::fromLocal8Bit(strerror(errno))), false};
        const ssize_t wrote = ::write(fd, payload.constData(), size_t(payload.size()));
        const int err = errno;
        ::close(fd);
        if (wrote != payload.size())
            return {QString("error: write to %1 failed: %2").arg(virt, wrote < 0 ? QString::fromLocal8Bit(strerror(err)) : QString("short write")), false};
        return {QString("wrote '%1' to %2").arg(val, virt), true, virt, "edit"};
    }
};

}  // namespace nox
