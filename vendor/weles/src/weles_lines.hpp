// SPDX-License-Identifier: MPL-2.0
// weles_lines.hpp — which lines differ between two versions of a text. The editor lights them up after an undo, a paste
// or a fix, and marks the ones that are not saved yet.
#pragma once
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <vector>

namespace weles {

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

} // namespace weles
