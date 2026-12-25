// changes.hpp — what became of a file's lines: the text it had when NOX first touched it, beside the text it has now.
#pragma once
#include <QFile>
#include <QFileInfo>
#include <QString>
#include <QStringList>
#include <vector>

namespace nox {

struct Line { char kind; QString text; };                             // ' ' as it was, '-' taken out, '+' put in, '~' lines left out here

inline QStringList linesOf(const QString& t) { QStringList l = t.split('\n'); if (!l.isEmpty() && l.last().isEmpty()) l.removeLast(); return l; }

// the shortest way from one text to the other, line by line
inline QList<Line> changesBetween(const QString& was, const QString& is) {
    const QStringList a = linesOf(was), b = linesOf(is);
    qsizetype head = 0, tail = 0;
    while (head < a.size() && head < b.size() && a[head] == b[head]) ++head;
    while (tail < a.size() - head && tail < b.size() - head && a[a.size() - 1 - tail] == b[b.size() - 1 - tail]) ++tail;
    const qsizetype n = a.size() - head - tail, m = b.size() - head - tail;
    QList<Line> out;
    for (qsizetype i = 0; i < head; ++i) out << Line{' ', a[i]};
    if (n * m <= 4'000'000) {
        std::vector<int> common(size_t((n + 1) * (m + 1)), 0);        // how many lines are the same from here on
        auto at = [&](qsizetype i, qsizetype j) -> int& { return common[size_t(i * (m + 1) + j)]; };
        for (qsizetype i = n - 1; i >= 0; --i) for (qsizetype j = m - 1; j >= 0; --j) at(i, j) = a[head + i] == b[head + j] ? at(i + 1, j + 1) + 1 : std::max(at(i + 1, j), at(i, j + 1));
        qsizetype i = 0, j = 0;
        while (i < n || j < m) {
            if (i < n && j < m && a[head + i] == b[head + j]) out << Line{' ', a[head + i]}, ++i, ++j;
            else if (i < n && (j == m || at(i + 1, j) >= at(i, j + 1))) out << Line{'-', a[head + i++]};
            else out << Line{'+', b[head + j++]};
        }
    } else {                                                          // too much of it is new to compare: all of it out, all of it in
        for (qsizetype i = 0; i < n; ++i) out << Line{'-', a[head + i]};
        for (qsizetype j = 0; j < m; ++j) out << Line{'+', b[head + j]};
    }
    for (qsizetype i = a.size() - tail; i < a.size(); ++i) out << Line{' ', a[i]};
    return out;
}

// the changed lines with a few around them; what lies between is counted
inline QList<Line> around(const QList<Line>& all, int near = 3) {
    std::vector<bool> keep(size_t(all.size()), false);
    for (qsizetype i = 0; i < all.size(); ++i) if (all[i].kind != ' ') for (qsizetype j = std::max<qsizetype>(0, i - near); j <= std::min(all.size() - 1, i + near); ++j) keep[size_t(j)] = true;
    QList<Line> out;
    for (qsizetype i = 0; i < all.size();) {
        if (keep[size_t(i)]) { out << all[i++]; continue; }
        const qsizetype from = i;
        while (i < all.size() && !keep[size_t(i)]) ++i;
        out << Line{'~', QString("%1 line%2 as before").arg(i - from).arg(i - from == 1 ? "" : "s")};
    }
    return out;
}

// a file as text, or why it is not shown
struct Text { QString text, trouble; };
inline Text textOf(const QString& path) {
    const QFileInfo i(path);
    if (!i.exists()) return {{}, "It is not there any more."};
    if (i.isDir()) return {{}, "This is a folder."};
    if (i.size() > 2'000'000) return {{}, "It is too large to show here."};
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {{}, "It can not be read."};
    const QByteArray b = f.readAll();
    if (b.contains('\0')) return {{}, "This is not a text."};
    return {QString::fromUtf8(b).remove('\r'), {}};
}

}  // namespace nox
