// SPDX-License-Identifier: MPL-2.0
// weles_style.hpp — writing conventions, for learning one while writing: each place that departs from it, in a plain
// sentence, with what the guide says and the change where only one is possible. The rules were read from the guides
// themselves; what a guide only shows by example is said to be an example. Nothing here replaces a compiler or a linter.
#pragma once
#include "weles_code.hpp"

namespace weles {

struct Convention {
    QString key, name, language;      // the language it is for, by its LSP id
    QString says;                     // how a note begins to quote it
    bool tabs;
    int indent, ruler;                // ruler 0: the guide sets no limit
    QStringList formatter;            // a program that reads the file and writes it formatted; %f is the file's name
};

struct Note {
    QString rule, say, why, button;
    int line = 0, from = 0, to = 0;
    QJsonArray edits;
    bool sure = true;                 // false: the change may be wrong where something was meant that way
};

inline const QList<Convention> &conventions() {
    static const QString knf = "{BasedOnStyle: LLVM, IndentWidth: 8, TabWidth: 8, UseTab: Always, ContinuationIndentWidth: 4, ColumnLimit: 80, "
                               "BreakBeforeBraces: Linux, AlignAfterOpenBracket: DontAlign, AlignOperands: DontAlign, AllowShortFunctionsOnASingleLine: None, "
                               "AllowShortIfStatementsOnASingleLine: Never, AllowShortLoopsOnASingleLine: false, AlignEscapedNewlines: Right, "
                               "IndentCaseLabels: false, SpaceAfterCStyleCast: false, SortIncludes: Never, ";
    static const QList<Convention> list{
        {"openbsd", "OpenBSD style(9)", "c", "style(9)", true, 8, 80,
         {"clang-format", "--style=" + knf + "AlwaysBreakAfterReturnType: AllDefinitions}", "--assume-filename=%f"}},
        {"linux", "Linux kernel coding style", "c", "The kernel's guide", true, 8, 80,
         {"clang-format", "--style=" + knf + "AlwaysBreakAfterReturnType: None}", "--assume-filename=%f"}},
        {"gnu", "GNU Coding Standards", "c", "The GNU standards", false, 2, 79,
         {"clang-format", "--style={BasedOnStyle: GNU, ColumnLimit: 79, SortIncludes: Never, UseTab: Never}", "--assume-filename=%f"}},
        {"llvm", "LLVM Coding Standards", "cpp", "LLVM's guide", false, 2, 80, {"clang-format", "--style=LLVM", "--assume-filename=%f"}},
        {"pep8", "PEP 8", "python", "PEP 8", false, 4, 79, {"black", "-q", "-l", "79", "-"}},
        {"google-shell", "Google Shell Style Guide", "shellscript", "The guide", false, 2, 80, {"shfmt", "-i", "2", "-ci", "-filename", "%f"}},
        {"go", "gofmt and Go Code Review Comments", "go", "Go's review notes", true, 8, 0, {"gofmt"}},
        {"rust", "Rust Style Guide", "rust", "The Rust guide", false, 4, 100, {"rustfmt", "--emit", "stdout", "--edition", "2021"}},
        {"google-js", "Google JavaScript Style Guide", "javascript", "The guide", false, 2, 80,
         {"clang-format", "--style=Google", "--assume-filename=%f"}},
    };
    return list;
}
inline const Convention *convention(const QString &key) {
    for (const auto &c : conventions())
        if (c.key == key) return &c;
    return nullptr;
}

class StyleCheck {
    using Re = QRegularExpression;
    const Convention &style;
    const Code code;
    const QString path;
    QList<Note> notes;
    const int count = int(code.raw.size());

    int columns(const QString &s, int tab = 8) const {
        int n = 0;
        for (const QChar c : s) n += c == '\t' ? tab - n % tab : c.isLowSurrogate() ? 0 : 1;
        return n;
    }
    QString indent(int line) const { return code.raw[line].left(Code::lead(code.raw[line])); }
    QString trimmed(int line) const { return line < 0 || line >= count ? QString() : code.text[line].trimmed(); }
    Note &add(const char *rule, int line, int from, int to, const QString &say, const QString &why,
              const QString &button = {}, const QJsonArray &edits = {}, bool sure = true) {
        const int size = int(code.raw[line].size());
        from = qBound(0, from, size);
        notes.append({rule, say, why, edits.isEmpty() ? QString() : button, line, from, qBound(from, to, size), edits, sure});
        return notes.last();
    }
    QString says(const QString &rest) const { return style.says + " " + rest; }
    // one note for a line, however many places on it break the rule. `change` says what a match becomes (null: leave it).
    void each(const char *rule, int line, const Re &re, const QString &say, const QString &why, const QString &button,
              const std::function<QString(const QRegularExpressionMatch &)> &change, bool sure = true) {
        QJsonArray edits;
        int from = -1, to = -1;
        for (auto it = re.globalMatch(code.text[line]); it.hasNext();) {
            const auto m = it.next();
            bool comment = false;          // what looks like a space may be a comment that was blanked out
            for (int i = int(m.capturedStart()); i < m.capturedEnd(); ++i) comment = comment || (code.text[line][i] == ' ' && !code.raw[line][i].isSpace());
            const auto text = change && !comment ? change(m) : QString();
            if (text.isNull()) continue;
            if (from < 0) { from = int(m.capturedStart()); to = int(m.capturedEnd()); }
            edits.append(textEdit(line, int(m.capturedStart()), int(m.capturedEnd()), text));
        }
        if (from >= 0) add(rule, line, from, to, say, why, button, edits, sure);
    }
    bool is(const char *key) const { return style.key == key; }

    // ---- what every guide has something to say about --------------------------------------------------------------
    void trailing(const QString &why) {
        for (int l = 0; l < count; ++l) {
            const auto &s = code.raw[l];
            int n = int(s.size());
            while (n > 0 && s[n - 1].isSpace()) --n;
            if (n == s.size() || (l + 1 < count && code.inside[l + 1])) continue;
            add("trailing", l, n, int(s.size()), "There are spaces at the end of this line", why, "Remove them",
                {textEdit(l, n, int(s.size()), "")});
        }
    }
    void width(int max, const QString &why, const Re &except = Re("(?!)")) {
        for (int l = 0; l < count; ++l) {
            const int n = columns(code.raw[l]);
            if (n <= max || except.match(code.raw[l]).hasMatch()) continue;
            int at = 0;
            while (at < code.raw[l].size() && columns(code.raw[l].left(at + 1)) <= max) ++at;
            add("width", l, at, int(code.raw[l].size()), QString("This line is %1 columns wide; the limit is %2").arg(n).arg(max), why);
        }
    }
    void leadingTabs(int width, const QString &why) {
        for (int l = 0; l < count; ++l) {
            const auto lead = indent(l);
            if (lead.contains('\t') && !code.inside[l])
                add("indent", l, 0, int(lead.size()), "Indent with spaces here, not a tab", why, "Use spaces",
                    {textEdit(l, 0, int(lead.size()), QString(lead).replace('\t', QString(width, ' ')))});
        }
    }
    // indentation goes for a whole file: one note at the first line, whose change mends them all
    void gather() {
        QHash<QString, int> first;
        QHash<QString, int> lines;
        for (int i = 0; i < notes.size();) {
            const auto n = notes[i];
            const auto key = n.rule + n.say;
            if (n.rule != "indent" || !first.contains(key)) {
                if (n.rule == "indent") { first[key] = i; lines[key] = 1; }
                ++i;
                continue;
            }
            auto &into = notes[first[key]];
            for (const auto &e : n.edits) into.edits.append(e);
            ++lines[key];
            notes.removeAt(i);
        }
        for (auto it = first.cbegin(); it != first.cend(); ++it) {
            auto &n = notes[it.value()];
            const int more = lines[it.key()] - 1;
            if (more) n.say += QString(", and in %1 more line%2").arg(more).arg(more == 1 ? "" : "s");
        }
    }
    void commaSpace(const QString &why) {
        for (int l = 0; l < count; ++l)
            each("comma", l, Re(R"(,(?=[^\s)\]}>]))"), "A space goes after a comma", why, "Add the space",
                 [](const auto &) { return QString(", "); });
    }
    void insideBrackets(const QString &open, const QString &shut, const QString &why) {
        const Re re("(?<=[" + Re::escape(open) + "])[ ]+(?=[^\\s])|(?<=[^\\s;,(\\[{])[ ]+(?=[" + Re::escape(shut) + "])");
        for (int l = 0; l < count; ++l)
            each("inside", l, re, "No space just inside the brackets", why, "Close it up", [&](const auto &m) {
                return m.capturedStart() <= Code::lead(code.text[l]) ? QString() : QString("");
            });
    }

    // ---- C and C++ -------------------------------------------------------------------------------------------------
    struct Line {
        bool start = false, preprocessor = false;
        int parens = 0;           // brackets still open where the line begins
        int depth = 0;            // how many levels of blocks it is in, a body without braces included
        QChar kind = 'n';         // the innermost block: f function, s struct, e enum or initialiser, c control, w switch, b other, n none
    };
    struct Open {
        QChar kind;
        int line, head;           // where its { is, and where its statement began
        int cases = -1;
    };
    QList<Line> shape;
    static const Re &control() { static const Re re(R"(^(?:\}\s*)?(?:else\s+)?(?:if|for|while|switch)\b|^(?:\}\s*)?(?:else|do)$)"); return re; }

    static const QString &types() {
        static const QString list = R"((?:void|char|short|int|long|float|double|bool|size_t|ssize_t|FILE|(?:struct|union|enum)\s+\w+|unsigned|signed|u?int\d+_t|[a-z]\w*_t))";
        return list;
    }
    // a function's definition was met: its first line, the line of its {
    void function(int head, int brace, int at) {
        static const Re definition("^((?:[A-Za-z_]\\w*[\\s*]+)+)([A-Za-z_]\\w*)\\s*\\(");
        const auto m = definition.match(code.text[head]);
        const bool own = trimmed(brace).startsWith('{');
        if ((is("openbsd") || is("gnu")) && m.hasMatch() && !m.captured(1).trimmed().isEmpty() && code.text[head][0] != ' ') {
            const auto type = m.captured(1);
            int end = int(type.size());
            while (end > 0 && type[end - 1].isSpace()) --end;
            add("type-line", head, int(m.capturedStart(2)), int(m.capturedEnd(2)), "The name of a function starts its own line",
                is("openbsd") ? says("puts the return type alone on the line above. That way a search for “^" + m.captured(2) + "” finds the definition.")
                              : says("want the name in column one, and their examples put the return type on the line above."),
                "Move the type up", {textEdit(head, end, int(m.capturedStart(2)), "\n")});
        }
        if (!is("llvm") && !own) {
            const auto &t = code.text[brace];
            int end = at;
            while (end > 0 && t[end - 1].isSpace()) --end;
            const bool last = t.mid(at + 1).trimmed().isEmpty();
            add("function-brace", brace, at, at + 1, "The { of a function goes on a line of its own",
                is("linux") ? says("makes functions the one exception: every other block opens at the end of its line.")
                : is("gnu") ? says("ask for it in column one, because tools look for functions there.")
                            : QString("Every example in style(9) has it in the first column, below the function's name."),
                "Move it down", last ? QJsonArray{textEdit(brace, end, at + 1, "\n{")} : QJsonArray());
        }
        if (is("linux") || is("gnu")) naming(m.captured(2), head, int(m.capturedStart(2)));
    }
    void naming(const QString &name, int line, int at) {
        static const Re mixed("^[a-z]+[a-z0-9]*[A-Z]");
        if (name.isEmpty() || !mixed.match(name).hasMatch()) return;
        add("naming", line, at, at + int(name.size()), name + " mixes small and capital letters",
            is("linux") ? says("frowns on names like that. Words are written small, with _ between them.")
                        : says("separate the words of a name with _ and keep capitals for macros and enum constants."));
    }
    void blocks() {
        shape.resize(count);
        QList<Open> stack;
        int parens = 0, extra = 0, head = -1;
        bool within = false;
        QString statement;
        QHash<int, QJsonArray> outdent;
        for (int l = 0; l < count; ++l) {
            auto &s = shape[l];
            const auto &t = code.text[l];
            const auto body = t.trimmed();
            s.preprocessor = body.startsWith('#') || (l > 0 && shape[l - 1].preprocessor && code.raw[l - 1].endsWith('\\'));
            if (s.preprocessor || body.isEmpty()) continue;
            int levels = 0;
            for (const auto &o : stack) levels += o.kind != 'n';
            s.kind = stack.isEmpty() ? QChar('n') : stack.last().kind;
            s.start = !within && parens == 0;
            s.parens = parens;
            int segment = 0;               // where the statement at hand begins or goes on, on this line
            s.depth = levels + extra - (body.startsWith('}') && s.kind != 'n' ? 1 : 0);
            if (s.start) { head = l; statement.clear(); }
            static const Re label(R"(^(?:case\b.*|default\s*):)"), jump(R"(^\w+\s*:(?!:))");
            const bool isCase = label.match(body).hasMatch();
            if (s.start && s.kind == 'w' && isCase) {
                --s.depth;
                auto &o = stack.last();
                if (o.cases < 0) o.cases = l;
            } else if (s.start && jump.match(body).hasMatch()) s.kind = 'l';   // a goto's label has a place of its own
            for (int i = 0; i < t.size(); ++i) {
                const QChar c = t[i];
                if (c == '(' || c == '[') ++parens;
                else if (c == ')' || c == ']') parens = qMax(0, parens - 1);
                else if (c == '{') {
                    const auto text = (statement + ' ' + t.mid(segment, i - segment)).simplified();
                    static const Re record(R"(\b(?:struct|union|class)\b[^()]*$)"), space(R"(^(?:inline\s+)?namespace\b|^extern\s*"[^"]*"$)");
                    QChar kind = 'b';
                    if (text.endsWith('=') || text.contains(Re("=\\s*\\([^()]*\\)$")) || text.contains(Re("\\benum\\b[^()]*$")) || parens > 0) kind = 'e';
                    else if (space.match(text).hasMatch()) kind = 'n';
                    else if (Re("^(?:\\}\\s*)?(?:else\\s+)?switch\\b").match(text).hasMatch()) kind = 'w';
                    else if (Re("^(?:\\}\\s*)?(?:if|for|while|else|do)\\b").match(text).hasMatch()) kind = 'c';
                    else if (record.match(text).hasMatch()) kind = 's';
                    else if (text.contains(')') && (stack.isEmpty() || stack.last().kind == 'n' || stack.last().kind == 's')) kind = 'f';
                    else if (!stack.isEmpty() && stack.last().kind == 'e') kind = 'e';
                    const int from = head < 0 ? l : head;
                    if (kind == 'f' && (stack.isEmpty() || stack.last().kind == 'n')) function(from, l, i);
                    else if (!is("gnu") && !is("llvm") && (kind == 'c' || kind == 'w' || kind == 's') && t.left(i).trimmed().isEmpty() && parens == 0) {
                        const int up = code.before(l);
                        const bool join = up == l - 1 && code.comment[up] < 0 && code.end(l) == i + 1 && code.comment[l] < 0;
                        add("brace", l, i, i + 1, kind == 's' ? "This { goes at the end of the line above" : "This { goes at the end of the line that opens the block",
                            is("linux") ? says("puts it last on that line, and the } first on its own. Only functions differ.")
                                        : QString("In every example of style(9) it stands there. Only the { of a function gets its own line."),
                            "Move it up", join ? QJsonArray{textEdit(up, code.end(up), l, i + 1, " {")} : QJsonArray());
                    }
                    stack << Open{kind, l, from};
                    statement.clear();
                    segment = i + 1;
                    extra = 0;
                    within = false;
                    head = l;
                } else if (c == '}') {
                    if (!stack.isEmpty()) {
                        const auto o = stack.takeLast();
                        const auto lead = indent(o.head);
                        if (o.kind == 'w' && o.cases >= 0 && (is("openbsd") || is("linux")) && columns(indent(o.cases)) > columns(lead)) {
                            const auto step = indent(o.cases).mid(lead.size());
                            QJsonArray edits;
                            bool whole = indent(o.cases).startsWith(lead);
                            for (int k = o.line + 1; k < l; ++k) {
                                if (code.raw[k].trimmed().isEmpty()) continue;
                                whole = whole && code.raw[k].startsWith(lead + step);
                                edits.append(textEdit(k, int(lead.size()), int(lead.size() + step.size()), ""));
                            }
                            add("case", o.cases, int(indent(o.cases).size()), code.end(o.cases), "case lines up with its switch, not one step in",
                                is("linux") ? says("keeps both in one column, so that the code inside is not indented twice.")
                                            : QString("The switch in style(9) carries the remark “Don't indent the case.”"),
                                "Move the cases left", whole ? edits : QJsonArray());
                        }
                    }
                    extra = 0;
                    within = false;
                    statement.clear();
                    segment = i + 1;
                } else if (c == ';' && parens == 0) {
                    extra = 0;
                    within = false;
                    statement.clear();
                    segment = i + 1;
                } else if (!c.isSpace()) within = true;
            }
            statement += ' ' + t.mid(segment);
            if (within && parens == 0) {
                const auto whole = statement.simplified();
                if (isCase && body.endsWith(':')) { within = false; statement.clear(); }
                else if (s.kind == 'l' && body.endsWith(':')) { within = false; statement.clear(); }
                else if (control().match(whole).hasMatch() && (whole.endsWith(')') || whole.endsWith("else") || whole.endsWith("do"))) {
                    const int next = code.after(l);
                    if (next < 0 || !trimmed(next).startsWith('{')) { within = false; statement.clear(); ++extra; }
                }
            }
        }
    }
    void cIndent() {
        for (int l = 0; l < count; ++l) {
            const auto &s = shape[l];
            const auto lead = indent(l);
            if (s.preprocessor || code.blank(l) || code.inside[l]) continue;
            if (style.tabs) {
                if (s.start && s.kind != 'e' && s.kind != 'l' && s.depth > 0 && lead.contains(' '))
                    add("indent", l, 0, int(lead.size()), "Indent with a tab here, not with spaces",
                        is("linux") ? says("uses tabs of 8 columns and never spaces for this. Deep indentation is a hint to split a function.")
                                    : says("indents each level with one tab, 8 columns wide. Four spaces mark a line that continues the one above."),
                        "Use tabs", {textEdit(l, 0, int(lead.size()), QString(s.depth, '\t'))});
                else if (!s.start && is("openbsd") && lead.contains(Re("        | +\\t"))) {
                    const int n = columns(lead);
                    add("indent", l, 0, int(lead.size()), "Eight spaces are a tab", says("fills with tabs first, and with spaces only for what is left."),
                        "Use tabs", {textEdit(l, 0, int(lead.size()), QString(n / 8, '\t') + QString(n % 8, ' '))});
                }
            } else if (is("llvm") && lead.contains('\t'))
                add("indent", l, 0, int(lead.size()), "Indent with spaces here, not a tab", says("prefers spaces to tabs in source files."), "Use spaces",
                    {textEdit(l, 0, int(lead.size()), QString(lead).replace('\t', "  "))});
        }
    }
    void cSpacing() {
        static const QString known = "if|for|while|switch|return|sizeof|typeof|alignof|do|else|case|catch|new|delete|throw|constexpr|noexcept|requires|decltype|alignas|"
                                     "operator|co_return|co_await|co_yield|and|or|not|const|volatile|static|extern|inline|register|restrict|unsigned|signed|void|char|short|int|"
                                     "long|float|double|bool|auto|goto|defined|asm|typedef|struct|union|enum|using|template|typename|static_assert|_Static_assert|_Alignas|_Generic";
        static const Re keyword(R"(\b(if|for|while|switch|return)\()"), kernelKeyword(R"(\b(if|for|while|switch|case)\()"), controls(R"(\b(if|for|while|switch)\()");
        static const Re called("\\b(?!(?:" + known + ")\\b)([A-Za-z_]\\w*)[ \\t]+\\((?!\\*)"), tight("\\b(?!(?:" + QString(known).replace("sizeof|typeof|alignof|", "") + ")\\b)([A-Za-z_]\\w*)\\((?!\\s*\\))");
        static const Re sizeofSpace(R"(\b(sizeof|typeof|alignof)\s+\()"), castSpace("\\((?:const\\s+)?" + types() + "(?:\\s+(?:int|char|long))?\\s*\\**\\)[ ]+(?=[\\w(&*\"'!~-])");
        static const Re operators(R"((?<![=!<>+\-*/%&|^])(==|!=|<=|>=|\+=|-=|\*=|/=|%=|\|=|&=|\^=|&&|\|\||=|(?<=[\w\]])(?<!\d[eE])[+\-/%](?=[\w(]))(?![=&|]))");
        for (int l = 0; l < count; ++l) {
            if (shape[l].preprocessor || code.blank(l)) continue;
            const auto &t = code.text[l];
            each("keyword", l, is("linux") ? kernelKeyword : is("llvm") ? controls : keyword, "A space goes between the word and its (",
                 is("gnu") ? says("put a space before every opening parenthesis.")
                 : is("llvm") ? says("puts one there for if, for, while and switch, and for nothing else: it sets them apart from calls.")
                              : says("puts one after if, for, while and the like. It sets them apart from calls, which have none."),
                 "Add the space", [](const auto &m) { return m.captured(1) + " ("; });
            const bool declares = shape[l].depth == 0 && shape[l].start;
            if (is("openbsd") || is("llvm"))
                each("call", l, called, "No space between a function's name and its (", is("llvm") ? says("keeps that space for if, for, while and switch.") : says("puts none there."),
                     "Close it up", [&](const auto &m) {
                         const auto name = m.captured(1);
                         return name.startsWith("__") || name.endsWith("_t") || name.toUpper() == name ? QString() : name + "(";
                     });
            if (is("gnu"))
                each("call", l, tight, "A space goes before the ( of a call", says("find code easier to read with one there."), "Add the space",
                     [](const auto &m) { return m.captured(1).toUpper() == m.captured(1) ? QString() : m.captured(1) + " ("; });
            if (is("openbsd") || is("linux"))
                each("sizeof", l, sizeofSpace, "sizeof takes no space before its (", is("linux") ? says("treats it like a function, together with typeof and alignof.") : says("writes it like a call."),
                     "Close it up", [](const auto &m) { return m.captured(1) + "("; });
            if (is("openbsd"))
                each("cast", l, castSpace, "No space after a cast", says("writes (char *)p, with nothing between them."), "Close it up", [&](const auto &m) {
                    const auto left = t.left(m.capturedStart()).remove(Re("\\b(?:return|case)\\s*$"));
                    static const Re name(R"([\w)]\s*$|\bsizeof\s*$)");
                    return declares || name.match(left).hasMatch() ? QString() : m.captured(0).trimmed();
                });
            if (is("openbsd") || is("linux"))
                each("operator", l, operators, "A space goes on both sides of this operator",
                     is("linux") ? says("puts one around =, ==, <, + and the others that stand between two values.") : says("puts one around operators that stand between two values."),
                     "Add the spaces", [&](const auto &m) {
                         const int a = int(m.capturedStart()), b = int(m.capturedEnd());
                         const bool left = a == 0 || t[a - 1].isSpace(), right = b >= t.size() || t[b].isSpace();
                         return left && right ? QString() : (left ? QString() : QString(" ")) + m.captured(1) + (right ? QString() : QString(" "));
                     });
        }
    }
    static int closing(const QString &t, int open) {   // the ) of the ( at `open`, -1 when it is not on this line
        int depth = 0;
        for (int i = open; i < t.size(); ++i) {
            if (t[i] == '(') ++depth;
            else if (t[i] == ')' && --depth == 0) return i;
        }
        return -1;
    }
    void singleStatements() {
        // if (x) {  one statement;  }  and no else
        static const Re opener(R"(^\s*(if|for|while)\b.*\)\s*\{$)");
        const auto why = is("linux") ? says("leaves them out where a single statement will do. When one side of an if/else needs them, both sides get them.")
                         : is("llvm") ? says("leaves them out around a single simple statement without a comment.")
                                      : says("uses none around a single statement, unless it takes more than one line.");
        for (int l = 0; l + 2 < count; ++l) {
            const auto t = code.text[l].left(code.end(l));
            const auto one = trimmed(l + 1);
            if (shape[l].preprocessor || !shape[l].start || !opener.match(t).hasMatch() || !one.endsWith(';') || trimmed(l + 2) != "}" ||
                control().match(one).hasMatch() || one.count(';') != 1 || code.comment[l] >= 0 || code.comment[l + 1] >= 0 || code.comment[l + 2] >= 0 ||
                trimmed(code.after(l + 2)).startsWith("else") || (l > 0 && Re("(^|\\})\\s*else$").match(trimmed(l - 1)).hasMatch()))
                continue;
            static const Re declaration("^(?:const\\s+|static\\s+)*" + types() + "[\\s*]+\\w+\\s*(?:[=;\\[(])");
            if (declaration.match(one).hasMatch()) continue;   // a declaration needs its block
            int end = int(t.size()) - 1;
            while (end > 0 && t[end - 1].isSpace()) --end;
            const bool last = l + 3 >= count;
            add("single", l, int(t.size()) - 1, int(t.size()), "One statement needs no { }", why, "Remove them",
                {textEdit(l, end, int(code.raw[l].size()), ""),
                 last ? textEdit(l + 1, int(code.raw[l + 1].size()), l + 2, int(code.raw[l + 2].size()), "") : textEdit(l + 2, 0, l + 3, 0, "")});
        }
    }
    void elses() {
        for (int l = 1; l < count; ++l) {
            const auto t = trimmed(l);
            const int up = code.before(l);
            if (!Re("^(?:\\}\\s*)?else\\b").match(t).hasMatch() || up < 0) continue;
            const bool apart = t.startsWith("else") && trimmed(up) == "}";
            if (apart && (is("openbsd") || is("linux")))
                add("else", l, code.lead(code.raw[l]), code.lead(code.raw[l]) + 4, "else goes on the line of the } before it",
                    says("writes “} else {” on one line."), "Join them",
                    up == l - 1 && code.comment[up] < 0 ? QJsonArray{textEdit(up, code.end(up), l, code.lead(code.raw[l]), " ")} : QJsonArray());
            else if (t.startsWith('}') && is("gnu"))
                add("else", l, 0, code.end(l), "else gets a line of its own", QString("The examples in the GNU standards put }, else and { on separate lines."));
            if (is("llvm")) {
                const int leave = t.startsWith('}') ? up : apart ? code.before(up) : up;
                if (Re("^(return|break|continue|goto)\\b.*;$").match(trimmed(leave)).hasMatch() && !t.contains("constexpr"))
                    add("else-after", l, int(code.text[l].indexOf("else")), int(code.text[l].indexOf("else")) + 4, "No else is needed after a " + trimmed(leave).section(Re("\\W"), 0, 0),
                        says("asks for the rest to go on without it: the block above has already left."));
            }
        }
    }
    void fallThrough(const QString &how, const QString &why) {
        static const Re label(R"(^(?:case\b.*|default\s*):$)"), leaves(R"(^(?:break|return|goto|continue|throw|exit|_exit|abort|err|errx|verr|usage|fallthrough|\[\[fallthrough\]\]|__attribute__|__unreachable|unreachable|panic)\b)"),
            says(R"(fall\s*-?s?\s*thr)", Re::CaseInsensitiveOption);
        for (int l = 1; l < count; ++l) {
            if (!label.match(trimmed(l)).hasMatch()) continue;
            int up = code.before(l);
            if (up < 0 || !trimmed(up).endsWith(';')) continue;
            const int last = up;               // the statement may take several lines: its first one says what it is
            for (int open = 0; up >= 0; up = code.before(up)) {
                open += int(code.text[up].count(')') - code.text[up].count('('));
                if (open <= 0) break;
            }
            if (up < 0 || Re("^[A-Z][A-Z0-9_]+\\s*\\(").match(trimmed(up)).hasMatch() || leaves.match(trimmed(up)).hasMatch()) continue;
            if (columns(indent(up)) <= columns(indent(l)) || trimmed(up).contains(Re("\\b(?:break|return|goto|continue)\\b"))) continue;
            bool said = false;
            for (int k = last; k < l; ++k) said = said || says.match(code.raw[k]).hasMatch();
            if (!said) add("fall-through", l, code.lead(code.raw[l]), code.end(l), "The case above runs on into this one",
                           "Without “break” that is what C does. " + why + " If it was not meant, a break is missing: " + how);
        }
    }
    void prototypes() {
        static const Re proto("^((?:[A-Za-z_]\\w*[\\s*]+)+)(\\w+)\\s*\\((.*)\\)\\s*;$");
        for (int l = 0; l < count; ++l) {
            if (shape[l].preprocessor || !shape[l].start || shape[l].depth != 0 || shape[l].kind != 'n') continue;
            const auto t = code.text[l].left(code.end(l));
            const auto m = proto.match(t);
            if (!m.hasMatch() || m.captured(1).startsWith("return") || m.captured(1).startsWith("typedef") || m.captured(3).contains('(')) continue;
            if (is("linux") && m.captured(1).startsWith("extern "))
                add("extern", l, 0, 6, "extern is not needed on a function", says("leaves it out: it makes the line longer and adds nothing."), "Remove it", {textEdit(l, 0, 7, "")});
            QJsonArray edits;
            int at = int(m.capturedStart(3)), named = 0, bare = 0;
            for (const auto &part : m.captured(3).split(',')) {
                static const Re argument("^\\s*((?:const\\s+|volatile\\s+)*(?:(?:struct|union|enum)\\s+\\w+|(?:unsigned|signed)(?:\\s+(?:int|char|short|long))*|(?:long|short)(?:\\s+(?:int|long|double))*|\\w+)(?:\\s*\\*|\\s+const\\b)*)\\s*(\\w+)?\\s*((?:\\[[^\\]]*\\])*)\\s*$");
                const auto a = argument.match(part);
                if (a.hasMatch() && !a.captured(2).isEmpty()) {
                    ++named;
                    const int from = at + int(a.capturedEnd(1)), to = at + int(a.capturedEnd(2));
                    edits.append(textEdit(l, from, to, a.captured(3).isEmpty() || a.captured(1).endsWith('*') ? "" : " "));
                } else if (a.hasMatch() && a.captured(1) != "void") ++bare;
                at += int(part.size()) + 1;
            }
            if (is("openbsd") && named)
                add("prototype", l, int(m.capturedStart(3)), int(m.capturedEnd(3)), "A declaration names only the types of its arguments",
                    says("writes void function(int); so that a name in a header can never clash with a macro."), "Leave out the names", edits);
            if (is("linux") && bare)
                add("prototype", l, int(m.capturedStart(3)), int(m.capturedEnd(3)), "Give the arguments their names here too",
                    says("includes them: a simple way to tell the reader what each one is."));
        }
    }
    void includes() {
        static const Re line(R"(^#\s*include\s*([<"])([^>"]+)[>"])");
        const bool bsd = is("openbsd");
        int from = -1;
        QString kind;
        QStringList group;
        bool others = false, sysTypes = false;
        const auto finish = [&](int to) {
            auto sorted = group;
            std::sort(sorted.begin(), sorted.end());
            if (group.size() > 1 && sorted != group && !(bsd && (kind == "sys" || kind == "\"")))
                add("includes", from, 0, int(code.raw[from].size()), "These #include lines are not in alphabetical order",
                    bsd ? says("sorts the headers from /usr/include. A missing or doubled one is then easy to see.") : says("sorts each group by its full path."),
                    "Sort them", {textEdit(from, 0, to - 1, int(code.raw[to - 1].size()), sorted.join('\n'))});
            group.clear();
        };
        for (int l = 0; l <= count; ++l) {
            const auto m = l < count ? line.match(code.raw[l]) : QRegularExpressionMatch();
            const auto now = !m.hasMatch() ? QString() : m.captured(1) == "\"" ? QString("\"") : m.captured(2).startsWith("sys/") ? "sys" : m.captured(2).contains('/') && bsd ? "dir" : "<";
            if (now != kind) { finish(l); from = l; }
            kind = now;
            if (now.isEmpty()) continue;
            group << code.raw[l];
            if (!bsd) continue;
            const auto file = m.captured(2);
            if (now == "sys" && others)
                add("includes", l, 0, int(code.raw[l].size()), "<sys/…> headers come first", says("starts with them, then the network ones, a blank line, and the rest of /usr/include in order."));
            if (file == "sys/types.h" || file == "sys/param.h") {
                if (sysTypes) add("includes", l, 0, int(code.raw[l].size()), "Take <sys/types.h> or <sys/param.h>, not both", says("says one is enough: param.h already brings in types.h."));
                sysTypes = true;
            }
            others = others || now != "sys";
        }
    }
    void c() {
        blocks();
        cIndent();
        cSpacing();
        elses();
        const bool bsd = is("openbsd"), linux = is("linux"), gnu = is("gnu"), llvm = is("llvm");
        if (!gnu) {
            trailing(bsd ? says("asks for none. They show up as noise in every diff.") : says("asks for none."));
            singleStatements();
        }
        if (linux) width(80, says("prefers 80 columns. Break a long line up, but never the text of a message: people search for it."), Re("^\\s*#\\s*include|\""));
        else width(style.ruler, bsd ? says("wants code to fit in 80 columns. A line that continues starts four spaces further in.")
                                : gnu ? says("ask for 79 characters or fewer. Split before an operator, not after it.") : says("keeps code within 80 columns."), Re("^\\s*#\\s*include"));
        if (bsd || linux) {
            insideBrackets("([", ")]", says(linux ? "calls a space there bad." : "puts none after ( or [ and none before ) or ]."));
            fallThrough("add it, or the comment /* FALLTHROUGH */.", linux ? says("marks it with “fallthrough;”.") : says("marks it with /* FALLTHROUGH */, so that a reader knows it is on purpose."));
            prototypes();
        }
        if (bsd || gnu) commaSpace(says(gnu ? "put one there." : "puts one after every comma."));
        if (bsd || llvm) includes();
        static const Re record(R"(^\s*typedef\s+(?:struct|union)\b)"), allocated(R"((=\s*|return\s+)(\([^()]*\*\s*\))\s*(?=(?:malloc|calloc|realloc|reallocarray)\s*\())"),
            bare(R"(\bunsigned\b(?!\s*\*?\s*(?:int|char|long|short|__int\w*)\b))"), notCompare(R"(!\s*((?:str|strn|mem|strcase|strncase|wcs)cmp)\s*\()"), notChar(R"(!\*+\w)"),
            zero(R"(\((?:const\s+)?(?:struct\s+)?\w+\s*\*+\)\s*0\b)"), initial("^\\s+(?:const\\s+|unsigned\\s+|struct\\s+\\w+\\s*|static\\s+)*(?:" + types() + ")?[\\s*]*\\w+\\s*=\\s*(?!sizeof\\b)[a-z_]\\w*\\("),
            declared("^\\s+(?:const\\s+|static\\s+)*" + types() + "[\\s*]+(\\w+)\\s*[=;,]"), member(R"(^(\s*)((?:struct|union|enum)|\w+)( +)(?=[\w*]))"),
            pointer("\\b(" + types() + ")\\* (?=\\w)"), truth(R"(\bbool\s+\w+\s*=\s*([01])\s*;)"), errLabel(R"(^(err\d+):)"), chain(R"(^\s*\w+\s*=\s*\w+\s*=[^=])"),
            twice(R"(;\s*(?=[^\s}]))"), condition(R"(\bif\s*\((?:.*[^=!<>+\-*/%&|^])?=[^=])"), opEnd(R"((&&|\|\|)$)");
        for (int l = 0; l < count; ++l) {
            if (shape[l].preprocessor || code.blank(l)) continue;
            const auto t = code.text[l].left(code.end(l));
            const bool body = shape[l].start && shape[l].depth > 0 && shape[l].kind != 's' && shape[l].kind != 'e';
            if (bsd || linux) {
                if (const auto m = record.match(t); m.hasMatch())
                    add("typedef", l, 0, int(m.capturedEnd()), "No typedef for a struct",
                        linux ? says("never does this: “struct foo *p” says what p is, and a made-up name hides it.") : says("avoids it, and writes “struct foo” wherever one is used."));
                if (const auto m = allocated.match(t); m.hasMatch())
                    add("allocation", l, int(m.capturedStart(2)), int(m.capturedEnd(2)), "The result of an allocation needs no cast",
                        says(linux ? "calls it redundant: C turns void * into any pointer by itself." : "leaves it out: C turns void * into any pointer by itself."), "Remove the cast",
                        {textEdit(l, int(m.capturedStart(2)), int(m.capturedEnd()), "")});
            }
            if (bsd) {
                each("unsigned", l, bare, "Write unsigned int, not unsigned alone", says("asks for the full name of the type."), "Add int", [](const auto &) { return QString("unsigned int"); });
                each("return", l, Re("(?<=^|[\\s;{])return\\s*\\("), "return needs no parentheses here", says("uses them only where the meaning needs them."), "Remove them", [&](const auto &m) {
                    const int open = int(m.capturedEnd()) - 1, shut = closing(t, open);
                    return shut < 0 || shut + 1 >= t.size() || t[shut + 1] != ';' ? QString() : QString("\1");
                });
                if (!notes.isEmpty() && notes.last().rule == "return" && notes.last().line == l) {   // the pair, not only the first
                    auto &n = notes.last();
                    const int open = int(t.indexOf('(', n.from)), shut = closing(t, open);
                    n.edits = {textEdit(l, n.from + 6, open + 1, " "), textEdit(l, shut, shut + 1, "")};
                    n.to = shut + 1;
                }
                if (const auto m = notCompare.match(t); m.hasMatch()) {
                    const int open = int(m.capturedEnd()) - 1, shut = closing(t, open);
                    add("boolean", l, int(m.capturedStart()), int(m.capturedEnd()), m.captured(1) + " gives a number, so compare it with 0",
                        says("keeps ! for values that are true or false. Read aloud, !strcmp(a, b) says “not equal” where it means “equal”."), "Write == 0",
                        shut < 0 ? QJsonArray() : QJsonArray{textEdit(l, int(m.capturedStart()), int(m.capturedStart(1)), ""), textEdit(l, shut + 1, shut + 1, " == 0")});
                }
                if (const auto m = notChar.match(t); m.hasMatch())
                    add("boolean", l, int(m.capturedStart()), int(m.capturedEnd()), "Say what it is compared with", says("keeps ! for values that are true or false. For the end of a text it writes *p == '\\0'."));
                if (const auto m = zero.match(t); m.hasMatch())
                    add("null", l, int(m.capturedStart()), int(m.capturedEnd()), "Write NULL for a pointer to nothing", says("prefers it to a 0 with a cast. The one exception: an argument of a function that takes any number of them."),
                        "Use NULL", {textEdit(l, int(m.capturedStart()), int(m.capturedEnd()), "NULL")}, false);
                if (const auto m = initial.match(t); body && m.hasMatch() && declared.match(t).hasMatch())
                    add("initial", l, int(t.indexOf('=')), int(t.size()), "Do not call a function where a variable is declared", says("wants it in a statement of its own, below the declarations. There its result can be checked."));
                if (const auto m = member.match(t); shape[l].start && shape[l].kind == 's' && shape[l].depth > 0 && m.hasMatch() &&
                    !t.mid(int(m.capturedEnd(2))).contains('\t') && !Re("^(?:unsigned|signed|const|volatile|static|long|short)$").match(m.captured(2)).hasMatch())
                    add("member", l, int(m.capturedStart(2)), int(m.capturedEnd(2)), "In a struct, a tab follows the first word", says("lines the names of the members up that way."), "Use a tab",
                        {textEdit(l, int(m.capturedStart(3)), int(m.capturedEnd(3)), "\t")});
            }
            if (linux) {
                each("pointer", l, pointer, "The * belongs to the name, not to the type", says("writes char *p. In “char *a, b” only a is a pointer, and this way it shows."), "Move the *",
                     [](const auto &m) { return m.captured(1) + " *"; });
                if (const auto m = truth.match(t); m.hasMatch())
                    add("bool", l, int(m.capturedStart(1)), int(m.capturedEnd(1)), "Write true or false for a bool", says("uses the words, not 1 and 0."), "Use the word",
                        {textEdit(l, int(m.capturedStart(1)), int(m.capturedEnd(1)), m.captured(1) == "1" ? "true" : "false")});
                if (const auto m = errLabel.match(t); m.hasMatch())
                    add("label", l, 0, int(m.capturedEnd(1)), "Name this label after what it does", says("prefers out_free_buffer: to numbered ones, which have to be renumbered when one is added."));
                if (chain.match(t).hasMatch() && shape[l].start) add("one-line", l, 0, int(t.size()), "One assignment to a line", says("keeps the code simple to read from top to bottom."));
                int depth = shape[l].parens, at = -1;
                for (int i = 0; i < t.size() && at < 0; ++i) {
                    if (t[i] == '(') ++depth;
                    else if (t[i] == ')') --depth;
                    else if (t[i] == ';' && depth == 0 && i + 1 < t.size() && !t.mid(i + 1).trimmed().startsWith('}')) at = i;
                }
                if (at >= 0) {
                    int next = at + 1;
                    while (t[next].isSpace()) ++next;
                    add("one-line", l, next, int(t.size()), "One statement to a line", says("asks what you have to hide when there are two."), "Split the line", {textEdit(l, at + 1, next, "\n" + indent(l))});
                }
                if (const auto m = declared.match(t); body && m.hasMatch()) naming(m.captured(1), l, int(m.capturedStart(1)));
            }
            if (gnu) {
                const int next = code.after(l);
                if (const auto m = opEnd.match(t); m.hasMatch() && next == l + 1 && code.comment[l] < 0) {
                    int end = int(m.capturedStart());
                    while (end > 0 && t[end - 1].isSpace()) --end;
                    const int to = code.lead(code.raw[next]);
                    add("split", l, int(m.capturedStart()), int(m.capturedEnd()), "Split a long expression before the operator, not after it", says("begin the next line with it, where it is easy to see."), "Move it down",
                        {textEdit(l, end, int(t.size()), ""), textEdit(next, to, to, m.captured(1) + " ")});
                }
                if (const auto m = condition.match(t); m.hasMatch())
                    add("condition", l, int(m.capturedStart()), int(m.capturedEnd()), "Assign first, then test", says("keep assignments out of the condition of an if. In a while they are fine."));
                if (const auto m = declared.match(t); body && m.hasMatch()) naming(m.captured(1), l, int(m.capturedStart(1)));
            }
        }
        if (llvm) cxx();
    }
    void cxx() {
        static const Re post(R"(^(\s*)(\w+)(\+\+|--);$)"), third(R"((;\s*)(\w+)(\+\+|--)(?=\)))"), endl(R"(\bstd::endl\b)"), usingStd(R"(^\s*using\s+namespace\s+std\s*;)"),
            asserted(R"(\bassert\s*\()"), local("^\\s+(?:const\\s+)?(?:auto|std::string|" + types() + ")[\\s*&]+([a-z]\\w*)\\s*(?:=|;)"), block(R"(^\s*/\*(.*)\*/\s*$)");
        const bool header = path.endsWith(".h") || path.endsWith(".hpp") || path.endsWith(".hh");
        bool spaces = false;
        for (int l = 0; l < count; ++l) {
            const auto t = code.text[l].left(code.end(l));
            const auto &raw = code.raw[l];
            if (header && Re("^\\s*#\\s*include\\s*<iostream>").match(raw).hasMatch())
                add("iostream", l, 0, int(raw.size()), "<iostream> stays out of headers and library files", says("forbids it: it puts a start-up routine into every file that includes it."));
            if (const auto m = block.match(raw); m.hasMatch() && t.trimmed().isEmpty() && m.captured(1).contains(Re("\\w")) && !m.captured(1).contains("*/") && !path.endsWith(".h"))
                add("comment", l, code.lead(raw), int(raw.size()), "Write a comment with //", says("prefers it. /* */ is for code that C has to read as well."), "Use //",
                    {textEdit(l, code.lead(raw), int(raw.size()), "// " + m.captured(1).trimmed())});
            if (t.isEmpty() || shape[l].preprocessor) continue;
            if (const auto m = post.match(t); m.hasMatch())
                add("increment", l, int(m.capturedStart(2)), int(m.capturedEnd(3)), "Write " + m.captured(3) + " in front", says("does so wherever it can: for an iterator the other form makes a copy nobody uses."),
                    "Move it", {textEdit(l, int(m.capturedStart(2)), int(m.capturedEnd(3)), m.captured(3) + m.captured(2))});
            each("increment", l, third, "Write ++ and -- in front", says("does so wherever it can: for an iterator the other form makes a copy nobody uses."), "Move it",
                 [](const auto &m) { return m.captured(1) + m.captured(3) + m.captured(2); });
            each("endl", l, endl, "Write '\\n' for the end of a line", says("prefers it: std::endl also flushes the output each time, which is slow."), "Use '\\n'", [](const auto &) { return QString("'\\n'"); });
            if (usingStd.match(t).hasMatch()) add("using", l, 0, int(t.size()), "Do not open the whole of std", says("never writes this. std:: in front of a name says where it comes from."));
            if (const auto m = asserted.match(t); m.hasMatch() && closing(t, int(m.capturedEnd()) - 1) > 0 && !t.contains('"'))
                add("assert", l, int(m.capturedStart()), int(t.size()), "Say what went wrong in the assert", says("adds a message: assert(N > 0 && \"no items\"). It is printed when it fails."));
            if (const auto m = local.match(t); m.hasMatch() && shape[l].start && shape[l].depth > 0 && shape[l].kind != 'e')
                add("naming", l, int(m.capturedStart(1)), int(m.capturedEnd(1)), "A variable's name starts with a capital letter", says("writes Count and MaxSize for variables, and getSize() for functions."));
            if (!spaces && shape[l].start && shape[l].depth == 0 && shape[l].kind == 'n' && !indent(l).isEmpty() && !Re("^(?:public|private|protected)\\b").match(t.trimmed()).hasMatch()) {
                spaces = true;
                add("namespace", l, 0, int(indent(l).size()), "What is inside a namespace is not indented", says("saves the columns: the closing } gets a comment with the name if it is far away."));
            }
        }
    }

    // ---- Python ----------------------------------------------------------------------------------------------------
    void python() {
        trailing(says("asks for none, on any line."));
        leadingTabs(4, says("indents with four spaces. Tabs are only for files that already use them."));
        static const QString known = "and|as|assert|async|await|case|class|def|del|elif|else|except|finally|for|from|global|if|import|in|is|lambda|match|nonlocal|not|or|pass|print|raise|return|try|while|with|yield";
        static const Re call("\\b(?!(?:" + known + ")\\b)([A-Za-z_]\\w*) +([(\\[])"), before(R"((?<=\S) +(?=[,;]))"), colon(R"((?<=\S) +(:)$)"),
            compare(R"((?<![=!<>:+\-*/%&|^@])(==|!=|<=|>=|\+=|-=|\*=|/=|->|:=)(?![=>]))"), manyImports(R"(^(\s*)import\s+(\w[\w.]*(?:\s*,\s*\w[\w.]*)+)$)"),
            star(R"(^\s*from\s+[\w.]+\s+import\s+\*)"), none(R"((==|!=)\s*None\b)"), notIs(R"(\bnot\s+([\w.]+)\s+is\s+None\b)"), truth(R"((==|!=|\bis)\s*(True|False)\b)"),
            bare(R"(^\s*except\s*:)"), lambda(R"(^\s*\w+\s*=\s*lambda\b)"), typed(R"(\btype\([^()]*\)\s*(?:==|!=|is)\s*)"), length(R"(\b(?:if|elif|while)\s+(?:not\s+)?len\(\w+\)\s*(?:==\s*0|>\s*0|!=\s*0)?\s*:)"),
            slice(R"(\w\[(?::\d+|-\d+:)\]\s*(?:==|!=)\s*['"])"), defined(R"(^(\s*)(?:async\s+)?(def|class)\s+(\w+))"), header(R"(^(\s*)(?:if|for|while|else|elif|try|finally|except|with|def|class)\b)");
        QList<QChar> brackets;
        QList<bool> annotated;
        bool codeSeen = false;
        for (int l = 0; l < count; ++l) {
            const auto t = code.text[l].left(code.end(l));
            const auto &raw = code.raw[l];
            const int at = code.comment[l];
            // comments
            if (at >= 0) {
                const auto text = raw.mid(at + 1);
                if (!text.isEmpty() && !text[0].isSpace() && text[0] != '#' && !(l == 0 && text[0] == '!') && text[0] != ':')
                    add("comment", l, at, int(raw.size()), "A comment starts with # and one space", says("writes it that way for comments of their own and for those after code."), "Add the space", {textEdit(l, at + 1, at + 1, " ")});
                if (!t.isEmpty() && at - int(t.size()) < 2)
                    add("comment", l, int(t.size()), at + 1, "Two spaces go before a comment that follows code", says("asks for at least two."), "Add the space", {textEdit(l, int(t.size()), at, "  ")});
            }
            const bool only = t.isEmpty() && at >= 0;
            if (const int n = columns(raw); n > (only ? 72 : 79))
                add("width", l, only ? 72 : 79, int(raw.size()), QString("This line is %1 columns wide; the limit is %2").arg(n).arg(only ? 72 : 79),
                    only ? says("keeps comments to 72 columns.") : says("limits code to 79. Inside brackets a line can go on without any mark."));
            if (t.isEmpty() || code.inside[l]) {
                for (const QChar c : t)
                    if (c == '(' || c == '[' || c == '{') { brackets << c; annotated << false; }
                    else if ((c == ')' || c == ']' || c == '}') && !brackets.isEmpty()) { brackets.removeLast(); annotated.removeLast(); }
                continue;
            }
            const bool start = brackets.isEmpty() && !(l > 0 && code.raw[l - 1].endsWith('\\') && code.comment[l - 1] < 0);
            const auto lead = indent(l);
            if (start && !lead.contains('\t') && lead.size() % 4)
                add("indent", l, 0, int(lead.size()), "Indent by four spaces for each level", says(QString("does. This line starts after %1.").arg(lead.size())));
            // imports
            if (start) {
                if (const auto m = manyImports.match(t); m.hasMatch()) {
                    QStringList each;
                    for (const auto &name : m.captured(2).split(',')) each << m.captured(1) + "import " + name.trimmed();
                    add("import", l, 0, int(t.size()), "One module to an import line", says("gives each its own line. Several names from one module may share one: from os import path, sep."), "Split the line",
                        {textEdit(l, 0, int(t.size()), each.join('\n'))});
                }
                if (star.match(t).hasMatch()) add("import", l, 0, int(t.size()), "Name what you import", says("avoids *: nobody can tell any more where a name comes from."));
                const bool import = t.startsWith("import ") || t.startsWith("from ");
                if (import && codeSeen) add("import", l, 0, int(t.size()), "Imports go to the top of the file", says("puts them below the comment or text that opens the file, before any code."));
                if (!import && !t.startsWith("\"\"\"") && !t.startsWith("'''") && !t.startsWith('"') && !t.startsWith("__") && !Re("^\\s*(?:if|try|except|else|finally)\\b|^\\s").match(t).hasMatch()) codeSeen = true;
            }
            // spaces
            each("call", l, call, "No space before this bracket", says("writes spam(1) and items[0], with nothing between."), "Close it up", [&](const auto &m) {
                return m.captured(1) == "type" && start && t.trimmed().startsWith("type ") ? QString() : m.captured(1) + m.captured(2);
            });
            each("before", l, before, "No space before this sign", says("puts none in front of a comma or a semicolon."), "Close it up", [](const auto &) { return QString(""); });
            each("before", l, colon, "No space before the colon", says("puts none there."), "Close it up", [](const auto &) { return QString(":"); });
            each("operator", l, compare, "One space goes on each side of this operator", says("always surrounds =, ==, <, += and the like with one."), "Add the spaces", [&](const auto &m) {
                const int a = int(m.capturedStart()), b = int(m.capturedEnd());
                const bool left = a == 0 || t[a - 1].isSpace(), right = b >= t.size() || t[b].isSpace();
                return left && right ? QString() : (left ? QString() : QString(" ")) + m.captured(1) + (right ? QString() : QString(" "));
            });
            QJsonArray named, assigned;
            int namedAt = -1, assignedAt = -1;
            for (int i = 0; i < t.size(); ++i) {
                const QChar c = t[i];
                if (c == '(' || c == '[' || c == '{') { brackets << c; annotated << false; }
                else if (c == ')' || c == ']' || c == '}') { if (!brackets.isEmpty()) { brackets.removeLast(); annotated.removeLast(); } }
                else if (c == ',' && !annotated.isEmpty()) annotated.last() = false;
                else if (c == ':' && !annotated.isEmpty()) annotated.last() = brackets.last() == '(' && Re("^\\s*(?:async\\s+)?def\\b").match(trimmedStart(l)).hasMatch();
                else if (c == '=' && !QStringView(u"=!<>:+-*/%&|^@").contains(i ? t[i - 1] : QChar(' ')) && (i + 1 >= t.size() || t[i + 1] != '=')) {
                    int a = i, b = i + 1;
                    while (a > 0 && t[a - 1] == ' ') --a;
                    while (b < t.size() && t[b] == ' ') ++b;
                    const bool inCall = !brackets.isEmpty() && brackets.last() == '(' && !annotated.last();
                    if (inCall && (a < i || b > i + 1) && a > Code::lead(t)) {
                        if (namedAt < 0) namedAt = i;
                        named.append(textEdit(l, a, b, "="));
                    } else if (!inCall && b < t.size() && (i - a != 1 || b - i != 2)) {
                        if (assignedAt < 0) assignedAt = i;
                        assigned.append(textEdit(l, a, b, " = "));
                    }
                }
            }
            if (namedAt >= 0) add("named", l, namedAt, namedAt + 1, "No spaces around = in a call or a default", says("writes f(size=3). With them it is an assignment."), "Close it up", named);
            if (assignedAt >= 0) add("operator", l, assignedAt, assignedAt + 1, "One space goes on each side of =", says("asks for exactly one, and does not line = up over several lines."), "Set one space", assigned);
            each("comma", l, Re(R"(,(?=[^\s)\]}]))"), "A space goes after a comma", QString("Every example in PEP 8 has one there."), "Add the space", [](const auto &) { return QString(", "); });
            each("inside", l, Re(R"((?<=[(\[{]) +(?=\S)|(?<=[^\s(\[{,]) +(?=[)\]}])|(?<=,) +(?=[)\]}]))"), "No space just inside the brackets", says("writes spam(ham[1]), with nothing between."), "Close it up",
                 [&](const auto &m) { return m.capturedStart() <= Code::lead(t) ? QString() : QString(""); });
            // statements
            if (start) {
                int depth = 0, split = -1, semi = -1;
                for (int i = 0; i < t.size(); ++i) {
                    if (QStringView(u"([{").contains(t[i])) ++depth;
                    else if (QStringView(u")]}").contains(t[i])) --depth;
                    else if (t[i] == ':' && depth == 0 && split < 0 && (i + 1 >= t.size() || t[i + 1] != '=')) split = i;
                    else if (t[i] == ';' && depth == 0 && semi < 0) semi = i;
                }
                const auto rest = split < 0 ? QString() : t.mid(split + 1).trimmed();
                if (header.match(t).hasMatch() && !rest.isEmpty() && rest != "..." && !t.left(split).contains(Re("\\blambda\\b")))
                    add("compound", l, split + 1, int(t.size()), "Put the body on a line of its own", says("discourages it here, and rules it out where else, except or finally follow."), "Split the line",
                        {textEdit(l, split + 1, int(t.indexOf(rest[0], split + 1)), "\n" + lead + "    ")});
                if (semi >= 0) {
                    const bool last = t.mid(semi + 1).trimmed().isEmpty();
                    int next = semi + 1;
                    while (next < t.size() && t[next].isSpace()) ++next;
                    add("compound", l, semi, semi + 1, last ? "Python needs no semicolon" : "One statement to a line", says("discourages putting several on one."), last ? "Remove it" : "Split the line",
                        rest.isEmpty() || split > semi || !header.match(t).hasMatch() ? QJsonArray{textEdit(l, semi, next, last ? "" : "\n" + lead)} : QJsonArray());
                }
            }
            // what it recommends
            each("none", l, none, "Compare with None using is", says("always does: there is only one None, and == can be made to lie."), "Use is", [](const auto &m) { return m.captured(1) == "==" ? QString("is None") : QString("is not None"); });
            each("none", l, notIs, "Write “is not None”", says("finds it easier to read than “not … is None”."), "Change it", [](const auto &m) { return m.captured(1) + " is not None"; });
            if (const auto m = truth.match(t); m.hasMatch()) add("true", l, int(m.capturedStart()), int(m.capturedEnd()), "No need to compare with " + m.captured(2), says("writes “if ready:” and “if not ready:”."));
            if (bare.match(t).hasMatch()) add("except", l, int(lead.size()), int(t.size()), "Name the error you expect", says("asks for it: a bare except also swallows Ctrl+C and typing mistakes in names."));
            if (lambda.match(t).hasMatch()) add("lambda", l, int(lead.size()), int(t.size()), "Give a function a name with def", says("always uses def here: errors then show the name instead of <lambda>."));
            if (const auto m = typed.match(t); m.hasMatch()) add("isinstance", l, int(m.capturedStart()), int(m.capturedEnd()), "Ask with isinstance()", says("always does: isinstance(x, int) also accepts the kinds built on int."));
            if (const auto m = length.match(t); m.hasMatch()) add("empty", l, int(m.capturedStart()), int(m.capturedEnd()) - 1, "An empty list counts as false", says("writes “if items:” and “if not items:”."));
            if (const auto m = slice.match(t); m.hasMatch()) add("starts", l, int(m.capturedStart()), int(m.capturedEnd()), "Use startswith() or endswith()", says("prefers them to cutting a piece out: there is no length to count wrong."));
            if (const auto m = Re(R"((?:^|for|,)\s*([lOI])\s*(?:=[^=]|in\b|,))").match(t); m.hasMatch() && brackets.isEmpty())
                add("naming", l, int(m.capturedStart(1)), int(m.capturedEnd(1)), "Never call a variable " + m.captured(1), says("bans l, O and I: in many fonts they look like 1 and 0."));
            if (const auto m = defined.match(t); m.hasMatch() && start) define(l, m);
            else if (start && lead.isEmpty()) {     // two empty lines after a function too
                const int up = code.before(l);
                int above = l - 1;
                while (above >= 0 && code.raw[above].trimmed().isEmpty()) --above;
                if (up >= 0 && !code.raw[up].isEmpty() && code.raw[up][0].isSpace() && above == up && l - above - 1 < 2 && !code.inside[up] && belongsToDefinition(up) && !Re("^(?:else|elif|except|finally|case|[)\\]}])").match(t).hasMatch())
                    add("blank", l, 0, int(t.size()), "Two empty lines go after a function or class", says("sets them apart that way."), "Add them", {textEdit(l, 0, 0, QString(2 - (l - above - 1), '\n'))});
            }
        }
    }
    QString trimmedStart(int line) const {   // the line on which the statement around this one began
        int l = line;
        while (l > 0 && indent(l).size() > 0 && !Re("^\\s*(?:async\\s+)?(?:def|class)\\b").match(code.text[l]).hasMatch() && line - l < 40) --l;
        return code.text[l];
    }
    bool belongsToDefinition(int line) const {
        for (int l = line; l >= 0; --l)
            if (!code.blank(l) && !code.raw[l][0].isSpace() && !code.inside[l]) return Re("^(?:async\\s+)?(?:def|class)\\b").match(code.text[l]).hasMatch();
        return false;
    }
    void define(int l, const QRegularExpressionMatch &m) {
        const auto lead = m.captured(1), kind = m.captured(2), name = m.captured(3);
        const int at = int(m.capturedStart(3));
        if (kind == "class" && (name[0].isLower() || name.contains(Re("\\w_\\w"))))
            add("naming", l, at, at + int(name.size()), "A class is named LikeThis", says("starts every word with a capital, without _."));
        if (kind == "def" && name.contains(Re("[a-z][A-Z]|^[A-Z][a-z]")))
            add("naming", l, at, at + int(name.size()), "A function is named like_this", says("uses small letters, with _ between the words."));
        int top = l;                         // with the decorators and comments right above it
        while (top > 0 && !code.raw[top - 1].trimmed().isEmpty() && (code.raw[top - 1].trimmed().startsWith('@') || (code.blank(top - 1) && code.comment[top - 1] >= 0)) &&
               indent(top - 1).size() == lead.size()) --top;
        int above = top - 1;
        while (above >= 0 && code.raw[above].trimmed().isEmpty()) --above;
        const int gap = top - above - 1;
        int parent = l - 1;
        while (parent >= 0 && (code.blank(parent) || code.inside[parent] || indent(parent).size() >= lead.size())) --parent;
        const bool method = !lead.isEmpty() && parent >= 0 && Re("^\\s*class\\b").match(code.text[parent]).hasMatch();
        if (lead.isEmpty() && above >= 0 && gap != 2)
            add("blank", l, 0, at + int(name.size()), gap < 2 ? "Two empty lines go above a function or class" : "Two empty lines are enough here", says("sets the outermost ones apart that way."),
                gap < 2 ? "Add them" : "Remove the rest", {gap < 2 ? textEdit(top, 0, 0, QString(2 - gap, '\n')) : textEdit(above + 1, 0, above + 1 + gap - 2, 0, "")});
        if (method && above > parent && gap != 1 && !(code.end(parent) && above == parent))
            add("blank", l, 0, at + int(name.size()), "One empty line goes between methods", says("sets them apart that way."), gap < 1 ? "Add it" : "Remove the rest",
                {gap < 1 ? textEdit(top, 0, 0, "\n") : textEdit(above + 1, 0, above + 1 + gap - 1, 0, "")});
        if (method && kind == "def") {
            const int next = code.after(l);
            auto first = Re("\\(\\s*(\\w*)").match(code.text[l], at + name.size()).captured(1);
            if (first.isEmpty() && next >= 0 && trimmed(l).endsWith('(')) first = Re("^\\w*").match(trimmed(next)).captured(0);
            bool decorated = false, ofClass = false;
            for (int k = top; k < l; ++k) { decorated = decorated || code.raw[k].contains("staticmethod"); ofClass = ofClass || code.raw[k].contains("classmethod"); }
            if (!decorated && !ofClass && first != "self" && first != "cls" && name != "__new__" && !name.startsWith("__init_sub"))
                add("self", l, at, at + int(name.size()), "The first name in a method is self", says("always calls it that. It stands for the object the method was called on."));
            if (ofClass && first != "cls") add("self", l, at, at + int(name.size()), "The first name in a class method is cls", says("always calls it that."));
        }
    }

    // ---- shell -----------------------------------------------------------------------------------------------------
    void shell() {
        const bool bash = code.raw.value(0).contains(Re("^#!.*\\bbash\\b"));
        if (count && !code.raw[0].startsWith("#!"))
            add("shebang", 0, 0, int(code.raw[0].size()), "The first line says which shell runs this", says("starts every program with #!/bin/bash. A file that others only load with “source” needs none."), "Add it", {textEdit(0, 0, 0, "#!/bin/bash\n")}, false);
        else if (count && !bash) add("shebang", 0, 0, int(code.raw[0].size()), "This guide is for bash", says("allows no other shell. For a script that has to run under plain sh, some of its advice ([[ ]], arrays) does not work."));
        if (count > 1 && code.raw[0].startsWith("#!") && !code.raw[1].trimmed().startsWith('#') && !(code.raw[1].trimmed().isEmpty() && code.raw.value(2).trimmed().startsWith('#')))
            add("header", 0, 0, int(code.raw[0].size()), "Say in a comment what this script does", says("wants one below the first line of every file."));
        width(80, says("allows 80 columns. A long path or address may run over."), Re("https?://|\\S{60}"));
        static const Re opener(R"(^\s*(?:if|elif|while|until|for|select)\b)"), named(R"(^(\s*)function\s+([\w:-]+)\s*(\(\s*\))?\s*(\{)?)"), spaced(R"(^(\s*)([\w:-]+)\s+\(\s*\))"), alone(R"(^\s*(?:function\s+)?([\w:-]+)\s*\(\s*\)$)"),
            ticks("`([^`\\\\]*)`"), test(R"((^|[;!(]\s*|\b(?:if|elif|while|until|then|do)\s+|&&\s*|\|\|\s*)\[ (.*?) \](?=\s|;|$))"), old(R"((?:^|[\s;(])(let|expr)\s|\$\[)"),
            split(R"(^(\s*)(local|readonly|export|declare)\s+(\w+)=(["]?\$\())"), piped(R"(\|\s*while\b)"), evals(R"((?:^|[;&|]\s*|\s)eval\s)"), changes(R"(^(\s*)cd\s+[^\s;&|]+$)"),
            stars(R"(^\s*(?:rm|cp|mv|cat|chmod|chown|grep|tar|wc|ls)\s(?:[^;|&]*\s)?(\*[\w.*]*)(?=\s|$))"), echoes(R"(^\s*(?:echo|printf)\s)"), leaves(R"(^\s*exit\s+(?:[1-9]|"?\$\?))");
        const bool strict = code.raw.contains(Re("^set\\s+-\\w*e")) || code.raw.filter(Re("^\\s*set\\s+(?:-\\w*e|-o errexit)")).size() > 0;
        bool functions = false, main = false;
        int after = -1;
        for (int l = 0; l < count; ++l) {
            const auto t = code.text[l].left(code.end(l));
            if (code.inside[l] || t.isEmpty()) continue;
            const auto lead = indent(l), body = t.trimmed();
            if (lead.contains('\t'))
                add("indent", l, 0, int(lead.size()), "Indent with spaces here, not a tab", says("indents by two spaces and never with tabs."), "Use spaces", {textEdit(l, 0, int(lead.size()), QString(lead).replace('\t', "  "))});
            const int up = code.before(l);
            if ((body == "then" || body == "do") && up >= 0 && opener.match(code.text[up]).hasMatch())
                add("then", l, int(lead.size()), int(t.size()), body + " goes on the line of its " + trimmed(up).section(Re("\\W"), 0, 0), says("writes “if …; then” and “for …; do”."), "Move it up",
                    up == l - 1 && code.comment[up] < 0 && !trimmed(up).endsWith('\\') ? QJsonArray{textEdit(up, code.end(up), l, int(lead.size()), trimmed(up).endsWith(';') ? " " : "; ")} : QJsonArray());
            if (const auto m = named.match(t); m.hasMatch() && m.captured(3).isEmpty())
                add("function", l, int(lead.size()), int(m.capturedEnd(2)), "Write a function as name() {", says("requires the parentheses. The word “function” can then go."), "Change it",
                    {textEdit(l, 0, int(m.capturedEnd()), lead + m.captured(2) + "()" + (m.captured(4).isEmpty() ? "" : " {"))});
            else if (const auto s = spaced.match(t); s.hasMatch() && s.captured(2) != "function")
                add("function", l, int(s.capturedStart(2)), int(s.capturedEnd()), "No space between a function's name and ()", says("writes it as one word: name()."), "Close it up", {textEdit(l, int(s.capturedStart(2)), int(s.capturedEnd()), s.captured(2) + "()")});
            if (body == "{" && up == l - 1 && alone.match(trimmed(up)).hasMatch())
                add("function", l, int(lead.size()), int(t.size()), "The { goes on the line of the function's name", says("requires it."), "Move it up", code.comment[up] < 0 ? QJsonArray{textEdit(up, code.end(up), l, int(t.size()), " {")} : QJsonArray());
            if (const auto m = Re(R"(^\s*(?:function\s+)?([\w:-]+)\s*(?:\(\s*\)|\{))").match(t); m.hasMatch() && t.contains(Re("\\(\\s*\\)|^\\s*function\\b"))) {
                functions = true;
                main = main || m.captured(1) == "main";
                if (m.captured(1).contains(Re("[A-Z]")))
                    add("naming", l, int(m.capturedStart(1)), int(m.capturedEnd(1)), "A function is named like_this", says("uses small letters, with _ between the words."));
            } else if (functions && lead.isEmpty() && !Re("^(?:[{})]|\\w+=|readonly|export|set|source|\\.)").match(body).hasMatch() && after < 0) after = l;
            each("command", l, ticks, "Write $( ) for the output of a command", says("prefers it to `…`: it can be nested, and nobody takes it for a quote."), "Use $( )", [&](const auto &m) { return "$(" + code.raw[l].mid(m.capturedStart(1), m.capturedLength(1)) + ")"; });
            each("test", l, test, "Test with [[ ]]", says("prefers it to [ ]: inside it a variable with spaces in it stays one piece."), "Use [[ ]]", [&](const auto &m) {
                const auto in = m.captured(2);
                if (!bash || in.contains(Re("\\s-[ao]\\s|\\\\|[=]\\s*\\$|<|>"))) return QString();
                return m.captured(1) + "[[ " + code.raw[l].mid(m.capturedStart(2), m.capturedLength(2)) + " ]]";
            });
            if (const auto m = old.match(t); m.hasMatch()) add("arithmetic", l, int(m.capturedStart()), int(m.capturedEnd()), "Count with (( )) or $(( ))", says("never uses let, expr or $[ ]."));
            if (const auto m = split.match(t); m.hasMatch() && l + 1 <= count)
                add("local", l, int(m.capturedStart(2)), int(m.capturedEnd(3)), "Declare first, then run the command", says("requires two statements: “" + m.captured(2) + "” always succeeds, so the command's own failure would be lost."),
                    "Split it", m.captured(2) == "local" ? QJsonArray{textEdit(l, 0, int(m.capturedEnd(3)), lead + "local " + m.captured(3) + "\n" + lead + m.captured(3))} : QJsonArray());
            if (const auto m = piped.match(t); m.hasMatch()) add("pipe", l, int(m.capturedStart()), int(m.capturedEnd()), "Variables set in this loop are lost after it", says("prefers “done < <(command)”: a pipe runs the loop in a shell of its own."));
            if (const auto m = evals.match(t); m.hasMatch()) add("eval", l, int(m.capturedStart()), int(m.capturedEnd()), "Do without eval", says("avoids it: it runs whatever its text turns out to be."));
            if (const auto m = changes.match(t); m.hasMatch() && !strict) add("check", l, int(lead.size()), int(t.size()), "What if cd fails?", says("always checks. Otherwise the next commands run in the wrong folder."), "Add || exit", {textEdit(l, int(t.size()), int(t.size()), " || exit")});
            if (const auto m = stars.match(t); m.hasMatch()) add("star", l, int(m.capturedStart(1)), int(m.capturedEnd(1)), "Write ./* for all files here", says("does: a file called -rf would otherwise be taken for an option."), "Add ./", {textEdit(l, int(m.capturedStart(1)), int(m.capturedStart(1)), "./")});
            if (const int next = code.after(l); echoes.match(t).hasMatch() && next == l + 1 && leaves.match(code.text[next]).hasMatch() && !t.contains('>') && !t.contains('|'))
                add("stderr", l, int(lead.size()), int(t.size()), "An error message goes to standard error", says("sends all of them there, so that they do not end up in the output of the program."), "Add >&2", {textEdit(l, int(t.size()), int(t.size()), " >&2")});
            quoting(l, t);
        }
        if (functions && !main && after >= 0)
            add("main", after, 0, code.end(after), "Put this into a function called main", says("requires one once a script has another function. The last line is then: main \"$@\"."));
    }
    void quoting(int l, const QString &t) {
        static const Re variable(R"(\$(?:\w+|\{[^}]*\}|@|\*))"), assignment(R"((?:^|[;&|({]|\b(?:then|do|else)\s)\s*(?:(?:local|readonly|export|declare)\s+(?:-\w+\s+)?)?\w+(?:\[[^\]]*\])?\+?=\S*$)"), list(R"(\b(?:in|case)\s+$)");
        int quote = 0;
        QChar in;
        for (auto it = variable.globalMatch(t); it.hasNext();) {
            const auto m = it.next();
            const int a = int(m.capturedStart()), b = int(m.capturedEnd());
            const auto left = t.left(a);
            for (; quote < a; ++quote)
                if (in.isNull() && (t[quote] == '"' || t[quote] == '\'')) in = t[quote];
                else if (t[quote] == in) in = QChar();
            if (!in.isNull() || m.captured(0).startsWith("${#") || assignment.match(left).hasMatch() || list.match(left).hasMatch() || left.endsWith('"')) continue;
            if (left.count("[[") > left.count("]]") || left.count("((") > left.count("))") || left.contains("<<<")) continue;
            const bool whole = (a == 0 || t[a - 1].isSpace() || t[a - 1] == '(') && (b == t.size() || t[b].isSpace() || QStringView(u";)|&").contains(t[b]));
            const bool all = m.captured(0) == "$@" || m.captured(0) == "$*";
            if (all) add("quotes", l, a, b, "Write \"$@\" to pass the arguments on", says("does: each one stays whole, spaces included."), "Use \"$@\"", whole ? QJsonArray{textEdit(l, a, b, "\"$@\"")} : QJsonArray());
            else if (left.trimmed().isEmpty()) continue;   // a command kept in a variable
            else add("quotes", l, a, b, "Put this variable in quotes", says("always does: a value with spaces would fall apart into several. If that is what you want, use an array."), "Add the quotes",
                     whole ? QJsonArray{textEdit(l, a, b, "\"" + m.captured(0) + "\"")} : QJsonArray(), false);
        }
    }

    // ---- Go --------------------------------------------------------------------------------------------------------
    void go() {
        static const Re name(R"(^\s*(?:func(?:\s*\([^)]*\))?|var|const|type)\s+(\w+)|^\s*(\w+)(?:\s*,\s*\w+)*\s*:=)"), initial(R"((?:^|[a-z])(Url|Http|Id|Json|Xml|Html|Api|Sql)(?=[A-Z]|$))"), receiver(R"(^func\s*\(\s*(self|this|me)\b)"),
            message(R"re((?:errors\.New|fmt\.Errorf)\("((?:[^"\\]|\\.)*)")re"), dot(R"(^\s*(?:import\s+)?\.\s+")"), other(R"(^\s*\}\s*else\s*\{$)"), dropped(R"(^\s*_\s*=\s*[\w.]+\()"), getter(R"(^func\s*\([^)]*\)\s*Get([A-Z]\w*)\(\s*\))"),
            exported(R"(^(?:func(?:\s*\([^)]*\))?|type)\s+([A-Z]\w*))"), wrapped(R"(^(\s*(?:\}\s*else\s+)?(?:if|for|switch)\s+)\((.*)\)(\s*\{)$)");
        for (int l = 0; l < count; ++l) {
            const auto t = code.text[l].left(code.end(l));
            const auto &raw = code.raw[l];
            if (t.isEmpty() || code.inside[l]) continue;
            const auto lead = indent(l);
            if (lead.contains(' ') && brace(l))
                add("indent", l, 0, int(lead.size()), "Indent with a tab here", "gofmt writes every Go file that way, so nobody has to discuss it.", "Use tabs", {textEdit(l, 0, int(lead.size()), QString(qMax(1, columns(lead, 4) / 4), '\t'))});
            if (t.endsWith(';')) add("semicolon", l, int(t.size()) - 1, int(t.size()), "Go needs no semicolon here", "Effective Go: they stay only in the head of a for loop, or between statements on one line.", "Remove it", {textEdit(l, int(t.size()) - 1, int(t.size()), "")});
            if (const auto m = wrapped.match(t); m.hasMatch() && closing(t, int(m.capturedStart(2)) - 1) == int(m.capturedEnd(2)))
                add("parentheses", l, int(m.capturedStart(2)) - 1, int(m.capturedEnd(2)) + 1, "No parentheses around the condition", "Effective Go: if, for and switch have none. The { } are always there instead.", "Remove them",
                    {textEdit(l, int(m.capturedStart(2)) - 1, int(m.capturedStart(2)), ""), textEdit(l, int(m.capturedEnd(2)), int(m.capturedEnd(2)) + 1, "")});
            if (const auto m = name.match(t); m.hasMatch()) {
                const int which = m.captured(1).isEmpty() ? 2 : 1, at = int(m.capturedStart(which));
                const auto word = m.captured(which);
                if (word.contains(Re("\\w_\\w")) && !word.contains(Re("^(?:Test|Benchmark|Example|Fuzz)")))
                    add("naming", l, at, at + int(word.size()), "Go joins words with capitals: likeThis", "Effective Go uses MixedCaps or mixedCaps, not underscores. That holds for constants too: maxLength.");
                else if (const auto i = initial.match(word); i.hasMatch())
                    add("naming", l, at + int(i.capturedStart(1)), at + int(i.capturedEnd(1)), "Write " + i.captured(1).toUpper() + " in capitals", says("keep short forms in one case: serveHTTP, userID, or url at the start of a name."));
            }
            if (const auto m = receiver.match(t); m.hasMatch()) add("receiver", l, int(m.capturedStart(1)), int(m.capturedEnd(1)), "Name the receiver after its type", says("use one or two letters of it, such as c for Client, and never self, this or me."));
            if (const auto m = message.match(raw); m.hasMatch()) {
                const auto text = m.captured(1);
                if (text.size() > 1 && ((text[0].isUpper() && text[1].isLower()) || QStringView(u".!").contains(text.back())))
                    add("error", l, int(m.capturedStart(1)), int(m.capturedEnd(1)), "An error text starts small and ends without a full stop", says("give the reason: it is printed in the middle of another sentence. Names keep their capital."));
            }
            if (dot.match(raw).hasMatch()) add("import", l, int(lead.size()), int(raw.size()), "Do not import with a dot", says("forbid it: nobody can tell where a name comes from."));
            if (const int up = code.before(l); other.match(t).hasMatch() && up >= 0 && Re("^(?:return|break|continue|goto|panic)\\b").match(trimmed(up)).hasMatch())
                add("else-after", l, int(t.indexOf("else")), int(t.indexOf("else")) + 4, "No else is needed after a " + trimmed(up).section(Re("\\W"), 0, 0), says("keep the normal way through at the left edge and only the exceptions indented."));
            if (dropped.match(t).hasMatch()) add("error", l, int(lead.size()), int(t.size()), "Do not throw an error away", says("ask you to handle it, return it, or stop if it really cannot go on."));
            if (const auto m = getter.match(t); m.hasMatch()) add("getter", l, int(m.capturedStart(1)) - 3, int(m.capturedEnd(1)), "Call it " + m.captured(1) + ", without Get", "Effective Go: the capital letter already says that it is for others to use.");
            if (const auto m = exported.match(t); m.hasMatch()) {
                const auto above = code.raw.value(l - 1).trimmed();
                if (!above.startsWith("//") && !above.endsWith("*/")) add("doc", l, int(m.capturedStart(1)), int(m.capturedEnd(1)), "Say what " + m.captured(1) + " does", says("want a comment above every name others can use. It begins with the name: // " + m.captured(1) + " …"));
                else if (above.startsWith("// ")) {
                    int top = l - 1;
                    while (top > 0 && code.raw[top - 1].trimmed().startsWith("//")) --top;
                    if (!code.raw[top].mid(3).contains(Re("^(?:(?:A|An|The) )?" + m.captured(1) + "\\b")) && !code.raw[top].startsWith("//go:"))
                        add("doc", top, 0, int(code.raw[top].size()), "Begin the comment with " + m.captured(1), says("do, so that it reads as a sentence and a search finds it."));
                }
            }
        }
    }
    bool brace(int line) const {   // inside some block, and not a line that continues another
        const int up = code.before(line);
        return up >= 0 && Re("[{};(,]$|^(?:case|default)\\b|[\\w)\"'\\]]$").match(trimmed(up)).hasMatch();
    }

    // ---- Rust ------------------------------------------------------------------------------------------------------
    void rust() {
        trailing(says("allows none, in comments too."));
        leadingTabs(4, says("indents with four spaces."));
        static const Re function(R"(\bfn\s+(\w+))"), type(R"(\b(struct|enum|trait|union|type)\s+(\w+))"), constant(R"(\b(const|static)\s+(?!mut\b|fn\b|unsafe\b|_)(\w+)\s*:)"), local(R"(\blet\s+(?:mut\s+)?(\w+)\b(?!\s*(?:\(|\{|::)))"), getter(R"(\bfn\s+(get_(\w+))\s*\(\s*&(?:'\w+\s+)?self\s*\))"),
            derive(R"(^\s*#\[derive\((.*)\)\]$)"), block(R"(^(\s*)/\*(?![*!])\s*(.*?)\s*\*/\s*$)");
        int empty = 0;
        for (int l = 0; l < count; ++l) {
            const auto &raw = code.raw[l];
            const auto t = code.text[l].left(code.end(l));
            if (raw.trimmed().isEmpty() && !code.inside[l]) {
                if (++empty == 2 && l + 1 < count) add("blank", l, 0, 0, "One empty line is enough", says("puts none or one between items."), "Remove it", {textEdit(l, 0, l + 1, 0, "")});
                continue;
            }
            empty = 0;
            const int at = code.comment[l];
            const bool only = t.isEmpty() && at >= 0;
            const int wide = columns(raw), text = wide - columns(indent(l));
            if (wide > 100 || (only && text > 80))
                add("width", l, only ? 80 : 100, int(raw.size()), only ? QString("This comment is %1 columns wide; the limit is 80").arg(text) : QString("This line is %1 columns wide; the limit is 100").arg(wide), says(only ? "keeps comments to 80 columns, without their indentation." : "allows 100 columns."));
            if (const auto m = Re("//(?![/!])(\\S)").match(raw); at >= 0 && m.hasMatch() && m.capturedStart() == at)
                add("comment", l, at, int(raw.size()), "A space goes after //", says("puts one there."), "Add the space", {textEdit(l, at + 2, at + 2, " ")});
            if (const auto m = block.match(raw); m.hasMatch() && only)
                add("comment", l, at, int(raw.size()), "Write a comment with //", says("prefers it to /* */."), "Use //", {textEdit(l, 0, int(raw.size()), m.captured(1) + "// " + m.captured(2))});
            if (code.inside[l]) continue;
            const auto snake = [&](const QRegularExpressionMatch &m, int g, const QString &what) {
                if (m.hasMatch() && m.captured(g).contains(Re("[A-Z]")))
                    add("naming", l, int(m.capturedStart(g)), int(m.capturedEnd(g)), what + " is named like_this", says("uses small letters, with _ between the words."));
            };
            snake(function.match(t), 1, "A function");
            snake(local.match(t), 1, "A variable");
            if (const auto m = type.match(t); m.hasMatch() && (m.captured(2)[0].isLower() || m.captured(2).contains(Re("\\w_\\w"))))
                add("naming", l, int(m.capturedStart(2)), int(m.capturedEnd(2)), "A type is named LikeThis", says("starts every word with a capital. A short form counts as one word: Uuid, not UUID."));
            if (const auto m = constant.match(t); m.hasMatch() && m.captured(2).toUpper() != m.captured(2))
                add("naming", l, int(m.capturedStart(2)), int(m.capturedEnd(2)), "A constant is named LIKE_THIS", says("uses capitals, with _ between the words."));
            if (const auto m = getter.match(t); m.hasMatch() && !m.captured(2).endsWith("_mut")) add("getter", l, int(m.capturedStart(1)), int(m.capturedEnd(1)), "Call it " + m.captured(2) + ", without get_", "Rust's naming guidelines leave the prefix out: v.first(), not v.get_first().");
            if (const auto m = derive.match(t); m.hasMatch() && l > 0)
                if (const auto up = derive.match(code.text[l - 1].left(code.end(l - 1))); up.hasMatch())
                    add("derive", l, 0, int(t.size()), "One derive holds all the names", says("allows only a single one."), "Join them", {textEdit(l - 1, int(up.capturedEnd(1)), l, int(m.capturedStart(1)), ", ")});
        }
        lastComma(false, says("ends the last item with one when a new line follows. Adding an item later then changes one line, not two."));
    }

    // ---- JavaScript ------------------------------------------------------------------------------------------------
    void javascript() {
        trailing(says("forbids them."));
        leadingTabs(2, says("indents by two spaces and never with tabs."));
        width(80, says("allows 80 columns, except for imports."), Re("^\\s*(?:import|export\\s.*\\bfrom)\\b|https?://"));
        static const Re keyword(R"(\b(if|for|while|switch|catch)\()"), open(R"(\)\{)"), var(R"(^(\s*(?:for\s*\(\s*)?)var\b)"), several(R"(^\s*(?:let|const|var)\s+\w+\s*(?:=\s*[^,(\[{]*)?,\s*\w+\s*(?:=|;|,))"), equal(R"((?<![=!<>])(==|!=)(?!=)\s*(\w*))"),
            array(R"(\bnew\s+Array\(([^)]*)\))"), object(R"(\bnew\s+Object\(\s*\))"), evals(R"((?<![\w.])eval\()"), with(R"(^\s*with\s*\()"), body(R"(^\s*(?:\}\s*)?(?:else\s+)?(?:if|for|while)\b)"), statement(R"(^\s*(?:const|let|var|return|throw|break|continue|import|export\s+\*|[\w$.]+\s*=[^=>]|[\w$][\w$.]*\())"),
            named(R"(\bfunction\s*\*?\s*(\w+)|^\s*(?:let|const|var)\s+(\w+)\s*=)"), classes(R"(\bclass\s+(\w+))");
        QList<QChar> brackets;
        for (int l = 0; l < count; ++l) {
            const auto t = code.text[l].left(code.end(l));
            const auto &raw = code.raw[l];
            const auto lead = indent(l);
            const bool from = brackets.isEmpty() || brackets.last() == '{';
            const auto depthBefore = brackets.size();
            for (const QChar c : t)
                if (QStringView(u"([{").contains(c)) brackets << c;
                else if (QStringView(u")]}").contains(c) && !brackets.isEmpty()) brackets.removeLast();
            if (t.isEmpty() || code.inside[l]) continue;
            each("keyword", l, keyword, "A space goes between the word and its (", says("puts one after if, for, while and the like."), "Add the space", [](const auto &m) { return m.captured(1) + " ("; });
            each("brace", l, open, "A space goes before {", says("puts one there."), "Add the space", [](const auto &) { return QString(") {"); });
            each("comma", l, Re(R"(,(?=[^\s)\]}]))"), "A space goes after a comma", says("puts one after it and none before."), "Add the space", [](const auto &) { return QString(", "); });
            each("var", l, var, "Use const, or let when it changes", says("does not allow var: its name is visible in the whole function, even above this line."), "Use let", [](const auto &m) { return m.captured(1) + "let"; }, false);
            if (several.match(t).hasMatch()) add("one-line", l, int(lead.size()), int(t.size()), "Declare one variable to a line", says("asks for a separate const or let for each."));
            each("equal", l, equal, "Compare with three signs", says("uses === and !==: == turns the values into each other's kind first, so \"0\" == 0. Only == null is allowed."), "Use the long form",
                 [](const auto &m) { return m.captured(2) == "null" ? QString() : m.captured(1) + "=" + m.captured(0).mid(2); }, false);
            if (const auto m = array.match(t); m.hasMatch() && m.captured(1).contains(',')) add("literal", l, int(m.capturedStart()), int(m.capturedEnd()), "Write the array as […]", says("does: new Array(3) is three empty places, new Array(3, 4) two numbers."), "Use [ ]",
                {textEdit(l, int(m.capturedStart()), int(m.capturedEnd()), "[" + raw.mid(m.capturedStart(1), m.capturedLength(1)) + "]")});
            each("literal", l, object, "Write an empty object as {}", says("does not use the constructor."), "Use {}", [](const auto &) { return QString("{}"); });
            if (const auto m = evals.match(t); m.hasMatch()) add("eval", l, int(m.capturedStart()), int(m.capturedEnd()), "Do without eval", says("forbids it: it runs whatever its text turns out to be."));
            if (with.match(t).hasMatch()) add("with", l, int(lead.size()), int(lead.size()) + 4, "Do without with", says("forbids it: nobody can tell which object a name belongs to."));
            // a text in "…" that has no quote inside
            QJsonArray quotes;
            int first = -1;
            for (int i = 0; i < t.size(); ++i)
                if (t[i] == '"') {
                    const int end = int(t.indexOf('"', i + 1));
                    if (end < 0) break;
                    const auto inner = raw.mid(i + 1, end - i - 1);
                    if (!inner.contains('\'') && !inner.contains('\\')) {
                        if (first < 0) first = i;
                        quotes.append(textEdit(l, i, i + 1, "'"));
                        quotes.append(textEdit(l, end, end + 1, "'"));
                    }
                    i = end;
                }
            if (first >= 0) add("quotes", l, first, int(t.indexOf('"', first + 1)) + 1, "Put text in single quotes", says("uses '…', and `…` for text with values in it."), "Use '…'", quotes);
            // bodies without braces
            const int next = code.after(l);
            if (const int p = int(t.indexOf('(')); body.match(t).hasMatch() && p > 0 && closing(t, p) == t.size() - 1 && next == l + 1 && !trimmed(next).startsWith('{') && !trimmed(l).startsWith("} while")) {
                const bool simple = trimmed(next).endsWith(';') && !body.match(code.text[next]).hasMatch() && !trimmed(code.after(next)).startsWith("else") && code.comment[l] < 0 && code.comment[next] < 0;
                add("braces", l, int(t.size()) - 1, int(t.size()), "The body goes in { }", says("requires them, even for one statement. Only a short if that fits on one line may do without."), "Add them",
                    simple ? QJsonArray{textEdit(l, int(t.size()), int(t.size()), " {"), textEdit(next, int(code.raw[next].size()), int(code.raw[next].size()), "\n" + lead + "}")} : QJsonArray());
            }
            // the semicolon at the end of a statement
            if (from && brackets.size() == depthBefore && statement.match(t).hasMatch() && !body.match(t).hasMatch() && !QStringView(u";{},([=+-*/%&|?:.<>\\").contains(t.back()) &&
                (next < 0 || !Re("^[.,+\\-*/%?:&|=<>)(\\[`{]|^(?:instanceof|in)\\b").match(trimmed(next)).hasMatch()) && !Re("^\\s*(?:return|throw)$").match(t).hasMatch() && !Re("^\\s*(?:async|get|set|static)\\b").match(t).hasMatch())
                add("semicolon", l, int(t.size()) - 1, int(t.size()), "A semicolon ends every statement", says("requires it: JavaScript guesses where they are missing, and now and then it guesses wrong."), "Add it", {textEdit(l, int(t.size()), int(t.size()), ";")});
            if (const auto m = named.match(t); m.hasMatch()) {
                const int g = m.captured(1).isEmpty() ? 2 : 1;
                if (m.captured(g).contains(Re("[a-z0-9]_[a-z0-9]")))
                    add("naming", l, int(m.capturedStart(g)), int(m.capturedEnd(g)), "Join words with capitals: likeThis", says("writes functions and variables that way, and constants LIKE_THIS."));
            }
            if (const auto m = classes.match(t); m.hasMatch() && m.captured(1)[0].isLower()) add("naming", l, int(m.capturedStart(1)), int(m.capturedEnd(1)), "A class is named LikeThis", says("starts every word with a capital."));
        }
        fallThrough("add it, or the comment // fall through.", says("marks it with “// fall through”."));
        lastComma(true, says("puts one after the last item when a new line follows. Adding an item later then changes one line, not two."));
    }
    // a list over several lines whose last item has no comma
    void lastComma(bool js, const QString &why) {
        struct Bracket { QChar c; int line, column; };
        QList<Bracket> stack;
        for (int l = 0; l < count; ++l) {
            const auto &t = code.text[l];
            for (int i = 0; i < t.size(); ++i) {
                const QChar c = t[i];
                if (QStringView(u"([{").contains(c)) stack << Bracket{c, l, i};
                else if (QStringView(u")]}").contains(c)) {
                    if (stack.isEmpty()) return;
                    const auto open = stack.takeLast();
                    if (open.line == l || !t.left(i).trimmed().isEmpty() || !code.text[open.line].mid(open.column + 1).trimmed().isEmpty()) continue;
                    const auto left = code.text[open.line].left(open.column).trimmed();
                    const QChar before = left.isEmpty() ? QChar(' ') : left.back();
                    bool items;
                    if (js) items = open.c == '[' ? !before.isLetterOrNumber() && before != ')' && before != ']' : open.c == '{' && (QStringView(u"=(,:[?").contains(before) || left.endsWith("return")) && !left.endsWith("=>");
                    else items = (open.c == '(' && (before.isLetterOrNumber() || before == '>' || before == '_') && !Re("\\b(?:if|while|match|return|in|for|let|fn)$").match(left).hasMatch()) || (open.c == '[' && !before.isLetterOrNumber() && before != '!' && before != '#');
                    const int up = code.before(l);
                    if (!items || up <= open.line - 1 || up < 0) continue;
                    const int end = code.end(up);
                    const auto last = trimmed(up);
                    if (end == 0 || QStringView(u",;([{").contains(code.text[up][end - 1]) || last.startsWith("...") || last.startsWith("..")) continue;
                    add("last-comma", up, end - 1, end, "A comma goes after the last item too", why, "Add it", {textEdit(up, end, end, ",")});
                }
            }
        }
    }

public:
    StyleCheck(const Convention &c, const QStringList &lines, const QString &file) : style(c), code(readCode(c.language, lines)), path(file) {}
    QList<Note> run() {
        if (style.language == "c" || style.language == "cpp") c();
        else if (style.language == "python") python();
        else if (style.language == "shellscript") shell();
        else if (style.language == "go") go();
        else if (style.language == "rust") rust();
        else if (style.language == "javascript") javascript();
        std::stable_sort(notes.begin(), notes.end(), [](const Note &a, const Note &b) { return a.line != b.line ? a.line < b.line : a.from < b.from; });
        gather();
        return notes;
    }
};

inline QList<Note> departures(const Convention &c, const QStringList &lines, const QString &path = {}) {
    return StyleCheck(c, lines, path).run();
}

} // namespace weles
