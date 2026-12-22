// SPDX-License-Identifier: MPL-2.0
// weles_lines.hpp — which lines differ between two versions of a text. The editor lights them up after an undo, a paste
// or a fix, and marks the ones that are not saved yet.
#pragma once
#include <QFileInfo>
#include <QHash>
#include <QList>
#include <QPair>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <optional>
#include <vector>

namespace weles {

// FILE:LINE[:COLUMN], as compilers and grep print a place (both counted from 1). A file that really has such a name is
// itself, and a place in a file that is not there is taken as a name.
inline QString filePlace(const QString &arg, int &line, int &column) {
    line = column = 0;
    if (QFileInfo::exists(arg)) return arg;
    static const QRegularExpression last(R"(^(.+):([1-9]\d{0,8}):?$)", QRegularExpression::DotMatchesEverythingOption);
    const auto one = last.match(arg);
    if (!one.hasMatch()) return arg;
    if (QFileInfo(one.captured(1)).isFile()) {
        line = one.captured(2).toInt();
        return one.captured(1);
    }
    const auto two = last.match(one.captured(1));
    if (!two.hasMatch() || !QFileInfo(two.captured(1)).isFile()) return arg;
    line = two.captured(2).toInt();
    column = one.captured(2).toInt();
    return two.captured(1);
}

struct LineChanges {
    QList<int> lines;   // lines of the new text that are new or different, in order
    QList<int> cuts;    // lines of the new text (its line count for the end) with something removed right above them
    bool isEmpty() const { return lines.isEmpty() && cuts.isEmpty(); }
};

inline LineChanges lineChanges(const QStringList &a, const QStringList &b) {
    LineChanges out;
    qsizetype head = 0, tail = 0;
    while (head < a.size() && head < b.size() && a[head] == b[head]) ++head;
    while (tail < a.size() - head && tail < b.size() - head && a[a.size() - 1 - tail] == b[b.size() - 1 - tail]) ++tail;
    const int n = int(a.size() - head - tail), m = int(b.size() - head - tail), from = int(head);
    if (n == 0 && m == 0) return out;
    if (m == 0) {
        out.cuts << from;
        return out;
    }
    if (n == 0 || qint64(n) * m > 1000000) {
        if (n == m)                          // a replace all over a long file: line against line
            for (int j = 0; j < m; ++j) {
                if (a[from + j] != b[from + j]) out.lines << from + j;
            }
        else {                               // too much to line up: what the old text does not have anywhere
            QHash<QString, int> had;
            for (int i = 0; i < n; ++i) ++had[a[from + i]];
            for (int j = 0; j < m; ++j)
                if (--had[b[from + j]] < 0) out.lines << from + j;
        }
        return out;
    }
    // the longest common subsequence of what is left between the equal ends
    std::vector<int> best(size_t(n + 1) * size_t(m + 1), 0);
    auto at = [&](int i, int j) -> int & { return best[size_t(i) * size_t(m + 1) + size_t(j)]; };
    for (int i = n - 1; i >= 0; --i)
        for (int j = m - 1; j >= 0; --j)
            at(i, j) = a[from + i] == b[from + j] ? at(i + 1, j + 1) + 1 : std::max(at(i + 1, j), at(i, j + 1));
    int i = 0, j = 0;
    while (i < n || j < m) {
        if (i < n && j < m && a[from + i] == b[from + j]) { ++i; ++j; continue; }
        bool added = false, removed = false;   // one run of differences
        while ((i < n || j < m) && !(i < n && j < m && a[from + i] == b[from + j])) {
            if (i < n && (j == m || at(i + 1, j) >= at(i, j + 1))) { removed = true; ++i; }
            else { out.lines << from + j++; added = true; }
        }
        if (removed && !added) out.cuts << from + j;
    }
    return out;
}

// One place where two texts differ: `count` lines of the old one from line `from`, and the `size` lines of the new one
// from line `to` that stand there instead.
struct Hunk {
    int from = 0, count = 0, to = 0, size = 0;
};
inline QList<Hunk> hunks(const QStringList &a, const QStringList &b) {
    QList<Hunk> out;
    qsizetype head = 0, tail = 0;
    while (head < a.size() && head < b.size() && a[head] == b[head]) ++head;
    while (tail < a.size() - head && tail < b.size() - head && a[a.size() - 1 - tail] == b[b.size() - 1 - tail]) ++tail;
    const int n = int(a.size() - head - tail), m = int(b.size() - head - tail), at = int(head);
    if (!n && !m) return out;
    if (!n || !m || qint64(n) * m > 1000000) return {{at, n, at, m}};
    std::vector<int> best(size_t(n + 1) * size_t(m + 1), 0);
    const auto cell = [&](int i, int j) -> int & { return best[size_t(i) * size_t(m + 1) + size_t(j)]; };
    for (int i = n - 1; i >= 0; --i)
        for (int j = m - 1; j >= 0; --j)
            cell(i, j) = a[at + i] == b[at + j] ? cell(i + 1, j + 1) + 1 : std::max(cell(i + 1, j), cell(i, j + 1));
    for (int i = 0, j = 0; i < n || j < m;) {
        if (i < n && j < m && a[at + i] == b[at + j]) { ++i; ++j; continue; }
        Hunk h{at + i, 0, at + j, 0};
        while ((i < n || j < m) && !(i < n && j < m && a[at + i] == b[at + j])) {
            if (i < n && (j == m || cell(i + 1, j) >= cell(i, j + 1))) { ++i; ++h.count; }
            else { ++j; ++h.size; }
        }
        out << h;
    }
    return out;
}
// The line of the old text that a line of the new one is, or -1 when it is not in the old one.
inline int lineBefore(const QList<Hunk> &list, int line) {
    int shift = 0;
    for (const auto &h : list) {
        if (line < h.to) break;
        if (line < h.to + h.size) return -1;
        shift += h.count - h.size;
    }
    return line + shift;
}
// the old text with some of the changes made
inline QStringList withHunks(const QStringList &before, const QStringList &after, const QList<Hunk> &list, const QList<bool> &taken) {
    QStringList out;
    int at = 0;
    for (int i = 0; i < list.size(); ++i) {
        const auto &h = list[i];
        out += before.mid(at, h.from - at);
        out += taken[i] ? after.mid(h.to, h.size) : before.mid(h.from, h.count);
        at = h.from + h.count;
    }
    return out + before.mid(at);
}
// Which of the changes between `before` and `after` a third text holds, when it is `before` with some of them made.
// Nothing when it is some other text: then no single change can be put in or left out.
inline std::optional<QList<bool>> hunksIn(const QStringList &before, const QStringList &after, const QList<Hunk> &list, const QStringList &text) {
    QList<bool> taken;
    QSet<QPair<int, int>> dead;           // tried from here already, and it led nowhere
    const auto same = [&](int at, const QStringList &from, int start, int count) {
        if (at + count > text.size()) return false;
        for (int i = 0; i < count; ++i)
            if (text[at + i] != from[start + i]) return false;
        return true;
    };
    struct Step { int at; int tried; };   // where the text stands before change i, and which ways were tried
    QList<Step> path{{0, 0}};
    while (!path.isEmpty()) {
        const int i = int(path.size()) - 1, done = i ? list[i - 1].from + list[i - 1].count : 0;
        auto &step = path.last();
        const int until = i < list.size() ? list[i].from : int(before.size()), gap = until - done;
        const bool fits = step.tried || (!dead.contains({i, step.at}) && same(step.at, before, done, gap));
        if (fits && i == list.size() && !step.tried && step.at + gap == text.size()) return taken;
        if (fits && i < list.size() && step.tried < 2) {
            const bool with = step.tried++ == 0;
            const auto &h = list[i];
            const int at = step.at + gap, size = with ? h.size : h.count;
            if (with ? same(at, after, h.to, size) : same(at, before, h.from, size)) {
                taken.resize(i);
                taken << with;
                path.append({at + size, 0});
            }
            continue;
        }
        dead.insert({i, step.at});
        path.removeLast();
    }
    return {};
}

} // namespace weles
