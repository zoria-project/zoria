// SPDX-License-Identifier: MPL-2.0
// The words for errors and the writing conventions, without a window: every rule on a file that breaks it, silence on a
// file that keeps it, and fixes that end, repeat to nothing and leave the program's meaning alone.
#include "../src/weles_lines.hpp"
#include "../src/weles_plain.hpp"
#include "../src/weles_style.hpp"
#include <QtCore>

using namespace weles;
static void check(bool ok, const QString &what) {
    if (!ok) qFatal("%s", qPrintable(what));
}
static QStringList applied(const QStringList &lines, const QJsonArray &edits) {
    auto text = lines.join('\n');
    const auto at = [&](const QJsonObject &p) {
        int n = 0;
        for (int i = 0; i < p["line"].toInt(); ++i) n += int(lines[i].size()) + 1;
        return n + p["character"].toInt();
    };
    QList<std::tuple<int, int, QString>> list;
    for (auto v : edits) {
        const auto e = v.toObject(), r = e["range"].toObject();
        list.append({at(r["start"].toObject()), at(r["end"].toObject()), e["newText"].toString()});
    }
    std::stable_sort(list.begin(), list.end(), [](auto &a, auto &b) { return std::get<0>(a) > std::get<0>(b); });
    for (const auto &[a, b, s] : list) text.replace(a, b - a, s);
    return text.split('\n');
}
static QStringList read(const QString &name) {
    QFile f("tests/styles/" + name);
    check(f.open(QIODevice::ReadOnly), "cannot open " + name);
    return QString::fromUtf8(f.readAll()).split('\n');
}

static void styles() {
    struct Case { QString key, bad, good; QStringList rules; };
    const QList<Case> cases{
        {"openbsd", "bad.c", "good.c", {"includes", "typedef", "member", "prototype", "type-line", "function-brace", "indent", "return", "unsigned", "allocation", "initial",
                                        "keyword", "operator", "else", "brace", "sizeof", "case", "inside", "fall-through", "call", "boolean", "cast", "trailing"}},
        {"linux", "bad.c", "good-linux.c", {"typedef", "function-brace", "indent", "allocation", "keyword", "operator", "else", "brace", "sizeof", "case", "inside", "fall-through", "trailing"}},
        {"gnu", "bad.c", "good-gnu.c", {"call", "type-line", "function-brace", "keyword"}},
        {"llvm", "bad.cpp", "good.cpp", {"includes", "using", "namespace", "call", "indent", "naming", "increment", "single", "keyword", "else-after", "endl", "assert", "comment"}},
        {"pep8", "bad.py", "good.py", {"comment", "import", "operator", "blank", "naming", "inside", "named", "before", "indent", "none", "compound", "comma", "call", "self", "isinstance",
                                       "except", "lambda", "true"}},
        {"google-shell", "bad.sh", "good.sh", {"function", "naming", "indent", "local", "quotes", "main", "test", "then", "stderr", "command", "arithmetic", "star", "pipe", "check"}},
        {"go", "bad.go", "good.go", {"import", "doc", "receiver", "getter", "indent", "parentheses", "semicolon", "else-after", "naming", "error"}},
        {"rust", "bad.rs", "good.rs", {"naming", "comment", "derive", "blank", "indent", "last-comma", "getter"}},
        {"google-js", "bad.js", "good.js", {"var", "quotes", "semicolon", "one-line", "keyword", "equal", "braces", "naming", "comma", "brace", "indent", "literal", "last-comma", "fall-through"}},
    };
    check(cases.size() == conventions().size(), "a convention without a test");
    for (const auto &c : cases) {
        const auto style = convention(c.key);
        check(style, c.key);
        QSet<QString> found;
        for (const auto &n : departures(*style, read(c.bad), c.bad)) {
            found << n.rule;
            check(!n.say.isEmpty() && !n.why.isEmpty() && n.edits.isEmpty() == n.button.isEmpty(), c.key + ": half a note for " + n.rule);
        }
        for (const auto &rule : c.rules) check(found.contains(rule), c.key + " misses " + rule);
        for (const auto &n : departures(*style, read(c.good), c.good))
            check(false, QString("%1: %2:%3 is right, yet: %4").arg(c.key, c.good).arg(n.line + 1).arg(n.say));
        auto lines = read(c.bad);              // every change that is certain, one after the other
        int steps = 0;
        for (bool more = true; more; ++steps) {
            more = false;
            for (const auto &n : departures(*style, lines, c.bad))
                if (n.sure && !n.edits.isEmpty()) {
                    const auto next = applied(lines, n.edits);
                    check(next != lines, c.key + ": a fix that changes nothing, " + n.rule);
                    lines = next;
                    more = true;
                    break;
                }
            check(steps < 300, c.key + ": the fixes never end");
        }
    }
}

static void words() {
    struct Case { QString lang, message; int line, column; QStringList before; QString say, button; QStringList after; };
    const QList<Case> cases{
        {"python", "SyntaxError: expected ':'", 0, 13, {"for i in x   # all", "    print(i)"}, "colon", "Add the colon", {"for i in x:   # all", "    print(i)"}},
        {"python", "IndentationError: expected an indented block after 'if' statement on line 1", 1, 0, {"if x:", "print(x)"}, "indented", "Indent it", {"if x:", "    print(x)"}},
        {"python", "NameError: name 'math' is not defined. Did you forget to import 'math'?", 0, 0, {"print(math.pi)"}, "math", "Import math", {"import math", "", "print(math.pi)"}},
        {"python", "ZeroDivisionError: division by zero", 0, 0, {"1 / 0"}, "zero", "", {}},
        {"c", "expected ';' after expression", 1, 14, {"int main(void) {", "    puts(\"a;\")", "}"}, "semicolon", "Add the semicolon", {"int main(void) {", "    puts(\"a;\");", "}"}},
        {"c", "expected ‘;’ before ‘return’", 2, 4, {"int main(void) {", "    int x = 1", "    return x;", "}"}, "semicolon", "Add the semicolon",
         {"int main(void) {", "    int x = 1;", "    return x;", "}"}},
        {"c", "Use of undeclared identifier 'missing'", 0, 0, {"missing;"}, "missing", "", {}},
    };
    for (const auto &c : cases) {
        const auto p = explain(c.lang, c.message, c.line, c.column, c.before);
        check(p.known() && p.say.contains(c.say, Qt::CaseInsensitive), c.message + " → " + p.say);
        check(p.button == c.button, c.message + " offers " + p.button);
        if (!c.after.isEmpty()) check(applied(c.before, p.edits) == c.after, c.message + " made\n" + applied(c.before, p.edits).join('\n'));
        check(explain(c.lang, c.message, c.line, c.column, {}, false).known(), "words without the file: " + c.message);
    }
    check(!explain("python", "SyntaxError: something nobody has seen", 0, 0, {"x"}).known(), "an unknown error is left as it is");
    check(!explain("rust", "expected ';'", 0, 0, {"x"}).known(), "no words for a language without a table");

    const auto trace = faultIn("python", "Traceback (most recent call last):\n  File \"/home/a/work/x.py\", line 7, in <module>\n    json.loads(\"\")\n    ~~~~~~~~~~^^^^\n"
                                         "  File \"/usr/lib/python3.14/json/decoder.py\", line 3, in decode\n    raise x\njson.decoder.JSONDecodeError: Expecting value\n", "/home/a/work");
    check(trace.file.endsWith("x.py") && trace.line == 6, "the traceback's own file");
    const auto built = faultIn("c", "a.c: In function 'main':\na.c:3:5: warning: unused variable 'x' [-Wunused-variable]\na.c:9:2: error: expected ';' before '}' token\n", "/tmp");
    check(built.line == 8 && !built.warning, "an error before a warning");
}

static void lines() {
    const auto c = lineChanges({"a", "b", "c", "d"}, {"a", "x", "c", "d", "e"});
    check(c.lines == QList<int>({1, 4}) && c.cuts.isEmpty(), "changed and added lines");
    const auto cut = lineChanges({"a", "b", "c"}, {"a", "c"});
    check(cut.lines.isEmpty() && cut.cuts == QList<int>({1}), "a line cut out");
    check(lineChanges({"a"}, {"a"}).isEmpty(), "nothing changed");
}

int main() {
    lines();
    words();
    styles();
    puts("the words for errors and the writing conventions: ok");
}
