// SPDX-License-Identifier: MPL-2.0
// weles_editor.hpp — Weles's buffer: a QPlainTextEdit that behaves like a code editor (gutter with line numbers, git
// and diagnostic marks, indent guides, current line, bracket and occurrence highlights, auto-pairs, smart indent,
// line operations, an inline completion list, hover and drag-and-drop of files).
#pragma once
#include "apptheme.hpp"
#include <QtWidgets>
#ifdef WELES_SYNTAX
#include <KSyntaxHighlighting/Definition>
#include <KSyntaxHighlighting/Repository>
#include <KSyntaxHighlighting/SyntaxHighlighter>
#include <KSyntaxHighlighting/Theme>
namespace syntax = KSyntaxHighlighting;
static syntax::Repository &definitions() {
    static syntax::Repository repo;
    return repo;
}
#endif

namespace weles {

// The LSP language id of a file (also Weles's idea of its language): by name, then by extension, then by shebang.
inline QString languageId(const QString &path, const QString &firstLine = {}) {
    const QFileInfo info(path);
    const auto name = info.fileName();
    static const QHash<QString, QString> byName{
        {"Makefile", "makefile"},   {"makefile", "makefile"},   {"GNUmakefile", "makefile"},
        {"CMakeLists.txt", "cmake"}, {"PKGBUILD", "shellscript"}, {"Dockerfile", "dockerfile"},
        {".bashrc", "shellscript"}, {".zshrc", "shellscript"},  {".profile", "shellscript"},
        {"meson.build", "meson"}};
    if (byName.contains(name))
        return byName[name];
    if (info.suffix() == "C")
        return "cpp";
    static const QHash<QString, QString> byExt{
        {"c", "c"},          {"h", "cpp"},          {"cpp", "cpp"},         {"cc", "cpp"},
        {"cxx", "cpp"},      {"hh", "cpp"},         {"hpp", "cpp"},         {"hxx", "cpp"},
        {"ipp", "cpp"},      {"inl", "cpp"},        {"py", "python"},       {"pyi", "python"},
        {"rs", "rust"},      {"go", "go"},          {"js", "javascript"},   {"mjs", "javascript"},
        {"cjs", "javascript"}, {"jsx", "javascriptreact"}, {"ts", "typescript"}, {"mts", "typescript"},
        {"cts", "typescript"}, {"tsx", "typescriptreact"}, {"sh", "shellscript"}, {"bash", "shellscript"},
        {"zsh", "shellscript"}, {"ksh", "shellscript"}, {"lua", "lua"},     {"zig", "zig"},
        {"qml", "qml"},      {"json", "json"},      {"jsonc", "jsonc"},     {"md", "markdown"},
        {"markdown", "markdown"}, {"html", "html"}, {"htm", "html"},        {"css", "css"},
        {"scss", "scss"},    {"xml", "xml"},        {"svg", "xml"},         {"ui", "xml"},
        {"qrc", "xml"},      {"yaml", "yaml"},      {"yml", "yaml"},        {"toml", "toml"},
        {"java", "java"},    {"kt", "kotlin"},      {"cs", "csharp"},       {"rb", "ruby"},
        {"php", "php"},      {"sql", "sql"},        {"nix", "nix"},         {"cmake", "cmake"},
        {"ini", "ini"},      {"conf", "ini"},       {"cfg", "ini"},         {"desktop", "ini"},
        {"txt", "plaintext"}, {"swift", "swift"},   {"dart", "dart"},       {"hs", "haskell"},
        {"pl", "perl"},      {"r", "r"},            {"tex", "latex"},       {"el", "lisp"},
        {"lisp", "lisp"},    {"clj", "clojure"},    {"scm", "scheme"},      {"vim", "vim"}};
    const auto ext = info.suffix().toLower();
    if (byExt.contains(ext))
        return byExt[ext];
    if (firstLine.startsWith("#!")) {
        if (firstLine.contains("python"))
            return "python";
        if (firstLine.contains("node"))
            return "javascript";
        if (firstLine.contains(QRegularExpression("\\b(ba|z|k|da)?sh\\b")))
            return "shellscript";
        if (firstLine.contains("lua"))
            return "lua";
    }
    return ext.isEmpty() ? QString() : ext;
}

inline bool prose(const QString &lang) {
    return lang.isEmpty() || lang == "plaintext" || lang == "markdown" || lang == "latex";
}

// line comment, or the two halves of a block comment
inline QPair<QString, QString> commentFor(const QString &lang) {
    static const QStringList slashes{"c",    "cpp",   "rust",   "go",     "javascript", "javascriptreact",
                                     "typescript", "typescriptreact", "zig", "qml", "java", "kotlin",
                                     "csharp", "php", "jsonc", "scss", "swift", "dart"};
    static const QStringList hashes{"python", "shellscript", "yaml",  "toml", "ruby", "perl", "cmake",
                                    "makefile", "dockerfile", "nix", "r", "ini", "meson", "conf"};
    static const QStringList dashes{"lua", "sql", "haskell"};
    static const QStringList semis{"lisp", "clojure", "scheme"};
    if (slashes.contains(lang))
        return {"//", ""};
    if (hashes.contains(lang))
        return {"#", ""};
    if (dashes.contains(lang))
        return {"--", ""};
    if (semis.contains(lang))
        return {";;", ""};
    if (lang == "latex")
        return {"%", ""};
    if (lang == "vim")
        return {"\"", ""};
    if (lang == "css")
        return {"/*", "*/"};
    if (lang == "html" || lang == "xml" || lang == "markdown")
        return {"<!--", "-->"};
    return {};
}

// Subsequence match with bonuses for runs and for word starts; -1 when `pattern` is not in `text`.
inline int fuzzyScore(QStringView pattern, QStringView text) {
    if (pattern.isEmpty())
        return 0;
    int score = 0, ti = 0, last = -2;
    for (int pi = 0; pi < pattern.size(); ++pi) {
        const QChar exact = pattern[pi], pc = exact.toLower();
        bool found = false;
        for (; ti < text.size(); ++ti) {
            if (text[ti].toLower() != pc)
                continue;
            int s = 1;
            if (ti == last + 1)
                s += 6;
            if (ti == 0 || QStringView(u"/_-. :").contains(text[ti - 1]) ||
                (text[ti].isUpper() && text[ti - 1].isLower()))
                s += 5;
            if (text[ti] == exact)
                s += 1;
            score += s;
            last = ti++;
            found = true;
            break;
        }
        if (!found)
            return -1;
    }
    return score * 16 - int(text.size());
}

inline bool wordChar(QChar c) { return c.isLetterOrNumber() || c == '_'; }

inline QColor blend(QColor a, QColor b, qreal t) {
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}

struct Completion {
    QString label, text, detail, filter;
    int kind = 0;
};

} // namespace weles

class Buffer : public QPlainTextEdit {
    using Selection = QTextEdit::ExtraSelection;
    QWidget gutter{this};
    QListWidget *popup = new QListWidget(viewport());
    QList<weles::Completion> candidates;
    int completionStart = -1;
    QHash<int, int> errorLines; // line → worst severity (1 error, 2 warning, 3 info, 4 hint)
    apptheme::Theme theme;

    qreal space() const { return QFontMetricsF(font()).horizontalAdvance(' '); }
    int margin() const {
        return fontMetrics().horizontalAdvance('0') * qMax(3, int(QString::number(blockCount()).size())) + 34;
    }
    void layoutMargin() {
        int width = margin();
        setViewportMargins(width, 0, 0, 0);
        gutter.setGeometry(contentsRect().left(), contentsRect().top(), width, contentsRect().height());
        gutter.update();
    }
    void resizeEvent(QResizeEvent *e) override {
        QPlainTextEdit::resizeEvent(e);
        layoutMargin();
    }
    void paintGutter() {
        QPainter p(&gutter);
        const auto base = palette().color(QPalette::Base), text = palette().color(QPalette::Text);
        p.fillRect(gutter.rect(), base);
        p.setFont(font());
        const auto current = textCursor().block();
        const QColor added("#4fb46e"), changed("#4f94d4"), removed(theme.critical);
        const int numbers = gutter.width() - 18;
        for (auto block = firstVisibleBlock(); block.isValid(); block = block.next()) {
            const auto geo = blockBoundingGeometry(block).translated(contentOffset());
            if (geo.top() >= gutter.height())
                break;
            if (!block.isVisible())
                continue;
            const int y = qRound(geo.top()), h = qRound(geo.height()), line = block.blockNumber();
            p.setPen(block == current ? text : weles::blend(base, text, 0.38));
            p.drawText(0, y, numbers, fontMetrics().height(), Qt::AlignRight | Qt::AlignVCenter,
                       QString::number(line + 1));
            switch (git.value(line).unicode()) {
            case 'A':
                p.fillRect(2, y, 3, h, added);
                break;
            case 'M':
                p.fillRect(2, y, 3, h, changed);
                break;
            case 'D': {
                QPolygon arrow{{2, y - 4}, {8, y}, {2, y + 4}};
                p.setPen(Qt::NoPen);
                p.setBrush(removed);
                p.drawPolygon(arrow);
                break;
            }
            }
            if (errorLines.contains(line)) {
                int s = errorLines[line];
                QColor dot = diagnosticColor(s);
                p.setPen(Qt::NoPen);
                p.setBrush(dot);
                p.setRenderHint(QPainter::Antialiasing);
                p.drawEllipse(QPointF(gutter.width() - 9.5, y + fontMetrics().height() / 2.0), 3.2, 3.2);
                p.setRenderHint(QPainter::Antialiasing, false);
            }
        }
    }
    bool eventFilter(QObject *obj, QEvent *e) override {
        if (obj != &gutter)
            return false;
        if (e->type() == QEvent::Paint) {
            paintGutter();
            return true;
        }
        if (e->type() == QEvent::MouseButtonPress) {   // a click on a line number selects the line
            auto me = static_cast<QMouseEvent *>(e);
            auto c = cursorForPosition(QPoint(0, int(me->position().y())));
            auto block = c.block();
            c.setPosition(block.position());
            c.setPosition(block.next().isValid() ? block.next().position() : block.position() + block.length() - 1,
                          QTextCursor::KeepAnchor);
            setTextCursor(c);
            setFocus();
            return true;
        }
        return false;
    }
    void paintEvent(QPaintEvent *e) override {
        QPlainTextEdit::paintEvent(e);
        QPainter p(viewport());
        if (!ghost.isEmpty()) {
            p.save();
            p.setPen(palette().color(QPalette::PlaceholderText));
            auto rect = cursorRect();
            rect.setLeft(rect.left()+2);
            rect.setRight(viewport()->width());
            p.drawText(rect, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, ghost);
            p.restore();
        }
        const qreal sp = space(), x0 = contentOffset().x() + document()->documentMargin();
        QColor guide = palette().color(QPalette::Text);
        guide.setAlphaF(0.10);
        p.setPen(QPen(guide, 1));
        if (ruler > 0) {
            qreal x = qRound(x0 + ruler * sp) + 0.5;
            p.drawLine(QLineF(x, 0, x, viewport()->height()));
        }
        if (!guides)
            return;
        int last = 0;
        for (auto block = firstVisibleBlock(); block.isValid(); block = block.next()) {
            const auto geo = blockBoundingGeometry(block).translated(contentOffset());
            if (geo.top() > e->rect().bottom())
                break;
            if (!block.isVisible())
                continue;
            int indent = 0;
            bool blank = true;
            for (QChar ch : block.text()) {
                if (ch == ' ')
                    ++indent;
                else if (ch == '\t')
                    indent += indentWidth - indent % indentWidth;
                else {
                    blank = false;
                    break;
                }
            }
            if (blank)
                indent = last;   // blank lines carry the guides of the code above
            else
                last = indent;
            for (int col = 0; col < indent; col += indentWidth) {
                qreal x = qRound(x0 + col * sp) + 0.5;
                p.drawLine(QLineF(x, geo.top(), x, geo.bottom()));
            }
        }
    }

    // ---- typing -------------------------------------------------------------------------------------------------
    QString unit() const { return useTabs ? QString("\t") : QString(indentWidth, ' '); }
    static QString leading(const QString &s) {
        int i = 0;
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t'))
            ++i;
        return s.left(i);
    }
    int visualColumn(const QString &prefix) const {
        int col = 0;
        for (QChar ch : prefix)
            col += ch == '\t' ? indentWidth - col % indentWidth : 1;
        return col;
    }
    static QChar closerFor(QChar c) {
        switch (c.unicode()) {
        case '(': return ')';
        case '[': return ']';
        case '{': return '}';
        case '"': return '"';
        case '\'': return '\'';
        case '`': return '`';
        }
        return {};
    }
    void newline() {
        auto c = textCursor();
        c.beginEditBlock();
        c.removeSelectedText();
        const auto text = c.block().text();
        const auto prefix = text.left(c.positionInBlock());
        auto indent = leading(prefix);
        const auto trimmed = prefix.trimmed();
        const QChar before = trimmed.isEmpty() ? QChar() : trimmed.back();
        const QChar after = c.positionInBlock() < text.size() ? text[c.positionInBlock()] : QChar();
        const bool opens = QString("{[(").contains(before) && !before.isNull();
        const bool colon = before == ':' && (lang == "python" || lang == "yaml" || lang == "nim");
        if (opens && !after.isNull() && after == closerFor(before)) {
            c.insertText("\n" + indent + unit());
            int keep = c.position();
            c.insertText("\n" + indent);
            c.setPosition(keep);
        } else if (opens || colon)
            c.insertText("\n" + indent + unit());
        else {
            // the whitespace right of the cursor would only push the new line's text off its indent
            while (c.positionInBlock() < c.block().text().size() && c.block().text()[c.positionInBlock()] == ' ')
                c.deleteChar();
            c.insertText("\n" + indent);
        }
        c.endEditBlock();
        setTextCursor(c);
        ensureCursorVisible();
    }
    void insertIndent() {
        auto c = textCursor();
        if (useTabs) {
            c.insertText("\t");
        } else {
            int col = visualColumn(c.block().text().left(c.positionInBlock()));
            c.insertText(QString(indentWidth - col % indentWidth, ' '));
        }
        setTextCursor(c);
    }
    bool backspace() {
        auto c = textCursor();
        if (c.hasSelection())
            return false;
        const int col = c.positionInBlock();
        if (col == 0)
            return false;
        const auto text = c.block().text();
        const QChar prev = text[col - 1], next = col < text.size() ? text[col] : QChar();
        if (autoClose && !next.isNull() && closerFor(prev) == next) {
            c.movePosition(QTextCursor::Left);
            c.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, 2);
            c.removeSelectedText();
            setTextCursor(c);
            return true;
        }
        const auto prefix = text.left(col);
        if (!useTabs && !prefix.isEmpty() && prefix.count(' ') == prefix.size()) {
            int remove = col % indentWidth ? col % indentWidth : indentWidth;
            c.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, qMin(remove, col));
            c.removeSelectedText();
            setTextCursor(c);
            return true;
        }
        return false;
    }
    bool autoPair(QChar ch) {
        static const QString openers = "([{\"'`", closers = ")]}\"'`";
        auto c = textCursor();
        const auto text = c.block().text();
        const int col = c.positionInBlock();
        const QChar next = col < text.size() ? text[col] : QChar(), prev = col > 0 ? text[col - 1] : QChar();
        const bool quote = ch == '"' || ch == '\'' || ch == '`';
        if (!autoClose)
            return false;
        if (closers.contains(ch) && !c.hasSelection() && next == ch) {   // step over the closer already there
            c.movePosition(QTextCursor::Right);
            setTextCursor(c);
            return true;
        }
        if (!openers.contains(ch) || (ch == '\'' && weles::prose(lang)) || (ch == '`' && lang.isEmpty()))
            return false;
        if (c.hasSelection()) {   // wrap the selection
            int start = c.selectionStart(), length = c.selectionEnd() - start;
            auto inner = c.selectedText();
            c.insertText(ch + inner + closerFor(ch));
            c.setPosition(start + 1);
            c.setPosition(start + 1 + length, QTextCursor::KeepAnchor);
            setTextCursor(c);
            return true;
        }
        if (quote && (weles::wordChar(prev) || prev == ch))
            return false;
        if (!(next.isNull() || next.isSpace() || QString(")]};,:").contains(next)))
            return false;
        c.insertText(QString(ch) + closerFor(ch));
        c.movePosition(QTextCursor::Left);
        setTextCursor(c);
        return true;
    }
    void smartHome(bool select) {
        auto c = textCursor();
        const int first = leading(c.block().text()).size();
        const int target = c.positionInBlock() == first ? 0 : first;
        c.setPosition(c.block().position() + target, select ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
        setTextCursor(c);
    }
    void afterTyping(QChar ch) {
        const auto c = textCursor();
        const auto text = c.block().text();
        const int col = c.positionInBlock();
        const QChar before = col > 1 ? text[col - 2] : QChar();
        if (weles::wordChar(ch)) {
            if (popup->isVisible())
                refilter();
            else
                autoComplete.start();
        } else if (ch == '.' || (ch == '>' && before == '-') || (ch == ':' && before == ':')) {
            hidePopup();
            triggered = true;
            autoComplete.start();
        } else
            hidePopup();
    }
    void keyPressEvent(QKeyEvent *e) override {
        const auto mods = e->modifiers() & ~Qt::KeypadModifier;
        if (popup->isVisible()) {
            const int key = e->key();
            if (key == Qt::Key_Up || key == Qt::Key_Down || key == Qt::Key_PageUp || key == Qt::Key_PageDown) {
                const int n = popup->count();
                int step = key == Qt::Key_Up ? -1 : key == Qt::Key_Down ? 1 : key == Qt::Key_PageUp ? -8 : 8;
                int row = popup->currentRow() + step;
                row = qAbs(step) == 1 ? (row + n) % n : qBound(0, row, n - 1);
                popup->setCurrentRow(row);
                return;
            }
            if ((key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Tab) && mods == Qt::NoModifier) {
                acceptCompletion();
                return;
            }
            if (key == Qt::Key_Escape) {
                hidePopup();
                return;
            }
        }
        const QString typed = e->text();
        if (mods == Qt::NoModifier || mods == Qt::ShiftModifier) {
            switch (e->key()) {
            case Qt::Key_Return:
            case Qt::Key_Enter:
                hidePopup();
                newline();
                return;
            case Qt::Key_Tab:
                if (mods == Qt::NoModifier) {
                    auto c = textCursor();
                    if (document()->findBlock(c.selectionStart()) != document()->findBlock(c.selectionEnd()))
                        indentLines(true);
                    else
                        insertIndent();
                    return;
                }
                break;
            case Qt::Key_Backtab:
                indentLines(false);
                return;
            case Qt::Key_Backspace:
                if (mods == Qt::NoModifier && backspace()) {
                    if (popup->isVisible())
                        refilter();
                    return;
                }
                break;
            case Qt::Key_Home:
                smartHome(mods & Qt::ShiftModifier);
                return;
            }
            if (typed.size() == 1 && autoPair(typed[0])) {
                afterTyping(typed[0]);
                return;
            }
        }
        QPlainTextEdit::keyPressEvent(e);
        if (typed.size() == 1 && typed[0].isPrint() && !(mods & (Qt::ControlModifier | Qt::AltModifier)))
            afterTyping(typed[0]);
        else if (popup->isVisible() && (e->key() == Qt::Key_Backspace || e->key() == Qt::Key_Delete ||
                                        e->key() == Qt::Key_Left || e->key() == Qt::Key_Right))
            refilter();
    }
    void focusOutEvent(QFocusEvent *e) override {
        if (e->reason() != Qt::PopupFocusReason)
            hidePopup();
        QPlainTextEdit::focusOutEvent(e);
    }
    void mousePressEvent(QMouseEvent *e) override {
        hidePopup();
        auto c = textCursor();
        int at = cursorForPosition(e->pos()).position();
        if (e->button() == Qt::LeftButton && e->modifiers() == Qt::ControlModifier) {
            if (c.hasSelection() && at >= c.selectionStart() && at < c.selectionEnd()) {
                route();   // STYX: Ctrl+click on the selection sends it on
            } else {
                setTextCursor(cursorForPosition(e->pos()));
                if (definition)
                    definition();
            }
            e->accept();
            return;
        }
        QPlainTextEdit::mousePressEvent(e);
    }
    bool viewportEvent(QEvent *e) override {
        if (e->type() == QEvent::ToolTip) {
            auto he = static_cast<QHelpEvent *>(e);
            auto c = cursorForPosition(he->pos());
            auto end = c;
            end.movePosition(QTextCursor::EndOfBlock);
            if (he->pos().x() > cursorRect(end).right() + 4 || c.block().text().trimmed().isEmpty()) {
                QToolTip::hideText();
                return true;
            }
            const auto diag = diagnosticAt(c.blockNumber(), c.positionInBlock());
            if (hover)
                hover(he->globalPos(), c.blockNumber(), c.positionInBlock(), diag);
            else if (!diag.isEmpty())
                QToolTip::showText(he->globalPos(), diag, viewport());
            return true;
        }
        return QPlainTextEdit::viewportEvent(e);
    }
    void wheelEvent(QWheelEvent *e) override {
        if (e->modifiers() & Qt::ControlModifier) {
            if (zoomed && e->angleDelta().y())
                zoomed(e->angleDelta().y() > 0 ? 1 : -1);
            e->accept();
            return;
        }
        QPlainTextEdit::wheelEvent(e);
    }
    bool canInsertFromMimeData(const QMimeData *source) const override {
        return source->hasUrls() || QPlainTextEdit::canInsertFromMimeData(source);
    }
    void insertFromMimeData(const QMimeData *source) override {
        if (source->hasUrls() && openUrls) {
            openUrls(source->urls());
            return;
        }
        QPlainTextEdit::insertFromMimeData(source);
    }

    // ---- completion list ----------------------------------------------------------------------------------------
    void refilter() {
        auto c = textCursor();
        if (completionStart < 0 || c.position() < completionStart ||
            document()->findBlock(completionStart) != c.block()) {
            hidePopup();
            return;
        }
        const auto prefix = c.block().text().mid(completionStart - c.block().position(),
                                                 c.position() - completionStart);
        for (QChar ch : prefix)
            if (!weles::wordChar(ch)) {
                hidePopup();
                return;
            }
        QList<QPair<int, int>> ranked;
        for (int i = 0; i < candidates.size(); ++i) {
            int s = weles::fuzzyScore(prefix, candidates[i].filter);
            if (s >= 0)
                ranked.append({prefix.isEmpty() ? 0 : -s, i});
        }
        std::stable_sort(ranked.begin(), ranked.end(), [](auto a, auto b) { return a.first < b.first; });
        if (ranked.isEmpty() || (ranked.size() == 1 && candidates[ranked[0].second].text == prefix)) {
            hidePopup();
            return;
        }
        popup->clear();
        static const QHash<int, QString> glyphs{{2, "ƒ"}, {3, "ƒ"}, {4, "ƒ"}, {5, "◇"}, {6, "𝑥"}, {7, "◆"},
                                                {8, "◆"}, {9, "▣"}, {10, "◇"}, {13, "∈"}, {14, "⌘"}, {21, "π"},
                                                {22, "◆"}, {25, "T"}, {1, "≡"}};
        int widest = 0;
        for (int i = 0; i < qMin(int(ranked.size()), 200); ++i) {
            const auto &cand = candidates[ranked[i].second];
            auto label = glyphs.value(cand.kind, "·") + "  " + cand.label;
            auto item = new QListWidgetItem(label, popup);
            item->setData(Qt::UserRole, ranked[i].second);
            if (!cand.detail.isEmpty())
                item->setToolTip(cand.detail);
            widest = qMax(widest, popup->fontMetrics().horizontalAdvance(label));
        }
        popup->setCurrentRow(0);
        const int rowHeight = qMax(popup->sizeHintForRow(0), popup->fontMetrics().height() + 4);
        const int h = qMin(popup->count(), 10) * rowHeight + 6, w = qBound(240, widest + 48, 560);
        auto start = c;
        start.setPosition(completionStart);
        auto rect = cursorRect(start);
        QPoint pos = rect.bottomLeft() + QPoint(-6, 3);
        if (pos.y() + h > viewport()->height() && rect.top() - h - 3 > 0)
            pos.setY(rect.top() - h - 3);
        pos.setX(qMax(0, qMin(pos.x(), viewport()->width() - w)));
        popup->setGeometry(QRect(pos, QSize(w, h)));
        popup->show();
        popup->raise();
    }
    void acceptCompletion() {
        auto item = popup->currentItem();
        if (!item) {
            hidePopup();
            return;
        }
        const auto cand = candidates.value(item->data(Qt::UserRole).toInt());
        auto c = textCursor();
        c.beginEditBlock();
        c.setPosition(completionStart);
        c.setPosition(textCursor().position(), QTextCursor::KeepAnchor);
        c.insertText(cand.text);
        c.endEditBlock();
        setTextCursor(c);
        hidePopup();
    }

    // ---- decoration ---------------------------------------------------------------------------------------------
    int matchBracket(int pos) const {
        static const QString open = "([{", close = ")]}";
        const QChar ch = document()->characterAt(pos);
        int kind = open.indexOf(ch), dir = 1;
        if (kind < 0) {
            kind = close.indexOf(ch);
            dir = -1;
        }
        if (kind < 0)
            return -1;
        const QChar mine = ch, other = dir > 0 ? close[kind] : open[kind];
        int depth = 0;
        const int limit = document()->characterCount();
        for (int i = pos, steps = 0; i >= 0 && i < limit && steps < 100000; i += dir, ++steps) {
            const QChar at = document()->characterAt(i);
            if (at == mine)
                ++depth;
            else if (at == other && --depth == 0)
                return i;
        }
        return -1;
    }
    QString wordUnderCursor(const QTextCursor &c) const {
        const auto text = c.block().text();
        int a = c.positionInBlock(), b = a;
        while (a > 0 && weles::wordChar(text[a - 1]))
            --a;
        while (b < text.size() && weles::wordChar(text[b]))
            ++b;
        return text.mid(a, b - a);
    }
    void decorate() {
        QList<Selection> list;
        const auto c = textCursor();
        const QColor base = palette().color(QPalette::Base), text = palette().color(QPalette::Text);
        if (!c.hasSelection()) {
            Selection s;
            s.format.setBackground(weles::blend(base, text, 0.05));
            s.format.setProperty(QTextFormat::FullWidthSelection, true);
            s.cursor = c;
            list << s;
        }
        const auto first = firstVisibleBlock();
        auto lastBlock = cursorForPosition(QPoint(viewport()->width(), viewport()->height())).block();
        auto scan = [&](const QRegularExpression &re, const QTextCharFormat &format) {
            if (!re.isValid() || re.pattern().isEmpty())
                return;
            int count = 0;
            for (auto b = first; b.isValid() && count < 2000; b = b.next()) {
                auto it = re.globalMatch(b.text());
                while (it.hasNext() && count < 2000) {
                    auto m = it.next();
                    if (m.capturedLength() == 0)
                        break;
                    Selection s;
                    s.cursor = QTextCursor(document());
                    s.cursor.setPosition(b.position() + int(m.capturedStart()));
                    s.cursor.setPosition(b.position() + int(m.capturedEnd()), QTextCursor::KeepAnchor);
                    s.format = format;
                    list << s;
                    ++count;
                }
                if (b == lastBlock)
                    break;
            }
        };
        // other occurrences of the word under the cursor, or of the selected text
        QString needle;
        bool whole = false;
        if (c.hasSelection()) {
            auto sel = c.selectedText();
            if (sel.size() <= 200 && !sel.contains(QChar::ParagraphSeparator) && !sel.trimmed().isEmpty())
                needle = sel;
        } else if (auto word = wordUnderCursor(c); word.size() >= 2 && !word[0].isDigit()) {
            needle = word;
            whole = true;
        }
        if (!needle.isEmpty()) {
            QTextCharFormat f;
            f.setBackground(weles::blend(base, QColor(theme.accent), 0.16));
            auto escaped = QRegularExpression::escape(needle);
            scan(QRegularExpression(whole ? "\\b" + escaped + "\\b" : escaped), f);
        }
        if (!findPattern.pattern().isEmpty()) {
            QTextCharFormat f;
            QColor amber(theme.amber);
            amber.setAlphaF(0.35);
            f.setBackground(amber);
            scan(findPattern, f);
        }
        int bracket = matchBracket(c.position()), at = c.position();
        if (bracket < 0 && c.position() > 0) {
            at = c.position() - 1;
            bracket = matchBracket(at);
        }
        if (bracket >= 0) {
            for (int pos : {at, bracket}) {
                Selection s;
                s.cursor = QTextCursor(document());
                s.cursor.setPosition(pos);
                s.cursor.setPosition(pos + 1, QTextCursor::KeepAnchor);
                s.format.setBackground(weles::blend(base, text, 0.18));
                s.format.setFontWeight(QFont::Bold);
                list << s;
            }
        }
        int shown = 0;
        for (auto v : errors) {
            if (++shown > 500)
                break;
            auto d = v.toObject();
            auto range = d["range"].toObject();
            int a = positionOf(range["start"].toObject()), b = positionOf(range["end"].toObject());
            if (b <= a) {
                QTextCursor w(document());
                w.setPosition(a);
                w.movePosition(QTextCursor::EndOfWord, QTextCursor::KeepAnchor);
                b = qMax(w.position(), a + 1);
            }
            Selection s;
            s.cursor = QTextCursor(document());
            s.cursor.setPosition(qMin(a, document()->characterCount() - 1));
            s.cursor.setPosition(qMin(b, document()->characterCount() - 1), QTextCursor::KeepAnchor);
            int severity = d["severity"].toInt(1);
            s.format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
            s.format.setUnderlineColor(diagnosticColor(severity));
            list << s;
        }
        setExtraSelections(list);
    }

public:
    QString path, lang, syntaxName, ghost;
    QByteArray original;
    bool bom = false, crlf = false, newPath = false, useTabs = false, autoClose = true, guides = true;
    bool triggered = false;   // the pending automatic completion follows a trigger character (. -> ::)
    int indentWidth = 4, ruler = 0;
    QTimer debounce, autoComplete, decorateTimer;
    QJsonArray errors;
    QJsonObject diagnosticOverrides;
    static const QStringList &diagnosticKeys() {
        static const QStringList keys{"error","warning","info","hint"};
        return keys;
    }
    QColor diagnosticColor(int severity) const {
        const auto fallback = severity == 1 ? theme.critical : severity == 2 ? theme.amber : theme.fgDim;
        return QColor(diagnosticOverrides.value(diagnosticKeys().value(severity-1)).toString(fallback));
    }
    int lineSeverity(int line) const { return errorLines.value(line); }
    bool themedBase = false;   // keep the window theme's background under a syntax theme
    QHash<int, QChar> git;   // line → 'A' added, 'M' modified, 'D' lines removed above
    QRegularExpression findPattern;
    std::function<void()> route, definition;
    std::function<void(bool manual)> completionRequested;
    std::function<void(QPoint, int, int, QString)> hover;
    std::function<void(QList<QUrl>)> openUrls;
    std::function<void(int)> zoomed;
#ifdef WELES_SYNTAX
    syntax::SyntaxHighlighter *highlighter = new syntax::SyntaxHighlighter(document());
#endif
    Buffer() {
        setLineWrapMode(NoWrap);
        setFrameShape(QFrame::NoFrame);
        setCursorWidth(2);
        document()->setDocumentMargin(10);
        gutter.installEventFilter(this);
        gutter.setCursor(Qt::PointingHandCursor);
        popup->setObjectName("completion");
        popup->setFocusPolicy(Qt::NoFocus);
        popup->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        popup->setUniformItemSizes(true);
        popup->hide();
        connect(popup, &QListWidget::itemClicked, this, [this] { acceptCompletion(); });
        debounce.setSingleShot(true);
        debounce.setInterval(240);
        autoComplete.setSingleShot(true);
        autoComplete.setInterval(160);
        connect(&autoComplete, &QTimer::timeout, this, [this] {
            if (!hasFocus() || !completionRequested)
                return;
            auto c = textCursor();
            const auto prefix = c.block().text().left(c.positionInBlock());
            int word = 0;
            while (word < prefix.size() && weles::wordChar(prefix[prefix.size() - 1 - word]))
                ++word;
            if (triggered || word >= 2)
                completionRequested(false);
            triggered = false;
        });
        decorateTimer.setSingleShot(true);
        decorateTimer.setInterval(0);
        connect(&decorateTimer, &QTimer::timeout, this, [this] { decorate(); });
        connect(this, &Buffer::blockCountChanged, this, [this] { layoutMargin(); });
        connect(this, &Buffer::updateRequest, this, [this](const QRect &, int dy) {
            gutter.update();
            if (dy)
                decorateTimer.start();
        });
        connect(this, &Buffer::cursorPositionChanged, this, [this] {
            gutter.update();
            decorateTimer.start();
        });
        connect(this, &Buffer::textChanged, this, [this] { decorateTimer.start(); });
        connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this] {
            hidePopup();
            decorateTimer.start();
        });
    }
    void applyTheme(const apptheme::Theme &t, int pixelSize, const QString &syntaxTheme = {}, const QString &fontOverride = {}) {
        theme = t;
        auto f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        if (!fontOverride.isEmpty() && QFontDatabase::families().contains(fontOverride))
            f = QFont(fontOverride);
        else if (QFontDatabase::families().contains(t.font) && QFontDatabase::isFixedPitch(t.font))
            f = QFont(t.font);
        f.setStyleHint(QFont::Monospace);
        f.setPixelSize(pixelSize);
        setFont(f);
        popup->setFont(f);
        setTabStopDistance(space() * indentWidth);
        QPalette pal = qApp->palette();
#ifdef WELES_SYNTAX
        auto th = syntaxTheme.isEmpty() ? syntax::Theme() : definitions().theme(syntaxTheme);
        const bool custom = th.isValid();
        if (!custom)
            th = definitions().defaultTheme(t.dark ? syntax::Repository::DarkTheme : syntax::Repository::LightTheme);
        if (custom && !themedBase) {
            pal.setColor(QPalette::Base, QColor::fromRgba(th.editorColor(syntax::Theme::BackgroundColor)));
            pal.setColor(QPalette::Text, QColor::fromRgba(th.textColor(syntax::Theme::Normal)));
            pal.setColor(QPalette::Highlight, QColor::fromRgba(th.editorColor(syntax::Theme::TextSelection)));
            pal.setColor(QPalette::HighlightedText, pal.color(QPalette::Text));
        } else if (custom)   // Weles's own theme: its background and selection, the syntax theme's ink
            pal.setColor(QPalette::Text, QColor::fromRgba(th.textColor(syntax::Theme::Normal)));
        highlighter->setTheme(th);
        rehighlightDefinition();
#else
        Q_UNUSED(syntaxTheme);
#endif
        setPalette(pal);
        // The viewport may retain an explicit palette after Qt repolishes the window.
        viewport()->setPalette(pal);
        viewport()->update();
        layoutMargin();
        decorate();
    }
    void rehighlightDefinition() {
#ifdef WELES_SYNTAX
        auto def = syntaxName.isEmpty() ? definitions().definitionForFileName(path)
                                        : definitions().definitionForName(syntaxName);
        if (!def.isValid() && !lang.isEmpty()) {
            static const QHash<QString, QString> names{{"shellscript", "Bash"}, {"python", "Python"},
                                                       {"javascript", "JavaScript"}, {"lua", "Lua"}};
            def = definitions().definitionForName(names.value(lang));
        }
        highlighter->setDefinition(def);
        highlighter->rehighlight();
#endif
    }
    QString syntaxLabel() const {
#ifdef WELES_SYNTAX
        if (highlighter->definition().isValid())
            return highlighter->definition().name();
#endif
        return lang.isEmpty() ? QString("Plain Text") : lang;
    }
    void detectLanguage() { lang = weles::languageId(path, document()->firstBlock().text()); }
    // spaces or tabs, and how many spaces, from the lines that are already there
    void detectIndent() {
        int tabs = 0, spaces = 0;
        QHash<int, int> widths;
        int previous = 0, lines = 0;
        for (auto b = document()->firstBlock(); b.isValid() && lines < 2000; b = b.next(), ++lines) {
            const auto text = b.text();
            if (text.trimmed().isEmpty())
                continue;
            if (text.startsWith('\t'))
                ++tabs;
            int n = 0;
            while (n < text.size() && text[n] == ' ')
                ++n;
            if (n > 0 && text.size() > n && text[n] != '*')
                ++spaces;
            int delta = qAbs(n - previous);
            if (delta >= 2 && delta <= 8)
                ++widths[delta];
            previous = n;
        }
        useTabs = tabs > spaces;
        if (!useTabs && !widths.isEmpty()) {
            int best = 4, votes = 0;
            for (auto it = widths.begin(); it != widths.end(); ++it)
                if (it.value() > votes || (it.value() == votes && it.key() < best)) {
                    best = it.key();
                    votes = it.value();
                }
            indentWidth = best == 2 || best == 4 || best == 8 || best == 3 ? best : 4;
        }
        setTabStopDistance(space() * indentWidth);
    }
    QString uri() const { return QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded); }
    int positionOf(const QJsonObject &pos) const {
        auto block = document()->findBlockByNumber(pos["line"].toInt());
        if (!block.isValid())
            return qMax(0, document()->characterCount() - 1);
        return block.position() + qBound(0, pos["character"].toInt(), block.length() - 1);
    }
    void go(QJsonObject pos) {
        QTextCursor c(document());
        c.setPosition(positionOf(pos));
        setTextCursor(c);
        centerCursor();
        setFocus();
    }
    void goToLine(int line, int column = 0) {
        go(QJsonObject{{"line", line}, {"character", column}});
    }
    QByteArray bytes() const {
        auto text = document()->toRawText().replace(QChar::ParagraphSeparator, '\n').replace(QChar::LineSeparator, '\n');
        if (crlf)
            text.replace("\n", "\r\n");
        return (bom ? QByteArray::fromHex("efbbbf") : QByteArray()) + text.toUtf8();
    }
    void setErrors(const QJsonArray &list) {
        errors = list;
        errorLines.clear();
        for (auto v : list) {
            auto d = v.toObject();
            int line = d["range"].toObject()["start"].toObject()["line"].toInt();
            int severity = d["severity"].toInt(1);
            errorLines[line] = errorLines.contains(line) ? qMin(errorLines[line], severity) : severity;
        }
        gutter.update();
        decorate();
    }
    int errorCount(int severity) const {
        int n = 0;
        for (auto v : errors)
            n += v.toObject()["severity"].toInt(1) == severity;
        return n;
    }
    QString diagnosticAt(int line, int column) const {
        QStringList found;
        for (auto v : errors) {
            auto d = v.toObject();
            auto range = d["range"].toObject();
            auto a = range["start"].toObject(), b = range["end"].toObject();
            int l0 = a["line"].toInt(), l1 = b["line"].toInt(), c0 = a["character"].toInt(), c1 = b["character"].toInt();
            bool inside = (line > l0 || (line == l0 && column >= c0)) && (line < l1 || (line == l1 && column <= c1));
            if (inside || (l0 == l1 && line == l0 && c0 == c1 && qAbs(column - c0) <= 1))
                found << d["message"].toString();
        }
        return found.join("\n");
    }
    void setGit(const QHash<int, QChar> &marks) {
        git = marks;
        gutter.update();
    }
    void setFind(const QRegularExpression &re) {
        findPattern = re;
        decorate();
    }
    void setWrap(bool on) { setLineWrapMode(on ? WidgetWidth : NoWrap); }
    void setWhitespace(bool on) {
        auto option = document()->defaultTextOption();
        option.setFlags(on ? option.flags() | QTextOption::ShowTabsAndSpaces
                           : option.flags() & ~QTextOption::ShowTabsAndSpaces);
        document()->setDefaultTextOption(option);
    }
    void refreshGutter() { gutter.update(); viewport()->update(); }

    // ---- completion API -----------------------------------------------------------------------------------------
    int wordStart() const {
        auto c = textCursor();
        const auto text = c.block().text();
        int col = c.positionInBlock();
        while (col > 0 && weles::wordChar(text[col - 1]))
            --col;
        return c.block().position() + col;
    }
    QString currentPrefix() const {
        auto c = textCursor();
        int start = wordStart();
        return c.block().text().mid(start - c.block().position(), c.position() - start);
    }
    void showCompletions(const QList<weles::Completion> &list, int start) {
        if (!ghost.isEmpty()) return;
        candidates = list;
        completionStart = start;
        refilter();
    }
    void hidePopup() {
        popup->hide();
        completionStart = -1;
    }
    bool completing() const { return popup->isVisible(); }

    // ---- line operations ----------------------------------------------------------------------------------------
    QPair<QTextBlock, QTextBlock> selectedBlocks() const {
        auto c = textCursor();
        auto first = document()->findBlock(c.selectionStart()), last = document()->findBlock(c.selectionEnd());
        if (c.hasSelection() && last != first && c.selectionEnd() == last.position())
            last = last.previous();
        return {first, last};
    }
    void indentLines(bool in) {
        auto [first, last] = selectedBlocks();
        QTextCursor e(document());
        e.beginEditBlock();
        for (auto b = first;; b = b.next()) {
            e.setPosition(b.position());
            const auto text = b.text();
            if (in) {
                if (!text.trimmed().isEmpty())
                    e.insertText(unit());
            } else {
                int n = 0;
                if (text.startsWith('\t'))
                    n = 1;
                else
                    while (n < indentWidth && n < text.size() && text[n] == ' ')
                        ++n;
                e.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, n);
                e.removeSelectedText();
            }
            if (b == last)
                break;
        }
        e.endEditBlock();
        auto c = textCursor();
        c.setPosition(first.position());
        c.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
        setTextCursor(c);
    }
    void moveLines(int dir) {
        auto [first, last] = selectedBlocks();
        if ((dir < 0 && !first.previous().isValid()) || (dir > 0 && !last.next().isValid()))
            return;
        auto c = textCursor();
        const int anchor = c.anchor() - first.position(), pos = c.position() - first.position();
        QTextCursor e(document());
        e.beginEditBlock();
        e.setPosition(first.position());
        e.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
        const auto lines = e.selectedText();
        int start;
        if (dir < 0) {
            auto prev = first.previous();
            start = prev.position();
            const auto prevText = prev.text();
            e.setPosition(prev.position());
            e.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
            e.insertText(lines + "\n" + prevText);
        } else {
            auto next = last.next();
            const auto nextText = next.text();
            start = first.position() + int(nextText.size()) + 1;
            e.setPosition(first.position());
            e.setPosition(next.position() + next.length() - 1, QTextCursor::KeepAnchor);
            e.insertText(nextText + "\n" + lines);
        }
        e.endEditBlock();
        c.setPosition(start + anchor);
        c.setPosition(start + pos, QTextCursor::KeepAnchor);
        setTextCursor(c);
    }
    void duplicateLines() {
        auto [first, last] = selectedBlocks();
        auto c = textCursor();
        const int anchor = c.anchor(), pos = c.position();
        QTextCursor e(document());
        e.setPosition(first.position());
        e.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
        const auto lines = e.selectedText();
        e.setPosition(last.position() + last.length() - 1);
        e.insertText("\n" + lines);
        const int shift = int(lines.size()) + 1;
        c.setPosition(anchor + shift);
        c.setPosition(pos + shift, QTextCursor::KeepAnchor);
        setTextCursor(c);
    }
    void deleteLines() {
        auto [first, last] = selectedBlocks();
        QTextCursor e(document());
        if (last.next().isValid()) {
            e.setPosition(first.position());
            e.setPosition(last.next().position(), QTextCursor::KeepAnchor);
        } else {
            e.setPosition(first.previous().isValid() ? first.position() - 1 : first.position());
            e.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
        }
        e.removeSelectedText();
        setTextCursor(e);
    }
    void selectLine() {
        auto c = textCursor();
        auto [first, last] = selectedBlocks();
        if (c.hasSelection() && last.next().isValid() && c.selectionEnd() == last.next().position() - 0 &&
            c.selectionStart() == first.position())
            last = last.next();   // pressing again takes the next line too
        c.setPosition(first.position());
        c.setPosition(last.next().isValid() ? last.next().position() : last.position() + last.length() - 1,
                      QTextCursor::KeepAnchor);
        setTextCursor(c);
    }
    bool toggleComment() {
        const auto [open, close] = weles::commentFor(lang);
        if (open.isEmpty())
            return false;
        auto [first, last] = selectedBlocks();
        bool all = true;
        int column = INT_MAX;
        for (auto b = first;; b = b.next()) {
            const auto text = b.text();
            if (!text.trimmed().isEmpty()) {
                column = qMin(column, int(leading(text).size()));
                if (!text.trimmed().startsWith(open))
                    all = false;
            }
            if (b == last)
                break;
        }
        if (column == INT_MAX)
            return true;
        QTextCursor e(document());
        e.beginEditBlock();
        for (auto b = first;; b = b.next()) {
            const auto text = b.text();
            if (!text.trimmed().isEmpty()) {
                if (all) {
                    int at = int(text.indexOf(open));
                    int n = int(open.size()) + (text.mid(at + open.size(), 1) == " " ? 1 : 0);
                    if (!close.isEmpty()) {
                        int end = int(text.lastIndexOf(close));
                        if (end >= at + n) {
                            int m = int(close.size()), from = end;
                            if (from > 0 && text[from - 1] == ' ')
                                --from, ++m;
                            e.setPosition(b.position() + from);
                            e.setPosition(b.position() + from + m, QTextCursor::KeepAnchor);
                            e.removeSelectedText();
                        }
                    }
                    e.setPosition(b.position() + at);
                    e.setPosition(b.position() + at + n, QTextCursor::KeepAnchor);
                    e.removeSelectedText();
                } else {
                    if (!close.isEmpty()) {
                        e.setPosition(b.position() + int(text.size()));
                        e.insertText(" " + close);
                    }
                    e.setPosition(b.position() + column);
                    e.insertText(open + " ");
                }
            }
            if (b == last)
                break;
        }
        e.endEditBlock();
        return true;
    }
    void selectNextOccurrence() {
        auto c = textCursor();
        if (!c.hasSelection()) {
            c.select(QTextCursor::WordUnderCursor);
            setTextCursor(c);
            return;
        }
        const auto needle = c.selectedText();
        auto next = document()->find(needle, c.selectionEnd(), QTextDocument::FindCaseSensitively);
        if (next.isNull())
            next = document()->find(needle, 0, QTextDocument::FindCaseSensitively);
        if (!next.isNull()) {
            setTextCursor(next);
            centerCursor();
        }
    }
    void trimTrailingWhitespace() {
        QTextCursor e(document());
        e.beginEditBlock();
        static const QRegularExpression trailing("[ \\t]+$");
        for (auto b = document()->firstBlock(); b.isValid(); b = b.next()) {
            auto m = trailing.match(b.text());
            if (!m.hasMatch())
                continue;
            e.setPosition(b.position() + int(m.capturedStart()));
            e.setPosition(b.position() + int(m.capturedEnd()), QTextCursor::KeepAnchor);
            e.removeSelectedText();
        }
        e.endEditBlock();
    }
    void sortLines() {
        auto [first, last] = selectedBlocks();
        if (first == last)
            return;
        QTextCursor e(document());
        e.setPosition(first.position());
        e.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
        auto lines = e.selectedText().split(QChar::ParagraphSeparator);
        std::stable_sort(lines.begin(), lines.end(),
                         [](const QString &a, const QString &b) { return a.localeAwareCompare(b) < 0; });
        e.insertText(lines.join("\n"));
    }
    void transformCase(bool upper) {
        auto c = textCursor();
        if (!c.hasSelection())
            c.select(QTextCursor::WordUnderCursor);
        const int a = c.anchor(), p = c.position();
        auto s = c.selectedText();
        c.insertText(upper ? s.toUpper() : s.toLower());
        c.setPosition(a);
        c.setPosition(p, QTextCursor::KeepAnchor);
        setTextCursor(c);
    }
    // LSP TextEdits, applied back to front so that earlier ranges stay valid
    void applyEdits(const QJsonArray &edits) {
        QList<std::tuple<int, int, QString>> list;
        for (auto v : edits) {
            auto o = v.toObject();
            auto r = o["range"].toObject();
            list.append({positionOf(r["start"].toObject()), positionOf(r["end"].toObject()), o["newText"].toString()});
        }
        std::stable_sort(list.begin(), list.end(),
                         [](auto &a, auto &b) { return std::get<0>(a) > std::get<0>(b); });
        QTextCursor e(document());
        e.beginEditBlock();
        for (auto &[a, b, text] : list) {
            e.setPosition(a);
            e.setPosition(b, QTextCursor::KeepAnchor);
            e.insertText(text);
        }
        e.endEditBlock();
    }
};
