// SPDX-License-Identifier: MPL-2.0
// weles_replace.hpp — Replace in Folder: the places a search found, each with its old and new text and a tick, and the
// change of a file on disk. A file is only touched when every ticked place is still what the list shows.
#pragma once
#include <QtWidgets>
#include <functional>
#include <optional>

namespace weles {

// one place in one file: `text` is its whole line, as it was when it was found
struct Place {
    int line = 0, column = 0, length = 0;
    QString text;
    QRegularExpressionMatch match;
    QString found() const { return text.mid(column, length); }
};

// $1 and \1 are what the pattern's groups caught, \n a new line; only for a regular expression
inline QString expanded(const QRegularExpressionMatch &m, const QString &with, bool pattern) {
    if (!pattern) return with;
    QString out;
    for (int i = 0; i < with.size(); ++i) {
        if ((with[i] == '$' || with[i] == '\\') && i + 1 < with.size() && with[i + 1].isDigit()) {
            out += m.captured(with[++i].digitValue());
        } else if (with[i] == '\\' && i + 1 < with.size() && with[i + 1] == 'n') {
            out += '\n';
            ++i;
        } else
            out += with[i];
    }
    return out;
}

// Every place of a pattern in a text, line by line; `each`: all of a line's, not only its first
inline QList<Place> placesIn(const QStringList &lines, const QRegularExpression &re, bool each, int most) {
    QList<Place> out;
    for (int i = 0; i < lines.size() && out.size() < most; ++i) {
        const auto &line = lines[i];
        for (auto it = re.globalMatch(line); it.hasNext() && out.size() < most;) {
            const auto m = it.next();
            if (!m.capturedLength()) continue;
            out.append({i, int(m.capturedStart()), int(m.capturedLength()), line, m});
            if (!each) break;
        }
    }
    return out;
}

// a file's lines as the search reads them: no byte order mark, no carriage returns at the ends
inline QStringList linesOf(const QByteArray &bytes) {
    auto lines = QString::fromUtf8(bytes.startsWith("\xef\xbb\xbf") ? bytes.mid(3) : bytes).split('\n');
    for (auto &l : lines)
        if (l.endsWith('\r')) l.chop(1);
    return lines;
}

// The bytes of a file with the places changed, everything else as it was: line ends, byte order mark, the last line.
// Nothing when a line is no longer what was found, or the file is not UTF-8.
inline std::optional<QByteArray> rewritten(const QByteArray &bytes, const QList<QPair<Place, QString>> &changes) {
    const QByteArray mark = bytes.startsWith("\xef\xbb\xbf") ? bytes.left(3) : QByteArray();
    auto text = QString::fromUtf8(bytes.mid(mark.size()));
    if (mark + text.toUtf8() != bytes) return {};
    QList<int> starts{0};
    for (int i = 0; i < text.size(); ++i)
        if (text[i] == '\n') starts << i + 1;
    const bool crlf = text.contains("\r\n");
    auto list = changes;
    std::stable_sort(list.begin(), list.end(), [](const auto &a, const auto &b) {
        return std::make_pair(a.first.line, a.first.column) > std::make_pair(b.first.line, b.first.column);
    });
    for (const auto &[place, with] : list) {      // checked before anything moves
        if (place.line >= starts.size()) return {};
        const int from = starts[place.line];
        int end = place.line + 1 < starts.size() ? starts[place.line + 1] - 1 : int(text.size());
        if (end > from && text[end - 1] == '\r') --end;
        if (QStringView(text).mid(from, end - from) != place.text) return {};
    }
    for (const auto &[place, with] : list) {
        auto fresh = with;
        if (crlf) fresh.replace("\n", "\r\n");
        text.replace(starts[place.line] + place.column, place.length, fresh);
    }
    return mark + text.toUtf8();
}

// what a replace did to one file on disk, kept to take it back
struct Written {
    QString path;
    QByteArray before, after;
    QString problem;                              // why it was left alone
};
inline bool writeFile(const QString &path, const QByteArray &bytes, QString *problem) {
    QSaveFile out(path);
    if (out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size() && out.commit()) return true;
    if (problem) *problem = out.errorString();
    return false;
}
inline Written replaceOnDisk(const QString &path, const QList<QPair<Place, QString>> &changes) {
    Written w{path, {}, {}, {}};
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly)) { w.problem = "cannot be read"; return w; }
    w.before = in.readAll();
    in.close();
    const auto next = rewritten(w.before, changes);
    if (!next) { w.problem = "changed since the search"; return w; }
    w.after = *next;
    if (w.after != w.before && !writeFile(path, w.after, &w.problem) && w.problem.isEmpty()) w.problem = "cannot be written";
    return w;
}
inline QString takeBack(const Written &w) {       // empty: done
    QFile in(w.path);
    if (!in.open(QIODevice::ReadOnly)) return "cannot be read";
    if (in.readAll() != w.after) return "changed since";
    in.close();
    QString problem;
    return writeFile(w.path, w.before, &problem) ? QString() : problem.isEmpty() ? QString("cannot be written") : problem;
}

// A row of the results: the line, with what goes struck out and what comes beside it. A file's row is its name and how
// many of its places are ticked.
class PlaceDelegate : public QStyledItemDelegate {
public:
    static constexpr int At = Qt::UserRole + 4;   // which place of `place` a row is
    std::function<const Place *(int)> place;
    std::function<QString(const Place &)> with;
    bool replacing = false;
    QColor gone, fresh, dim;

    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        const auto at = index.data(At);
        const Place *here = at.isValid() && place ? place(at.toInt()) : nullptr;
        if (!here) return QStyledItemDelegate::paint(p, option, index);
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);
        const auto style = opt.widget ? opt.widget->style() : QApplication::style();
        auto r = style->subElementRect(QStyle::SE_ItemViewItemText, &opt, opt.widget);
        r.setRight(option.rect.right() - 6);
        opt.text.clear();
        style->drawControl(QStyle::CE_ItemViewItem, &opt, p, opt.widget);
        // a long line is shown from a little before the place
        int from = 0;
        while (from < here->column && here->text[from].isSpace()) ++from;
        const bool cut = here->column - from > 60;
        if (cut) from = here->column - 40;
        const bool on = replacing && index.data(Qt::CheckStateRole).toInt() == Qt::Checked;
        const auto flat = [](QString s) { return s.replace('\t', ' ').replace('\n', QChar(0x21b5)); };
        const auto ink = opt.palette.color(QPalette::Text);
        p->save();
        p->setClipRect(r);
        if (!(option.state & QStyle::State_Enabled)) p->setOpacity(0.45);   // already replaced
        const QFontMetrics fm(opt.font);
        int x = r.left() + 3;
        const auto put = [&](const QString &s, const QColor &colour, const QColor &under = {}, bool struck = false) {
            if (s.isEmpty() || x > r.right()) return;
            const int w = fm.horizontalAdvance(s);
            if (under.isValid()) {
                auto wash = under;
                wash.setAlphaF(0.18f);
                p->fillRect(QRect(x - 1, r.center().y() - fm.height() / 2, w + 2, fm.height() + 1), wash);
            }
            auto f = opt.font;
            f.setStrikeOut(struck);
            p->setFont(f);
            p->setPen(colour);
            p->drawText(QRect(x, r.top(), w + 4, r.height()), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, s);
            x += w;
        };
        put(QString::number(here->line + 1).rightJustified(5) + "   ", dim);
        put((cut ? QString("…") : QString()) + flat(here->text.mid(from, here->column - from)), ink);
        if (on) {
            put(flat(here->found()), gone, gone, true);
            x += 3;
            const auto next = flat(with ? with(*here) : QString());
            put(next.isEmpty() ? QString("(nothing)") : next, fresh, fresh);
        } else
            put(flat(here->found()), ink, replacing ? QColor() : fresh);
        put(flat(here->text.mid(here->column + here->length, 200)), ink);
        p->restore();
    }
};

} // namespace weles
