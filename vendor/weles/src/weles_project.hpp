// SPDX-License-Identifier: MPL-2.0
// weles_project.hpp — how a project wants its files written: the .editorconfig files (editorconfig.org) above a file.
#pragma once
#include <QtCore>
#include <optional>

namespace weles {

// The pattern in a section's name as an anchored regular expression. Each {1..9} in it is a captured number, and `ranges`
// says between which two it must be. A brace without its pair, or around a single name, stands for itself.
inline QString globPattern(const QString &glob, QList<QPair<int, int>> &ranges) {
    static const QRegularExpression range("^([+-]?\\d+)\\.\\.([+-]?\\d+)$");
    // which braces are a pair, and what each pair is: 'a' names to choose from, 'r' a range, 'l' itself
    QHash<int, QChar> kind;
    QHash<int, int> ends;
    QSet<int> commas;
    QList<QPair<int, QList<int>>> open;
    int slashes = 0;
    const auto classEnd = [&](int i) {   // the ] of the [ at i, or -1
        for (int j = i + 1; j < glob.size(); ++j) {
            if (glob[j] == '\\') ++j;
            else if (glob[j] == '/') return -1;
            else if (glob[j] == ']') return j > i + 1 ? j : -1;
        }
        return -1;
    };
    for (int i = 0; i < glob.size(); ++i) {
        const auto ch = glob[i];
        if (ch == '\\') ++i;
        else if (ch == '[' && classEnd(i) > 0) i = classEnd(i);
        else if (ch == '/') ++slashes;
        else if (ch == '{') open.append(QPair<int, QList<int>>(i, {}));
        else if (ch == ',' && !open.isEmpty()) open.last().second << i;
        else if (ch == '}' && !open.isEmpty()) {
            const auto [from, parts] = open.takeLast();
            const auto m = range.match(glob.mid(from + 1, i - from - 1));
            const bool number = m.hasMatch() && m.captured(1).toInt() < m.captured(2).toInt();
            kind[from] = kind[i] = !parts.isEmpty() ? 'a' : number ? 'r' : 'l';
            ends[from] = i;
            for (int c : parts) commas << c;
        }
    }
    // the limit keeps a pattern full of stars from holding the window up
    QString out = "(*LIMIT_MATCH=100000)\\A";
    int i = 0;
    if (!slashes) out += "(?:.*/)?";
    else if (glob.startsWith("/**/")) { out += "(?:.*/)?"; i = 4; }
    else if (glob.startsWith('/')) i = 1;
    for (; i < glob.size(); ++i) {
        const auto ch = glob[i];
        const auto rest = QStringView(glob).mid(i);
        if (ch == '\\' && i + 1 < glob.size()) out += QRegularExpression::escape(QString(glob[++i]));
        else if (rest.startsWith(QLatin1String("/**/"))) { out += "(?:/|/.*/)"; i += 3; }
        else if (rest.startsWith(QLatin1String("**"))) { out += ".*"; ++i; }
        else if (ch == '*') out += "[^/]*";
        else if (ch == '?') out += "[^/]";
        else if (ch == '[' && classEnd(i) > 0) {
            const int end = classEnd(i);
            const bool no = glob[i + 1] == '!' && end > i + 2;
            out += no ? "[^" : "[";
            for (int j = i + (no ? 2 : 1); j < end; ++j) {
                if (glob[j] == '\\' && j + 1 < end) ++j;
                out += glob[j] == '-' ? QString("-") : QRegularExpression::escape(QString(glob[j]));
            }
            out += ']';
            i = end;
        } else if (ch == '{' && kind.value(i) == 'a') out += "(?:";
        else if (ch == '}' && kind.value(i) == 'a') out += ')';
        else if (ch == ',' && commas.contains(i)) out += '|';
        else if (ch == '{' && kind.value(i) == 'r') {
            const auto m = range.match(glob.mid(i + 1, ends[i] - i - 1));
            ranges.append({m.captured(1).toInt(), m.captured(2).toInt()});
            out += "([+-]?(?:0|[1-9][0-9]*))";
            i = ends[i];
        } else
            out += QRegularExpression::escape(QString(ch));
    }
    return out + "\\z";
}

inline bool globMatches(const QString &glob, const QString &path) {   // `path` from the folder of the .editorconfig, no / first
    QList<QPair<int, int>> ranges;
    const QRegularExpression re(globPattern(glob, ranges), QRegularExpression::DotMatchesEverythingOption);
    const auto m = re.match(path);
    if (!m.hasMatch()) return false;
    for (int i = 0; i < ranges.size(); ++i) {
        if (m.capturedStart(i + 1) < 0) continue;   // in a choice that was not taken
        bool ok = false;
        const int n = m.captured(i + 1).toInt(&ok);
        if (!ok || n < ranges[i].first || n > ranges[i].second) return false;
    }
    return true;
}

// What one .editorconfig says about a file, laid over `props`; true when it is the topmost one
inline bool readEditorConfig(const QByteArray &bytes, const QString &path, QMap<QString, QString> &props) {
    static const QRegularExpression comment("\\s[;#].*$");
    auto text = QString::fromUtf8(bytes);
    if (text.startsWith(QChar(0xfeff))) text.remove(0, 1);
    bool top = false, preamble = true, here = false;
    for (const auto &raw : text.split('\n')) {
        auto line = raw.trimmed();
        if (line.isEmpty() || line[0] == '#' || line[0] == ';') continue;
        if (line[0] == '[') {
            // a name that cannot be read still ends the section before it
            if (!line.endsWith(']')) line = line.remove(comment).trimmed();
            preamble = false;
            here = line.size() > 2 && line.endsWith(']') && globMatches(line.mid(1, line.size() - 2), path);
            continue;
        }
        const int eq = int(line.indexOf('='));
        if (eq < 1) continue;
        const auto key = line.left(eq).trimmed().toLower();
        const auto value = (" " + line.mid(eq + 1)).remove(comment).trimmed();
        if (preamble) {
            if (key == "root") top = value.compare("true", Qt::CaseInsensitive) == 0;
        } else if (here)
            props[key] = value;
    }
    return top;
}

// What Weles does with it. Nothing set: the file is as it would be without a project.
struct Project {
    std::optional<bool> tabs, crlf, bom, trim, newline;
    int indent = 0, tab = 0;        // columns; 0: not said
    std::optional<int> longest;     // 0: no limit
    QString charset;                // one that Weles cannot write
    QStringList files;              // the .editorconfig files that said it, the nearest first
    bool operator==(const Project &o) const {
        return tabs == o.tabs && crlf == o.crlf && bom == o.bom && trim == o.trim && newline == o.newline && indent == o.indent &&
               tab == o.tab && longest == o.longest && charset == o.charset && files == o.files;
    }
    bool operator!=(const Project &o) const { return !(*this == o); }
    bool indents() const { return tabs || indent || tab; }
};

inline Project projectFrom(const QMap<QString, QString> &props) {
    Project p;
    const auto value = [&](const char *key) {
        const auto v = props.value(key).toLower();
        return v == "unset" ? QString() : v;
    };
    const auto yes = [&](const char *key, const char *on, const char *off) -> std::optional<bool> {
        const auto v = value(key);
        return v == on ? std::optional<bool>(true) : v == off ? std::optional<bool>(false) : std::nullopt;
    };
    const auto columns = [&](const char *key) {
        const int n = value(key).toInt();
        return n >= 1 && n <= 32 ? n : 0;
    };
    p.tabs = yes("indent_style", "tab", "space");
    p.tab = columns("tab_width");
    p.indent = value("indent_size") == "tab" ? p.tab : columns("indent_size");
    if (!p.tab) p.tab = p.indent;
    p.crlf = yes("end_of_line", "crlf", "lf");
    p.trim = yes("trim_trailing_whitespace", "true", "false");
    p.newline = yes("insert_final_newline", "true", "false");
    p.bom = yes("charset", "utf-8-bom", "utf-8");
    if (const auto c = value("charset"); c == "latin1" || c.startsWith("utf-16")) p.charset = c;
    if (const auto n = value("max_line_length"); n == "off") p.longest = 0;
    else if (n.toInt() > 0) p.longest = n.toInt();
    return p;
}

inline Project projectOf(const QString &path) {
    if (path.isEmpty()) return {};
    QList<QPair<QString, QByteArray>> found;   // the nearest first
    for (QDir dir = QFileInfo(path).absoluteDir();;) {
        const auto name = dir.absoluteFilePath(".editorconfig");
        if (QFile f(name); QFileInfo(name).isFile() && f.size() <= 1024 * 1024 && f.open(QIODevice::ReadOnly)) {
            found.append({name, f.readAll()});
            QMap<QString, QString> none;
            if (readEditorConfig(found.last().second, "", none)) break;
        }
        const auto here = dir.absolutePath();
        const auto up = here.left(qMax(1, int(here.lastIndexOf('/'))));   // the folder may not exist yet
        if (up == here) break;
        dir.setPath(up);
    }
    QMap<QString, QString> props;
    QStringList files;
    const auto whole = QFileInfo(path).absoluteFilePath();
    for (auto it = found.crbegin(); it != found.crend(); ++it) {
        const auto before = props;
        readEditorConfig(it->second, QFileInfo(it->first).absoluteDir().relativeFilePath(whole), props);
        if (props != before) files.prepend(it->first);
    }
    auto p = projectFrom(props);
    if (p != Project{}) p.files = files;
    return p;
}

} // namespace weles
