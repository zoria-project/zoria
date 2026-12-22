// SPDX-License-Identifier: MPL-2.0
// weles_vi.hpp — Weles's Vi mode: normal, insert, visual and visual-line on top of a QPlainTextEdit.
//
// Counts, the operators d c y > < with motions (h j k l w b e W B E 0 ^ $ gg G { } f F t T) and text objects
// (iw aw i" a" i' i( a( i{ i[ i< ib iB …), x X s S C D Y p P J r ~ u Ctrl+R o O i a I A v V, Ctrl+D/U, zz, n N * #
// and / ? : as callbacks to the window (its find bar and a one-line ex prompt). Off, it lets every key through.
#pragma once
#include <QtWidgets>
#include <functional>

class Vi : public QObject {
public:
    enum Mode { Normal, Insert, Visual, VisualLine };
    std::function<void()> modeChanged;
    std::function<void()> ex;                                // ":"
    std::function<void(bool backward)> search, searchNext;   // "/" "?" and "n" "N"
    std::function<void(const QString &, bool backward)> searchWord;   // "*" "#"
    std::function<void()> dismissSuggestions;
    std::function<void(const std::function<void()> &)> flashing;   // a change that lights the lines it touches
    std::function<void(bool back)> step;                     // undo and redo, when they are not the widget's own
    std::function<void(char)> fold;                          // za zc zo zM zR
    std::function<void(bool in)> shift;                      // > and < over the selected lines

    explicit Vi(QPlainTextEdit *editor) : QObject(editor), ed(editor) { editor->installEventFilter(this); }

    bool enabled() const { return on; }
    void setEnabled(bool enable) {
        on = enable;
        keys.clear();
        setMode(enable ? Normal : Insert);
        if (!enable)
            ed->setOverwriteMode(false);
    }
    Mode mode() const { return current; }
    QString label() const {
        if (!on)
            return {};
        switch (current) {
        case Normal: return "NORMAL";
        case Insert: return "INSERT";
        case Visual: return "VISUAL";
        case VisualLine: return "V-LINE";
        }
        return {};
    }
    QString pending() const { return keys; }

    // :s/a/b/[g] on the cursor's line, :%s on every line; false when it is not a substitution
    bool substitute(const QString &cmd) {
        bool done = false;
        lit([&] { done = replaceBy(cmd); });
        return done;
    }
    bool replaceBy(QString cmd) {
        bool all = false;
        if (cmd.startsWith('%')) { all = true; cmd = cmd.mid(1); }
        if (!cmd.startsWith("s") || cmd.size() < 2)
            return false;
        const QChar sep = cmd[1];
        auto parts = cmd.mid(2).split(sep);
        if (parts.size() < 2)
            return false;
        QRegularExpression re(parts[0]);
        if (!re.isValid())
            return false;
        const QString with = QString(parts[1]).replace("\\n", "\n").replace('&', "\\0");
        const bool global = parts.value(2).contains('g');
        auto c = ed->textCursor();
        c.beginEditBlock();
        int first = all ? 0 : c.blockNumber(), last = all ? ed->document()->blockCount() - 1 : c.blockNumber();
        for (int n = first; n <= last; ++n) {
            auto block = ed->document()->findBlockByNumber(n);
            QString text = block.text(), out;
            int from = 0;
            auto it = re.globalMatch(text);
            bool changed = false;
            while (it.hasNext()) {
                auto m = it.next();
                if (m.capturedLength() == 0 && m.capturedStart() < from) continue;
                out += text.mid(from, m.capturedStart() - from);
                QString rep = with;
                for (int g = 9; g >= 0; --g)
                    rep.replace("\\" + QString::number(g), m.captured(g));
                out += rep;
                from = m.capturedEnd();
                changed = true;
                if (!global) break;
            }
            if (!changed) continue;
            out += text.mid(from);
            QTextCursor line(block);
            line.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
            line.insertText(out);
        }
        c.endEditBlock();
        return true;
    }

private:
    QPlainTextEdit *ed;
    bool on = false;
    Mode current = Insert;
    QString keys;          // what has been typed of the command so far
    QString reg;           // the unnamed register
    bool regLines = false;
    int anchor = 0, head = 0;   // visual modes: where the selection began, and the moving end

    QTextDocument *doc() const { return ed->document(); }
    QChar at(int pos) const { return doc()->characterAt(pos); }
    int lastPos() const { return qMax(0, doc()->characterCount() - 1); }
    static bool newline(QChar c) { return c == QChar::ParagraphSeparator || c == '\n' || c.isNull(); }
    static int kind(QChar c, bool big) {
        if (c.isSpace() || newline(c)) return 0;
        if (big) return 1;
        return (c.isLetterOrNumber() || c == '_') ? 1 : 2;
    }

    void setMode(Mode m) {
        const Mode before = current;
        current = m;
        ed->setOverwriteMode(on && m != Insert);   // a block cursor outside insert mode
        if (m == Normal && before != Normal) {
            auto c = ed->textCursor();
            const int pos = c.position();
            c.clearSelection();
            c.setPosition(pos);
            ed->setTextCursor(c);
            clamp();
        }
        if (modeChanged) modeChanged();
    }
    // normal mode never rests past the last character of a line
    void clamp() {
        auto c = ed->textCursor();
        if (c.hasSelection()) return;
        if (c.atBlockEnd() && !c.atBlockStart()) {
            c.movePosition(QTextCursor::Left);
            ed->setTextCursor(c);
        }
    }

    // ---- motions: from `pos`, `count` times; the new position, or -1 -----------------------------------------
    int wordForward(int pos, bool big) const {
        const int end = lastPos();
        if (pos >= end) return end;
        int k = kind(at(pos), big);
        if (k) while (pos < end && kind(at(pos), big) == k) ++pos;
        while (pos < end && kind(at(pos), big) == 0) {
            if (newline(at(pos)) && pos + 1 < end && newline(at(pos + 1))) return pos + 1;   // an empty line stops w
            ++pos;
        }
        return pos;
    }
    int wordBackward(int pos, bool big) const {
        if (pos <= 0) return 0;
        --pos;
        while (pos > 0 && kind(at(pos), big) == 0) {
            if (newline(at(pos)) && newline(at(pos - 1))) return pos;
            --pos;
        }
        int k = kind(at(pos), big);
        while (pos > 0 && kind(at(pos - 1), big) == k) --pos;
        return pos;
    }
    int wordEnd(int pos, bool big) const {
        const int end = lastPos();
        if (pos >= end) return end;
        ++pos;
        while (pos < end && kind(at(pos), big) == 0) ++pos;
        int k = kind(at(pos), big);
        while (pos + 1 < end && kind(at(pos + 1), big) == k) ++pos;
        return pos;
    }
    int firstNonBlank(const QTextBlock &b) const {
        const auto t = b.text();
        int i = 0;
        while (i < t.size() && t[i].isSpace()) ++i;
        return b.position() + i;
    }
    // to a column of another line, kept as far as that line allows
    int lineWithColumn(int pos, int lines) const {
        auto b = doc()->findBlock(pos);
        const int col = pos - b.position();
        const auto t = shownLine(b, lines);
        return t.position() + qMin(col, qMax(0, t.length() - 2));
    }
    // so many lines up or down, a folded block being one
    QTextBlock shownLine(QTextBlock b, int lines) const {
        for (int n = qAbs(lines); n > 0; --n) {
            auto next = lines > 0 ? b.next() : b.previous();
            while (next.isValid() && !next.isVisible()) next = lines > 0 ? next.next() : next.previous();
            if (!next.isValid()) break;
            b = next;
        }
        return b;
    }
    struct Motion {
        int pos = -1;
        bool linewise = false, inclusive = false;
    };
    // `m` is complete, or the motion is unknown (pos -1); `more` says it needs another key
    Motion motion(const QString &m, int count, int pos, bool explicitCount, bool &more) const {
        Motion r;
        more = false;
        const auto block = doc()->findBlock(pos);
        const int n = qMax(1, count);
        auto repeat = [&](auto step) { int p = pos; for (int i = 0; i < n; ++i) p = step(p); return p; };
        if (m == "h") r.pos = qMax(block.position(), pos - n);
        else if (m == "l") r.pos = qMin(block.position() + qMax(0, block.length() - 1), pos + n);
        else if (m == "j") { r.pos = lineWithColumn(pos, n); r.linewise = true; }
        else if (m == "k") { r.pos = lineWithColumn(pos, -n); r.linewise = true; }
        else if (m == "w" || m == "W") r.pos = repeat([&](int p) { return wordForward(p, m == "W"); });
        else if (m == "b" || m == "B") r.pos = repeat([&](int p) { return wordBackward(p, m == "B"); });
        else if (m == "e" || m == "E") { r.pos = repeat([&](int p) { return wordEnd(p, m == "E"); }); r.inclusive = true; }
        else if (m == "0") r.pos = block.position();
        else if (m == "^" || m == "_") r.pos = firstNonBlank(block);
        else if (m == "$") {
            auto b = doc()->findBlockByNumber(qMin(doc()->blockCount() - 1, block.blockNumber() + n - 1));
            r.pos = b.position() + qMax(0, b.length() - 2);
            r.inclusive = b.length() > 1;
        } else if (m == "G" || m == "gg") {
            int line = explicitCount ? count - 1 : (m == "G" ? doc()->blockCount() - 1 : 0);
            r.pos = firstNonBlank(doc()->findBlockByNumber(qBound(0, line, doc()->blockCount() - 1)));
            r.linewise = true;
        } else if (m == "g") more = true;
        else if (m == "}" || m == "{") {
            auto b = block;
            for (int i = 0; i < n; ++i) {
                b = m == "}" ? b.next() : b.previous();
                while (b.isValid() && !b.text().trimmed().isEmpty()) b = m == "}" ? b.next() : b.previous();
                if (!b.isValid()) break;
            }
            r.pos = b.isValid() ? b.position() : (m == "}" ? lastPos() : 0);
        } else if (m.size() == 1 && QString("fFtT").contains(m)) more = true;
        else if (m.size() == 2 && QString("fFtT").contains(m[0])) {
            const auto text = block.text();
            int col = pos - block.position(), found = col;
            const bool forward = m[0] == 'f' || m[0] == 't';
            for (int i = 0; i < n; ++i) {
                int next = forward ? text.indexOf(m[1], found + 1 + (m[0] == 't' && i == 0 ? 1 : 0))
                                   : (found - 1 - (m[0] == 'T' && i == 0 ? 1 : 0) < 0 ? -1
                                                                                    : text.lastIndexOf(m[1], found - 1 - (m[0] == 'T' && i == 0 ? 1 : 0)));
                if (next < 0) return r;
                found = next;
            }
            if (m[0] == 't') --found;
            if (m[0] == 'T') ++found;
            r.pos = block.position() + found;
            r.inclusive = forward;
        } else if (m == "%") {
            r.pos = matchBracket(pos);
            r.inclusive = true;
        }
        return r;
    }
    int matchBracket(int pos) const {
        static const QString open = "([{", close = ")]}";
        const auto text = doc()->findBlock(pos).text();
        const int base = doc()->findBlock(pos).position();
        int i = pos - base;
        while (i < text.size() && !open.contains(text[i]) && !close.contains(text[i])) ++i;
        if (i >= text.size()) return -1;
        const QChar c = text[i];
        const bool forward = open.contains(c);
        const QChar mate = forward ? close[open.indexOf(c)] : open[close.indexOf(c)];
        int depth = 0;
        for (int p = base + i; p >= 0 && p <= lastPos(); p += forward ? 1 : -1) {
            if (at(p) == c) ++depth;
            else if (at(p) == mate && --depth == 0) return p;
        }
        return -1;
    }
    // a text object around `pos`: [start, end)
    bool object(QChar inner, QChar what, int pos, int &start, int &end) const {
        const bool in = inner == 'i';
        if (what == 'w' || what == 'W') {
            const bool big = what == 'W';
            const auto block = doc()->findBlock(pos);
            const int lo = block.position(), hi = block.position() + block.length() - 1;
            int k = kind(at(pos), big);
            start = end = pos;
            while (start > lo && kind(at(start - 1), big) == k) --start;
            while (end < hi && kind(at(end), big) == k) ++end;
            if (!in) while (end < hi && kind(at(end), big) == 0) ++end;
            return end > start;
        }
        if (what == '"' || what == '\'' || what == '`') {
            const auto block = doc()->findBlock(pos);
            const auto text = block.text();
            int col = pos - block.position();
            int left = text.lastIndexOf(what, col == text.size() ? col - 1 : col);
            int right = left < 0 ? -1 : text.indexOf(what, left == col ? col + 1 : qMax(col, left + 1));
            if (left == col) {   // on a quote: the pair it opens, or the one it closes
                int before = text.left(col).count(what);
                if (before % 2 == 1) { right = col; left = text.lastIndexOf(what, col - 1); }
            }
            if (left < 0 || right < 0) return false;
            start = block.position() + left + (in ? 1 : 0);
            end = block.position() + right + (in ? 0 : 1);
            return true;
        }
        static const QHash<QChar, QPair<QChar, QChar>> pairs{
            {'(', {'(', ')'}}, {')', {'(', ')'}}, {'b', {'(', ')'}}, {'{', {'{', '}'}}, {'}', {'{', '}'}},
            {'B', {'{', '}'}}, {'[', {'[', ']'}}, {']', {'[', ']'}}, {'<', {'<', '>'}}, {'>', {'<', '>'}}};
        if (!pairs.contains(what)) return false;
        const auto [o, c] = pairs[what];
        int depth = 0, left = -1;
        for (int p = pos; p >= 0; --p) {
            if (at(p) == c && p != pos) ++depth;
            else if (at(p) == o) { if (depth == 0) { left = p; break; } --depth; }
        }
        if (left < 0) return false;
        depth = 0;
        int right = -1;
        for (int p = left + 1; p <= lastPos(); ++p) {
            if (at(p) == o) ++depth;
            else if (at(p) == c) { if (depth == 0) { right = p; break; } --depth; }
        }
        if (right < 0) return false;
        start = in ? left + 1 : left;
        end = in ? right : right + 1;
        return true;
    }

    // ---- editing --------------------------------------------------------------------------------------------
    void yank(const QString &text, bool lines) {
        reg = text;
        regLines = lines;
        QApplication::clipboard()->setText(text);
    }
    // [start, end) as whole lines when `lines`; the cursor is left selecting it
    QTextCursor range(int start, int end, bool lines) {
        if (start > end) std::swap(start, end);
        QTextCursor c(doc());
        if (lines) {
            auto first = doc()->findBlock(start), last = doc()->findBlock(qMax(start, end));
            start = first.position();
            end = last.position() + last.length();   // with its newline
            if (end > lastPos()) {                   // the last line: take the newline before it instead
                end = lastPos();
                if (start > 0) --start;
            }
        }
        c.setPosition(qBound(0, start, lastPos()));
        c.setPosition(qBound(0, end, lastPos()), QTextCursor::KeepAnchor);
        return c;
    }
    QString selectedText(const QTextCursor &c) const {
        return c.selectedText().replace(QChar::ParagraphSeparator, '\n');
    }
    void apply(QChar op, int start, int end, bool lines) {
        auto c = range(start, end, lines);
        auto text = selectedText(c);
        if (lines && !text.endsWith('\n')) text = text.startsWith('\n') ? text.mid(1) + "\n" : text + "\n";
        if (op == 'y') {
            yank(text, lines);
            QTextCursor to(doc());
            to.setPosition(lines ? doc()->findBlock(qMin(start, end)).position() : qMin(start, end));
            ed->setTextCursor(to);
            setMode(Normal);
            return;
        }
        if (op == '>' || op == '<') {
            ed->setTextCursor(range(start, end, true));
            if (shift) shift(op == '>');
            auto to = ed->textCursor();
            to.setPosition(firstNonBlank(doc()->findBlock(to.selectionStart())));
            ed->setTextCursor(to);
            setMode(Normal);
            return;
        }
        if (op == '~' || op == 'u' || op == 'U') {
            QString out;
            for (QChar ch : c.selectedText())
                out += op == 'u' ? ch.toLower() : op == 'U' ? ch.toUpper() : (ch.isUpper() ? ch.toLower() : ch.toUpper());
            const int from = c.selectionStart();
            c.insertText(out);
            c.setPosition(from);
            ed->setTextCursor(c);
            setMode(Normal);
            return;
        }
        yank(text, lines);
        c.beginEditBlock();
        if (op == 'c' && lines) {   // change lines: keep one empty line with the indent of the first
            auto first = doc()->findBlock(qMin(start, end));
            auto indent = first.text().left(firstNonBlank(first) - first.position());
            auto last = doc()->findBlock(qMax(start, end));
            c.setPosition(first.position());
            c.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
            c.insertText(indent);
        } else
            c.removeSelectedText();
        c.endEditBlock();
        if (lines && op == 'd')
            c.setPosition(firstNonBlank(c.block()));
        ed->setTextCursor(c);
        setMode(op == 'c' ? Insert : Normal);
        if (current == Normal) clamp();
    }
    void lit(const std::function<void()> &change) { flashing ? flashing(change) : change(); }
    void paste(bool before, int count) { lit([&] { put(before, count); }); }
    void put(bool before, int count) {
        if (reg.isEmpty()) {
            reg = QApplication::clipboard()->text();
            regLines = reg.endsWith('\n');
        }
        if (reg.isEmpty()) return;
        auto c = ed->textCursor();
        c.beginEditBlock();
        QString text;
        for (int i = 0; i < qMax(1, count); ++i) text += reg;
        if (regLines) {
            if (before) c.movePosition(QTextCursor::StartOfBlock);
            else {
                c.movePosition(QTextCursor::EndOfBlock);
                if (c.atEnd()) { c.insertText("\n"); text.chop(1); }
                else c.movePosition(QTextCursor::NextBlock);
            }
            const int at = c.position();
            c.insertText(text);
            c.setPosition(at);
            c.setPosition(firstNonBlank(c.block()));
        } else {
            if (!before && !c.atBlockEnd()) c.movePosition(QTextCursor::Right);
            c.insertText(text);
            c.movePosition(QTextCursor::Left);
        }
        c.endEditBlock();
        ed->setTextCursor(c);
    }
    void moveTo(int pos) {
        auto c = ed->textCursor();
        c.setPosition(qBound(0, pos, lastPos()));
        ed->setTextCursor(c);
        clamp();
    }
    void openLine(bool above) {
        auto c = ed->textCursor();
        const auto indent = c.block().text().left(firstNonBlank(c.block()) - c.block().position());
        c.beginEditBlock();
        if (above) {
            c.movePosition(QTextCursor::StartOfBlock);
            c.insertText(indent + "\n");
            c.movePosition(QTextCursor::Left);
        } else {
            c.movePosition(QTextCursor::EndOfBlock);
            c.insertText("\n" + indent);
        }
        c.endEditBlock();
        ed->setTextCursor(c);
        setMode(Insert);
    }
    void joinLines(int count) {
        auto c = ed->textCursor();
        c.beginEditBlock();
        for (int i = 0; i < qMax(1, count - 1) || i == 0; ++i) {
            c.movePosition(QTextCursor::EndOfBlock);
            if (c.atEnd()) break;
            const int join = c.position();
            auto next = c.block().next();
            c.setPosition(firstNonBlank(next), QTextCursor::KeepAnchor);
            const bool empty = c.block().text().isEmpty() || next.text().trimmed().isEmpty();
            c.insertText(empty ? QString() : " ");
            c.setPosition(join);
            if (i + 2 >= count) break;
        }
        c.endEditBlock();
        ed->setTextCursor(c);
    }
    QString wordUnder() const {
        auto c = ed->textCursor();
        c.select(QTextCursor::WordUnderCursor);
        return c.selectedText();
    }

    // visual modes: show [anchor, head] (lines in V-LINE), the cursor at the moving end
    void showVisual() {
        QTextCursor c(doc());
        if (current == VisualLine) {
            auto a = doc()->findBlock(anchor), h = doc()->findBlock(head);
            if (head >= anchor) {
                c.setPosition(a.position());
                c.setPosition(h.position() + h.length() - 1, QTextCursor::KeepAnchor);
            } else {
                c.setPosition(a.position() + a.length() - 1);
                c.setPosition(h.position(), QTextCursor::KeepAnchor);
            }
        } else {
            if (head >= anchor) {
                c.setPosition(anchor);
                c.setPosition(qMin(head + 1, lastPos()), QTextCursor::KeepAnchor);
            } else {
                c.setPosition(qMin(anchor + 1, lastPos()));
                c.setPosition(head, QTextCursor::KeepAnchor);
            }
        }
        ed->setTextCursor(c);
    }

    // ---- the command line of keys -----------------------------------------------------------------------------
    // what a key types for Vi: its text, or a name for the keys without one
    static QString keyName(QKeyEvent *e) {
        const auto mods = e->modifiers() & ~(Qt::KeypadModifier | Qt::ShiftModifier);
        if (mods & Qt::ControlModifier) {
            switch (e->key()) {
            case Qt::Key_R: return "<C-r>";
            case Qt::Key_D: return "<C-d>";
            case Qt::Key_U: return "<C-u>";
            case Qt::Key_BracketLeft: return "<Esc>";
            }
            return {};
        }
        if (mods & (Qt::AltModifier | Qt::MetaModifier)) return {};
        switch (e->key()) {
        case Qt::Key_Escape: return "<Esc>";
        case Qt::Key_Left: return "h";
        case Qt::Key_Right: return "l";
        case Qt::Key_Up: return "k";
        case Qt::Key_Down: return "j";
        case Qt::Key_Home: return "0";
        case Qt::Key_End: return "$";
        case Qt::Key_Backspace: return "h";
        case Qt::Key_Delete: return "x";
        case Qt::Key_Return:
        case Qt::Key_Enter: return "+";
        }
        const auto t = e->text();
        return t.size() == 1 && t[0].isPrint() ? t : QString();
    }
    // takes a key in normal or visual mode; false when Vi has no use for it
    bool feed(const QString &key) {
        if (key == "<Esc>") {
            if (dismissSuggestions) dismissSuggestions();
            keys.clear();
            if (current == Insert) {
                auto c = ed->textCursor();
                if (!c.atBlockStart()) c.movePosition(QTextCursor::Left);
                ed->setTextCursor(c);
            } else if (current == Visual || current == VisualLine) {
                // QTextCursor selects up to an exclusive end. Vi rests on the included character.
                moveTo(head);
            }
            setMode(Normal);
            return true;
        }
        keys += key;
        run();
        if (modeChanged) modeChanged();
        return true;
    }
    void run() {
        const QString s = keys;
        int i = 0, count = 0;
        bool explicitCount = false;
        auto readCount = [&] {
            int n = 0;
            bool any = false;
            while (i < s.size() && s[i].isDigit() && !(s[i] == '0' && !any)) { n = n * 10 + s[i].digitValue(); ++i; any = true; }
            return any ? n : -1;
        };
        int c1 = readCount();
        if (i >= s.size()) return;   // only a count so far
        const bool visual = current == Visual || current == VisualLine;
        QChar op;
        if (QString("dcy<>").contains(s[i]) && !visual) {
            op = s[i++];
            if (i >= s.size()) return;
        }
        int c2 = op.isNull() ? -1 : readCount();
        if (i >= s.size()) return;
        explicitCount = c1 > 0 || c2 > 0;
        count = qMax(1, c1) * qMax(1, c2);
        const QString rest = s.mid(i);
        auto done = [this] { keys.clear(); };
        auto pos = ed->textCursor().position();
        if (visual) pos = head;

        // the operator twice: whole lines
        if (!op.isNull() && rest == QString(op)) {
            done();
            const auto b = doc()->findBlock(pos);
            auto last = doc()->findBlockByNumber(qMin(doc()->blockCount() - 1, b.blockNumber() + count - 1));
            apply(op, b.position(), last.position(), true);
            return;
        }
        // text objects after an operator, or in visual mode
        if ((!op.isNull() || visual) && (rest[0] == 'i' || rest[0] == 'a')) {
            if (rest.size() < 2) return;
            done();
            int start, end;
            if (!object(rest[0], rest[1], pos, start, end)) return;
            if (visual) {
                if (current == VisualLine) current = Visual;
                anchor = start;
                head = qMax(start, end - 1);
                showVisual();
            } else
                apply(op, start, end, false);
            return;
        }
        bool more = false;
        Motion m = motion(rest, count, pos, explicitCount, more);
        if (more) return;
        if (m.pos >= 0) {
            done();
            if (!op.isNull()) {
                if (op == 'c' && (rest == "w" || rest == "W") && !at(pos).isSpace()) {   // cw is ce
                    m = motion(rest == "w" ? "e" : "E", count, pos, explicitCount, more);
                    if (kind(at(pos), rest == "W") != kind(at(pos + 1), rest == "W")) m.pos = pos;
                }
                int end = m.pos;
                if (m.inclusive) end = qMax(pos, end) + 1, pos = qMin(pos, m.pos);
                else if (rest == "w" || rest == "W") {   // dw at the end of a line keeps the newline
                    auto b = doc()->findBlock(pos);
                    end = qMin(end, b.position() + b.length() - 1);
                    if (end == pos && m.pos > pos) end = b.position() + b.length() - 1;
                }
                apply(op, pos, end, m.linewise);
            } else if (visual) {
                head = m.pos;
                showVisual();
            } else
                moveTo(m.pos);
            return;
        }
        done();
        if (visual) { visualCommand(rest, count); return; }
        if (!op.isNull()) return;   // an operator with something that is not a motion
        normalCommand(rest, count, pos);
    }
    void visualCommand(const QString &k, int count) {
        auto c = ed->textCursor();
        const bool lines = current == VisualLine;
        const int start = qMin(anchor, head), end = qMax(anchor, head) + (lines ? 0 : 1);
        if (k == "d" || k == "x" || k == "X" || k == "D") apply('d', start, end, lines || k == "X" || k == "D");
        else if (k == "y" || k == "Y") apply('y', start, end, lines || k == "Y");
        else if (k == "c" || k == "s" || k == "S" || k == "C") apply('c', start, end, lines || k == "S" || k == "C");
        else if (k == ">" || k == "<") apply(k[0], start, end, true);
        else if (k == "~" || k == "u" || k == "U") apply(k[0], start, lines ? doc()->findBlock(qMax(anchor, head)).position() + doc()->findBlock(qMax(anchor, head)).length() - 1 : end, false);
        else if (k == "o") { std::swap(anchor, head); showVisual(); }
        else if (k == "v" || k == "V") {
            const Mode want = k == "v" ? Visual : VisualLine;
            if (current == want) setMode(Normal);
            else { current = want; showVisual(); setMode(want); }
        }
        else if (k == "J") { moveTo(start); joinLines(qMax(2, doc()->findBlock(end).blockNumber() - doc()->findBlock(start).blockNumber() + 1)); setMode(Normal); }
        else if (k == "p" || k == "P") {
            const QString saved = reg; const bool savedLines = regLines;
            apply('d', start, end, lines);
            reg = saved; regLines = savedLines;
            paste(true, count);
        } else if (k == ":") { if (ex) ex(); }
        Q_UNUSED(c);
    }
    void normalCommand(const QString &k, int count, int pos) {
        auto c = ed->textCursor();
        const auto block = c.block();
        if (k == "i") setMode(Insert);
        else if (k == "a") { if (!c.atBlockEnd()) c.movePosition(QTextCursor::Right); ed->setTextCursor(c); setMode(Insert); }
        else if (k == "I") { moveTo(firstNonBlank(block)); setMode(Insert); }
        else if (k == "A") { c.movePosition(QTextCursor::EndOfBlock); ed->setTextCursor(c); setMode(Insert); }
        else if (k == "o" || k == "O") openLine(k == "O");
        else if (k == "x") { if (block.length() > 1) apply('d', pos, qMin(pos + count, block.position() + block.length() - 1), false); }
        else if (k == "X") { if (pos > block.position()) apply('d', qMax(block.position(), pos - count), pos, false); }
        else if (k == "s") { apply('c', pos, qMin(pos + count, block.position() + block.length() - 1), false); }
        else if (k == "S") { apply('c', pos, doc()->findBlockByNumber(qMin(doc()->blockCount() - 1, block.blockNumber() + count - 1)).position(), true); }
        else if (k == "D" || k == "C") apply(k == "D" ? 'd' : 'c', pos, block.position() + block.length() - 1, false);
        else if (k == "Y") apply('y', pos, doc()->findBlockByNumber(qMin(doc()->blockCount() - 1, block.blockNumber() + count - 1)).position(), true);
        else if (k == "p" || k == "P") paste(k == "P", count);
        else if (k == "u") { lit([&] { for (int i = 0; i < count; ++i) step ? step(true) : ed->undo(); }); setMode(Normal); }
        else if (k == "<C-r>") { lit([&] { for (int i = 0; i < count; ++i) step ? step(false) : ed->redo(); }); setMode(Normal); }
        else if (k == "J") joinLines(qMax(2, count));
        else if (k == "~") {
            const int end = qMin(pos + count, block.position() + block.length() - 1);
            if (end > pos) { apply('~', pos, end, false); moveTo(end); }
        } else if (k.size() == 2 && k[0] == 'r') {
            const int end = pos + count;
            if (end <= block.position() + block.length() - 1) {
                c.setPosition(pos);
                c.setPosition(end, QTextCursor::KeepAnchor);
                c.insertText(QString(count, k[1]));
                moveTo(end - 1);
            }
        } else if (k == "r") keys = (count > 1 ? QString::number(count) : QString()) + k;   // wait for the character
        else if (k == "v" || k == "V") {
            anchor = head = pos;
            current = k == "v" ? Visual : VisualLine;
            showVisual();
            setMode(current);
        } else if (k == "+" ) { moveTo(firstNonBlank(shownLine(block, count))); }
        else if (k == "-") { moveTo(firstNonBlank(shownLine(block, -count))); }
        else if (k == "<C-d>" || k == "<C-u>") {
            const int lines = qMax(1, ed->viewport()->height() / qMax(1, ed->fontMetrics().height()) / 2);
            moveTo(firstNonBlank(shownLine(block, k == "<C-d>" ? lines : -lines)));
            ed->centerCursor();
        } else if (k == "z") keys = k;
        else if (k.size() == 2 && k[0] == 'z' && QString("acoMR").contains(k[1])) { if (fold) fold(k[1].toLatin1()); }
        else if (k == "zz") ed->centerCursor();
        else if (k == "zt" || k == "zb") ed->centerCursor();
        else if (k == "/" || k == "?") { if (search) search(k == "?"); }
        else if (k == "n" || k == "N") { if (searchNext) for (int i = 0; i < count; ++i) searchNext(k == "N"); clamp(); }
        else if (k == "*" || k == "#") { if (searchWord) searchWord(wordUnder(), k == "#"); clamp(); }
        else if (k == ":") { if (ex) ex(); }
    }

    bool eventFilter(QObject *obj, QEvent *e) override {
        if (!on || obj != ed) return false;
        if (e->type() != QEvent::ShortcutOverride && e->type() != QEvent::KeyPress) return false;
        auto k = static_cast<QKeyEvent *>(e);
        const auto name = keyName(k);
        // Reserve Esc (and Ctrl+[) even when a popup is visible. Only KeyPress changes mode.
        if (current == Insert && name != "<Esc>") return false;
        if (e->type() == QEvent::ShortcutOverride) {
            if (name.isEmpty()) return false;
            e->accept();
            return true;
        }
        if (name.isEmpty()) {
            // keys Vi does not know: shortcuts go on; typed text is never inserted outside insert mode
            const auto t = k->text();
            return !t.isEmpty() && t[0].isPrint() && !(k->modifiers() & (Qt::ControlModifier | Qt::AltModifier));
        }
        return feed(name);
    }
};
