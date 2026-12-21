// SPDX-License-Identifier: MPL-2.0
// weles_code.hpp — a source file with its strings and comments blanked out, so that a rule about code can be a short
// pattern and never trips over text. Every column stays where it was.
#pragma once
#include <QChar>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QString>
#include <QStringList>

namespace weles {

constexpr QChar filler(0xE000);   // stands for each character inside a string; not a letter, a space or a sign

struct Code {
    QStringList raw, text;        // the lines as they are, and with strings filled and comments turned to spaces
    QList<int> comment;           // the column where the line's comment begins, -1 for none
    QList<bool> inside;           // the line begins inside a string or a here-document
    int end(int line) const {     // the column after the last character of code
        const auto &t = text[line];
        int n = int(t.size());
        while (n > 0 && t[n - 1].isSpace()) --n;
        return n;
    }
    bool blank(int line) const { return end(line) == 0; }
    int before(int line) const {  // the line of code above this one, -1 when there is none
        for (--line; line >= 0 && blank(line);) --line;
        return line;
    }
    int after(int line) const {
        for (++line; line < text.size() && blank(line);) ++line;
        return line < text.size() ? line : -1;
    }
    static int lead(const QString &s) {
        int n = 0;
        while (n < s.size() && (s[n] == ' ' || s[n] == '\t')) ++n;
        return n;
    }
};

inline Code readCode(const QString &lang, const QStringList &lines) {
    Code out;
    out.raw = lines;
    const bool python = lang == "python", shell = lang == "shellscript", js = lang.startsWith("javascript") || lang.startsWith("typescript");
    const bool go = lang == "go", rust = lang == "rust", hash = python || shell || lang == "ruby" || lang == "perl";
    enum { Plain, Block, Text, Here };
    int state = Plain;
    QString close;            // what ends the string
    bool spans = false;       // it may run over the end of the line
    QString here;             // the word that ends a here-document
    bool hereTabs = false;
    struct Nest { int parens; };
    QList<Nest> nest;         // "$( … )" inside a shell string is code again
    static const QRegularExpression character(R"(\G'(\\[^']+|\\'|[^\\'])')"), hereDoc(R"((?<!<)<<(-?)\s*\\?(['"]?)(\w+)\2)");
    for (const auto &line : lines) {
        QString t(line.size(), ' ');
        int comment = -1;
        out.inside << (state == Text || state == Here);
        if (state == Here) {
            const auto s = hereTabs ? line.mid(Code::lead(line)) : line;
            if (s == here) { state = Plain; t = line; }
            else t.fill(filler);
            out.text << t;
            out.comment << -1;
            continue;
        }
        int i = 0;
        const int n = int(line.size());
        while (i < n) {
            const QChar c = line[i];
            if (state == Block) {
                if (line.mid(i, 2) == "*/") { i += 2; state = Plain; }
                else ++i;
                if (comment < 0) comment = 0;
                continue;
            }
            if (state == Text) {
                if (shell && close == "\"" && line.mid(i, 2) == "$(") {
                    nest << Nest{0};
                    t[i] = '$';
                    t[i + 1] = '(';
                    i += 2;
                    state = Plain;
                    continue;
                }
                if (c == '\\' && !(shell && close == "'") && !(go && close == "`")) {
                    t[i] = filler;
                    if (i + 1 < n) t[i + 1] = filler;
                    i += 2;
                    continue;
                }
                if (line.mid(i, close.size()) == close) {
                    for (int k = 0; k < close.size(); ++k) t[i + k] = close[k];
                    i += int(close.size());
                    state = Plain;
                    continue;
                }
                t[i++] = filler;
                continue;
            }
            // code
            if (hash && c == '#' && !(shell && i > 0 && !line[i - 1].isSpace() && line[i - 1] != ';' && line[i - 1] != '(')) {
                comment = i;
                break;
            }
            if (!hash && line.mid(i, 2) == "//") { comment = i; break; }
            if (!hash && line.mid(i, 2) == "/*") {
                if (comment < 0) comment = i;
                state = Block;
                i += 2;
                continue;
            }
            if (c == '\'' && !hash && !js) {      // a character; in Rust also a lifetime, in C++ a digit separator
                const auto m = character.match(line, i);
                if (m.hasMatch() && !(i > 0 && line[i - 1].isLetterOrNumber())) {
                    const int len = int(m.capturedLength());
                    t[i] = t[i + len - 1] = '\'';
                    for (int k = 1; k < len - 1; ++k) t[i + k] = filler;
                    i += len;
                } else t[i++] = c;
                continue;
            }
            if (c == '\\' && shell) {
                t[i] = c;
                if (i + 1 < n) t[i + 1] = filler;
                i += 2;
                continue;
            }
            if (c == '"' || (c == '\'' && (hash || js)) || (c == '`' && (js || go))) {
                close = c;
                if (python && line.mid(i, 3) == QString(3, c)) close = QString(3, c);
                for (int k = 0; k < close.size(); ++k) t[i + k] = c;
                i += int(close.size());
                spans = close.size() == 3 || shell || rust || c == '`';
                state = Text;
                continue;
            }
            if (js && c == '/') {                 // a regular expression where a value is expected
                const auto left = t.left(i).trimmed();
                const bool value = left.isEmpty() || QStringView(u"(,=:[!&|?{};+").contains(left.back()) || left.endsWith("return");
                if (value) {
                    bool set = false;
                    int k = i + 1;
                    for (; k < n && (set || line[k] != '/'); ++k) {
                        if (line[k] == '\\') ++k;
                        else if (line[k] == '[') set = true;
                        else if (line[k] == ']') set = false;
                    }
                    if (k < n) {
                        for (int q = i; q <= k; ++q) t[q] = filler;
                        i = k + 1;
                        continue;
                    }
                }
            }
            if (!nest.isEmpty()) {
                if (c == '(') ++nest.last().parens;
                else if (c == ')' && nest.last().parens-- == 0) {
                    nest.removeLast();
                    t[i++] = c;
                    state = Text;
                    close = "\"";
                    spans = true;
                    continue;
                }
            }
            t[i] = c == '\t' ? QChar('\t') : c;
            ++i;
        }
        if (state == Text && !spans && !line.endsWith('\\')) state = Plain;
        if (shell && state == Plain)
            if (const auto m = hereDoc.match(line); m.hasMatch() && t.mid(m.capturedStart(), 2) == "<<") {
                state = Here;
                hereTabs = !m.captured(1).isEmpty();
                here = m.captured(3);
            }
        out.text << t;
        out.comment << comment;
    }
    return out;
}

// a change of the text, as language servers write them
inline QJsonObject textEdit(int line, int from, int toLine, int to, const QString &text) {
    return {{"range", QJsonObject{{"start", QJsonObject{{"line", line}, {"character", from}}},
                                  {"end", QJsonObject{{"line", toLine}, {"character", to}}}}},
            {"newText", text}};
}
inline QJsonObject textEdit(int line, int from, int to, const QString &text) { return textEdit(line, from, line, to, text); }

} // namespace weles
