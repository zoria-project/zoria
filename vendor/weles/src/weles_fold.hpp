// SPDX-License-Identifier: MPL-2.0
// weles_fold.hpp — where a block of a text begins and ends when only its indentation tells: Python, YAML, plain text.
// Languages with brackets have their blocks from the highlighting (weles_editor.hpp).
#pragma once
#include <QTextBlock>

namespace weles {

// The lines a fold hides: from the one after `head` to `last`. `tail`: the last of them closes the block and is shown
// after the mark. Nothing to fold when `last` is -1.
struct Region {
    int last = -1;
    bool tail = false;
};
// a line's indentation in columns; -1: nothing on it
inline int indentOf(const QTextBlock &b, int tab) {
    int col = 0;
    for (const QChar c : b.text()) {
        if (c == '\t') col += tab - col % tab;
        else if (c == ' ') ++col;
        else if (!c.isSpace()) return col;
    }
    return -1;
}
inline Region indentRegion(const QTextBlock &head, int tab) {
    const int own = indentOf(head, tab);
    if (own < 0) return {};
    int last = -1, line = head.blockNumber();
    for (auto b = head.next(); b.isValid(); b = b.next()) {
        ++line;
        const int in = indentOf(b, tab);
        if (in < 0) continue;
        if (in > own) { last = line; continue; }
        if (last < 0 || in < own) break;
        // the bracket that closes it goes in as well, unless another block begins on that line
        const auto text = b.text().trimmed();
        auto after = b.next();
        while (after.isValid() && indentOf(after, tab) < 0) after = after.next();
        if (QString("})]").contains(text[0]) && !(after.isValid() && indentOf(after, tab) > in)) return {line, true};
        break;
    }
    return {last, false};
}

} // namespace weles
