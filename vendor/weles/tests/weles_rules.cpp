// SPDX-License-Identifier: MPL-2.0
// The words for errors and the writing conventions, without a window: every rule on a file that breaks it, silence on a
// file that keeps it, and fixes that end, repeat to nothing and leave the program's meaning alone.
#include "../src/weles_git.hpp"
#include "../src/weles_project.hpp"
#include "../src/weles_replace.hpp"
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

// changes taken one by one: any choice of them, put into the old text, is recognised again
static void changes() {
    QRandomGenerator dice(7);
    const auto text = [&](int n) {
        QStringList l;
        for (int i = 0; i < n; ++i) l << QString(QChar('a' + dice.bounded(4)));   // few letters: many lines alike
        return l;
    };
    for (int round = 0; round < 4000; ++round) {
        const auto a = text(dice.bounded(14)), b = text(dice.bounded(14));
        const auto list = hunks(a, b);
        check(withHunks(a, b, list, QList<bool>(list.size(), true)) == b && withHunks(a, b, list, QList<bool>(list.size(), false)) == a, "all of it, none of it");
        QList<bool> some;
        for (int i = 0; i < list.size(); ++i) some << bool(dice.bounded(2));
        const auto part = withHunks(a, b, list, some);
        const auto found = hunksIn(a, b, list, part);
        check(found && found->size() == list.size() && withHunks(a, b, list, *found) == part, "some of it, found again");
        check(!hunksIn(a, b, list, part + QStringList{"other"}), "a text that is neither");
    }
    const auto status = statusFrom(QByteArray("## main...origin/main [ahead 1]\0 M a b.c\0M  in.c\0MM half.c\0?? new.txt\0D  gone.c\0UU both.c\0", 88));
    check(status.branch == "main" && !status.unborn && status.files.size() == 6, "a status");
    check(status.files[0].path == "a b.c" && status.files[0].in == Changed::Out && status.files[1].in == Changed::All && status.files[2].in == Changed::Part, "what is in");
    check(status.files[3].fresh && status.files[4].gone && status.files[4].in == Changed::All && status.files[5].conflict, "what kind");
    check(statusFrom(QByteArray("## No commits yet on trunk\0", 27)).branch == "trunk" && statusFrom("## HEAD (no branch)").branch.isEmpty(), "a branch without commits, and none");
    const auto n = placesIn(QByteArray("diff --git a/x y b/x y\n--- a/x y\t\n+++ b/x y\t\n@@ -1 +1 @@\n--- a/fake\n+++ b/fake\n@@ -9 +9 @@\ndiff --git a/z b/z\n--- a/z\n+++ /dev/null\n@@ -1 +0,0 @@\n"));
    check(n.size() == 2 && n["x y"] == 2 && n["z"] == 1, "places in each file");
}

static void replacing() {
    const auto change = [](const QByteArray &bytes, const QString &pattern, const QString &with, bool regex) {
        QList<QPair<Place, QString>> list;
        for (const auto &p : placesIn(linesOf(bytes), QRegularExpression(pattern), true, 100)) list.append({p, expanded(p.match, with, regex)});
        return rewritten(bytes, list);
    };
    check(change("a total, total\nno\ntotal", "total", "sum", false) == QByteArray("a sum, sum\nno\nsum"), "every place, the last line kept without an end");
    check(change("\xef\xbb\xbftotal\r\nx total\r\n", "total$", "sum\\n", true) == QByteArray("\xef\xbb\xbfsum\r\n\r\nx sum\r\n\r\n"), "the mark and the line ends stay");
    check(change("f(a, b)", "(\\w), (\\w)", "$2, \\1", true) == QByteArray("f(b, a)"), "groups");
    check(change("cost", "cost", "$1", false) == QByteArray("$1"), "a dollar is a dollar outside a pattern");
    check(change("zażółć total", "total", "", false) == QByteArray("zażółć "), "nothing in its place");
    const auto places = placesIn({"one total"}, QRegularExpression("total"), true, 9);
    check(!rewritten("one  total", {{places[0], "sum"}}) && !rewritten("", {{places[0], "sum"}}), "a line that moved on is left alone");
    check(!rewritten("one total\n\xff", {{places[0], "sum"}}), "not UTF-8: left alone");
}

static void projects() {
    const auto yes = [](const char *glob, const char *path) { check(globMatches(glob, path), QString("%1 names %2").arg(glob, path)); };
    const auto no = [](const char *glob, const char *path) { check(!globMatches(glob, path), QString("%1 does not name %2").arg(glob, path)); };
    yes("*", "a/b.c"); yes("*.c", "a/b.c"); no("*.c", "b.cpp"); no("*.c", "b.C"); yes("a/*.c", "a/b.c"); no("a/*.c", "a/x/b.c"); no("a/*.c", "z/a/b.c");
    yes("/b.c", "b.c"); no("/b.c", "a/b.c"); yes("a/**/z.c", "a/z.c"); yes("a/**/z.c", "a/b/c/z.c"); yes("a/**", "a/b/c"); yes("/**/a", "a"); yes("/**/a", "b/c/a"); yes("Makefile", "x/Makefile");
    yes("?.c", "a.c"); no("a?b", "a/b"); yes("[ab].c", "b.c"); no("[ab].c", "c.c"); yes("[!ab].c", "c.c"); no("[!ab].c", "a.c"); yes("[*?].c", "*.c"); no("[*?].c", "x.c");
    yes("*.{c,h}", "a.h"); yes("*.{c,h,}", "a."); yes("{a,b{c,d}}", "bd"); no("{a,b{c,d}}", "b"); yes("{x}.c", "{x}.c"); no("{x}.c", "x.c"); yes("{a,b.c", "{a,b.c"); yes("a}b", "a}b");
    yes("n{1..12}", "n12"); no("n{1..12}", "n13"); no("n{1..12}", "n07"); yes("{-3..2}", "-2"); yes("{a,{1..3}}", "a"); no("{a,{1..3}}", "4"); yes("\\*.c", "*.c"); no("\\*.c", "a.c");
    yes("a.b(c)|+^$", "a.b(c)|+^$"); no("a/", "a/b"); yes("żółw*", "x/żółw 1.txt"); no("[ab", "a"); yes("[ab", "[ab");
    QElapsedTimer clock;
    clock.start();
    no(QByteArray("*a").repeated(400) + "b", QByteArray(4000, 'a'));
    check(clock.elapsed() < 2000, "a pattern full of stars does not hold the window up");

    QMap<QString, QString> props;
    check(readEditorConfig("\xef\xbb\xbf# top\r\nROOT = True\r\nindent_size = 9\r\n[*.c]\r\nIndent_Style=TAB\r\nnonsense\r\n=x\r\n[*.c] ; said again\r\ntab_width = 4 # four\r\n[broken\r\ntab_width = 7\r\n", "a.c", props), "the topmost");
    check(props == QMap<QString, QString>{{"indent_style", "TAB"}, {"tab_width", "4"}}, "keys, comments, a line and a name that cannot be read");
    check(!readEditorConfig("[*]\nroot = true\n", "a.c", props), "root counts only before the first name");
    const auto p = [](QMap<QString, QString> m) { return projectFrom(m); };
    auto one = p({{"indent_style", "Tab"}, {"tab_width", "3"}, {"indent_size", "tab"}, {"end_of_line", "CRLF"}, {"charset", "utf-8-bom"}, {"max_line_length", "off"}});
    check(one.tabs == true && one.indent == 3 && one.tab == 3 && one.crlf == true && one.bom == true && one.longest == 0 && !one.trim && !one.newline, "every value");
    one = p({{"indent_size", "2"}, {"tab_width", "8"}, {"trim_trailing_whitespace", "false"}});
    check(!one.tabs && one.indent == 2 && one.tab == 8 && one.trim == false, "two widths");
    check(p({{"indent_size", "6"}}).tab == 6 && p({{"indent_size", "0"}, {"tab_width", "-1"}, {"indent_style", "both"}, {"end_of_line", "cr"}, {"indent_size ", "99"}}) == Project{}, "what cannot be followed is left out");
    check(p({{"indent_style", "unset"}, {"charset", "UNSET"}, {"max_line_length", "unset"}}) == Project{} && p({{"charset", "latin1"}}).charset == "latin1", "unset, and a charset out of reach");

    QTemporaryDir tmp;
    const auto put = [&](const QString &name, const QByteArray &bytes) {
        QDir().mkpath(QFileInfo(tmp.filePath(name)).path());
        QFile f(tmp.filePath(name));
        check(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size(), "a file for the test");
    };
    put(".editorconfig", "root = true\n[*]\nindent_style = space\nindent_size = 4\nend_of_line = lf\n[sub/*.c]\ntrim_trailing_whitespace = true\n");
    put("sub/.editorconfig", "[*.c]\nindent_size = 2\nend_of_line = unset\n");
    put("sub/own/.editorconfig", "root = true\n");
    check(projectOf("/a.c").files.isEmpty() && projectOf("/not/a folder/at all/a.c").files.isEmpty(), "up to the top, and no further");
    const auto near = projectOf(tmp.filePath("sub/a.c"));
    check(near.tabs == false && near.indent == 2 && !near.crlf && near.trim == true && near.files.size() == 2 && near.files[0].endsWith("/sub/.editorconfig"), "the nearest wins, and the rest still counts");
    check(projectOf(tmp.filePath("sub/a.h")).indent == 4 && projectOf(tmp.filePath("sub/a.h")).files.size() == 1, "one that says nothing is not named");
    check(projectOf(tmp.filePath("sub/own/a.c")) == Project{} && projectOf({}) == Project{} && projectOf(tmp.filePath("sub/not there/a.h")).indent == 4, "its own top, no file, and a folder still to be made");
}

static void places() {
    QTemporaryDir tmp;
    for (auto name : {"a.c", "b:7", "a b.c"}) {
        QFile f(tmp.filePath(name));
        check(f.open(QIODevice::WriteOnly), "a file for the test");
    }
    const auto at = [&](const QString &name, const QString &file, int line, int column) {
        int l = -1, c = -1;
        return weles::filePlace(tmp.filePath(name), l, c) == tmp.filePath(file) && l == line && c == column;
    };
    check(at("a.c", "a.c", 0, 0) && at("a.c:42", "a.c", 42, 0) && at("a.c:42:7", "a.c", 42, 7) && at("a.c:42:7:", "a.c", 42, 7) && at("a b.c:3", "a b.c", 3, 0), "a file and a place in it");
    check(at("b:7", "b:7", 0, 0) && at("b:7:9", "b:7", 9, 0), "a name with a colon is the file's own");
    check(at("a.c:0", "a.c:0", 0, 0) && at("a.c:x", "a.c:x", 0, 0) && at("new.c:3", "new.c:3", 0, 0) && at("a.c:99999999999", "a.c:99999999999", 0, 0), "not a place");
}

int main() {
    lines();
    places();
    changes();
    replacing();
    projects();
    words();
    styles();
    puts("the words for errors, the writing conventions, changes, replacing and .editorconfig: ok");
}
