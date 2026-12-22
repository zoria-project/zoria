// SPDX-License-Identifier: MPL-2.0
// weles_editor.hpp — Weles's buffer: a QPlainTextEdit that behaves like a code editor (gutter with line numbers, git
// and diagnostic marks, indent guides, current line, bracket and occurrence highlights, auto-pairs, smart indent,
// line operations, an inline completion list, hover and drag-and-drop of files).
#pragma once
#include "apptheme.hpp"
#include "weles_fold.hpp"
#include "weles_git.hpp"
#include "weles_marks.hpp"
#include "weles_pins.hpp"
#include "weles_project.hpp"
#include "weles_style.hpp"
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
    // what an undo, a paste or a fix just changed, lit for a moment; and what is not saved yet
    weles::LineChanges flash, unsaved;
    int flashRevision = -1;
    QVariantAnimation flashFade;
    QStringList savedLines;
    QTimer unsavedTimer;

    qreal space() const { return QFontMetricsF(font()).horizontalAdvance(' '); }
    int margin() const {
        return fontMetrics().horizontalAdvance('0') * qMax(3, int(QString::number(blockCount()).size())) + 48;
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
        pinsStale();
    }
    void paintGutter() {
        QPainter p(&gutter);
        const auto base = palette().color(QPalette::Base), text = palette().color(QPalette::Text);
        p.fillRect(gutter.rect(), base);
        p.setFont(font());
        const auto current = textCursor().block();
        const QColor added("#4fb46e"), changed("#4f94d4"), removed(theme.critical), pending(theme.amber);
        const int numbers = gutter.width() - 32;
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
            const auto cut = [&](int at, const QColor &colour) {
                QPolygon arrow{{2, at - 4}, {8, at}, {2, at + 4}};
                p.setPen(Qt::NoPen);
                p.setBrush(colour);
                p.drawPolygon(arrow);
            };
            // what a fold hides is marked on the line that is left of it
            const int last = foldedTo(line);
            const auto pendingIn = [&] {
                const auto it = std::lower_bound(unsaved.lines.begin(), unsaved.lines.end(), line);
                return it != unsaved.lines.end() && *it <= qMax(line, last);
            };
            auto mark = git.value(line);
            for (int i = line + 1; i <= last && mark != 'M'; ++i)
                if (const auto m = git.value(i); !m.isNull()) mark = m == 'A' && (mark == 'A' || mark.isNull()) ? 'A' : 'M';
            // a wide bar: not saved yet. A thin line: saved, and different from the last commit.
            if (pendingIn())
                p.fillRect(2, y, 3, h, pending);
            else if (mark == 'A' || mark == 'M')
                p.fillRect(2, y, 1, h, mark == 'A' ? added : changed);
            else if (mark == 'D')
                cut(y, removed);
            if (unsaved.cuts.contains(line))
                cut(y, pending);
            else if (!block.next().isValid() && unsaved.cuts.contains(line + 1))
                cut(y + h, pending);
            if (last > line || overGutter)
                if (last > line || regionAt(block).last > line) {
                    const qreal x = gutter.width() - 9, m = y + fontMetrics().height() / 2.0 + 0.5;
                    p.setRenderHint(QPainter::Antialiasing);
                    p.setPen(QPen(last > line ? QColor(theme.accent) : weles::blend(base, text, line == arrowLine ? 0.9 : 0.55), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                    p.drawPolyline(last > line ? QPolygonF{{x - 1.5, m - 4}, {x + 2.5, m}, {x - 1.5, m + 4}} : QPolygonF{{x - 4, m - 2}, {x, m + 2}, {x + 4, m - 2}});
                    p.setRenderHint(QPainter::Antialiasing, false);
                }
            int worst = errorLines.value(line);
            if (last > line)
                for (auto it = errorLines.cbegin(); it != errorLines.cend(); ++it)
                    if (it.key() > line && it.key() <= last) worst = worst ? qMin(worst, it.value()) : it.value();
            if (worst) {
                int s = worst;
                QColor dot = diagnosticColor(s);
                p.setPen(Qt::NoPen);
                p.setBrush(dot);
                p.setRenderHint(QPainter::Antialiasing);
                p.drawEllipse(QPointF(gutter.width() - 23.5, y + fontMetrics().height() / 2.0), 3.2, 3.2);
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
        if (e->type() == QEvent::Enter || e->type() == QEvent::Leave) {
            overGutter = e->type() == QEvent::Enter;
            arrowLine = -1;
            gutter.update();
            return false;
        }
        if (e->type() == QEvent::MouseMove) {
            const auto at = static_cast<QMouseEvent *>(e)->position();
            const int line = overArrow(at.x()) ? cursorForPosition(QPoint(0, int(at.y()))).blockNumber() : -1;
            if (line != arrowLine) {
                arrowLine = line;
                gutter.update();
            }
            return false;
        }
        if (e->type() == QEvent::ToolTip) {
            auto he = static_cast<QHelpEvent *>(e);
            if (const auto block = cursorForPosition(QPoint(0, he->pos().y())).block(); overArrow(he->pos().x()) && regionAt(block).last >= 0) {
                QToolTip::showText(he->globalPos(), foldedTo(block.blockNumber()) >= 0 ? "Show the lines again" : "Fold these lines", &gutter);
                return true;
            }
            if (he->pos().x() <= 12 && changeAt(cursorForPosition(QPoint(0, he->pos().y())).blockNumber()) >= 0)
                QToolTip::showText(he->globalPos(), "Changed since the last commit · click to see what was here", &gutter);
            else
                QToolTip::hideText();
            return true;
        }
        if (e->type() == QEvent::MouseButtonPress) {   // a click on a line number selects the line, one on its mark opens the change
            auto me = static_cast<QMouseEvent *>(e);
            auto c = cursorForPosition(QPoint(0, int(me->position().y())));
            if (const int change = changeAt(c.blockNumber()); change >= 0 && me->position().x() <= 12 && changeClicked) {
                changeClicked(change);
                return true;
            }
            auto block = c.block();
            if (const bool shut = foldedTo(block.blockNumber()) >= 0; overArrow(me->position().x()) || (shut && me->position().x() <= 12)) {
                if (shut) unfoldAt(block.blockNumber());
                else foldLines({block.blockNumber()});
                if (shut || regionAt(block).last >= 0) return true;
            }
            c.setPosition(block.position());
            c.setPosition(block.next().isValid() ? block.next().position() : block.position() + block.length() - 1,
                          QTextCursor::KeepAnchor);
            setTextCursor(c);
            setFocus();
            return true;
        }
        return false;
    }
    void paintFlash(QPainter &p) {
        if (flash.isEmpty() || flashRevision != document()->revision())
            return;
        const qreal left = 1 - flashFade.currentValue().toReal();
        QColor lit(theme.accent), gone(theme.critical);
        lit.setAlphaF(0.16 * left);
        gone.setAlphaF(0.9 * left);
        for (auto block = firstVisibleBlock(); block.isValid(); block = block.next()) {
            const auto geo = blockBoundingGeometry(block).translated(contentOffset());
            if (geo.top() > viewport()->height())
                break;
            if (!block.isVisible())
                continue;
            const int line = block.blockNumber();
            if (std::binary_search(flash.lines.begin(), flash.lines.end(), line))
                p.fillRect(QRectF(0, geo.top(), viewport()->width(), geo.height()), lit);
            if (flash.cuts.contains(line))
                p.fillRect(QRectF(0, geo.top() - 1, viewport()->width(), 2), gone);
            else if (!block.next().isValid() && flash.cuts.contains(line + 1))
                p.fillRect(QRectF(0, geo.bottom() - 1, viewport()->width(), 2), gone);
        }
    }
    void paintEvent(QPaintEvent *e) override {
        QPlainTextEdit::paintEvent(e);
        QPainter p(viewport());
        paintFlash(p);
        paintCursors(p);
        paintFolds(p);
        paintNote(p);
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
                    indent += tab() - indent % tab();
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

    // ---- folded lines -------------------------------------------------------------------------------------------
    bool overGutter = false, chipHeld = false, settling = false;
    int arrowLine = -1;
    bool overArrow(qreal x) const { return x >= gutter.width() - 18; }
    struct Fold {
        QTextCursor head, last;   // in the line that is left, and in the last one hidden
        size_t inside = 0;        // the hidden text, to notice a change in it
    };
    QList<Fold> folds;
    bool hides = false;           // some lines are not shown
    QHash<int, int> shut;         // folded line → the last one it hides, as `folds` say
    int inSight = 0;              // folds that are not inside another
    mutable QHash<int, weles::Region> regions;   // worked out so far, for this revision of the text
    mutable int regionsOf = -1;

    QFont chipFont() const {
        auto f = QApplication::font();
        f.setPixelSize(qMax(9, font().pixelSize() - 2));
        return f;
    }
    void paintFolds(QPainter &p) {
        if (!hides) return;
        const auto base = palette().color(QPalette::Base), text = palette().color(QPalette::Text);
        for (auto head = firstVisibleBlock(); head.isValid(); head = head.next()) {
            if (!head.isVisible()) continue;
            const auto geo = blockBoundingGeometry(head).translated(contentOffset());
            if (geo.top() > viewport()->height()) break;
            const int last = foldedTo(head.blockNumber());
            if (last < 0) continue;
            const auto c = chipOf(head, last);
            const bool held = chipHeld && c.rect.contains(viewport()->mapFromGlobal(QCursor::pos()));
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(held ? QColor(theme.accent) : weles::blend(base, text, 0.28));
            p.setBrush(base);
            p.drawRoundedRect(QRectF(c.rect).adjusted(0.5, 0.5, -0.5, -0.5), 5, 5);
            p.setFont(chipFont());
            p.setPen(weles::blend(base, text, held ? 0.95 : 0.62));
            p.drawText(c.rect, Qt::AlignCenter, c.text);
            if (!c.tail.isEmpty()) {
                p.setFont(font());
                p.setPen(text);
                p.drawText(QRect(c.rect.right() + 1 + int(space()), qRound(geo.top()), c.right - c.rect.right() + 4, fontMetrics().height()),
                           Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, c.tail);
            }
            p.restore();
        }
    }
    int chipAt(QPoint at) const {   // the line whose mark is there, or -1
        if (!hides) return -1;
        const auto head = cursorForPosition(at).block();
        const int last = foldedTo(head.blockNumber());
        return last >= 0 && chipOf(head, last).rect.contains(at) ? head.blockNumber() : -1;
    }
    weles::Region workOut(const QTextBlock &head) const {
#ifdef WELES_SYNTAX
        const auto def = highlighter->definition();
        if (def.isValid() && !def.indentationBasedFoldingEnabled() && def.foldingEnabled()) {
            if (!highlighter->startsFoldingRegion(head)) return {};
            const auto end = highlighter->findFoldingRegionEnd(head);
            if (!end.isValid()) return {};
            // the line that ends one block and begins the next ("} else {") stays
            const bool next = highlighter->startsFoldingRegion(end);
            return {end.blockNumber() - (next ? 1 : 0), !next};
        }
#endif
        return weles::indentRegion(head, tab());
    }
    template <class F> void hold(F f) {   // the text's cursor is moved by the folding itself
        const bool was = settling;
        settling = true;
        f();
        settling = was;
    }
    size_t insideOf(int from, int to) const {
        size_t h = 0;
        auto b = document()->findBlockByNumber(from);
        for (int n = from; b.isValid() && n <= to; b = b.next(), ++n) h = qHash(b.text(), h * 31 + 1);
        return h;
    }
    // shows and hides the lines as `folds` say; the text on the screen stays where it is
    void settle() {
        std::sort(folds.begin(), folds.end(), [](const Fold &a, const Fold &b) { return a.head.position() < b.head.position(); });
        if (folds.isEmpty() && !hides) return;
        shut.clear();
        inSight = 0;
        QList<QPair<int, int>> lines;
        for (const auto &f : folds) lines.append({f.head.blockNumber(), f.last.blockNumber()});
        auto top = firstVisibleBlock();
        int until = -1;
        qsizetype next = 0;
        bool any = false;
        int line = 0;
        for (auto b = document()->begin(); b.isValid(); b = b.next(), ++line) {
            const bool show = line > until;
            for (; next < lines.size() && lines[next].first <= line; ++next) {
                until = qMax(until, lines[next].second);
                shut.insert(lines[next].first, lines[next].second);
                inSight += show;
            }
            if (b.isVisible() == show) continue;
            b.setVisible(show);
            b.setLineCount(show ? qMax(1, b.layout()->lineCount()) : 0);
            any = true;
        }
        hides = !folds.isEmpty();
        if (any) {
            while (top.isValid() && !top.isVisible()) top = top.previous();
            const auto layout = document()->documentLayout();
            emit layout->documentSizeChanged(layout->documentSize());
            if (top.isValid()) verticalScrollBar()->setValue(top.firstLineNumber());
            viewport()->update();
            gutter.update();
            decorateTimer.start();
        }
        barStale();
        pinsStale();
        if (foldsChanged) foldsChanged();
    }
    // the text changed: a fold whose lines did is opened, so nothing is written where it cannot be seen
    void refold() {
        if (folds.isEmpty() && !hides) return;
        for (auto i = folds.size() - 1; i >= 0; --i) {
            auto &f = folds[i];
            const int head = f.head.blockNumber(), last = f.last.blockNumber();
            const bool twice = i > 0 && folds[i - 1].head.blockNumber() == head;
            const auto now = insideOf(head + 1, last);
            if (twice || last <= head || regionAt(f.head.block()).last != last || (now != f.inside && !repeating)) folds.removeAt(i);
            else f.inside = now;
        }
        settle();
    }
    void reveal() {   // the lines the cursors are on
        if (!hides || settling) return;
        QList<int> at;
        if (!textCursor().block().isVisible()) at << textCursor().blockNumber();
        for (const auto &c : more)
            if (!c.block().isVisible()) at << c.blockNumber();
        if (at.isEmpty()) return;
        folds.removeIf([&](const Fold &f) {
            return std::any_of(at.begin(), at.end(), [&](int n) { return n > f.head.blockNumber() && n <= f.last.blockNumber(); });
        });
        settle();
    }
    // arrows go over what is folded
    bool stepOver(QKeyEvent *e) {
        const bool right = e->matches(QKeySequence::MoveToNextChar) || e->matches(QKeySequence::SelectNextChar),
                   left = e->matches(QKeySequence::MoveToPreviousChar) || e->matches(QKeySequence::SelectPreviousChar),
                   down = e->matches(QKeySequence::MoveToNextLine) || e->matches(QKeySequence::SelectNextLine),
                   up = e->matches(QKeySequence::MoveToPreviousLine) || e->matches(QKeySequence::SelectPreviousLine);
        const bool select = e->modifiers() & Qt::ShiftModifier;
        auto c = textCursor();
        if (!(right || left || up || down) || (c.hasSelection() && !select && (right || left))) return false;
        const auto mode = select ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor;
        if (up || down) {
            c.setVisualNavigation(true);
            if (!c.movePosition(down ? QTextCursor::Down : QTextCursor::Up, mode)) return false;
        } else {
            if (right ? !c.atBlockEnd() : !c.atBlockStart()) return false;
            auto b = right ? c.block().next() : c.block().previous();
            if (!b.isValid() || b.isVisible()) return false;
            while (b.isValid() && !b.isVisible()) b = right ? b.next() : b.previous();
            if (!b.isValid()) return true;
            c.setPosition(right ? b.position() : b.position() + b.length() - 1, mode);
        }
        setTextCursor(c);
        ensureCursorVisible();
        return true;
    }

    // ---- who wrote the line -------------------------------------------------------------------------------------
    // after the end of the cursor's line, in the window's own type
    void paintNote(QPainter &p) {
        const auto r = noteRect();
        if (r.isEmpty()) return;
        p.save();
        p.setFont(noteFont());
        const auto base = palette().color(QPalette::Base), text = palette().color(QPalette::Text);
        p.setPen(noteHeld ? text : weles::blend(base, text, 0.5));
        p.drawText(r, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, p.fontMetrics().elidedText(note, Qt::ElideRight, r.width()));
        p.restore();
    }
    void holdNote(bool on) {
        if (on == noteHeld) return;
        noteHeld = on;
        viewport()->setCursor(on ? Qt::PointingHandCursor : Qt::IBeamCursor);
        viewport()->update();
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
            col += ch == '\t' ? tab() - col % tab() : 1;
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
    void newline(QTextCursor &c) {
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
    }
    void insertIndent(QTextCursor &c) {
        if (useTabs) {
            c.insertText("\t");
        } else {
            int col = visualColumn(c.block().text().left(c.positionInBlock()));
            c.insertText(QString(indentWidth - col % indentWidth, ' '));
        }
    }
    bool backspace(QTextCursor &c) {
        if (c.hasSelection())
            return false;
        const int col = c.positionInBlock();
        if (col == 0)
            return false;
        const auto text = c.block().text();
        const QChar prev = text[col - 1], next = col < text.size() ? text[col] : QChar();
        if (autoClose && !next.isNull() && closerFor(prev) == next) {
            c.setPosition(c.position() - 1);
            c.setPosition(c.position() + 2, QTextCursor::KeepAnchor);
            c.removeSelectedText();
            return true;
        }
        const auto prefix = text.left(col);
        if (!useTabs && !prefix.isEmpty() && prefix.count(' ') == prefix.size()) {
            int remove = col % indentWidth ? col % indentWidth : indentWidth;
            c.setPosition(c.position() - qMin(remove, col), QTextCursor::KeepAnchor);
            c.removeSelectedText();
            return true;
        }
        return false;
    }
    bool autoPair(QTextCursor &c, QChar ch) {
        static const QString openers = "([{\"'`", closers = ")]}\"'`";
        const auto text = c.block().text();
        const int col = c.positionInBlock();
        const QChar next = col < text.size() ? text[col] : QChar(), prev = col > 0 ? text[col - 1] : QChar();
        const bool quote = ch == '"' || ch == '\'' || ch == '`';
        if (!autoClose)
            return false;
        if (closers.contains(ch) && !c.hasSelection() && next == ch) {   // step over the closer already there
            c.setPosition(c.position() + 1);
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
            return true;
        }
        if (quote && (weles::wordChar(prev) || prev == ch))
            return false;
        if (!(next.isNull() || next.isSpace() || QString(")]};,:").contains(next)))
            return false;
        c.insertText(QString(ch) + closerFor(ch));
        c.setPosition(c.position() - 1);
        return true;
    }
    void smartHome(QTextCursor &c, bool select) {
        const int first = leading(c.block().text()).size();
        const int target = c.positionInBlock() == first ? 0 : first;
        c.setPosition(c.block().position() + target, select ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
    }
    // the same with the text's own cursor
    void newline() { auto c = textCursor(); newline(c); setTextCursor(c); ensureCursorVisible(); }
    void insertIndent() { auto c = textCursor(); insertIndent(c); setTextCursor(c); }
    bool backspace() { auto c = textCursor(); return backspace(c) && (setTextCursor(c), true); }
    bool autoPair(QChar ch) { auto c = textCursor(); return autoPair(c, ch) && (setTextCursor(c), true); }
    void smartHome(bool select) { auto c = textCursor(); smartHome(c, select); setTextCursor(c); }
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
    // ---- many cursors -------------------------------------------------------------------------------------------
    // The first is the text's own cursor; `more` holds the rest. A key goes to each of them in one undo step. Anything
    // else that moves the text's cursor (a click, a search, a jump) leaves only that one.
    enum Kind { Move, Type, Erase, Other };
    bool keeping = false;                // the text's cursor is moved by the code below
    bool wholeWord = false;              // the search for the next place began from a word, not from a selection
    Kind lastKind = Other;
    int lastRevision = -1;
    static inline QStringList copied;    // what each cursor had when many were copied

    template <class F> void keep(const F &f) {
        const bool was = std::exchange(keeping, true);
        f();
        keeping = was;
    }
    void moreChanged() {
        reveal();
        decorateTimer.start();
        viewport()->update();
        if (cursorsChanged) cursorsChanged();
    }
    void eachCursor(Kind kind, const std::function<void(QTextCursor &, int)> &op) {
        autoComplete.stop();
        hidePopup();
        auto main = textCursor();
        QList<QTextCursor *> all{&main};
        for (auto &c : more) all << &c;
        std::sort(all.begin(), all.end(), [](auto a, auto b) { return a->selectionStart() < b->selectionStart(); });
        const int at = verticalScrollBar()->value();
        QTextCursor group(document());
        if (kind != Move) {
            // a word typed at every place is one step back, as it is with one cursor
            joining = kind != Other && kind == lastKind && lastRevision == document()->revision();
            joining ? group.joinPreviousEditBlock() : group.beginEditBlock();
        }
        keep([&] {   // the end of the block tells that the text's cursor moved
            for (int i = 0; i < all.size(); ++i) op(*all[i], i);
            if (kind != Move) group.endEditBlock();
            setTextCursor(main);
        });
        joining = false;
        lastKind = kind;
        lastRevision = document()->revision();
        verticalScrollBar()->setValue(at);
        mergeCursors();
        moreChanged();
    }
    // two that met are one; the text's own stays
    void mergeCursors() {
        const auto main = textCursor();
        std::sort(more.begin(), more.end(), [](const auto &a, const auto &b) { return a.selectionStart() < b.selectionStart(); });
        const auto meet = [](const QTextCursor &a, const QTextCursor &b) {
            if (a.position() == b.position() && a.anchor() == b.anchor()) return true;
            const int from = qMax(a.selectionStart(), b.selectionStart()), to = qMin(a.selectionEnd(), b.selectionEnd());
            return from < to || (from == to && (!a.hasSelection() || !b.hasSelection()));
        };
        QList<QTextCursor> left;
        for (const auto &c : more)
            if (!meet(c, main) && (left.isEmpty() || !meet(c, left.last()))) left << c;
        more = left;
    }
    void show(const QTextCursor &c) {
        const auto r = cursorRect(c);
        if (r.top() >= 0 && r.bottom() <= viewport()->height()) return;
        const auto main = textCursor();
        keep([&] {
            setTextCursor(c);
            centerCursor();
            const int at = verticalScrollBar()->value();
            setTextCursor(main);
            verticalScrollBar()->setValue(at);
        });
    }
    // every place with this text, in order
    QList<QTextCursor> places(const QString &needle, bool whole, int most) const {
        QList<QTextCursor> out;
        if (needle.isEmpty()) return out;
        const auto text = document()->toRawText();
        for (qsizetype i = text.indexOf(needle); i >= 0 && out.size() < most; i = text.indexOf(needle, i)) {
            const auto end = i + needle.size();
            if (whole && ((i > 0 && weles::wordChar(text[i - 1])) || (end < text.size() && weles::wordChar(text[end])))) {
                ++i;
                continue;
            }
            QTextCursor c(document());
            c.setPosition(int(i));
            c.setPosition(int(end), QTextCursor::KeepAnchor);
            out << c;
            i = end;
        }
        return out;
    }
    bool taken(const QTextCursor &c) const {
        const auto same = [&](const QTextCursor &o) { return o.selectionStart() == c.selectionStart() && o.selectionEnd() == c.selectionEnd(); };
        return same(textCursor()) || std::any_of(more.begin(), more.end(), same);
    }
    void takeWord() {
        auto c = textCursor();
        c.select(QTextCursor::WordUnderCursor);
        keep([&] { setTextCursor(c); });
        wholeWord = c.hasSelection();
    }
    // a key with many cursors; false: not one that all of them can take
    bool keyForEach(QKeyEvent *e, Qt::KeyboardModifiers mods) {
        using C = QTextCursor;
        struct Step { QKeySequence::StandardKey key; C::MoveOperation op; bool select; };
        static const Step steps[] = {
            {QKeySequence::MoveToNextChar, C::Right, false}, {QKeySequence::SelectNextChar, C::Right, true},
            {QKeySequence::MoveToPreviousChar, C::Left, false}, {QKeySequence::SelectPreviousChar, C::Left, true},
            {QKeySequence::MoveToNextWord, C::WordRight, false}, {QKeySequence::SelectNextWord, C::WordRight, true},
            {QKeySequence::MoveToPreviousWord, C::WordLeft, false}, {QKeySequence::SelectPreviousWord, C::WordLeft, true},
            {QKeySequence::MoveToNextLine, C::Down, false}, {QKeySequence::SelectNextLine, C::Down, true},
            {QKeySequence::MoveToPreviousLine, C::Up, false}, {QKeySequence::SelectPreviousLine, C::Up, true},
            {QKeySequence::MoveToEndOfLine, C::EndOfLine, false}, {QKeySequence::SelectEndOfLine, C::EndOfLine, true}};
        if (e->key() == Qt::Key_Escape) return oneCursor(), true;
        if (e->matches(QKeySequence::Cut)) return cut(), true;
        for (const auto &s : steps)
            if (e->matches(s.key)) {
                eachCursor(Move, [&](C &c, int) {
                    if (c.hasSelection() && !s.select && (s.op == C::Left || s.op == C::Right)) c.setPosition(s.op == C::Left ? c.selectionStart() : c.selectionEnd());
                    else {
                        c.setVisualNavigation(true);
                        c.movePosition(s.op, s.select ? C::KeepAnchor : C::MoveAnchor);
                    }
                });
                return true;
            }
        const bool word = mods == Qt::ControlModifier;
        const bool plain = mods == Qt::NoModifier || mods == Qt::ShiftModifier;
        switch (e->key()) {
        case Qt::Key_Home:
            if (!plain) return false;
            eachCursor(Move, [&](C &c, int) { smartHome(c, mods & Qt::ShiftModifier); });
            return true;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            if (!plain) return false;
            eachCursor(Other, [&](C &c, int) { newline(c); });
            return true;
        case Qt::Key_Tab:
            if (mods != Qt::NoModifier) return false;
            if (spansLines()) eachLines([&](C &c) { indentLines(c, true); });
            else eachCursor(Other, [&](C &c, int) { insertIndent(c); });
            return true;
        case Qt::Key_Backtab:
            eachLines([&](C &c) { indentLines(c, false); });
            return true;
        case Qt::Key_Backspace:
        case Qt::Key_Delete: {
            if (!plain && !word) return false;
            const bool back = e->key() == Qt::Key_Backspace;
            if (!back && mods == Qt::ShiftModifier) return false;
            eachCursor(Erase, [&](C &c, int) {
                if (c.hasSelection()) return c.removeSelectedText();
                if (word) {
                    c.movePosition(back ? C::WordLeft : C::WordRight, C::KeepAnchor);
                    c.removeSelectedText();
                } else if (!back) c.deleteChar();
                else if (!backspace(c)) c.deletePreviousChar();
            });
            return true;
        }
        }
        const auto typed = e->text();
        if (typed.isEmpty() || !typed[0].isPrint() || mods == Qt::ControlModifier || mods == (Qt::ControlModifier | Qt::ShiftModifier)) return false;
        typeEach(typed);
        return true;
    }
    void typeEach(const QString &typed) {
        eachCursor(Type, [&](QTextCursor &c, int) {
            if (typed.size() != 1 || !autoPair(c, typed[0])) c.insertText(typed);
        });
    }
    bool spansLines() const {
        const auto spans = [this](const QTextCursor &c) { return document()->findBlock(c.selectionStart()) != document()->findBlock(c.selectionEnd()); };
        return spans(textCursor()) || std::any_of(more.begin(), more.end(), spans);
    }
    // for what is done to whole lines: a line with two cursors gets it once
    void eachLines(const std::function<void(QTextCursor &)> &op) {
        int done = -1;
        eachCursor(Other, [&](QTextCursor &c, int) {
            const auto [first, last] = selectedBlocks(c);
            const int from = first.blockNumber(), to = last.blockNumber();
            if (from > done) op(c);
            done = qMax(done, to);
        });
    }
    void inputMethodEvent(QInputMethodEvent *e) override {   // a letter put together with a dead key
        if (more.isEmpty() || e->commitString().isEmpty() || e->replacementLength()) return QPlainTextEdit::inputMethodEvent(e);
        QInputMethodEvent end;
        QPlainTextEdit::inputMethodEvent(&end);
        typeEach(e->commitString());
    }
    QMimeData *createMimeDataFromSelection() const override {
        if (more.isEmpty()) return QPlainTextEdit::createMimeDataFromSelection();
        QList<QTextCursor> all = more;
        all << textCursor();
        std::sort(all.begin(), all.end(), [](const auto &a, const auto &b) { return a.selectionStart() < b.selectionStart(); });
        copied.clear();
        for (const auto &c : all) copied << c.selection().toPlainText();
        auto data = new QMimeData;
        data->setText(copied.join('\n'));
        return data;
    }
    void paintCursors(QPainter &p) {
        if (!others.isEmpty()) {
            QColor line = palette().color(QPalette::Text);
            line.setAlphaF(0.35);
            p.save();
            p.setPen(line);
            for (const auto &c : others) {
                auto a = c, b = c;
                a.setPosition(c.selectionStart());
                b.setPosition(c.selectionEnd());
                const auto from = cursorRect(a), to = cursorRect(b);
                if (from.top() == to.top()) p.drawRect(QRect(from.left(), from.top(), to.left() - from.left(), from.height() - 1));
            }
            p.restore();
        }
        if (!more.isEmpty() && hasFocus())
            for (const auto &c : more) {
                const auto r = cursorRect(c);
                if (r.bottom() >= 0 && r.top() <= viewport()->height())
                    p.fillRect(QRect(r.left(), r.top(), qMax(2, cursorWidth()), r.height()), QColor(theme.accent));
            }
    }

    // Qt's text widget claims Ctrl+Z for itself before the menu sees it, and would undo without a word
    bool event(QEvent *e) override {
        if (e->type() == QEvent::ShortcutOverride)
            if (auto k = static_cast<QKeyEvent *>(e); k->matches(QKeySequence::Undo) || k->matches(QKeySequence::Redo)) {
                e->ignore();
                return true;
            }
        return QPlainTextEdit::event(e);
    }
    void keyPressEvent(QKeyEvent *e) override {
        if (e->matches(QKeySequence::Undo)) return undo();
        if (e->matches(QKeySequence::Redo)) return redo();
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
        if (!more.isEmpty() && keyForEach(e, mods)) return;
        if (hides && more.isEmpty() && stepOver(e)) return;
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
    void focusInEvent(QFocusEvent *e) override {
        QPlainTextEdit::focusInEvent(e);
        if (focused) focused();
    }
    void focusOutEvent(QFocusEvent *e) override {
        if (e->reason() != Qt::PopupFocusReason)
            hidePopup();
        QPlainTextEdit::focusOutEvent(e);
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        QPlainTextEdit::mouseMoveEvent(e);
        const bool chip = hides && !e->buttons() && chipAt(e->pos()) >= 0;
        if (chip != chipHeld) {
            chipHeld = chip;
            viewport()->setCursor(chip ? Qt::PointingHandCursor : Qt::IBeamCursor);
            viewport()->update();
        }
        holdNote(noteClicked && noteOpens && !e->buttons() && noteRect().contains(e->pos()));
    }
    void mousePressEvent(QMouseEvent *e) override {
        hidePopup();
        if (const int line = e->button() == Qt::LeftButton ? chipAt(e->pos()) : -1; line >= 0) {
            unfoldAt(line);
            e->accept();
            return;
        }
        if (e->button() == Qt::LeftButton && !e->modifiers() && noteClicked && noteOpens && noteRect().contains(e->pos())) {
            holdNote(false);
            noteClicked();
            e->accept();
            return;
        }
        if (e->button() == Qt::LeftButton && e->modifiers() == Qt::AltModifier && !viKeys) {
            toggleCursor(cursorForPosition(e->pos()));
            e->accept();
            return;
        }
        if (e->button() == Qt::LeftButton) oneCursor();
        if (e->button() == Qt::LeftButton && e->modifiers() == Qt::ControlModifier) {
            // Ctrl+click goes to the definition; STYX is the right click's menu and Ctrl+Enter (2026-12-17)
            setTextCursor(cursorForPosition(e->pos()));
            if (definition)
                definition();
            e->accept();
            return;
        }
        QPlainTextEdit::mousePressEvent(e);
    }
    bool viewportEvent(QEvent *e) override {
        if (e->type() == QEvent::Leave) {
            holdNote(false);
            if (chipHeld) {
                chipHeld = false;
                viewport()->update();
            }
        }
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
        if (!more.isEmpty()) {
            // as many pieces as there are cursors: one each
            const auto text = source->text();
            auto parts = copied.join('\n') == text ? copied : QString(text).remove('\r').split('\n');
            if (parts.size() == more.size() + 2 && parts.last().isEmpty()) parts.removeLast();
            const bool share = parts.size() == more.size() + 1;
            flashing([&] { eachCursor(Other, [&](QTextCursor &c, int i) { c.insertText(share ? parts[i] : text); }); });
            return;
        }
        flashing([&] { QPlainTextEdit::insertFromMimeData(source); });
        if (pasted) pasted(source->text());
    }
    void contextMenuEvent(QContextMenuEvent *e) override {
        std::unique_ptr<QMenu> menu(ownMenu(e->pos()));
        menu->exec(e->globalPos());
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
        for (const auto &m : more) {
            Selection s;
            s.cursor = m;
            s.format.setBackground(palette().color(QPalette::Highlight));
            s.format.setForeground(palette().color(QPalette::HighlightedText));
            list << s;
        }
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
        others.clear();
        if (!more.isEmpty()) {   // these are only framed: what has the colour of a selection is taken
            if (c.hasSelection() && !needle.isEmpty() && first.isValid()) {
                const int from = first.position(), to = lastBlock.position() + lastBlock.length();
                for (const auto &at : places(needle, wholeWord, 2000))
                    if (at.selectionEnd() >= from && at.selectionStart() < to && !taken(at)) others << at;
            }
            viewport()->update();
        } else if (!needle.isEmpty()) {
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
            s.format.setUnderlineStyle(isNote(d) ? QTextCharFormat::DotLine : QTextCharFormat::WaveUnderline);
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
    int tabWidth = 0;         // how wide a tab character is, where that is not one step of indentation
    weles::Project project;   // what the .editorconfig files above it say
    int tab() const { return tabWidth ? tabWidth : indentWidth; }
    void showTabs() { setTabStopDistance(fontMetrics().horizontalAdvance(' ') * tab()); }
    QTimer debounce, autoComplete, decorateTimer;
    QJsonArray errors, reported, notes;   // everything marked in the text: what the server reported, and where a convention is left
    std::function<QString(const QJsonObject &)> wording;   // what a problem's tooltip says
    QTimer styleTimer;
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
    QStringList headLines;   // the file in the last commit; empty and hasHead false: not in it
    bool hasHead = false;
    QList<weles::Hunk> gitChanges;   // from the last commit to the text as it is now
    std::function<void(int)> changeClicked;
    weles::HunkCard *hunkCard = nullptr;
    weles::CommitCard *commitCard = nullptr;
    QString note;                          // who wrote the cursor's line
    bool noteOpens = false, noteHeld = false, headRead = false;
    std::function<void()> noteClicked;
    QHash<int, weles::Authored> authored;  // line of the last commit's text → who wrote it, as far as it was asked
    QRect noteRect() const {
        if (note.isEmpty() || !ghost.isEmpty()) return {};
        auto end = textCursor();
        end.movePosition(QTextCursor::EndOfBlock);
        const auto at = cursorRect(end);
        const QFontMetrics fm(noteFont());
        const int shut = foldedTo(end.blockNumber());
        const int left = (shut >= 0 ? chipOf(end.block(), shut).right : at.right()) + 28, room = viewport()->width() - left - 8;
        if (room < 80) return {};
        return {left, at.top(), qMin(room, fm.horizontalAdvance(note) + 2), at.height()};
    }
    QFont noteFont() const {
        auto f = QApplication::font();
        f.setPixelSize(qMax(9, font().pixelSize() - 1));
        return f;
    }
    void setNote(const QString &text, bool opens = false) {
        if (note == text && noteOpens == opens) return;
        note = text;
        noteOpens = opens;
        if (!opens) holdNote(false);
        viewport()->update();
    }
    QHash<int, QChar> git;   // line → 'A' added, 'M' modified, 'D' lines removed above
    QRegularExpression findPattern;
    std::function<void()> route, definition;
    std::function<void(bool manual)> completionRequested;
    std::function<void(QPoint, int, int, QString)> hover;
    std::function<void(QList<QUrl>)> openUrls;
    std::function<void(int)> zoomed;
    std::function<void(const QString &)> pasted;
    std::function<void()> unsavedChanged;
    std::function<void()> undone;
#ifdef WELES_SYNTAX
    syntax::SyntaxHighlighter *highlighter = new syntax::SyntaxHighlighter(document());
#endif
    std::function<void(int line)> jump;   // to a line picked beside the text
    // ---- the block one is in, at the top ----------------------------------------------------------------------------
    weles::Pins *pins = new weles::Pins(this);
    QTimer pinTimer;
    bool pinning = false;
    mutable QHash<int, int> outer;   // a block's line → the line of the one around it, for one state of the text
    mutable int outerOf = -1;
    void setPins(bool on) {
        pinning = on;
        layoutPins();
    }
    void pinsStale() {
        if (pinning && !pinTimer.isActive()) pinTimer.start(blockCount() > 3000 ? 120 : 0);
    }
    // the line that says what a block is: not a bracket alone, nor the last line of a long list of parameters
    QTextBlock nameOf(const QTextBlock &head) const {
        auto b = head;
        const auto text = head.text().trimmed();
        if (text == "{" || text == "{{") {
            do b = b.previous(); while (b.isValid() && b.text().trimmed().isEmpty() && head.blockNumber() - b.blockNumber() < 4);
            if (!b.isValid() || weles::indentOf(b, tab()) < weles::indentOf(head, tab()) || QString(";}{").contains(b.text().trimmed().right(1)) || !weles::pinnable(b.text())) return head;
        }
        int open = 0;
        for (auto x = b; x.isValid() && b.blockNumber() - x.blockNumber() < 20; x = x.previous()) {
            open += x.text().count(')') - x.text().count('(');
            if (open <= 0) return x;
        }
        return b;
    }
    // the nearest block a line is inside of, by the line it folds at: -1, none. One that is around another begins
    // no further right, so most lines are passed over by their indentation alone
    int blockAround(const QTextBlock &line, int least) const {
        const int at = line.blockNumber();
        auto b = line;
        if (least == INT_MAX) for (int i = 0; i < 6 && b.next().isValid(); ++i) b = b.next();   // a name may stand some lines above its bracket
        for (int n = b.blockNumber(); b.isValid() && least > 0 && at - n < 20000; b = b.previous(), --n) {
            const int in = weles::indentOf(b, tab());
            if (n < at && in >= 0 && in <= least)   // a block whose own is known: whatever is around this line is around it too
                if (auto known = outer.constFind(n); known != outer.constEnd()) {
                    const auto reaches = [&](int head) {
                        const auto r = regionAt(document()->findBlockByNumber(head));
                        return r.last - (r.tail ? 1 : 0) >= at;
                    };
                    if (in < least && reaches(n)) return n;
                    while (known != outer.constEnd() && *known >= 0 && !reaches(*known)) known = outer.constFind(*known);
                    if (known != outer.constEnd()) return *known;
                }
            if (in < 0 || in >= least) continue;
            const auto region = regionAt(b);
            if (region.last - (region.tail ? 1 : 0) >= at && weles::pinnable(b.text()) && nameOf(b).blockNumber() < at) return n;
        }
        return -1;
    }
    // the blocks a line is inside of, the outermost first, by the line that names each
    QList<int> around(const QTextBlock &line) const {
        if (outerOf != document()->revision()) {
            outer.clear();
            outerOf = document()->revision();
        }
        QList<int> out;
        for (int head = blockAround(line, INT_MAX); head >= 0;) {
            const auto b = document()->findBlockByNumber(head);
            const auto name = nameOf(b);
            if (out.isEmpty() || out.first() != name.blockNumber()) out.prepend(name.blockNumber());
            auto known = outer.constFind(head);
            if (known == outer.constEnd()) known = outer.insert(head, blockAround(name, weles::indentOf(b, tab()) + 1));
            head = *known;
        }
        if (out.size() > 3) {   // the function, and the two nearest
            int f = 0;
            while (f < out.size() - 3 && weles::holder(document()->findBlockByNumber(out[f]).text())) ++f;
            out = QList<int>{out[f]} + out.last(2);
        }
        return out;
    }
    void layoutPins() {
        QList<int> lines;
        const int row = qMax(1, qRound(blockBoundingRect(firstVisibleBlock()).height() / qMax(1, firstVisibleBlock().lineCount())));
        if (pinning && viewport()->height() >= 10 * row && viewport()->width() >= 40 * space()) {
            // as many as there are blocks around the first line they leave in sight
            auto b = firstVisibleBlock();
            for (int k = 0; k <= 3 && b.isValid(); ++k) {
                const auto at = around(b);
                if (at.size() <= k) {
                    lines = at;
                    break;
                }
                // the next row on the screen: a wrapped line has several
                const auto geo = blockBoundingGeometry(b).translated(contentOffset());
                if (geo.bottom() <= (k + 1) * row + 1) do b = b.next(); while (b.isValid() && !b.isVisible());
            }
        }
        pins->row = row;
        pins->lines = lines;
        pins->hovered = pins->rowAt(pins->underMouse() ? pins->mapFromGlobal(QCursor::pos()).y() : -1);
        if (!lines.isEmpty()) pins->setGeometry(contentsRect().left(), contentsRect().top(), viewport()->geometry().right() + 1 - contentsRect().left(), row * int(lines.size()) + 1);
        pins->setVisible(!lines.isEmpty());
        pins->update();
    }
    // the cursor is not left beneath them
    void clearPins() {
        if (!pinning) return;
        for (int i = 0; i < 8 && pins->isVisibleTo(this); ++i) {
            const auto at = cursorRect();
            const int under = pins->height() - 1 - at.top(), value = verticalScrollBar()->value();
            if (under <= 0 || at.bottom() < 0 || !value) return;
            verticalScrollBar()->setValue(value - (under + pins->row - 1) / pins->row);
        }
    }
    void paintPins(QPainter &p) {
        const auto base = palette().color(QPalette::Base), text = palette().color(QPalette::Text);
        const int row = pins->row, left = viewport()->geometry().left() - contentsRect().left();
        p.fillRect(pins->rect(), weles::blend(base, text, 0.045));
        p.setFont(font());
        for (int i = 0; i < pins->lines.size(); ++i) {
            const auto b = document()->findBlockByNumber(pins->lines[i]);
            if (!b.isValid()) continue;
            if (i == pins->hovered) p.fillRect(0, i * row, pins->width(), row, weles::blend(base, text, 0.1));
            p.setPen(weles::blend(base, text, 0.62));
            p.drawText(0, i * row, gutter.width() - 32, fontMetrics().height(), Qt::AlignRight | Qt::AlignVCenter, QString::number(b.blockNumber() + 1));
            blockBoundingRect(b);   // laid out only once it has been seen
            p.save();
            p.setClipRect(left, i * row, pins->width() - left, row);
            p.setPen(text);
            b.layout()->draw(&p, QPointF(left, i * row));
            p.restore();
        }
        p.fillRect(0, pins->height() - 1, pins->width(), 1, weles::blend(base, text, 0.2));
    }
    // ---- the whole file on the scroll bar -------------------------------------------------------------------------
    weles::MarkBar *bar = new weles::MarkBar;
    QTimer barTimer;
    void setMarksOn(bool on) {
        bar->setOn(on);
        barStale();
        // the bar's width is asked for only when the area is laid out
        QResizeEvent again(size(), size());
        QApplication::sendEvent(this, &again);
    }
    void barStale() {
        if (bar->isOn() && bar->isVisible() && !barTimer.isActive()) barTimer.start(blockCount() > 5000 ? 150 : 0);
    }
    int rowOf(int line) const {   // where a line is shown; one that is folded, at the line left of it
        const auto b = document()->findBlockByNumber(qBound(0, line, blockCount() - 1));
        return qMax(0, b.firstLineNumber() - (b.isVisible() ? 0 : 1));
    }
    QList<weles::Mark> barMarks() const {
        using weles::Mark;
        QList<Mark> out;
        const auto add = [&](int from, int to, Mark::Lane lane, const QColor &c, const QString &what) {
            to = qMin(to, blockCount() - 1);
            from = qMin(from, to);
            const int row = rowOf(from);
            out.append({row, qMax(1, rowOf(to) - row + 1), from, to, lane, c, what});
        };
        for (const auto &h : gitChanges)
            add(h.to, h.to + qMax(1, h.size) - 1, Mark::Left, h.count ? QColor("#4f94d4") : QColor("#4fb46e"),
                !h.size ? "Lines gone since the last commit" : h.count ? "Changed since the last commit" : "New since the last commit");
        for (int i = 0; i < unsaved.lines.size();) {
            const int from = unsaved.lines[i];
            int to = from;
            while (++i < unsaved.lines.size() && unsaved.lines[i] == to + 1) ++to;
            add(from, to, Mark::Left, theme.amber, "Not saved");
        }
        for (const int line : unsaved.cuts) add(line, line, Mark::Left, theme.amber, "Not saved");
        if (!findPattern.pattern().isEmpty() && findPattern.isValid()) {
            const QColor found(theme.dark ? "#a98be0" : "#7d5cc6");
            int n = 0;
            for (auto b = document()->begin(); b.isValid() && n < 20000; b = b.next())
                if (const auto m = findPattern.match(b.text()); m.hasMatch() && m.capturedLength() > 0) {
                    add(b.blockNumber(), b.blockNumber(), Mark::Right, found, "Found");
                    ++n;
                }
        }
        for (const int severity : {2, 1})   // errors over warnings
            for (auto it = errorLines.cbegin(); it != errorLines.cend(); ++it)
                if (it.value() == severity)
                    add(it.key(), it.key(), Mark::Across, severity == 1 ? diagnosticColor(1) : weles::blend(QColor(theme.amber), QColor(theme.critical), 0.4),
                        severity == 1 ? "Error" : "Warning");
        return out;
    }
    Buffer() {
        setVerticalScrollBar(bar);   // first: the rest listens to it
        bar->shown = [this] { barStale(); };
        bar->jump = [this](int line) { if (jump) jump(line); };
        pins->picked = bar->jump;
        pins->scrolled = [this](QWheelEvent *e) { wheelEvent(e); };
        pins->draw = [this](QPainter &p) { paintPins(p); };
        pinTimer.setSingleShot(true);
        connect(&pinTimer, &QTimer::timeout, this, [this] { layoutPins(); });
        connect(bar, &QScrollBar::valueChanged, this, [this] { if (pinning) layoutPins(); });
        barTimer.setSingleShot(true);
        connect(&barTimer, &QTimer::timeout, this, [this] {
            bar->setMarks(barMarks());
            bar->setCursorRow(rowOf(textCursor().blockNumber()));
        });
        setLineWrapMode(NoWrap);
        setFrameShape(QFrame::NoFrame);
        setCursorWidth(2);
        document()->setDocumentMargin(10);
        gutter.installEventFilter(this);
        gutter.setMouseTracking(true);
        gutter.setObjectName("gutter");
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
            if (pins->isVisible()) pins->update();
            if (dy)
                decorateTimer.start();
        });
        connect(this, &Buffer::selectionChanged, this, [this] { if (!keeping) wholeWord = false; });
        connect(this, &Buffer::cursorPositionChanged, this, [this] {
            if (!keeping) oneCursor();
            reveal();
            if (bar->isOn()) bar->setCursorRow(rowOf(textCursor().blockNumber()));
            if (pinning) QTimer::singleShot(0, this, [this] { clearPins(); });   // once Qt has scrolled to it
            gutter.update();
            decorateTimer.start();
        });
        connect(this, &Buffer::textChanged, this, [this] {
            refold();
            barStale();
            pinsStale();
            decorateTimer.start();
            unsavedTimer.start(blockCount() > 5000 ? 150 : 0);
        });
        unsavedTimer.setSingleShot(true);
        connect(&unsavedTimer, &QTimer::timeout, this, [this] { markUnsaved(); });
        flashFade.setStartValue(0.0);
        flashFade.setEndValue(1.0);
        flashFade.setDuration(600);
        connect(&flashFade, &QVariantAnimation::valueChanged, this, [this] { viewport()->update(); });
        connect(&flashFade, &QVariantAnimation::finished, this, [this] {
            flash = {};
            viewport()->update();
        });
        connect(horizontalScrollBar(), &QScrollBar::valueChanged, this, [this] { if (!note.isEmpty()) viewport()->update(); });
        connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this] {
            hidePopup();
            decorateTimer.start();
        });
    }
    static QFont codeFont(const apptheme::Theme &t, int pixelSize, const QString &fontOverride) {
        auto f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        if (!fontOverride.isEmpty() && QFontDatabase::families().contains(fontOverride))
            f = QFont(fontOverride);
        else if (QFontDatabase::families().contains(t.font) && QFontDatabase::isFixedPitch(t.font))
            f = QFont(t.font);
        f.setStyleHint(QFont::Monospace);
        f.setPixelSize(pixelSize);
        return f;
    }
    void applyTheme(const apptheme::Theme &t, int pixelSize, const QString &syntaxTheme = {}, const QString &fontOverride = {}) {
        theme = t;
        const auto f = codeFont(t, pixelSize, fontOverride);
        setFont(f);
        popup->setFont(f);
        showTabs();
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
        bar->setColours(pal.color(QPalette::Base), pal.color(QPalette::Text));
        barStale();
        viewport()->update();
        layoutMargin();
        pinsStale();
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
        regionsOf = -1;
        refold();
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
        tabWidth = 0;
        if (!useTabs && !widths.isEmpty()) {
            int best = 4, votes = 0;
            for (auto it = widths.begin(); it != widths.end(); ++it)
                if (it.value() > votes || (it.value() == votes && it.key() < best)) {
                    best = it.key();
                    votes = it.value();
                }
            indentWidth = best == 2 || best == 4 || best == 8 || best == 3 ? best : 4;
        }
        showTabs();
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
        return encoded(document()->toRawText().replace(QChar::ParagraphSeparator, '\n').replace(QChar::LineSeparator, '\n'));
    }
    QByteArray encoded(QString text) const {   // as this file keeps it on disk
        if (crlf)
            text.replace("\n", "\r\n");
        return (bom ? QByteArray::fromHex("efbbbf") : QByteArray()) + text.toUtf8();
    }
    static bool isNote(const QJsonObject &d) { return d.contains("weles"); }
    void setErrors(const QJsonArray &list) {
        reported = list;
        mark();
    }
    void setNotes(const QList<weles::Note> &list) {
        QJsonArray next;
        for (const auto &n : list)
            next.append(QJsonObject{{"range", QJsonObject{{"start", QJsonObject{{"line", n.line}, {"character", n.from}}},
                                                          {"end", QJsonObject{{"line", n.line}, {"character", n.to}}}}},
                                    {"severity", 4}, {"message", n.say}, {"weles", n.rule}, {"why", n.why}});
        if (next == notes) return;
        notes = next;
        mark();
    }
    void mark() {
        errors = reported;
        for (auto v : notes) errors.append(v);
        errorLines.clear();
        for (auto v : reported) {          // a note is underlined in the text, and leaves the gutter alone
            auto d = v.toObject();
            int line = d["range"].toObject()["start"].toObject()["line"].toInt();
            int severity = d["severity"].toInt(1);
            errorLines[line] = errorLines.contains(line) ? qMin(errorLines[line], severity) : severity;
        }
        gutter.update();
        barStale();
        decorate();
        told();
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
                found << (wording ? wording(d) : d["message"].toString());
        }
        return found.join("\n");
    }
    void setHead(bool known, const QStringList &text = {}) {
        hasHead = known;
        headRead = true;
        headLines = text;
        authored.clear();
        markGit();
        told();
    }
    void markGit() {
        gitChanges = hasHead ? weles::hunks(headLines, lines()) : QList<weles::Hunk>();
        git.clear();
        for (const auto &h : gitChanges) {
            if (!h.size) git[qMin(h.to, blockCount() - 1)] = 'D';
            for (int i = 0; i < h.size; ++i) git[h.to + i] = h.count ? 'M' : 'A';
        }
        barStale();
        gutter.update();
    }
    int changeAt(int line) const {
        int cut = -1;
        for (int i = 0; i < gitChanges.size(); ++i) {
            const auto &h = gitChanges[i];
            if (line >= h.to && line < h.to + h.size) return i;
            if (!h.size && line == qMin(h.to, blockCount() - 1)) cut = i;
        }
        return cut;
    }
    // the card for one change, under its last line, or above its first when there is no room below
    weles::HunkCard *openCard(int change) {
        if (!hunkCard) {
            hunkCard = new weles::HunkCard(viewport());
            hunkCard->closed = [this] { setFocus(); };
            connect(document(), &QTextDocument::contentsChanged, hunkCard, &QWidget::hide);
            connect(verticalScrollBar(), &QScrollBar::valueChanged, hunkCard, &QWidget::hide);
            connect(horizontalScrollBar(), &QScrollBar::valueChanged, hunkCard, &QWidget::hide);
        }
        const auto h = gitChanges[change];
        if (commitCard) commitCard->hide();
        hunkCard->fill(headLines.mid(h.from, h.count), lines().mid(h.to, h.size), font(), tab());
        hunkCard->setFixedWidth(qBound(240, viewport()->width() - 40, 620));
        hunkCard->adjustSize();
        const auto place = [this](int line) {
            const auto b = document()->findBlockByNumber(qBound(0, line, blockCount() - 1));
            return blockBoundingGeometry(b).translated(contentOffset());
        };
        const int above = qRound(place(h.to).top()), below = h.size ? qRound(place(h.to + h.size - 1).bottom()) : above;
        int y = below + 2;
        if (y + hunkCard->height() + 30 > viewport()->height()) y = qMax(2, above - hunkCard->height() - 34);
        hunkCard->move(8, y);
        hunkCard->show();
        hunkCard->raise();
        hunkCard->setFocus();
        return hunkCard;
    }
    weles::CommitCard *openCommitCard(const weles::Authored &a) {
        if (!commitCard) {
            commitCard = new weles::CommitCard(viewport());
            commitCard->closed = [this] { setFocus(); };
            connect(document(), &QTextDocument::contentsChanged, commitCard, &QWidget::hide);
            connect(this, &QPlainTextEdit::cursorPositionChanged, commitCard, &QWidget::hide);
            connect(verticalScrollBar(), &QScrollBar::valueChanged, commitCard, &QWidget::hide);
            connect(horizontalScrollBar(), &QScrollBar::valueChanged, commitCard, &QWidget::hide);
        }
        if (hunkCard) hunkCard->hide();
        commitCard->fill(a);
        commitCard->setFixedWidth(qBound(220, viewport()->width() - 40, 420));
        placeCommitCard();
        commitCard->show();
        commitCard->raise();
        commitCard->setFocus();
        return commitCard;
    }
    void placeCommitCard() {
        commitCard->adjustSize();
        const auto line = blockBoundingGeometry(textCursor().block()).translated(contentOffset());
        int y = qRound(line.bottom()) + 3;
        if (y + commitCard->height() > viewport()->height()) y = qMax(2, qRound(line.top()) - commitCard->height() - 3);
        commitCard->move(8, y);
    }
    // the lines of one change as they were in the last commit
    void putBack(int change) {
        const auto h = gitChanges[change];
        auto text = lines();
        text = text.mid(0, h.to) + headLines.mid(h.from, h.count) + text.mid(h.to + h.size);
        become(text.join('\n'));
        markUnsaved();
    }
    // ---- what changed --------------------------------------------------------------------------------------------
    QStringList lines() const {
        QStringList list;
        list.reserve(blockCount());
        for (auto block = document()->begin(); block.isValid(); block = block.next())
            list << block.text();
        return list;
    }
    // Makes a change the user did not type, and lights the lines it touched for 0.6 s: a cut shows as a thin red line.
    // With the desktop's animations off the lines stay lit for that time and go out, with no fade.
    void flashing(const std::function<void()> &change) {
        const auto before = lines();
        change();
        flashFade.stop();
        flash = weles::lineChanges(before, lines());
        flashRevision = document()->revision();
        viewport()->update();
        if (flash.isEmpty()) return;
        const bool still = style()->styleHint(QStyle::SH_Widget_Animation_Duration, nullptr, this) == 0;
        flashFade.setKeyValues(still ? QVariantAnimation::KeyValues{{0.0, 0.0}, {0.999, 0.0}, {1.0, 1.0}}
                                     : QVariantAnimation::KeyValues{{0.0, 0.0}, {1.0, 1.0}});
        flashFade.start();
    }
    const weles::LineChanges &lit() const { return flash; }
    // ---- the same file twice --------------------------------------------------------------------------------------
    // The second view is a Buffer with a text of its own that repeats every change made in the first, and the other way
    // round. The file belongs to the first (`file()`): what is known of it, its undo steps, saving. Each has its own
    // cursor, place and wrapping.
    Buffer *of = nullptr, *twin = nullptr;
    Buffer *file() { return of ? of : this; }
    void beTwinOf(Buffer *first) {
        of = first;
        first->twin = this;
        document()->setUndoRedoEnabled(false);
        setPlainText(first->document()->toRawText());
        take();
        connect(first->document(), &QTextDocument::contentsChange, this, [this, first](int pos, int removed, int added) { repeat(first, this, pos, removed, added); });
        connect(document(), &QTextDocument::contentsChange, first, [this, first](int pos, int removed, int added) { if (of) repeat(this, first, pos, removed, added); });
        connect(first->document(), &QTextDocument::modificationChanged, this, [this](bool on) { document()->setModified(on); });
    }
    void part() {   // the first stays alone
        if (!of) return;
        disconnect(document(), nullptr, of, nullptr);
        disconnect(of->document(), nullptr, this, nullptr);
        of->twin = nullptr;
        of = nullptr;
    }
    // what the first knows of the file
    void take() {
        const auto &o = *of;
        const bool head = hasHead != o.hasHead || headLines != o.headLines;
        const bool other = lang != o.lang || path != o.path || syntaxName != o.syntaxName;
        path = o.path; lang = o.lang; syntaxName = o.syntaxName;
        original = o.original; bom = o.bom; crlf = o.crlf; newPath = o.newPath;
        useTabs = o.useTabs; indentWidth = o.indentWidth; tabWidth = o.tabWidth; ruler = o.ruler; project = o.project;
        headLines = o.headLines; hasHead = o.hasHead; savedLines = o.savedLines;
        document()->setModified(o.document()->isModified());
        if (other) rehighlightDefinition();
        showTabs();
        if (reported != o.reported || notes != o.notes) {
            reported = o.reported;
            notes = o.notes;
            mark();
        }
        head ? markUnsaved(), markGit() : markUnsaved();
        viewport()->update();
    }
    void told() { if (twin) twin->take(); }
    static void repeat(Buffer *from, Buffer *to, int pos, int removed, int added) {
        if (from->repeating || (!removed && !added)) return;
        const int length = from->document()->characterCount() - 1, was = to->document()->characterCount() - 1;
        // the signal may count the end of the text, which is no character
        int stop = qMin(pos + added, length), end = qMin(pos + removed, was);
        if (was - (end - pos) + (stop - pos) != length) pos = 0, stop = length, end = was;
        QTextCursor a(from->document()), b(to->document());
        a.setPosition(pos);
        a.setPosition(stop, QTextCursor::KeepAnchor);
        b.setPosition(pos);
        b.setPosition(end, QTextCursor::KeepAnchor);
        auto text = a.selectedText();
        const auto old = b.selectedText();
        if (text == old) return;      // colours only
        // only what differs, so the other view's cursors stay where they are
        const int most = qMin(text.size(), old.size());
        int head = 0, tail = 0;
        while (head < most && text[head] == old[head]) ++head;
        while (tail < most - head && text[text.size() - 1 - tail] == old[old.size() - 1 - tail]) ++tail;
        b.setPosition(pos + head);
        b.setPosition(end - tail, QTextCursor::KeepAnchor);
        text = text.mid(head, text.size() - head - tail);
        to->repeating = true;
        if (from->joining) b.joinPreviousEditBlock();   // else as typed: letters in a row are one step
        text.isEmpty() ? b.removeSelectedText() : b.insertText(text);
        if (from->joining) b.endEditBlock();
        to->repeating = false;
        stop -= tail;
        to->changedAt = stop;
        if (from->of) from->document()->setModified(to->document()->isModified());
    }
    void step(bool back) {   // undo and redo are the file's
        if (!of) return back ? QPlainTextEdit::undo() : QPlainTextEdit::redo();
        changedAt = -1;
        back ? of->document()->undo() : of->document()->redo();
        if (changedAt < 0) return;
        QTextCursor c(document());
        c.setPosition(qMin(changedAt, document()->characterCount() - 1));
        setTextCursor(c);
        ensureCursorVisible();
    }
    // the cursors stay at the places the change was made in
    void stepBack(const std::function<void()> &step) {
        if (more.isEmpty()) return step();
        auto main = textCursor();
        keep([&] {
            step();
            setTextCursor(main);
        });
        mergeCursors();
        moreChanged();
    }
    void undo() {
        flashing([this] { stepBack([this] { step(true); }); });
        if (undone && !flash.isEmpty()) undone();
    }
    void redo() { flashing([this] { stepBack([this] { step(false); }); }); }
    // the text as it is now is the one on disk
    void markSaved() {
        savedLines = lines();
        markUnsaved();
        told();
    }
    void markUnsaved() {
        unsavedTimer.stop();
        unsaved = document()->isModified() ? weles::lineChanges(savedLines, lines()) : weles::LineChanges{};
        markGit();
        gutter.update();
        if (unsavedChanged) unsavedChanged();
    }
    const weles::LineChanges &notSaved() const { return unsaved; }
    // Qt's menu, with an Undo and a Redo that light their lines too
    QMenu *ownMenu(const QPoint &p) {
        auto menu = createStandardContextMenu(p);
        for (auto a : menu->actions()) {
            const bool back = a->objectName() == "edit-undo";
            if (!back && a->objectName() != "edit-redo") continue;
            a->disconnect(SIGNAL(triggered(bool)));
            connect(a, &QAction::triggered, this, [this, back] { back ? undo() : redo(); });
        }
        return menu;
    }

    void setFind(const QRegularExpression &re) {
        if (findPattern != re) barStale();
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
    // ---- folding ------------------------------------------------------------------------------------------------
    std::function<void()> foldsChanged;
    // the mark after a folded line, and where what is drawn after it ends
    struct Chip { QRect rect; QString text, tail; int right = 0; };
    Chip chipOf(const QTextBlock &head, int last) const {
        const auto region = regionAt(head);
        const int n = last - head.blockNumber() - (region.tail ? 1 : 0);
        Chip c;
        c.text = QString("⋯ %1 line%2").arg(n).arg(n == 1 ? "" : "s");
        QTextCursor end(head);
        end.movePosition(QTextCursor::EndOfBlock);
        const auto at = cursorRect(end);
        const int h = qMin(at.height(), QFontMetrics(chipFont()).height() + 2);
        c.rect = {at.left() + 9, at.top() + (at.height() - h) / 2, QFontMetrics(chipFont()).horizontalAdvance(c.text) + 16, h};
        c.right = c.rect.right();
        if (region.tail) {
            c.tail = document()->findBlockByNumber(last).text().trimmed().left(60);
            c.right += int(space()) + fontMetrics().horizontalAdvance(c.tail);
        }
        return c;
    }
    int middleOf(int line) const { return int(blockBoundingGeometry(document()->findBlockByNumber(line)).translated(contentOffset()).center().y()); }
    // what folding this line would hide
    weles::Region regionAt(const QTextBlock &head) const {
        if (regionsOf != document()->revision()) {
            regions.clear();
            regionsOf = document()->revision();
        }
        const int line = head.blockNumber();
        if (const auto known = regions.constFind(line); known != regions.constEnd()) return *known;
        auto r = workOut(head);
        if (r.last - line - (r.tail ? 1 : 0) < 1) r = {};
        regions.insert(line, r);
        return r;
    }
    int foldedTo(int line) const {   // the last line hidden under this one, or -1
        return hides ? shut.value(line, -1) : -1;
    }
    QList<int> foldedLines() const {
        QList<int> out;
        for (const auto &f : folds) out << f.head.blockNumber();
        return out;
    }
    int foldsShown() const { return hides ? inSight : 0; }   // not counting the ones inside another
    bool foldLines(const QList<int> &lines) {
        const auto before = folds.size();
        QSet<int> had;
        for (const auto &f : folds) had.insert(f.head.blockNumber());
        for (const int line : lines) {
            const auto head = document()->findBlockByNumber(line);
            if (!head.isValid() || had.contains(line)) continue;
            const auto r = regionAt(head);
            if (r.last < 0) continue;
            had.insert(line);
            folds.append({QTextCursor(head), QTextCursor(document()->findBlockByNumber(r.last)), insideOf(line + 1, r.last)});
        }
        if (folds.size() == before) return false;
        hold([&] {   // a cursor inside goes to the line that is left
            settle();
            const auto away = [](const QTextCursor &c) {
                return !c.block().isVisible() || !c.document()->findBlock(c.anchor()).isVisible();
            };
            if (std::any_of(more.begin(), more.end(), away)) oneCursor();
            if (auto c = textCursor(); away(c)) {
                auto b = c.block();
                while (b.isValid() && !b.isVisible()) b = b.previous();
                if (b != c.block()) c.setPosition(b.position() + b.length() - 1);
                else c.clearSelection();
                setTextCursor(c);
            }
        });
        return true;
    }
    bool unfoldAt(int line) {
        if (!folds.removeIf([&](const Fold &f) { return f.head.blockNumber() == line; })) return false;
        settle();
        return true;
    }
    void unfoldAll() {
        folds.clear();
        settle();
    }
    // a bracket on the line below belongs to this one
    QTextBlock opening(const QTextBlock &b) const {
        const auto next = b.next();
        return regionAt(b).last < 0 && next.isValid() && next.isVisible() && next.text().trimmed().startsWith('{') ? next : b;
    }
    bool foldHere() {
        const int line = textCursor().blockNumber();
        const auto own = opening(textCursor().block());
        if (foldLines({own.blockNumber()})) return true;
        for (auto b = textCursor().block().previous(); b.isValid(); b = b.previous())
            if (b.isVisible() && regionAt(b).last >= line) return foldLines({b.blockNumber()});
        return false;
    }
    bool unfoldHere() { return unfoldAt(textCursor().blockNumber()) || unfoldAt(opening(textCursor().block()).blockNumber()); }
    bool foldAll() {
        QList<int> lines;
        for (auto b = document()->begin(); b.isValid(); b = b.next())
            if (regionAt(b).last >= 0) lines << b.blockNumber();
        return foldLines(lines);
    }
    void refreshGutter() { gutter.update(); viewport()->update(); told(); }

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

    // ---- many cursors -------------------------------------------------------------------------------------------
    static constexpr int most = 2000;
    bool viKeys = false;                          // Vi mode has one cursor
    std::function<void()> cursorsChanged, focused;
    QList<QTextCursor> more;                      // the cursors beside the text's own
    QList<QTextCursor> others;                    // the same text elsewhere in view, not taken
    int cursors() const { return int(more.size()) + 1; }
    void oneCursor() {
        if (more.isEmpty()) return;
        more.clear();
        others.clear();
        lastKind = Other;
        moreChanged();
    }
    // Ctrl+D: the word, then its next place, and the next; false when there is no other
    bool addNextPlace() {
        if (!textCursor().hasSelection()) {
            takeWord();
            return textCursor().hasSelection();
        }
        const auto all = places(textCursor().selectedText(), wholeWord, INT_MAX);
        const int after = more.isEmpty() ? textCursor().selectionEnd() : latest.selectionEnd();
        const QTextCursor *next = nullptr;
        for (const auto &c : all)
            if (!taken(c) && (!next || (next->selectionStart() < after && c.selectionStart() >= after))) next = &c;
        if (!next || cursors() >= most) return false;
        latest = *next;
        more << *next;
        show(latest);
        moreChanged();
        return true;
    }
    void addEveryPlace() {   // Ctrl+Shift+L
        if (!textCursor().hasSelection()) takeWord();
        if (!textCursor().hasSelection()) return;
        more.clear();
        for (const auto &c : places(textCursor().selectedText(), wholeWord, most))
            if (!taken(c)) more << c;
        if (!more.isEmpty()) latest = more.last();
        mergeCursors();
        moreChanged();
    }
    // Ctrl+Alt+Down and Up: one more on the next line, in the same column where the line is long enough
    void addOnLine(int dir) {
        auto edge = textCursor();
        const int want = visualColumn(edge.block().text().left(edge.positionInBlock()));
        if (edge.hasSelection()) {
            edge.setPosition(edge.position());
            keep([&] { setTextCursor(edge); });
            more.clear();
        }
        for (const auto &c : more)
            if (dir > 0 ? c.position() > edge.position() : c.position() < edge.position()) edge = c;
        auto block = dir > 0 ? edge.block().next() : edge.block().previous();
        while (block.isValid() && !block.isVisible()) block = dir > 0 ? block.next() : block.previous();
        if (!block.isValid() || cursors() >= most) return;
        const auto text = block.text();
        int col = 0;
        while (col < text.size() && visualColumn(text.left(col + 1)) <= want) ++col;
        QTextCursor c(document());
        c.setPosition(block.position() + col);
        latest = c;
        more << c;
        show(c);
        moreChanged();
    }
    void toggleCursor(const QTextCursor &at) {   // Alt+click
        for (int i = 0; i < more.size(); ++i)
            if (more[i].selectionStart() <= at.position() && more[i].selectionEnd() >= at.position()) {
                more.removeAt(i);
                return moreChanged();
            }
        if (cursors() >= most) return;
        latest = at;
        more << at;
        mergeCursors();
        moreChanged();
    }
    void cut() {
        if (more.isEmpty()) return QPlainTextEdit::cut();
        QApplication::clipboard()->setMimeData(createMimeDataFromSelection());
        eachCursor(Other, [](QTextCursor &c, int) { c.removeSelectedText(); });
    }
    void copy() {
        if (more.isEmpty()) return QPlainTextEdit::copy();
        QApplication::clipboard()->setMimeData(createMimeDataFromSelection());
    }
private:
    QTextCursor latest;
    bool repeating = false;   // this change came from the other view
    bool joining = false;     // this one goes with the step before it
    int changedAt = -1;       // where the last one that came ended
public:
    bool completing() const { return popup->isVisible(); }

    // ---- line operations ----------------------------------------------------------------------------------------
    QPair<QTextBlock, QTextBlock> selectedBlocks() const { return selectedBlocks(textCursor()); }
    QPair<QTextBlock, QTextBlock> selectedBlocks(const QTextCursor &c) const {
        auto first = document()->findBlock(c.selectionStart()), last = document()->findBlock(c.selectionEnd());
        if (c.hasSelection() && last != first && c.selectionEnd() == last.position())
            last = last.previous();
        return {first, last};
    }
    void indentLines(bool in) {
        if (!more.isEmpty()) return eachLines([&](QTextCursor &c) { indentLines(c, in); });
        auto c = textCursor();
        indentLines(c, in);
        setTextCursor(c);
    }
    void indentLines(QTextCursor &c, bool in) {
        auto [first, last] = selectedBlocks(c);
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
        if (!more.isEmpty() && !c.hasSelection()) return;   // each stays where it is in its line
        c.setPosition(first.position());
        c.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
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
        if (more.isEmpty()) toggleComment(textCursor(), open, close);
        else eachLines([&, open = open, close = close](QTextCursor &c) { toggleComment(c, open, close); });
        return true;
    }
    void toggleComment(const QTextCursor &on, const QString &open, const QString &close) {
        auto [first, last] = selectedBlocks(on);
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
            return;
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
    void endWithNewline() {
        if (document()->isEmpty() || document()->lastBlock().text().isEmpty()) return;
        const auto here = textCursor();
        const int anchor = here.anchor(), position = here.position();
        QTextCursor e(document());
        e.movePosition(QTextCursor::End);
        e.insertText("\n");
        e.setPosition(anchor);         // the cursor does not go down with the end of the text
        e.setPosition(position, QTextCursor::KeepAnchor);
        setTextCursor(e);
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
        if (!more.isEmpty()) return eachCursor(Other, [&](QTextCursor &c, int) { transformCase(c, upper); });
        auto c = textCursor();
        transformCase(c, upper);
        setTextCursor(c);
    }
    void transformCase(QTextCursor &c, bool upper) {
        if (!c.hasSelection())
            c.select(QTextCursor::WordUnderCursor);
        const int a = c.anchor(), p = c.position();
        auto s = c.selectedText();
        c.insertText(upper ? s.toUpper() : s.toLower());
        c.setPosition(a);
        c.setPosition(p, QTextCursor::KeepAnchor);
    }
    // LSP TextEdits, applied back to front so that earlier ranges stay valid
    // The whole text exchanged for another, touching only the lines from the first that differs to the last. The cursor
    // keeps its line and column.
    void become(const QString &text) {
        const auto before = lines(), after = text.split('\n');
        int head = 0, tail = 0;
        while (head < before.size() && head < after.size() && before[head] == after[head]) ++head;
        while (tail < before.size() - head && tail < after.size() - head &&
               before[before.size() - 1 - tail] == after[after.size() - 1 - tail]) ++tail;
        if (head == before.size() && head == after.size()) return;
        const int line = textCursor().blockNumber(), column = textCursor().positionInBlock(), top = verticalScrollBar()->value();
        flashing([&] {
            QTextCursor e(document());
            const int from = int(qMin<qsizetype>(head, before.size() - 1)), to = int(before.size()) - 1 - tail;
            auto fresh = after.mid(head, after.size() - tail - head).join('\n');
            const auto first = document()->findBlockByNumber(from), last = document()->findBlockByNumber(qMax(from, to));
            e.beginEditBlock();
            if (head >= before.size()) {              // lines added at the end
                e.movePosition(QTextCursor::End);
                e.insertText('\n' + fresh);
            } else if (to < head) {                   // lines added between two that stay
                e.setPosition(first.position());
                e.insertText(fresh + '\n');
            } else if (head + tail >= after.size()) { // lines taken out
                const bool end = !last.next().isValid();
                e.setPosition(end && head ? first.position() - 1 : first.position());
                e.setPosition(end ? last.position() + last.length() - 1 : last.next().position(), QTextCursor::KeepAnchor);
                e.removeSelectedText();
            } else {
                e.setPosition(first.position());
                e.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
                e.insertText(fresh);
            }
            e.endEditBlock();
        });
        const auto block = document()->findBlockByNumber(qMin(line, blockCount() - 1));
        auto c = textCursor();
        c.setPosition(block.position() + qMin(column, block.length() - 1));
        setTextCursor(c);
        verticalScrollBar()->setValue(top);
    }
    void applyEdits(const QJsonArray &edits) {
        QList<std::tuple<int, int, QString>> list;
        for (auto v : edits) {
            auto o = v.toObject();
            auto r = o["range"].toObject();
            list.append({positionOf(r["start"].toObject()), positionOf(r["end"].toObject()), o["newText"].toString()});
        }
        std::stable_sort(list.begin(), list.end(),
                         [](auto &a, auto &b) { return std::get<0>(a) > std::get<0>(b); });
        flashing([&] {
            QTextCursor e(document());
            e.beginEditBlock();
            for (auto &[a, b, text] : list) {
                e.setPosition(a);
                e.setPosition(b, QTextCursor::KeepAnchor);
                e.insertText(text);
            }
            e.endEditBlock();
        });
    }
};
