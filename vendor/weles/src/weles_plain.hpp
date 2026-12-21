// SPDX-License-Identifier: MPL-2.0
// weles_plain.hpp — what an error means, in plain words: one sentence, why, and a change where only one is possible.
// A table for the errors people meet first in Python and in C and C++ (GCC, Clang and clangd); no network and no model.
// An error it does not know is shown as the tool wrote it.
#pragma once
#include "weles_code.hpp"

namespace weles {

struct Plain {
    QString say, why, button;
    QJsonArray edits;
    bool known() const { return !say.isEmpty(); }
};

// One problem found in what a run printed.
struct Fault {
    QString file, message;
    int line = -1, column = -1;   // from 0; -1 when the tool did not say
    bool warning = false;
};

namespace plain {

struct Entry {
    const char *pattern, *say, *why;   // {1} … {3}: what the pattern caught
};

inline const QList<Entry> &python() {
    static const QList<Entry> list{
        {R"(^SyntaxError: expected ':')", "This line needs a colon at the end",
         "In Python, “for”, “if” and “def” open a block, and the colon says where it starts."},
        {R"(^SyntaxError: '(.)' was never closed)", "This {1} is never closed",
         "Every opening bracket needs its closing one. Python read on to the end of the file looking for it."},
        {R"(^SyntaxError: unmatched '(.)')", "There is a {1} too many", "It closes a bracket that was never opened."},
        {R"(^SyntaxError: closing parenthesis '(.)' does not match opening parenthesis '(.)')", "{2} is closed by {1}",
         "Brackets close in pairs: ( ), [ ] and { }."},
        {R"(^SyntaxError: unterminated (?:f-string|triple-quoted|string|triple-quoted f-string)[\w -]* literal)", "This text has no closing quote",
         "A string begins and ends with the same quote mark."},
        {R"(^SyntaxError: invalid syntax\. Maybe you meant '==')", "One = stores a value; to compare, use ==",
         "“x = 3” puts 3 into x. “x == 3” asks whether x is 3, and that is what a condition needs."},
        {R"(^SyntaxError: invalid syntax\. Perhaps you forgot a comma)", "A comma is missing between two values",
         "The items of a list and the arguments of a call are separated by commas."},
        {R"(^SyntaxError: Missing parentheses in call to '(\w+)')", "{1} needs parentheses around what it prints",
         "In Python 3 {1} is a function, so it is called like one: {1}(…). Older books show it without."},
        {R"(^SyntaxError: cannot assign to )", "The left side of = cannot take a value",
         "A name goes on the left and its value on the right: total = 3."},
        {R"(^SyntaxError: 'return' outside function)", "return works only inside a function",
         "This line is not indented under a “def”."},
        {R"(^SyntaxError: '(break|continue)' (?:outside loop|not properly in loop))", "{1} works only inside a loop",
         "This line is not indented under a “for” or a “while”."},
        {R"(^SyntaxError: invalid syntax)", "Python cannot read this line",
         "The mistake is at the mark or just before it: often a missing colon, comma or bracket, or a word in the wrong place."},
        {R"(^IndentationError: expected an indented block after (?:'(\w+)' statement|(function|class) definition) on line (\d+))",
         "This line belongs inside the block above and has to be indented",
         "Line {3} opened a block. What is inside a block starts four spaces further in."},
        {R"(^IndentationError: unexpected indent)", "This line starts too far to the right",
         "Python reads the spaces at the start: lines of one block begin in the same column."},
        {R"(^IndentationError: unindent does not match)", "This line lines up with none of the blocks above",
         "Going back out, a line has to begin exactly where an earlier block did."},
        {R"(^TabError)", "Tabs and spaces are mixed at the start of these lines",
         "They look alike and count differently. Use spaces everywhere in this file."},
        {R"(^UnboundLocalError: .*variable '(\w+)')", "{1} is used here before it has a value",
         "The function sets {1} further down, so inside it that name means its own variable, even above that line."},
        {R"(^NameError: name '(\w+)' is not defined\. Did you forget to import '(\w+)')", "{1} has to be imported first",
         "It is a part of Python that is loaded only when a file asks for it."},
        {R"(^NameError: name '(\w+)' is not defined\. Did you mean: '(\w+)')", "Nothing here is called {1}. Did you mean {2}?",
         "Names have to match letter for letter, capitals included."},
        {R"(^NameError: name '(\w+)' is not defined)", "Nothing here is called {1}",
         "A name exists after the line that gives it a value has run. If this was meant as text, it needs quotes."},
        {R"(^ModuleNotFoundError: No module named '([\w.]+)')", "Python has no module called {1}",
         "Either the name is misspelt, or it is a package that has to be installed first."},
        {R"(^ImportError: cannot import name '(\w+)' from '([\w.]+)')", "{2} has nothing called {1}",
         "Check the spelling. A file of your own with the same name as the module also hides it."},
        {R"re(^TypeError: can only concatenate str \(not "(\w+)"\) to str)re", "Text and a number cannot be joined with +",
         "Turn the value into text first with str(…), or write it into the text: f\"… {value}\"."},
        {R"(^TypeError: unsupported operand type\(s\) for (\S+): '(\w+)' and '(\w+)')", "{1} does not work between {2} and {3}",
         "The two values are of kinds that do not go together. input() gives text, even when a number was typed: int(…) turns it into one."},
        {R"(^TypeError: ([\w.<>]+)\(\) missing (\d+) required positional arguments?: (.+)$)", "{1} was called without {3}",
         "Each name in its “def” line without a default needs a value in the call."},
        {R"(^TypeError: ([\w.<>]+)\(\) takes (?:from )?(.+?) positional arguments? but (\d+) (?:was|were) given)", "{1} was given {3} values and takes {2}",
         "Count the names in its “def” line. A method also counts the object itself."},
        {R"(^TypeError: 'NoneType' object is not (subscriptable|iterable|callable))", "This value is None: there is nothing in it",
         "A function without “return” gives back None. So does list.sort(), which sorts in place."},
        {R"(^TypeError: '(\w+)' object is not callable)", "This is a value ({1}), not a function, so it cannot be called with ( )",
         "Often a variable was given the name of a function, such as list or str."},
        {R"(^TypeError: '(\w+)' object is not (subscriptable|iterable))", "A value of the kind {1} has no items to go through",
         "Lists, text and dictionaries have items. A single number does not."},
        {R"(^IndexError: (?:list|tuple|string) index out of range)", "There is no item with that number",
         "Counting starts at 0, so the last of three items is number 2."},
        {R"(^KeyError: (.+)$)", "The dictionary has no key {1}", "Use .get({1}) when a key may be missing."},
        {R"(^AttributeError: '(\w+)' object has no attribute '(\w+)'\. Did you mean: '(\w+)')", "{1} has no {2}. Did you mean {3}?",
         "Names after a dot have to match letter for letter."},
        {R"(^AttributeError: 'NoneType' object has no attribute '(\w+)')", "This value is None, so it has no {1}",
         "The step before gave nothing back: a search that found nothing, or a function without “return”."},
        {R"(^AttributeError: (?:'(\w+)' object|module '([\w.]+)') has no attribute '(\w+)')", "{1}{2} has no {3}",
         "Check the spelling, and that the value is of the kind you expect."},
        {R"(^ValueError: invalid literal for int\(\) with base 10: (.+)$)", "{1} is not a whole number",
         "int(…) reads digits only. For a decimal point use float(…)."},
        {R"(^ValueError: could not convert string to float: (.+)$)", "{1} is not a number", "float(…) reads digits with a point, not a comma."},
        {R"(^ValueError: (not enough|too many) values to unpack)", "The names on the left and the values on the right do not add up",
         "“a, b = …” needs exactly two values on the right."},
        {R"(^ZeroDivisionError)", "Something is divided by zero", "Check the value with “if” before dividing by it."},
        {R"(^FileNotFoundError: .*: (.+)$)", "There is no file {1}",
         "A name without a folder is looked for in the folder the program runs in."},
        {R"(^PermissionError: .*: (.+)$)", "This program may not open {1}", "The file belongs to someone else, or is a folder."},
        {R"(^RecursionError)", "A function calls itself without end", "It needs a case in which it returns without calling itself again."},
        {R"(^EOFError)", "input() waited for an answer and there was none", "The input ended before the program had asked all its questions."},
        {R"(^KeyboardInterrupt)", "The program was stopped from the keyboard", "That was Ctrl+C. Nothing is wrong with the code."},
    };
    return list;
}

inline const QList<Entry> &c() {
    static const QList<Entry> list{
        {R"(^included header (\S+) is not used directly)", "Nothing in this file uses {1}",
         "The #include can go, unless another file counts on it being here."},
        {R"(^expected (?:'[=,]+'(?:, '[^']+')*,? or )?';')", "A semicolon is missing", "In C every statement ends with one."},
        {R"(^expected '(\))')", "A closing ) is missing", "Every ( needs its ), in the order they were opened."},
        {R"(^expected (?:'\}'$|declaration or statement at end of input))", "A closing } is missing",
         "The file ended inside a block. Each { needs a } of its own."},
        {R"(^missing terminating (.) character)", "This text has no closing quote", "A string begins and ends with \" on the same line."},
        {R"(^(?:use of undeclared identifier '(\w+)'|'(\w+)' undeclared[^;]*|'(\w+)' was not declared in this scope); did you mean '(\w+)')",
         "Nothing here is called {1}{2}{3}. Did you mean {4}?", "Names have to match letter for letter, capitals included."},
        {R"(^(?:use of undeclared identifier '(\w+)'|'(\w+)' undeclared|'(\w+)' was not declared in this scope))",
         "Nothing here is called {1}{2}{3}", "A variable is declared with its type before it is used: int {1}{2}{3};"},
        {R"(^(?:call to undeclared (?:library )?function '(\w+)'|implicit declaration of function '(\w+)'))",
         "The compiler has not heard of {1}{2} yet", "A function is declared above the place that calls it, or comes with an #include."},
        {R"(^(?:'([^']+)' file not found|([\w./+-]+): No such file or directory))", "The file {1}{2} was not found",
         "“ ” looks next to this file, < > among the installed headers. A library may need its development package."},
        {R"(^unused variable '(\w+)')", "{1} is never used", "It does no harm. Often it is a sign that another name was used by mistake."},
        {R"(^unused parameter '(\w+)')", "{1} is passed in and never used", "It does no harm, and it can be on purpose."},
        {R"(^(?:control reaches end of non-void function|non-void function does not return a value))",
         "This function can end without returning a value", "It promises a result, so every way through it needs a “return”."},
        {R"(^format specifies type '([^']+)' but the argument has type '([^']+)')", "The % code asks for {1} and is given {2}",
         "Each % in printf has to match its value: %d int, %ld long, %f double, %s text, %zu size_t."},
        {R"(^format '([^']+)' expects argument of type '([^']+)', but argument \d+ has type '([^']+)')", "{1} asks for {2} and is given {3}",
         "Each % in printf has to match its value: %d int, %ld long, %f double, %s text, %zu size_t."},
        {R"(^(?:suggest parentheses around assignment used as truth value|using the result of an assignment as a condition))",
         "One = stores a value; to compare, use ==", "“if (x = 3)” puts 3 into x and is always true. “if (x == 3)” asks."},
        {R"(^too (few|many) arguments to function)", "This call passes too {1} values", "The values in the call have to match the function's declaration, one for one."},
        {R"(^(?:initialization|assignment|passing argument \d+)[^.]* makes (pointer|integer) from (integer|pointer) without a cast)",
         "A number and an address are mixed up", "A pointer holds the address of something. & takes an address, * follows one."},
        {R"(^incompatible (?:integer to pointer|pointer to integer) conversion)", "A number and an address are mixed up",
         "A pointer holds the address of something. & takes an address, * follows one."},
        {R"(^(?:lvalue required as left operand of assignment|expression is not assignable))", "The left side of = cannot take a value",
         "A variable goes on the left and its value on the right."},
        {R"(^'(\w+)' is used uninitialized|^variable '(\w+)' is uninitialized when used here)", "{1}{2} is read before it was given a value",
         "Until then it holds whatever was in memory. Give it a value where it is declared: int {1}{2} = 0;"},
        {R"(^redefinition of '(\w+)')", "{1} is defined twice", "A name can be defined once. Rename one of the two."},
        {R"(^conflicting types for '(\w+)')", "{1} is declared in two different ways", "The declaration and the definition need the same types."},
        {R"(^undefined reference to [`'](\w+)')", "{1} is declared, but its code is nowhere",
         "The compiler found its name and no body. It may be in another file, or in a library that has to be linked."},
        {R"(^undefined reference to )", "Something is declared, but its code is nowhere",
         "It may be in another file, or in a library that has to be linked."},
        {R"(^expected expression)", "Something is missing here", "A value was expected at this spot: look for a stray sign or a missing bracket just before it."},
    };
    return list;
}

// where a C function comes from
inline QString header(const QString &function) {
    static const QHash<QString, QString> list{
        {"printf", "stdio.h"}, {"fprintf", "stdio.h"}, {"snprintf", "stdio.h"}, {"sprintf", "stdio.h"}, {"puts", "stdio.h"},
        {"putchar", "stdio.h"}, {"getchar", "stdio.h"}, {"scanf", "stdio.h"}, {"sscanf", "stdio.h"}, {"fopen", "stdio.h"},
        {"fclose", "stdio.h"}, {"fgets", "stdio.h"}, {"fputs", "stdio.h"}, {"fread", "stdio.h"}, {"fwrite", "stdio.h"},
        {"getline", "stdio.h"}, {"perror", "stdio.h"}, {"malloc", "stdlib.h"}, {"calloc", "stdlib.h"}, {"realloc", "stdlib.h"},
        {"free", "stdlib.h"}, {"exit", "stdlib.h"}, {"atoi", "stdlib.h"}, {"strtol", "stdlib.h"}, {"strtod", "stdlib.h"},
        {"qsort", "stdlib.h"}, {"rand", "stdlib.h"}, {"srand", "stdlib.h"}, {"getenv", "stdlib.h"}, {"abs", "stdlib.h"},
        {"strlen", "string.h"}, {"strcmp", "string.h"}, {"strncmp", "string.h"}, {"strcpy", "string.h"}, {"strncpy", "string.h"},
        {"strcat", "string.h"}, {"strchr", "string.h"}, {"strrchr", "string.h"}, {"strstr", "string.h"}, {"strdup", "string.h"},
        {"strtok", "string.h"}, {"memcpy", "string.h"}, {"memmove", "string.h"}, {"memset", "string.h"}, {"memcmp", "string.h"},
        {"strerror", "string.h"}, {"isdigit", "ctype.h"}, {"isalpha", "ctype.h"}, {"isspace", "ctype.h"}, {"toupper", "ctype.h"},
        {"tolower", "ctype.h"}, {"sqrt", "math.h"}, {"pow", "math.h"}, {"sin", "math.h"}, {"cos", "math.h"}, {"floor", "math.h"},
        {"ceil", "math.h"}, {"fabs", "math.h"}, {"time", "time.h"}, {"localtime", "time.h"}, {"strftime", "time.h"},
        {"clock", "time.h"}, {"assert", "assert.h"}, {"read", "unistd.h"}, {"write", "unistd.h"}, {"close", "unistd.h"},
        {"fork", "unistd.h"}, {"getopt", "unistd.h"}, {"sleep", "unistd.h"}, {"open", "fcntl.h"}, {"err", "err.h"},
        {"errx", "err.h"}, {"warn", "err.h"}, {"warnx", "err.h"}};
    return list.value(function);
}

inline QString filled(const char *text, const QRegularExpressionMatch &m) {
    auto s = QString::fromUtf8(text);
    for (int i = 1; i <= 4; ++i) s.replace(QString("{%1}").arg(i), m.captured(i));
    return s;
}

// the name on that line changed to the one the tool suggests; nothing when it is there more than once
inline QJsonArray rename(const Code &code, int line, const QString &from, const QString &to) {
    auto it = QRegularExpression("\\b" + QRegularExpression::escape(from) + "\\b").globalMatch(code.text.value(line));
    if (!it.hasNext()) return {};
    const auto m = it.next();
    if (it.hasNext()) return {};
    return {textEdit(line, int(m.capturedStart()), int(m.capturedEnd()), to)};
}

} // namespace plain

inline bool explains(const QString &lang) { return lang == "python" || lang == "c" || lang == "cpp"; }

// `line` and `column` count from 0 and are where the tool says the problem is; column -1 when it did not say.
// `fixes` false: the words only, without reading the file.
inline Plain explain(const QString &lang, QString message, int line, int column, const QStringList &lines, bool fixes = true) {
    Plain out;
    if (!explains(lang)) return out;
    message.replace(QChar(0x2018), '\'').replace(QChar(0x2019), '\'');
    message = message.section('\n', 0, 0).trimmed();
    if (message.isEmpty()) return out;
    message = message.left(1) == "'" || lang == "python" ? message : message.left(1).toLower() + message.mid(1);   // clangd starts with a capital
    const bool python = lang == "python";
    QRegularExpressionMatch m;
    int at = -1;
    static QHash<QString, QRegularExpression> compiled;
    const auto &table = python ? plain::python() : plain::c();
    for (int i = 0; i < table.size() && at < 0; ++i) {
        auto &re = compiled[table[i].pattern];
        if (re.pattern().isEmpty()) re.setPattern(table[i].pattern);
        m = re.match(message);
        if (m.hasMatch()) at = i;
    }
    if (at < 0) return out;
    out.say = plain::filled(table[at].say, m);
    out.why = plain::filled(table[at].why, m);
    if (!fixes || line < 0 || line >= lines.size()) return out;
    const auto code = readCode(lang, lines);
    const auto has = [&](const char *start) { return message.startsWith(start); };
    const auto indentOf = [&](int l) { return lines[l].left(Code::lead(lines[l])); };
    const auto offer = [&](const QString &button, const QJsonArray &edits) {
        if (edits.isEmpty()) return;
        out.button = button;
        out.edits = edits;
    };
    if (python) {
        static const QRegularExpression opener(R"(^\s*(if|elif|else|for|while|def|class|try|except|finally|with|match|case|async)\b)"),
            print2(R"(^(\s*)print\s+(\S.*)$)"), single(R"((?<![=!<>:+\-*/%&|^@])=(?!=))"), future(R"(^from\s+__future__\b)");
        const int end = code.end(line);
        if (has("SyntaxError: expected ':'")) {
            // certain only when the mark is past the end of the code: “for i in x print(i)” needs it in the middle
            if (opener.match(code.text[line]).hasMatch() && (column < 0 || column >= end)) offer("Add the colon", {textEdit(line, end, end, ":")});
        } else if (has("IndentationError: expected an indented block")) {
            const int above = m.captured(3).toInt() - 1;
            if (above >= 0 && above < line) offer("Indent it", {textEdit(line, 0, Code::lead(lines[line]), indentOf(above) + (indentOf(above).contains('\t') ? "\t" : "    "))});
        } else if (has("SyntaxError: invalid syntax. Maybe you meant '=='")) {
            static const QRegularExpression condition(R"(^\s*(if|elif|while)\b)");
            auto it = single.globalMatch(code.text[line]);
            const auto first = it.hasNext() ? it.next() : QRegularExpressionMatch();
            if (first.hasMatch() && !it.hasNext() && condition.match(code.text[line]).hasMatch())
                offer("Use ==", {textEdit(line, int(first.capturedStart()), int(first.capturedEnd()), "==")});
        } else if (has("SyntaxError: Missing parentheses in call to 'print'")) {
            const auto p = print2.match(lines[line].left(end));
            if (p.hasMatch() && !code.text[line].contains(';') && !p.captured(2).startsWith(">>") && !p.captured(2).endsWith(','))
                offer("Add the parentheses", {textEdit(line, 0, end, p.captured(1) + "print(" + p.captured(2) + ")")});
        } else if (message.contains("Did you forget to import")) {
            int to = -1;                              // with the other imports, or above the first line of code
            for (int l = 0; l < lines.size(); ++l) {
                const auto &t = code.text[l];
                if (code.inside[l] || code.blank(l)) continue;
                if ((t.startsWith("import ") || t.startsWith("from ")) && !future.match(t).hasMatch()) { to = l; break; }
                if (future.match(t).hasMatch() || t.startsWith("\"\"\"") || t.startsWith("'''") || t.startsWith('"')) continue;
                to = l;
                break;
            }
            if (to >= 0) {
                const bool among = code.text[to].startsWith("import ") || code.text[to].startsWith("from ");
                offer("Import " + m.captured(2), {textEdit(to, 0, 0, "import " + m.captured(2) + (among ? "\n" : "\n\n"))});
            }
        } else if (has("NameError") && message.contains("Did you mean"))
            offer("Change it to " + m.captured(2), plain::rename(code, line, m.captured(1), m.captured(2)));
        else if (has("AttributeError") && message.contains("Did you mean"))
            offer("Change it to " + m.captured(3), plain::rename(code, line, m.captured(2), m.captured(3)));
        return out;
    }
    if (message.contains(QRegularExpression(R"(^expected (?:'[=,]+'(?:, '[^']+')*,? or )?';')"))) {
        // GCC may name the word that follows, on the next line of code; Clang points right behind the statement
        static const QRegularExpression next(R"(before '?([^' ]+)'?)");
        int l = line;
        const auto word = next.match(message).captured(1);
        if (!word.isEmpty() && code.text[l].trimmed().startsWith(word)) l = code.before(l);
        const int end = l < 0 ? 0 : code.end(l);
        const bool clang = word.isEmpty();
        if (end > 0 && !QStringView(u";{},").contains(code.text[l][end - 1]) && (!clang || column < 0 || column >= end) &&
            (word.isEmpty() || l != line || !code.text[l].mid(qMax(0, column)).contains(word)))
            offer("Add the semicolon", {textEdit(l, end, end, ";")});
    } else if (message.contains("; did you mean '")) {
        const auto from = m.captured(1) + m.captured(2) + m.captured(3);
        offer("Change it to " + m.captured(4), plain::rename(code, line, from, m.captured(4)));
    } else if (has("call to undeclared") || has("implicit declaration")) {
        const auto name = m.captured(1) + m.captured(2), file = plain::header(name);
        if (!file.isEmpty()) {
            out.say = name + " comes with <" + file + ">, which this file does not include";
            out.why = "An #include brings in the declarations of a part of the C library.";
            int to = 0;
            for (int l = 0; l < lines.size(); ++l)
                if (lines[l].startsWith("#include <")) to = l + 1;
            if (to == 0)                               // below the comment that opens the file
                while (to < lines.size() && code.blank(to) && code.comment[to] >= 0) ++to;
            const bool gap = to < lines.size() && !lines[to].trimmed().isEmpty() && !lines[to].startsWith('#') && !(to > 0 && lines[to - 1].startsWith('#'));
            offer("Add #include <" + file + ">", {textEdit(to, 0, 0, "#include <" + file + ">\n" + (gap ? "\n" : ""))});
        }
    } else if (has("suggest parentheses around assignment") || has("using the result of an assignment")) {
        static const QRegularExpression single(R"((?<![=!<>+\-*/%&|^])=(?!=))"), condition(R"(^\s*(\}\s*else\s+)?(if|while)\b)");
        auto it = single.globalMatch(code.text[line]);
        const auto first = it.hasNext() ? it.next() : QRegularExpressionMatch();
        if (first.hasMatch() && !it.hasNext() && condition.match(code.text[line]).hasMatch())
            offer("Use ==", {textEdit(line, int(first.capturedStart()), int(first.capturedEnd()), "==")});
    }
    return out;
}

// ---- what a run printed --------------------------------------------------------------------------------------------
inline QString withoutEscapes(const QByteArray &bytes) {
    static const QRegularExpression escapes("\x1b(?:\\[[0-9;?]*[ -/]*[@-~]|\\][^\x07\x1b]*(?:\x07|\x1b\\\\)|[@-Z\\\\-_])");
    return QString::fromUtf8(bytes).remove(escapes).remove('\r');
}

// The problem that ended a run, or the first the compiler named. `folder` picks the user's own frames of a traceback.
inline Fault faultIn(const QString &lang, const QString &output, const QString &folder) {
    Fault out;
    const auto lines = output.split('\n');
    if (lang == "python") {
        static const QRegularExpression where(R"re(^\s*File "([^"]+)", line (\d+))re"), what(R"(^([A-Za-z_][\w.]*(?:Error|Exception|Interrupt|Exit|Iteration|Warning)|[A-Z]\w+)(?:: .*)?$)"),
            mark(R"(^( *)[~^]+[~^ ]*$)");
        int frame = -1;
        for (int i = 0; i < lines.size(); ++i) {
            if (const auto m = where.match(lines[i]); m.hasMatch()) {
                const bool own = m.captured(1).startsWith(folder + "/") || !QStringView(m.captured(1)).startsWith(u'/');
                if (out.message.isEmpty() && (own || frame < 0) && !m.captured(1).startsWith('<')) {
                    out.file = m.captured(1);
                    out.line = m.captured(2).toInt() - 1;
                    out.column = -1;
                    frame = i;
                }
            } else if (frame >= 0 && i == frame + 2 && mark.match(lines[i]).hasMatch())
                out.column = int(mark.match(lines[i]).capturedLength(1)) - 4;   // Python shows the line without its indent, after four spaces
            else if (frame >= 0 && !lines[i].startsWith(' ') && what.match(lines[i]).hasMatch()) out.message = lines[i];
        }
        if (out.message.isEmpty()) return {};
        return out;
    }
    if (lang == "c" || lang == "cpp") {
        static const QRegularExpression at(R"(^([^\s:][^:]*):(\d+):(?:(\d+):)? (fatal error|error|warning): (.*)$)"), link(R"((undefined reference to .*)$)"),
            option(R"( \[-W[^\]]*\]$)");
        for (const auto &line : lines) {
            if (const auto m = at.match(line); m.hasMatch()) {
                const bool warning = m.captured(4) == "warning";
                if (!out.message.isEmpty() && (warning || !out.warning)) continue;
                out.file = m.captured(1);
                out.line = m.captured(2).toInt() - 1;
                out.column = m.captured(3).isEmpty() ? -1 : m.captured(3).toInt() - 1;
                out.message = m.captured(5).remove(option);
                out.warning = warning;
            } else if (const auto l = link.match(line); l.hasMatch() && (out.message.isEmpty() || out.warning)) {
                out = {};
                out.message = l.captured(1);
            }
        }
    }
    return out;
}

} // namespace weles
